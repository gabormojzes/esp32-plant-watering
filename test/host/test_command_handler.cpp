#include <doctest.h>
#include <driver/gpio.h>

#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <tuple>

#include "command_handler.hpp"
#include "hardware/adc_range.hpp"
#include "hardware/gpio_output.hpp"
#include "hardware/pump.hpp"
#include "irrigation_controller.hpp"
#include "irrigation_policy.hpp"
#include "shared/constants.hpp"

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

// The handler under test, handing pump requests to a real controller on a
// stubbed pin
struct Fixture {
    Fixture() {
        gpio_stub_level = 0;
        pump.init();
    }

    GpioOutput gpio_output{GpioOutput::Config{.pin = GPIO_NUM_22}};
    Pump pump{gpio_output};
    RuntimeSettings runtime_settings{RuntimeSettings::Config{
        .moisture_target = TARGET,
        .moisture_deadband = DEADBAND,
        .sensor_calibration = {.adc_min = ADC_MIN, .adc_max = ADC_MAX},
        .irrigation_run_length_us = RUN_LENGTH_US,
        .irrigation_wait_time_us = WAIT_TIME_US,
        .automatic_irrigation = true
    }};
    IrrigationPolicy irrigation_policy{
        runtime_settings, IrrigationPolicy::Config{.max_reading_age_us = 60 * US_PER_S}
    };
    IrrigationController irrigation_controller{
        pump,
        irrigation_policy,
        runtime_settings,
        IrrigationController::Config{.boot_lockout_us = 0}
    };
    CommandHandler handler{runtime_settings, irrigation_controller};
};

// A command carrying the pump requests and nothing else
Command pump_request_command(std::optional<bool> run, std::optional<bool> stop) {
    return {
        .sensor = {.calibration = NO_CALIBRATION},
        .irrigation =
            {.moisture_target = std::nullopt,
             .moisture_deadband = std::nullopt,
             .automatic = std::nullopt,
             .run_length_s = std::nullopt,
             .wait_time_s = std::nullopt},
        .pump = {.run = run, .stop = stop},
    };
}

}  // namespace

TEST_CASE("an empty command changes nothing") {
    Fixture fixture{};
    CHECK_FALSE(fixture.handler.handle({}, NOW_US));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(fixture.runtime_settings.irrigation_run_length() == RUN_LENGTH_US);
    CHECK(fixture.runtime_settings.irrigation_wait_time() == WAIT_TIME_US);
}

TEST_CASE("a command updates every field it carries") {
    Fixture fixture{};
    CHECK(fixture.handler.handle(
        {
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {.moisture_target = 75.0,
                 .moisture_deadband = 10.0,
                 .automatic = std::nullopt,
                 .run_length_s = 7,
                 .wait_time_s = 30},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.moisture_target() == 75.0f);
    CHECK(fixture.runtime_settings.moisture_deadband() == 10.0f);
    CHECK(fixture.runtime_settings.irrigation_run_length() == 7 * US_PER_S);
    CHECK(fixture.runtime_settings.irrigation_wait_time() == 30 * US_PER_S);
}

TEST_CASE("fields the command does not carry keep their values") {
    Fixture fixture{};
    CHECK(fixture.handler.handle(
        {
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {.moisture_target = std::nullopt,
                 .moisture_deadband = std::nullopt,
                 .automatic = std::nullopt,
                 .run_length_s = 7,
                 .wait_time_s = std::nullopt},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(fixture.runtime_settings.moisture_deadband() == DEADBAND);
    CHECK(fixture.runtime_settings.irrigation_run_length() == 7 * US_PER_S);
    CHECK(fixture.runtime_settings.irrigation_wait_time() == WAIT_TIME_US);
}

TEST_CASE("half a band carried judges itself against the half in use") {
    Fixture fixture{};
    // Fits around the target in use
    CHECK(fixture.handler.handle(
        {
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {.moisture_target = std::nullopt,
                 .moisture_deadband = 20.0,
                 .automatic = std::nullopt,
                 .run_length_s = std::nullopt,
                 .wait_time_s = std::nullopt},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(fixture.runtime_settings.moisture_deadband() == 20.0f);
    // That band no longer fits
    CHECK_FALSE(fixture.handler.handle(
        {
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {.moisture_target = 5.0,
                 .moisture_deadband = std::nullopt,
                 .automatic = std::nullopt,
                 .run_length_s = std::nullopt,
                 .wait_time_s = std::nullopt},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(fixture.runtime_settings.moisture_deadband() == 20.0f);
}

TEST_CASE("a band carried whole moves both halves at once") {
    Fixture fixture{};
    CHECK(fixture.handler.handle(
        {
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {.moisture_target = 5.0,
                 .moisture_deadband = 5.0,
                 .automatic = std::nullopt,
                 .run_length_s = std::nullopt,
                 .wait_time_s = std::nullopt},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.moisture_target() == 5.0f);
    CHECK(fixture.runtime_settings.moisture_deadband() == 5.0f);
}

TEST_CASE("a rejected value does not block the other fields") {
    Fixture fixture{};
    // The accepted field still counts as a change.
    CHECK(fixture.handler.handle(
        {
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {.moisture_target = 200.0,
                 .moisture_deadband = std::nullopt,
                 .automatic = std::nullopt,
                 .run_length_s = 7,
                 .wait_time_s = std::nullopt},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);  // Out of range, rejected
    CHECK(fixture.runtime_settings.irrigation_run_length() == 7 * US_PER_S);
}

TEST_CASE("every out-of-range value is rejected") {
    Fixture fixture{};
    CHECK_FALSE(fixture.handler.handle(
        {
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {.moisture_target = -1.0,
                 .moisture_deadband = std::nullopt,
                 .automatic = std::nullopt,
                 .run_length_s = 0,
                 .wait_time_s = -1},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(fixture.runtime_settings.irrigation_run_length() == RUN_LENGTH_US);
    CHECK(fixture.runtime_settings.irrigation_wait_time() == WAIT_TIME_US);
}

TEST_CASE("whole seconds carried as whole doubles are set") {
    Fixture fixture{};
    CHECK(fixture.handler.handle(
        {
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {.moisture_target = std::nullopt,
                 .moisture_deadband = std::nullopt,
                 .automatic = std::nullopt,
                 .run_length_s = 6.0,
                 .wait_time_s = std::nullopt},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.irrigation_run_length() == 6 * US_PER_S);
}

TEST_CASE("a command carrying only the values in use changes nothing") {
    Fixture fixture{};
    CHECK_FALSE(fixture.handler.handle(
        {
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {.moisture_target = TARGET,
                 .moisture_deadband = DEADBAND,
                 .automatic = true,
                 .run_length_s = RUN_LENGTH_S,
                 .wait_time_s = WAIT_TIME_S},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(fixture.runtime_settings.moisture_deadband() == DEADBAND);
    CHECK(fixture.runtime_settings.irrigation_run_length() == RUN_LENGTH_US);
    CHECK(fixture.runtime_settings.irrigation_wait_time() == WAIT_TIME_US);
    CHECK(fixture.runtime_settings.automatic_irrigation());
}

TEST_CASE("one changed field among values in use is a change") {
    SUBCASE("half of the band") {
        Fixture fixture{};
        CHECK(fixture.handler.handle(
            {
                .sensor = {.calibration = NO_CALIBRATION},
                .irrigation =
                    {.moisture_target = TARGET,
                     .moisture_deadband = 6.0,
                     .automatic = true,
                     .run_length_s = RUN_LENGTH_S,
                     .wait_time_s = WAIT_TIME_S},
                .pump = {.run = std::nullopt, .stop = std::nullopt},
            },
            NOW_US
        ));
        CHECK(fixture.runtime_settings.moisture_deadband() == 6.0f);
    }
    SUBCASE("the wait time") {
        Fixture fixture{};
        CHECK(fixture.handler.handle(
            {
                .sensor = {.calibration = NO_CALIBRATION},
                .irrigation =
                    {.moisture_target = TARGET,
                     .moisture_deadband = DEADBAND,
                     .automatic = true,
                     .run_length_s = RUN_LENGTH_S,
                     .wait_time_s = WAIT_TIME_S + 1},
                .pump = {.run = std::nullopt, .stop = std::nullopt},
            },
            NOW_US
        ));
        CHECK(fixture.runtime_settings.irrigation_wait_time() == WAIT_TIME_US + US_PER_S);
    }
    SUBCASE("automatic irrigation") {
        Fixture fixture{};
        CHECK(fixture.handler.handle(
            {
                .sensor = {.calibration = NO_CALIBRATION},
                .irrigation =
                    {.moisture_target = TARGET,
                     .moisture_deadband = DEADBAND,
                     .automatic = false,
                     .run_length_s = RUN_LENGTH_S,
                     .wait_time_s = WAIT_TIME_S},
                .pump = {.run = std::nullopt, .stop = std::nullopt},
            },
            NOW_US
        ));
        CHECK_FALSE(fixture.runtime_settings.automatic_irrigation());
    }
}

TEST_CASE("fractional seconds are ignored, not truncated") {
    Fixture fixture{};
    CHECK_FALSE(fixture.handler.handle(
        {
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {.moisture_target = std::nullopt,
                 .moisture_deadband = std::nullopt,
                 .automatic = std::nullopt,
                 .run_length_s = 2.7,
                 .wait_time_s = 0.5},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.irrigation_run_length() == RUN_LENGTH_US);
    CHECK(fixture.runtime_settings.irrigation_wait_time() == WAIT_TIME_US);
}

TEST_CASE("seconds too large for microseconds are ignored") {
    Fixture fixture{};
    CHECK_FALSE(fixture.handler.handle(
        {
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {.moisture_target = std::nullopt,
                 .moisture_deadband = std::nullopt,
                 .automatic = std::nullopt,
                 .run_length_s = 1e18,
                 .wait_time_s = -1e18},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.irrigation_run_length() == RUN_LENGTH_US);
    CHECK(fixture.runtime_settings.irrigation_wait_time() == WAIT_TIME_US);
}

TEST_CASE("percents on a tenth are set, however the double lands") {
    Fixture fixture{};
    CHECK(fixture.handler.handle(
        {
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {.moisture_target = 55.7,
                 .moisture_deadband = 0.3,
                 .automatic = std::nullopt,
                 .run_length_s = std::nullopt,
                 .wait_time_s = std::nullopt},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.moisture_target() == doctest::Approx(55.7f));
    CHECK(fixture.runtime_settings.moisture_deadband() == doctest::Approx(0.3f));
}

TEST_CASE("a percent that only just misses a tenth is set as that tenth") {
    Fixture fixture{};
    // 55.5, off by the last bits of a sender's arithmetic, is stored as the tenth.
    CHECK(fixture.handler.handle(
        {
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {.moisture_target = 55.50000000000005,
                 .moisture_deadband = 0.50000000000000044,
                 .automatic = std::nullopt,
                 .run_length_s = std::nullopt,
                 .wait_time_s = std::nullopt},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.moisture_target() == 55.5f);
    CHECK(fixture.runtime_settings.moisture_deadband() == 0.5f);
}

TEST_CASE("percents finer than a tenth are rounded onto one") {
    Fixture fixture{};
    CHECK(fixture.handler.handle(
        {
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {.moisture_target = 55.54,
                 .moisture_deadband = 0.26,
                 .automatic = std::nullopt,
                 .run_length_s = std::nullopt,
                 .wait_time_s = std::nullopt},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.moisture_target() == 55.5f);
    CHECK(fixture.runtime_settings.moisture_deadband() == 0.3f);
}

TEST_CASE("a percent that leaves the range once rounded drops the band") {
    Fixture fixture{};
    // Rounding comes first, and the range judges what would be set.
    CHECK_FALSE(fixture.handler.handle(
        {
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {.moisture_target = 100.06,
                 .moisture_deadband = 0.5,
                 .automatic = std::nullopt,
                 .run_length_s = std::nullopt,
                 .wait_time_s = std::nullopt},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(fixture.runtime_settings.moisture_deadband() == DEADBAND);
}

TEST_CASE("percents past what a double holds drop the band") {
    Fixture fixture{};
    constexpr double infinity{std::numeric_limits<double>::infinity()};
    CHECK_FALSE(fixture.handler.handle(
        {
            .sensor = {.calibration = NO_CALIBRATION},
            .irrigation =
                {.moisture_target = infinity,
                 .moisture_deadband = -infinity,
                 .automatic = std::nullopt,
                 .run_length_s = std::nullopt,
                 .wait_time_s = std::nullopt},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.moisture_target() == TARGET);
    CHECK(fixture.runtime_settings.moisture_deadband() == DEADBAND);
}

TEST_CASE("one unusable half drops the band, not just itself") {
    SUBCASE("the target is the unusable one") {
        Fixture fixture{};
        CHECK_FALSE(fixture.handler.handle(
            {
                .sensor = {.calibration = NO_CALIBRATION},
                .irrigation =
                    {.moisture_target = 150.0,
                     .moisture_deadband = 2.0,
                     .automatic = std::nullopt,
                     .run_length_s = std::nullopt,
                     .wait_time_s = std::nullopt},
                .pump = {.run = std::nullopt, .stop = std::nullopt},
            },
            NOW_US
        ));
        CHECK(fixture.runtime_settings.moisture_target() == TARGET);
        CHECK(fixture.runtime_settings.moisture_deadband() == DEADBAND);
    }
    SUBCASE("the deadband is the unusable one") {
        Fixture fixture{};
        CHECK_FALSE(fixture.handler.handle(
            {
                .sensor = {.calibration = NO_CALIBRATION},
                .irrigation =
                    {.moisture_target = 40.0,
                     .moisture_deadband = -1.0,
                     .automatic = std::nullopt,
                     .run_length_s = std::nullopt,
                     .wait_time_s = std::nullopt},
                .pump = {.run = std::nullopt, .stop = std::nullopt},
            },
            NOW_US
        ));
        CHECK(fixture.runtime_settings.moisture_target() == TARGET);
        CHECK(fixture.runtime_settings.moisture_deadband() == DEADBAND);
    }
}

TEST_CASE("a calibration carried whole moves both endpoints at once") {
    Fixture fixture{};
    CHECK(fixture.handler.handle(
        {
            .sensor = {.calibration = {.adc_min = 1200.0, .adc_max = 2900.0}},
            .irrigation =
                {.moisture_target = std::nullopt,
                 .moisture_deadband = std::nullopt,
                 .automatic = std::nullopt,
                 .run_length_s = std::nullopt,
                 .wait_time_s = std::nullopt},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(
        fixture.runtime_settings.sensor_calibration() ==
        SensorCalibration{.adc_min = 1200, .adc_max = 2900}
    );
}

TEST_CASE("half a calibration carried judges itself against the half in use") {
    Fixture fixture{};
    // Above the adc_min in use
    CHECK(fixture.handler.handle(
        {
            .sensor = {.calibration = {.adc_min = std::nullopt, .adc_max = 1500.0}},
            .irrigation =
                {.moisture_target = std::nullopt,
                 .moisture_deadband = std::nullopt,
                 .automatic = std::nullopt,
                 .run_length_s = std::nullopt,
                 .wait_time_s = std::nullopt},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(
        fixture.runtime_settings.sensor_calibration() ==
        SensorCalibration{.adc_min = ADC_MIN, .adc_max = 1500}
    );
    // Past that adc_max
    CHECK_FALSE(fixture.handler.handle(
        {
            .sensor = {.calibration = {.adc_min = 1600.0, .adc_max = std::nullopt}},
            .irrigation =
                {.moisture_target = std::nullopt,
                 .moisture_deadband = std::nullopt,
                 .automatic = std::nullopt,
                 .run_length_s = std::nullopt,
                 .wait_time_s = std::nullopt},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(
        fixture.runtime_settings.sensor_calibration() ==
        SensorCalibration{.adc_min = ADC_MIN, .adc_max = 1500}
    );
}

TEST_CASE("a count that is no whole raw count drops the calibration, not just itself") {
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
            CHECK_FALSE(fixture.handler.handle(
                {
                    .sensor = {.calibration = {.adc_min = unusable, .adc_max = 2900.0}},
                    .irrigation =
                        {.moisture_target = std::nullopt,
                         .moisture_deadband = std::nullopt,
                         .automatic = std::nullopt,
                         .run_length_s = std::nullopt,
                         .wait_time_s = std::nullopt},
                    .pump = {.run = std::nullopt, .stop = std::nullopt},
                },
                NOW_US
            ));
            CHECK(
                fixture.runtime_settings.sensor_calibration() ==
                SensorCalibration{.adc_min = ADC_MIN, .adc_max = ADC_MAX}
            );
        }
    }
    SUBCASE("the adc_max is the unusable one") {
        for (const double unusable : unusable_counts) {
            Fixture fixture{};
            CHECK_FALSE(fixture.handler.handle(
                {
                    .sensor = {.calibration = {.adc_min = 1200.0, .adc_max = unusable}},
                    .irrigation =
                        {.moisture_target = std::nullopt,
                         .moisture_deadband = std::nullopt,
                         .automatic = std::nullopt,
                         .run_length_s = std::nullopt,
                         .wait_time_s = std::nullopt},
                    .pump = {.run = std::nullopt, .stop = std::nullopt},
                },
                NOW_US
            ));
            CHECK(
                fixture.runtime_settings.sensor_calibration() ==
                SensorCalibration{.adc_min = ADC_MIN, .adc_max = ADC_MAX}
            );
        }
    }
}

TEST_CASE("an adc_max past what the ADC returns drops the calibration") {
    Fixture fixture{};
    CHECK_FALSE(fixture.handler.handle(
        {
            .sensor = {.calibration = {.adc_min = 1200.0, .adc_max = adc_range::MAX_RAW + 1.0}},
            .irrigation =
                {.moisture_target = std::nullopt,
                 .moisture_deadband = std::nullopt,
                 .automatic = std::nullopt,
                 .run_length_s = std::nullopt,
                 .wait_time_s = std::nullopt},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(
        fixture.runtime_settings.sensor_calibration() ==
        SensorCalibration{.adc_min = ADC_MIN, .adc_max = ADC_MAX}
    );
}

TEST_CASE("a rejected calibration does not block the band") {
    Fixture fixture{};
    CHECK(fixture.handler.handle(
        {
            .sensor = {.calibration = {.adc_min = ADC_MAX, .adc_max = ADC_MIN}},
            .irrigation =
                {.moisture_target = 60.0,
                 .moisture_deadband = std::nullopt,
                 .automatic = std::nullopt,
                 .run_length_s = std::nullopt,
                 .wait_time_s = std::nullopt},
            .pump = {.run = std::nullopt, .stop = std::nullopt},
        },
        NOW_US
    ));
    CHECK(fixture.runtime_settings.moisture_target() == 60.0f);
    CHECK(
        fixture.runtime_settings.sensor_calibration() ==
        SensorCalibration{.adc_min = ADC_MIN, .adc_max = ADC_MAX}
    );
}

TEST_CASE("automatic irrigation is turned off and back on as carried") {
    Fixture fixture{};
    Command command{};
    command.irrigation.automatic = false;
    CHECK(fixture.handler.handle(command, NOW_US));
    CHECK_FALSE(fixture.runtime_settings.automatic_irrigation());
    command.irrigation.automatic = true;
    CHECK(fixture.handler.handle(command, NOW_US));
    CHECK(fixture.runtime_settings.automatic_irrigation());
}

TEST_CASE("a run request starts the pump, and a stop request ends the run") {
    Fixture fixture{};
    CHECK_FALSE(fixture.handler.handle(pump_request_command(true, std::nullopt), NOW_US));
    CHECK(fixture.pump.is_on());
    CHECK_FALSE(fixture.handler.handle(pump_request_command(std::nullopt, true), NOW_US));
    CHECK_FALSE(fixture.pump.is_on());
}

TEST_CASE("a stop outranks a run carried alongside it") {
    Fixture fixture{};
    std::ignore = fixture.handler.handle(pump_request_command(true, std::nullopt), NOW_US);
    REQUIRE(fixture.pump.is_on());
    std::ignore = fixture.handler.handle(pump_request_command(true, true), NOW_US);
    CHECK_FALSE(fixture.pump.is_on());
}

TEST_CASE("the pump is asked for nothing unless a flag is true") {
    Fixture fixture{};
    std::ignore = fixture.handler.handle({}, NOW_US);
    std::ignore = fixture.handler.handle(pump_request_command(false, false), NOW_US);
    CHECK_FALSE(fixture.pump.is_on());
    // A stop carried as false holds back nothing.
    std::ignore = fixture.handler.handle(pump_request_command(true, false), NOW_US);
    CHECK(fixture.pump.is_on());
}

TEST_CASE("pump requests change no setting") {
    Fixture fixture{};
    CHECK_FALSE(fixture.handler.handle(pump_request_command(true, true), NOW_US));
}
