#include <doctest.h>
#include <driver/gpio.h>
#include <esp_adc/adc_oneshot.h>
#include <esp_event.h>
#include <esp_netif.h>
#include <nvs.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "application.hpp"
#include "fake_time_provider.hpp"
#include "fake_web_host.hpp"
#include "hardware/adc_reader.hpp"
#include "hardware/gpio_output.hpp"
#include "hardware/sensor.hpp"
#include "irrigation_policy.hpp"
#include "network/null_network_provider.hpp"
#include "shared/constants.hpp"
#include "shared/time_utils.hpp"
#include "shared/time_zone_utils.hpp"
#include "system_info.hpp"
#include "time/time_info.hpp"
#include "time/time_manager.hpp"
#include "time/time_provider.hpp"

using constants::US_PER_MS;
using constants::US_PER_S;

// The device's own figures, which the host has none of.
std::optional<float> system_info::chip_temperature() {
    return std::nullopt;
}

HeapInfo system_info::heap() {
    return {};
}

void system_info::log_memory_stats() {}

namespace {

constexpr float TARGET{50.0f};
constexpr float DEADBAND{5.0f};
constexpr std::uint16_t ADC_MIN{1000};
constexpr std::uint16_t ADC_MAX{3000};
constexpr double RUN_LENGTH_S{5.0};
constexpr std::int64_t RUN_LENGTH_US{5 * US_PER_S};
constexpr std::int64_t WAIT_TIME_US{60 * US_PER_S};
// A run length a command sets, longer than the one in use
constexpr double NEW_RUN_LENGTH_S{20.0};
constexpr std::int64_t NEW_RUN_LENGTH_US{20 * US_PER_S};
constexpr float NEW_TARGET{40.0f};

// The first tick of every case
constexpr std::int64_t START_US{1 * US_PER_S};
// The most commands Application takes in one tick
constexpr std::size_t COMMANDS_PER_TICK{4};

struct FakeIndicator : Indicator {
    void init() override {}
    void update(std::int64_t /*now_us*/) override {}
};

// Hands over the commands a test queued, one per poll, in order.
class FakeMessaging : public Messaging {
public:
    void start() override {}

    [[nodiscard]] std::optional<Command> poll() override {
        if (next_ == count_) {
            return std::nullopt;
        }
        return commands_[next_++];
    }

    void send(const Telemetry& /*telemetry*/) override {}
    void describe(MessagingInfo& /*messaging_info*/) const override {}

    void queue(const Command& command) {
        REQUIRE(count_ < commands_.size());
        commands_[count_++] = command;
    }

    std::size_t pending() const {
        return count_ - next_;
    }

private:
    std::array<Command, 8> commands_{};
    std::size_t count_{0};
    std::size_t next_{0};
};

Command run_length_command(double run_length_s) {
    Command command{};
    command.irrigation.run_length_s = run_length_s;
    return command;
}

// A new target, with the deadband in use as its other half
Command target_command(double target) {
    Command command{};
    command.irrigation.moisture_target = target;
    command.irrigation.moisture_deadband = DEADBAND;
    return command;
}

Command run_command() {
    Command command{};
    command.pump.run = true;
    return command;
}

Command time_command(double local_s) {
    Command command{};
    command.device.time.local_s = local_s;
    return command;
}

// Berlin, which has summer time
constexpr char ZONE[]{"Europe/Berlin"};
constexpr time_zone_utils::TimeZoneRule ZONE_RULE{
    time_zone_utils::parse_posix_tz("CET-1CEST,M3.5.0,M10.5.0/3")
        .value_or(time_zone_utils::TimeZoneRule{})
};

// Noon on 15 January 2027 on a local clock, clear of any zone's clock changes
constexpr std::int64_t LOCAL_NOON_S{
    (time_utils::days_from_civil({.year = 2027, .month = 1, .day = 15}) * constants::S_PER_DAY) +
    (12 * constants::S_PER_HOUR)
};

Command stop_command() {
    Command command{};
    command.pump.stop = true;
    return command;
}

// An initialized Application over real components, on stubbed hardware and
// flash. No sensor task runs, which leaves the pump to requests alone.
struct Fixture {
    Fixture() {
        adc_stub_reset();
        nvs_stub_reset();
        gpio_stub_level = 0;
        application.init();
        // Bring-up commits when it erases a table it cannot use. Only the commits
        // after it are a tick's.
        nvs_stub_commits = 0;
    }

    AdcReader adc_reader{{.unit = ADC_UNIT_1, .channel = ADC_CHANNEL_0}};
    Sensor sensor{adc_reader};
    SensorSampler sensor_sampler{
        sensor, {.sensor_calibration = {.adc_min = ADC_MIN, .adc_max = ADC_MAX}, .ema_alpha = 0.2f}
    };
    PeriodicTask<SensorSampler> sensor_task{{.period_ms = 1000, .name = "sensor"}, sensor_sampler};
    GpioOutput gpio_output{GpioOutput::Config{.pin = GPIO_NUM_22, .settle_time_us = 1 * US_PER_MS}};
    Pump pump{gpio_output};
    FakeIndicator indicator{};
    NullNetworkProvider network_provider{};
    FakeMessaging messaging{};
    FakeWebHost web_host{};
    RuntimeSettings runtime_settings{{
        .moisture_target = TARGET,
        .moisture_deadband = DEADBAND,
        .sensor_calibration = {.adc_min = ADC_MIN, .adc_max = ADC_MAX},
        .irrigation_run_length_us = RUN_LENGTH_US,
        .irrigation_wait_time_us = WAIT_TIME_US,
        .automatic_irrigation = true,
        .quiet_window = {},
    }};
    RuntimeSettingsStore runtime_settings_store{runtime_settings, {.version = 1}};
    FakeTimeProvider time_provider{};
    std::array<TimeProvider*, 1> time_providers{&time_provider};
    TimeManager time_manager{{.zone = ZONE, .rule = ZONE_RULE}, time_providers};
    IrrigationPolicy irrigation_policy{
        runtime_settings, time_manager, {.max_reading_age_us = 60 * US_PER_S}
    };
    IrrigationController irrigation_controller{
        pump, irrigation_policy, runtime_settings, {.boot_lockout_us = 0}
    };
    CommandHandler command_handler{runtime_settings, irrigation_controller, time_manager};
    TelemetryAssembler telemetry_assembler{
        "Device1", "0.0.0", "0000000", "ESP32-C6", "v0.1", "powerOn", false
    };
    FaultStore fault_store{};
    Application application{
        {.telemetry_interval_us = 10 * US_PER_S},
        {
            .sensor_sampler = sensor_sampler,
            .pump = pump,
            .indicator = indicator,
            .network_provider = network_provider,
            .messaging = messaging,
            .web_host = web_host,
            .sensor_task = sensor_task,
            .irrigation_controller = irrigation_controller,
            .command_handler = command_handler,
            .runtime_settings = runtime_settings,
            .runtime_settings_store = runtime_settings_store,
            .time_manager = time_manager,
            .telemetry_assembler = telemetry_assembler,
            .fault_store = fault_store,
        }
    };
};

// Delivers an IP event as ESP-IDF's event task would
void post_ip_event(ip_event_t id) {
    REQUIRE(esp_event_stub_handler != nullptr);
    esp_event_stub_handler(nullptr, IP_EVENT, id, nullptr);
}

}  // namespace

TEST_CASE("a tick without a command changes nothing and writes nothing") {
    Fixture fixture{};
    fixture.application.tick(START_US);
    CHECK(fixture.runtime_settings.irrigation_run_length() == RUN_LENGTH_US);
    CHECK_FALSE(fixture.pump.is_on());
    CHECK(nvs_stub_commits == 0);
}

TEST_CASE("a setting a command changes is in use and stored within the tick") {
    Fixture fixture{};
    fixture.messaging.queue(run_length_command(NEW_RUN_LENGTH_S));
    fixture.application.tick(START_US);
    CHECK(fixture.runtime_settings.irrigation_run_length() == NEW_RUN_LENGTH_US);
    CHECK(nvs_stub_commits > 0);
}

TEST_CASE("a command repeating the setting in use writes nothing") {
    Fixture fixture{};
    fixture.messaging.queue(run_length_command(RUN_LENGTH_S));
    fixture.application.tick(START_US);
    CHECK(nvs_stub_commits == 0);
}

TEST_CASE("a stored setting is not written again by the ticks after it") {
    Fixture fixture{};
    fixture.messaging.queue(run_length_command(NEW_RUN_LENGTH_S));
    fixture.application.tick(START_US);
    const int commits{nvs_stub_commits};
    fixture.application.tick(START_US + 1);
    CHECK(nvs_stub_commits == commits);
}

TEST_CASE("a refused setting changes nothing and writes nothing") {
    Fixture fixture{};
    fixture.messaging.queue(run_length_command(0.5));
    fixture.application.tick(START_US);
    CHECK(fixture.runtime_settings.irrigation_run_length() == RUN_LENGTH_US);
    CHECK(nvs_stub_commits == 0);
}

TEST_CASE("every command of a tick is applied, the ones after a change included") {
    Fixture fixture{};
    fixture.messaging.queue(run_length_command(NEW_RUN_LENGTH_S));
    fixture.messaging.queue(target_command(NEW_TARGET));
    fixture.application.tick(START_US);
    CHECK(fixture.runtime_settings.irrigation_run_length() == NEW_RUN_LENGTH_US);
    CHECK(fixture.runtime_settings.moisture_target() == NEW_TARGET);
}

TEST_CASE("a change is stored when a later command of the tick changes nothing") {
    Fixture fixture{};
    fixture.messaging.queue(run_length_command(NEW_RUN_LENGTH_S));
    fixture.messaging.queue(run_command());
    fixture.application.tick(START_US);
    CHECK(nvs_stub_commits > 0);
}

TEST_CASE("a run request starts the pump within the tick and stores nothing") {
    Fixture fixture{};
    fixture.messaging.queue(run_command());
    fixture.application.tick(START_US);
    CHECK(fixture.pump.is_on());
    CHECK(nvs_stub_commits == 0);
}

TEST_CASE("a stop request ends the run within the tick") {
    Fixture fixture{};
    fixture.messaging.queue(run_command());
    fixture.application.tick(START_US);
    REQUIRE(fixture.pump.is_on());
    fixture.messaging.queue(stop_command());
    fixture.application.tick(START_US + 1);
    CHECK_FALSE(fixture.pump.is_on());
}

TEST_CASE("a run carried with a new run length lasts the new run length") {
    Fixture fixture{};
    Command command{run_length_command(NEW_RUN_LENGTH_S)};
    command.pump.run = true;
    fixture.messaging.queue(command);
    fixture.application.tick(START_US);
    REQUIRE(fixture.pump.is_on());
    fixture.application.tick(START_US + NEW_RUN_LENGTH_US - 1);
    CHECK(fixture.pump.is_on());
    fixture.application.tick(START_US + NEW_RUN_LENGTH_US);
    CHECK_FALSE(fixture.pump.is_on());
}

TEST_CASE("a tick takes a bounded number of commands and the next takes the rest") {
    Fixture fixture{};
    for (std::size_t i{0}; i < COMMANDS_PER_TICK + 2; ++i) {
        fixture.messaging.queue(target_command(NEW_TARGET));
    }
    fixture.application.tick(START_US);
    CHECK(fixture.messaging.pending() == 2);
    fixture.application.tick(START_US + 1);
    CHECK(fixture.messaging.pending() == 0);
}

TEST_CASE("a new calibration maps the count already read within the tick") {
    Fixture fixture{};
    // Halfway between the endpoints in use, and a third of the way up the new pair
    adc_stub_read_value = 2000;
    fixture.sensor_sampler.tick(START_US);
    REQUIRE(fixture.sensor_sampler.snapshot().smoothed == doctest::Approx(50.0));

    Command command{};
    command.sensor.calibration.adc_min = ADC_MIN;
    command.sensor.calibration.adc_max = 4000.0;
    fixture.messaging.queue(command);
    fixture.application.tick(START_US);
    CHECK(fixture.sensor_sampler.snapshot().smoothed == doctest::Approx(66.67).epsilon(0.001));
}

TEST_CASE("a command's time is set on the zone's local clock within the tick") {
    Fixture fixture{};
    fixture.messaging.queue(time_command(static_cast<double>(LOCAL_NOON_S)));
    fixture.application.tick(START_US);

    const TimeInfo info{fixture.time_manager.info()};
    CHECK(std::string_view{info.source} == "manual");
    CHECK(info.utc_s == time_zone_utils::to_utc(LOCAL_NOON_S, ZONE_RULE));
    CHECK(info.local_s == LOCAL_NOON_S);
    CHECK(std::string_view{info.zone} == ZONE);
}

TEST_CASE("init starts the time providers") {
    const Fixture fixture{};
    CHECK(fixture.time_provider.start_count == 1);
}

TEST_CASE("a sync sets the time within the tick") {
    Fixture fixture{};
    const std::int64_t utc_s{time_zone_utils::to_utc(LOCAL_NOON_S, ZONE_RULE).value_or(0)};
    fixture.time_provider.sample = {.utc_us = utc_s * US_PER_S, .received_us = START_US};
    fixture.application.tick(START_US);

    const TimeInfo info{fixture.time_manager.info()};
    CHECK(std::string_view{info.source} == "sntp");
    CHECK(info.local_s == LOCAL_NOON_S);
}

TEST_CASE("a command's time stands over a sync arriving in the same tick") {
    Fixture fixture{};
    fixture.time_provider.sample = {.utc_us = 0, .received_us = START_US};
    fixture.messaging.queue(time_command(static_cast<double>(LOCAL_NOON_S)));
    fixture.application.tick(START_US);

    const TimeInfo info{fixture.time_manager.info()};
    CHECK(std::string_view{info.source} == "manual");
    CHECK(info.local_s == LOCAL_NOON_S);
}

TEST_CASE("a new address asks the time providers for the time once") {
    Fixture fixture{};
    // The count runs on across test cases, and the first tick takes it up.
    fixture.application.tick(START_US);
    const int resync_count{fixture.time_provider.resync_count};

    post_ip_event(IP_EVENT_STA_GOT_IP);
    fixture.application.tick(START_US + 1);
    CHECK(fixture.time_provider.resync_count == resync_count + 1);

    fixture.application.tick(START_US + 2);
    CHECK(fixture.time_provider.resync_count == resync_count + 1);
}

TEST_CASE("addresses between two ticks ask for the time once") {
    Fixture fixture{};
    fixture.application.tick(START_US);
    const int resync_count{fixture.time_provider.resync_count};

    post_ip_event(IP_EVENT_ETH_GOT_IP);
    post_ip_event(IP_EVENT_PPP_GOT_IP);
    post_ip_event(IP_EVENT_GOT_IP6);
    fixture.application.tick(START_US + 1);
    CHECK(fixture.time_provider.resync_count == resync_count + 1);
}

TEST_CASE("an IP event other than a new address asks for nothing") {
    Fixture fixture{};
    fixture.application.tick(START_US);
    const int resync_count{fixture.time_provider.resync_count};

    post_ip_event(IP_EVENT_STA_LOST_IP);
    post_ip_event(IP_EVENT_AP_STAIPASSIGNED);
    post_ip_event(IP_EVENT_TX_RX);
    fixture.application.tick(START_US + 1);
    CHECK(fixture.time_provider.resync_count == resync_count);
}

TEST_CASE("a refused command neither changes a setting nor starts the pump") {
    Fixture fixture{};
    Command command{run_length_command(0.5)};
    command.pump.run = true;
    fixture.messaging.queue(command);
    fixture.application.tick(START_US);
    CHECK(fixture.runtime_settings.irrigation_run_length() == RUN_LENGTH_US);
    CHECK_FALSE(fixture.pump.is_on());
    CHECK(nvs_stub_commits == 0);
}

TEST_CASE("a local time the zone's clock skips refuses the settings sent with it") {
    Fixture fixture{};
    // 02:30 on the last Sunday of March 2027, when Berlin's clock jumps from 02:00 to 03:00
    constexpr std::int64_t skipped_s{
        (time_utils::days_from_civil({.year = 2027, .month = 3, .day = 28}) *
         constants::S_PER_DAY) +
        (2 * constants::S_PER_HOUR) + (30 * constants::S_PER_MIN)
    };
    Command command{time_command(static_cast<double>(skipped_s))};
    command.irrigation.run_length_s = NEW_RUN_LENGTH_S;
    command.pump.run = true;
    fixture.messaging.queue(command);
    fixture.application.tick(START_US);
    CHECK(std::string_view{fixture.time_manager.info().source} == "none");
    CHECK(fixture.runtime_settings.irrigation_run_length() == RUN_LENGTH_US);
    CHECK_FALSE(fixture.pump.is_on());
}
