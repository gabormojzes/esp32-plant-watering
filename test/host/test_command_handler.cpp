#include <doctest.h>
#include <driver/gpio.h>

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <string_view>
#include <tuple>

#include "command_handler.hpp"
#include "fake_system_time.hpp"
#include "hardware/adc_range.hpp"
#include "hardware/gpio_output.hpp"
#include "hardware/pump.hpp"
#include "irrigation_controller.hpp"
#include "irrigation_policy.hpp"
#include "quiet_window.hpp"
#include "shared/constants.hpp"
#include "shared/time_utils.hpp"
#include "shared/time_zone_utils.hpp"
#include "time/time_info.hpp"
#include "time/time_manager.hpp"

using constants::US_PER_MS;
using constants::US_PER_S;

namespace {

constexpr float TARGET{50.0f};
constexpr float DEADBAND{5.0f};
constexpr std::uint16_t ADC_MIN{1000};
constexpr std::uint16_t ADC_MAX{3000};
constexpr Command::Sensor::Calibration NO_CALIBRATION{
    .adc_min = std::nullopt, .adc_max = std::nullopt
};
constexpr std::int64_t RUN_LENGTH_US{5 * US_PER_S};
constexpr std::int64_t WAIT_TIME_US{60 * US_PER_S};
// The same two settings as a command carries them
constexpr double RUN_LENGTH_S{static_cast<double>(RUN_LENGTH_US) / static_cast<double>(US_PER_S)};
constexpr double WAIT_TIME_S{static_cast<double>(WAIT_TIME_US) / static_cast<double>(US_PER_S)};
constexpr std::int64_t NOW_US{0};

constexpr QuietWindow QUIET_WINDOW{.enabled = false, .start_s = 79200, .end_s = 21600};

// Five characters as the decoder hands them on, unchecked
time_utils::TimeOfDayText clock_text(std::string_view text) {
    time_utils::TimeOfDayText copy{};
    std::ranges::copy(text.substr(0, copy.size() - 1), copy.begin());
    return copy;
}

// In UTC, where every local time in the span is one the clock has
constexpr TimeManager::Config UTC{.zone = "UTC", .rule = {}};

// The handler under test, handing pump requests to a real controller on a
// stubbed pin. The device time starts unset.
struct Fixture {
    explicit Fixture(const TimeManager::Config& time_manager_config = UTC)
        : time_manager{time_manager_config, {}} {
        fake_system_time::now_us = 0;
        gpio_stub_level = 0;
        pump.init();
    }

    GpioOutput gpio_output{GpioOutput::Config{.pin = GPIO_NUM_22, .settle_time_us = 1 * US_PER_MS}};
    Pump pump{gpio_output};
    RuntimeSettings runtime_settings{RuntimeSettings::Config{
        .moisture_target = TARGET,
        .moisture_deadband = DEADBAND,
        .sensor_calibration = {.adc_min = ADC_MIN, .adc_max = ADC_MAX},
        .irrigation_run_length_us = RUN_LENGTH_US,
        .irrigation_wait_time_us = WAIT_TIME_US,
        .automatic_irrigation = true,
        .quiet_window = QUIET_WINDOW,
    }};
    TimeManager time_manager;
    IrrigationPolicy irrigation_policy{
        runtime_settings,
        time_manager,
        IrrigationPolicy::Config{.max_reading_age_us = 60 * US_PER_S}
    };
    IrrigationController irrigation_controller{
        pump,
        irrigation_policy,
        runtime_settings,
        IrrigationController::Config{.boot_lockout_us = 0}
    };
    CommandHandler handler{runtime_settings, irrigation_controller, time_manager};

    // Handles the command. False when it is refused or changes nothing.
    bool apply(const Command& command) {
        return handler.handle(command, NOW_US);
    }
};

// A command carrying the pump requests and nothing else
Command pump_request_command(std::optional<bool> run, std::optional<bool> stop) {
    return {
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = std::nullopt,
                .moisture_deadband = std::nullopt,
                .automatic = std::nullopt,
                .run_length_s = std::nullopt,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = run, .stop = stop},
    };
}

}  // namespace

TEST_CASE("an empty command changes nothing") {
    Fixture fixture{};
    CHECK_FALSE(fixture.apply({}));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(fixture.runtime_settings.irrigation_run_length() == RUN_LENGTH_US);
    CHECK(fixture.runtime_settings.irrigation_wait_time() == WAIT_TIME_US);
}

TEST_CASE("a command updates every field it carries") {
    Fixture fixture{};
    CHECK(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = 75.0,
                .moisture_deadband = 10.0,
                .automatic = std::nullopt,
                .run_length_s = 7,
                .wait_time_s = 30,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.moisture_target() == 75.0f);
    CHECK(fixture.runtime_settings.moisture_deadband() == 10.0f);
    CHECK(fixture.runtime_settings.irrigation_run_length() == 7 * US_PER_S);
    CHECK(fixture.runtime_settings.irrigation_wait_time() == 30 * US_PER_S);
}

TEST_CASE("fields the command does not carry keep their values") {
    Fixture fixture{};
    CHECK(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = std::nullopt,
                .moisture_deadband = std::nullopt,
                .automatic = std::nullopt,
                .run_length_s = 7,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(fixture.runtime_settings.moisture_deadband() == DEADBAND);
    CHECK(fixture.runtime_settings.irrigation_run_length() == 7 * US_PER_S);
    CHECK(fixture.runtime_settings.irrigation_wait_time() == WAIT_TIME_US);
}

TEST_CASE("half a band refuses the command, whichever half it is") {
    Fixture fixture{};
    CHECK_FALSE(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = std::nullopt,
                .moisture_deadband = 20.0,
                .automatic = std::nullopt,
                .run_length_s = std::nullopt,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK_FALSE(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = 5.0,
                .moisture_deadband = std::nullopt,
                .automatic = std::nullopt,
                .run_length_s = std::nullopt,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(fixture.runtime_settings.moisture_deadband() == DEADBAND);
}

TEST_CASE("a band carried whole moves both halves at once") {
    Fixture fixture{};
    CHECK(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = 5.0,
                .moisture_deadband = 5.0,
                .automatic = std::nullopt,
                .run_length_s = std::nullopt,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.moisture_target() == 5.0f);
    CHECK(fixture.runtime_settings.moisture_deadband() == 5.0f);
}

TEST_CASE("one invalid field refuses the whole command") {
    Fixture fixture{};
    CHECK_FALSE(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = 200.0,
                .moisture_deadband = DEADBAND,
                .automatic = std::nullopt,
                .run_length_s = 7,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(fixture.runtime_settings.irrigation_run_length() == RUN_LENGTH_US);
}

TEST_CASE("out-of-range values refuse the command") {
    Fixture fixture{};
    CHECK_FALSE(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = -1.0,
                .moisture_deadband = DEADBAND,
                .automatic = std::nullopt,
                .run_length_s = 0,
                .wait_time_s = -1,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(fixture.runtime_settings.irrigation_run_length() == RUN_LENGTH_US);
    CHECK(fixture.runtime_settings.irrigation_wait_time() == WAIT_TIME_US);
}

TEST_CASE("whole seconds carried as whole doubles are set") {
    Fixture fixture{};
    CHECK(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = std::nullopt,
                .moisture_deadband = std::nullopt,
                .automatic = std::nullopt,
                .run_length_s = 6.0,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.irrigation_run_length() == 6 * US_PER_S);
}

TEST_CASE("a command carrying only the values in use changes nothing") {
    Fixture fixture{};
    CHECK_FALSE(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = TARGET,
                .moisture_deadband = DEADBAND,
                .automatic = true,
                .run_length_s = RUN_LENGTH_S,
                .wait_time_s = WAIT_TIME_S,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(fixture.runtime_settings.moisture_deadband() == DEADBAND);
    CHECK(fixture.runtime_settings.irrigation_run_length() == RUN_LENGTH_US);
    CHECK(fixture.runtime_settings.irrigation_wait_time() == WAIT_TIME_US);
    CHECK(fixture.runtime_settings.automatic_irrigation());
}

TEST_CASE("one changed field among values in use is a change") {
    SUBCASE("the deadband") {
        Fixture fixture{};
        CHECK(fixture.apply({
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {
                    .moisture_target = TARGET,
                    .moisture_deadband = 6.0,
                    .automatic = true,
                    .run_length_s = RUN_LENGTH_S,
                    .wait_time_s = WAIT_TIME_S,
                },
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        }));
        CHECK(fixture.runtime_settings.moisture_deadband() == 6.0f);
    }
    SUBCASE("the wait time") {
        Fixture fixture{};
        CHECK(fixture.apply({
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {
                    .moisture_target = TARGET,
                    .moisture_deadband = DEADBAND,
                    .automatic = true,
                    .run_length_s = RUN_LENGTH_S,
                    .wait_time_s = WAIT_TIME_S + 1,
                },
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        }));
        CHECK(fixture.runtime_settings.irrigation_wait_time() == WAIT_TIME_US + US_PER_S);
    }
    SUBCASE("automatic irrigation") {
        Fixture fixture{};
        CHECK(fixture.apply({
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {
                    .moisture_target = TARGET,
                    .moisture_deadband = DEADBAND,
                    .automatic = false,
                    .run_length_s = RUN_LENGTH_S,
                    .wait_time_s = WAIT_TIME_S,
                },
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        }));
        CHECK_FALSE(fixture.runtime_settings.automatic_irrigation());
    }
}

TEST_CASE("fractional seconds refuse the command rather than being truncated") {
    Fixture fixture{};
    CHECK_FALSE(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = std::nullopt,
                .moisture_deadband = std::nullopt,
                .automatic = std::nullopt,
                .run_length_s = 2.7,
                .wait_time_s = 0.5,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.irrigation_run_length() == RUN_LENGTH_US);
    CHECK(fixture.runtime_settings.irrigation_wait_time() == WAIT_TIME_US);
}

TEST_CASE("seconds too large for microseconds refuse the command") {
    Fixture fixture{};
    CHECK_FALSE(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = std::nullopt,
                .moisture_deadband = std::nullopt,
                .automatic = std::nullopt,
                .run_length_s = 1e18,
                .wait_time_s = -1e18,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.irrigation_run_length() == RUN_LENGTH_US);
    CHECK(fixture.runtime_settings.irrigation_wait_time() == WAIT_TIME_US);
}

TEST_CASE("percents on a tenth are set, however the double lands") {
    Fixture fixture{};
    CHECK(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = 55.7,
                .moisture_deadband = 0.3,
                .automatic = std::nullopt,
                .run_length_s = std::nullopt,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.moisture_target() == doctest::Approx(55.7f));
    CHECK(fixture.runtime_settings.moisture_deadband() == doctest::Approx(0.3f));
}

TEST_CASE("a percent that only just misses a tenth is set as that tenth") {
    Fixture fixture{};
    // 55.5, off by the last bits of a sender's arithmetic, is stored as the tenth.
    CHECK(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = 55.50000000000005,
                .moisture_deadband = 0.50000000000000044,
                .automatic = std::nullopt,
                .run_length_s = std::nullopt,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.moisture_target() == 55.5f);
    CHECK(fixture.runtime_settings.moisture_deadband() == 0.5f);
}

TEST_CASE("percents finer than a tenth are rounded onto one") {
    Fixture fixture{};
    CHECK(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = 55.54,
                .moisture_deadband = 0.26,
                .automatic = std::nullopt,
                .run_length_s = std::nullopt,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.moisture_target() == 55.5f);
    CHECK(fixture.runtime_settings.moisture_deadband() == 0.3f);
}

TEST_CASE("a percent that leaves the range once rounded refuses the command") {
    Fixture fixture{};
    // Rounding comes first, and the range judges what would be set.
    CHECK_FALSE(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = 100.06,
                .moisture_deadband = 0.5,
                .automatic = std::nullopt,
                .run_length_s = std::nullopt,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(fixture.runtime_settings.moisture_deadband() == DEADBAND);
}

TEST_CASE("percents past what a double holds refuse the command") {
    Fixture fixture{};
    constexpr double infinity{std::numeric_limits<double>::infinity()};
    CHECK_FALSE(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = infinity,
                .moisture_deadband = -infinity,
                .automatic = std::nullopt,
                .run_length_s = std::nullopt,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(fixture.runtime_settings.moisture_deadband() == DEADBAND);
}

TEST_CASE("an unusable half of the band refuses the command") {
    SUBCASE("the target is the unusable one") {
        Fixture fixture{};
        CHECK_FALSE(fixture.apply({
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {
                    .moisture_target = 150.0,
                    .moisture_deadband = 2.0,
                    .automatic = std::nullopt,
                    .run_length_s = std::nullopt,
                    .wait_time_s = std::nullopt,
                },
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        }));
        CHECK(fixture.runtime_settings.moisture_target() == TARGET);
        CHECK(fixture.runtime_settings.moisture_deadband() == DEADBAND);
    }
    SUBCASE("the deadband is the unusable one") {
        Fixture fixture{};
        CHECK_FALSE(fixture.apply({
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {
                    .moisture_target = 40.0,
                    .moisture_deadband = -1.0,
                    .automatic = std::nullopt,
                    .run_length_s = std::nullopt,
                    .wait_time_s = std::nullopt,
                },
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        }));
        CHECK(fixture.runtime_settings.moisture_target() == TARGET);
        CHECK(fixture.runtime_settings.moisture_deadband() == DEADBAND);
    }
}

TEST_CASE("a calibration carried whole moves both endpoints at once") {
    Fixture fixture{};
    CHECK(fixture.apply({
        .sensor = {.calibration = {.adc_min = 1200.0, .adc_max = 2900.0}},
        .irrigation =
            {
                .moisture_target = std::nullopt,
                .moisture_deadband = std::nullopt,
                .automatic = std::nullopt,
                .run_length_s = std::nullopt,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(
        fixture.runtime_settings.sensor_calibration() ==
        SensorCalibration{.adc_min = 1200, .adc_max = 2900}
    );
}

TEST_CASE("half a calibration refuses the command, whichever half it is") {
    Fixture fixture{};
    CHECK_FALSE(fixture.apply({
        .sensor = {.calibration = {.adc_min = std::nullopt, .adc_max = 1500.0}},
        .irrigation =
            {
                .moisture_target = std::nullopt,
                .moisture_deadband = std::nullopt,
                .automatic = std::nullopt,
                .run_length_s = std::nullopt,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK_FALSE(fixture.apply({
        .sensor = {.calibration = {.adc_min = 1200.0, .adc_max = std::nullopt}},
        .irrigation =
            {
                .moisture_target = std::nullopt,
                .moisture_deadband = std::nullopt,
                .automatic = std::nullopt,
                .run_length_s = std::nullopt,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(
        fixture.runtime_settings.sensor_calibration() ==
        SensorCalibration{.adc_min = ADC_MIN, .adc_max = ADC_MAX}
    );
}

TEST_CASE("a count that is no whole raw count refuses the command") {
    const std::initializer_list<double> unusable_counts{
        1200.5,
        -1.0,
        70000.0,
        std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::infinity()
    };
    SUBCASE("the adc_min is the unusable one") {
        for (const double unusable : unusable_counts) {
            Fixture fixture{};
            CHECK_FALSE(fixture.apply({
                .sensor = {.calibration = {.adc_min = unusable, .adc_max = 2900.0}},
                .irrigation =
                    {
                        .moisture_target = std::nullopt,
                        .moisture_deadband = std::nullopt,
                        .automatic = std::nullopt,
                        .run_length_s = std::nullopt,
                        .wait_time_s = std::nullopt,
                    },
                .pump = {.run = std::nullopt, .stop = std::nullopt},
            }));
            CHECK(
                fixture.runtime_settings.sensor_calibration() ==
                SensorCalibration{.adc_min = ADC_MIN, .adc_max = ADC_MAX}
            );
        }
    }
    SUBCASE("the adc_max is the unusable one") {
        for (const double unusable : unusable_counts) {
            Fixture fixture{};
            CHECK_FALSE(fixture.apply({
                .sensor = {.calibration = {.adc_min = 1200.0, .adc_max = unusable}},
                .irrigation =
                    {
                        .moisture_target = std::nullopt,
                        .moisture_deadband = std::nullopt,
                        .automatic = std::nullopt,
                        .run_length_s = std::nullopt,
                        .wait_time_s = std::nullopt,
                    },
                .pump = {.run = std::nullopt, .stop = std::nullopt},
            }));
            CHECK(
                fixture.runtime_settings.sensor_calibration() ==
                SensorCalibration{.adc_min = ADC_MIN, .adc_max = ADC_MAX}
            );
        }
    }
}

TEST_CASE("an adc_max past what the ADC returns refuses the command") {
    Fixture fixture{};
    CHECK_FALSE(fixture.apply({
        .sensor = {.calibration = {.adc_min = 1200.0, .adc_max = adc_range::MAX_RAW + 1.0}},
        .irrigation =
            {
                .moisture_target = std::nullopt,
                .moisture_deadband = std::nullopt,
                .automatic = std::nullopt,
                .run_length_s = std::nullopt,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(
        fixture.runtime_settings.sensor_calibration() ==
        SensorCalibration{.adc_min = ADC_MIN, .adc_max = ADC_MAX}
    );
}

TEST_CASE("a swapped calibration refuses a valid band sent with it") {
    Fixture fixture{};
    CHECK_FALSE(fixture.apply({
        .sensor = {.calibration = {.adc_min = ADC_MAX, .adc_max = ADC_MIN}},
        .irrigation =
            {
                .moisture_target = 60.0,
                .moisture_deadband = DEADBAND,
                .automatic = std::nullopt,
                .run_length_s = std::nullopt,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(
        fixture.runtime_settings.sensor_calibration() ==
        SensorCalibration{.adc_min = ADC_MIN, .adc_max = ADC_MAX}
    );
}

TEST_CASE("automatic irrigation is turned off and back on as carried") {
    Fixture fixture{};
    CHECK(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = std::nullopt,
                .moisture_deadband = std::nullopt,
                .automatic = false,
                .run_length_s = std::nullopt,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK_FALSE(fixture.runtime_settings.automatic_irrigation());
    CHECK(fixture.apply({
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {
                .moisture_target = std::nullopt,
                .moisture_deadband = std::nullopt,
                .automatic = true,
                .run_length_s = std::nullopt,
                .wait_time_s = std::nullopt,
            },
        .pump = {.run = std::nullopt, .stop = std::nullopt},
    }));
    CHECK(fixture.runtime_settings.automatic_irrigation());
}

TEST_CASE("a run request starts the pump, and a stop request ends the run") {
    Fixture fixture{};
    CHECK_FALSE(fixture.apply(pump_request_command(true, std::nullopt)));
    CHECK(fixture.pump.is_on());
    CHECK_FALSE(fixture.apply(pump_request_command(std::nullopt, true)));
    CHECK_FALSE(fixture.pump.is_on());
}

TEST_CASE("a stop outranks a run carried alongside it") {
    Fixture fixture{};
    std::ignore = fixture.apply(pump_request_command(true, std::nullopt));
    REQUIRE(fixture.pump.is_on());
    std::ignore = fixture.apply(pump_request_command(true, true));
    CHECK_FALSE(fixture.pump.is_on());
}

TEST_CASE("the pump is asked for nothing unless a flag is true") {
    Fixture fixture{};
    std::ignore = fixture.apply({});
    std::ignore = fixture.apply(pump_request_command(false, false));
    CHECK_FALSE(fixture.pump.is_on());
    // A stop carried as false holds back nothing.
    std::ignore = fixture.apply(pump_request_command(true, false));
    CHECK(fixture.pump.is_on());
}

TEST_CASE("a pump request in a refused command is refused with it") {
    Fixture fixture{};
    Command command{pump_request_command(true, std::nullopt)};
    command.irrigation.run_length_s = 0;
    CHECK_FALSE(fixture.apply(command));
    CHECK_FALSE(fixture.pump.is_on());
}

TEST_CASE("pump requests change no setting") {
    Fixture fixture{};
    CHECK_FALSE(fixture.apply(pump_request_command(true, true)));
}

TEST_CASE("a quiet window carried whole is set as sent") {
    Fixture fixture{};
    Command command{};
    command.irrigation.quiet_window = {
        .enabled = true, .start = clock_text("23:00"), .end = clock_text("07:00")
    };
    CHECK(fixture.apply(command));
    CHECK(
        fixture.runtime_settings.quiet_window() ==
        QuietWindow{.enabled = true, .start_s = 82800, .end_s = 25200}
    );
}

TEST_CASE("the quiet window flag alone keeps the start and end in use") {
    Fixture fixture{};
    Command command{};
    command.irrigation.quiet_window.enabled = true;
    CHECK(fixture.apply(command));
    CHECK(
        fixture.runtime_settings.quiet_window() ==
        QuietWindow{.enabled = true, .start_s = 79200, .end_s = 21600}
    );
}

TEST_CASE("start and end without the flag keep the flag in use") {
    Fixture fixture{};
    Command command{};
    command.irrigation.quiet_window = {
        .enabled = std::nullopt, .start = clock_text("23:00"), .end = clock_text("05:00")
    };
    CHECK(fixture.apply(command));
    CHECK(
        fixture.runtime_settings.quiet_window() ==
        QuietWindow{.enabled = false, .start_s = 82800, .end_s = 18000}
    );
}

TEST_CASE("half a quiet window refuses the command, whichever half it is") {
    for (const Command::QuietWindow& sent :
         {Command::QuietWindow{.enabled = true, .start = clock_text("06:00"), .end = std::nullopt},
          Command::QuietWindow{
              .enabled = std::nullopt, .start = std::nullopt, .end = clock_text("05:00")
          }}) {
        Fixture fixture{};
        Command command{};
        command.irrigation.quiet_window = sent;
        CHECK_FALSE(fixture.apply(command));
        CHECK(fixture.runtime_settings.quiet_window() == QUIET_WINDOW);
    }
}

TEST_CASE("an end that is not HH:MM refuses the command") {
    for (const std::string_view sent : {"24:00", "22:60", "22-00", "ab:cd", "-1:00", " 7:00", ""}) {
        CAPTURE(sent);
        for (const Command::QuietWindow& window :
             {Command::QuietWindow{
                  .enabled = true, .start = clock_text(sent), .end = clock_text("07:00")
              },
              Command::QuietWindow{
                  .enabled = true, .start = clock_text("23:00"), .end = clock_text(sent)
              }}) {
            Fixture fixture{};
            Command command{};
            command.irrigation.quiet_window = window;
            CHECK_FALSE(fixture.apply(command));
            CHECK(fixture.runtime_settings.quiet_window() == QUIET_WINDOW);
        }
    }
}

TEST_CASE("ends that meet refuse the command") {
    Fixture fixture{};
    Command command{};
    command.irrigation.quiet_window = {
        .enabled = true, .start = clock_text("07:00"), .end = clock_text("07:00")
    };
    CHECK_FALSE(fixture.apply(command));
    CHECK(fixture.runtime_settings.quiet_window() == QUIET_WINDOW);
}

TEST_CASE("a command without a local time leaves the time unset") {
    Fixture fixture{};
    std::ignore = fixture.apply({});
    CHECK(std::string_view{fixture.time_manager.info().source} == "none");
}

TEST_CASE("a local time in whole seconds within the span is set") {
    for (const double local_s : {0.0, 1795000000.0, static_cast<double>(time_utils::MAX_TIME_S)}) {
        CAPTURE(local_s);
        Fixture fixture{};
        Command command{};
        command.device.time.local_s = local_s;
        std::ignore = fixture.apply(command);
        const TimeInfo info{fixture.time_manager.info()};
        CHECK(std::string_view{info.source} == "manual");
        CHECK(info.local_s == static_cast<std::int64_t>(local_s));
    }
}

TEST_CASE("a fraction or a local time outside the span refuses the command") {
    for (const double local_s :
         {1795000000.5,
          -1.0,
          static_cast<double>(time_utils::MAX_TIME_S) + 1.0,
          std::numeric_limits<double>::infinity(),
          std::numeric_limits<double>::quiet_NaN()}) {
        CAPTURE(local_s);
        Fixture fixture{};
        Command command{};
        command.irrigation.run_length_s = 7;
        command.device.time.local_s = local_s;
        CHECK_FALSE(fixture.apply(command));
        CHECK(fixture.runtime_settings.irrigation_run_length() == RUN_LENGTH_US);
        CHECK(std::string_view{fixture.time_manager.info().source} == "none");
    }
}

TEST_CASE("a local time the zone's clock skips refuses the command") {
    Fixture fixture{{
        .zone = "Europe/Berlin",
        .rule = time_zone_utils::parse_posix_tz("CET-1CEST,M3.5.0,M10.5.0/3")
                    .value_or(time_zone_utils::TimeZoneRule{}),
    }};
    // 02:30 on the last Sunday of March 2027, when Berlin's clock jumps from 02:00 to 03:00
    constexpr std::int64_t skipped_s{
        (time_utils::days_from_civil({.year = 2027, .month = 3, .day = 28}) *
         constants::S_PER_DAY) +
        (2 * constants::S_PER_HOUR) + (30 * constants::S_PER_MIN)
    };
    Command command{pump_request_command(true, std::nullopt)};
    command.device.time.local_s = static_cast<double>(skipped_s);
    CHECK_FALSE(fixture.apply(command));
    CHECK(std::string_view{fixture.time_manager.info().source} == "none");
    CHECK_FALSE(fixture.pump.is_on());
    // An hour later the clock has it.
    command.device.time.local_s = static_cast<double>(skipped_s + constants::S_PER_HOUR);
    std::ignore = fixture.apply(command);
    CHECK(fixture.time_manager.info().local_s == skipped_s + constants::S_PER_HOUR);
    CHECK(fixture.pump.is_on());
}
