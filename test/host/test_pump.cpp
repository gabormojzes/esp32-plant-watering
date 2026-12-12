#include <doctest.h>
#include <driver/gpio.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

#include "fault/fault.hpp"
#include "fault/fault_definitions.hpp"
#include "fault/fault_manager.hpp"
#include "fault/fault_sink.hpp"
#include "fault/fault_store.hpp"
#include "hardware/gpio_output.hpp"
#include "hardware/pump.hpp"
#include "shared/constants.hpp"

namespace {

constexpr gpio_num_t PIN{GPIO_NUM_22};

// A pump over a claimable pin. For a faulted pump, a case fails the claim
// before calling init().
struct Fixture {
    Fixture() {
        gpio_stub_config_result = ESP_OK;
        gpio_stub_level = 1;
        gpio_stub_set_level_calls = 0;
        gpio_stub_set_level_result = ESP_OK;
        gpio_stub_read_level.reset();
        gpio_stub_set_direction_result = ESP_OK;
        gpio_stub_released = false;
        gpio_stub_released_level = 0;
    }

    GpioOutput gpio_output{
        GpioOutput::Config{.pin = PIN, .settle_time_us = 1 * constants::US_PER_MS}
    };
    Pump pump{gpio_output};
};

// A store installed for one case and uninstalled with it, because a later case
// must not raise into a store that is gone.
struct FaultFixture {
    FaultFixture() {
        FaultManager::instance().install(sinks);
    }

    ~FaultFixture() {
        FaultManager::instance().install({});
    }

    FaultFixture(const FaultFixture&) = delete;
    FaultFixture& operator=(const FaultFixture&) = delete;

    bool active(std::string_view code) const {
        std::array<FaultEntry, fault_definitions::ALL.size()> entries{};
        const std::size_t count{fault_store.snapshot(entries)};
        return std::any_of(
            entries.begin(), entries.begin() + count, [code](const FaultEntry& entry) {
                return entry.active && std::string_view{entry.fault.code} == code;
            }
        );
    }

    FaultStore fault_store{};
    const std::array<FaultSink*, 1> sinks{&fault_store};
};

}  // namespace

TEST_CASE("a pump starts off with its pin low") {
    Fixture fixture{};
    fixture.pump.init();
    CHECK_FALSE(fixture.pump.is_on());
    CHECK(gpio_stub_level == 0);
}

TEST_CASE("a healthy pump is not faulted") {
    Fixture fixture{};
    fixture.pump.init();
    CHECK_FALSE(fixture.pump.is_faulted());
}

TEST_CASE("a pump whose bring-up failed reports faulted and releases its pin") {
    Fixture fixture{};
    gpio_stub_config_result = ESP_FAIL;
    fixture.pump.init();
    CHECK(fixture.pump.is_faulted());
    CHECK(gpio_stub_released);
    CHECK_FALSE(fixture.pump.is_on());
}

TEST_CASE("a pump whose bring-up failed ignores requests and stays off") {
    Fixture fixture{};
    gpio_stub_config_result = ESP_FAIL;
    fixture.pump.init();
    gpio_stub_config_result = ESP_OK;
    fixture.pump.on();
    CHECK_FALSE(fixture.pump.is_on());
    CHECK(gpio_stub_set_level_calls == 0);  // The pin was never driven
}

TEST_CASE("on and off switch the pump") {
    Fixture fixture{};
    fixture.pump.init();
    fixture.pump.on();
    CHECK(fixture.pump.is_on());
    CHECK(gpio_stub_level == 1);
    fixture.pump.off();
    CHECK_FALSE(fixture.pump.is_on());
    CHECK(gpio_stub_level == 0);
}

TEST_CASE("on and off are idempotent") {
    Fixture fixture{};
    fixture.pump.init();
    gpio_stub_set_level_calls = 0;  // Discount the write init made
    fixture.pump.on();
    fixture.pump.on();
    CHECK(fixture.pump.is_on());
    fixture.pump.off();
    fixture.pump.off();
    CHECK_FALSE(fixture.pump.is_on());
    // The pump holds the level the output does not, giving one write each way.
    CHECK(gpio_stub_set_level_calls == 2);
}

TEST_CASE("snapshot carries the pump's on and fault state") {
    Fixture fixture{};
    fixture.pump.init();
    fixture.pump.on();
    const PumpSnapshot s{fixture.pump.snapshot()};
    CHECK(s.on);
    CHECK_FALSE(s.faulted);
}

TEST_CASE("a pump whose pin will not switch on is released, stays off and faults") {
    Fixture fixture{};
    const FaultFixture faults{};
    fixture.pump.init();
    gpio_stub_set_level_result = ESP_FAIL;
    fixture.pump.on();
    CHECK_FALSE(fixture.pump.is_on());
    CHECK(gpio_stub_released);
    CHECK(fixture.pump.is_faulted());
    CHECK(faults.active(fault_definitions::PUMP_SWITCH_FAILED.code));
}

TEST_CASE("a pump that failed to switch on refuses runs until restarted") {
    Fixture fixture{};
    const FaultFixture faults{};
    fixture.pump.init();
    gpio_stub_set_level_result = ESP_FAIL;
    fixture.pump.on();
    // The pin works again, and the pump still refuses it.
    gpio_stub_set_level_result = ESP_OK;
    gpio_stub_set_level_calls = 0;
    fixture.pump.on();
    CHECK_FALSE(fixture.pump.is_on());
    CHECK(fixture.pump.is_faulted());
    CHECK(gpio_stub_set_level_calls == 0);
    CHECK(faults.active(fault_definitions::PUMP_SWITCH_FAILED.code));
}

TEST_CASE("a pump whose pin reads back off after switching on faults") {
    Fixture fixture{};
    const FaultFixture faults{};
    fixture.pump.init();
    gpio_stub_read_level = 0;
    fixture.pump.on();
    CHECK_FALSE(fixture.pump.is_on());
    CHECK(fixture.pump.is_faulted());
    CHECK(faults.active(fault_definitions::PUMP_SWITCH_FAILED.code));
}

TEST_CASE("a pump whose pin will not switch off is released, and stays faulted") {
    Fixture fixture{};
    const FaultFixture faults{};
    fixture.pump.init();
    fixture.pump.on();
    REQUIRE(fixture.pump.is_on());
    gpio_stub_set_level_result = ESP_FAIL;
    fixture.pump.off();
    CHECK_FALSE(fixture.pump.is_on());
    CHECK(gpio_stub_released);
    CHECK(fixture.pump.is_faulted());
    CHECK(faults.active(fault_definitions::PUMP_SWITCH_FAILED.code));
}

TEST_CASE("a pump whose pin reads high once released stays on and faults") {
    Fixture fixture{};
    const FaultFixture faults{};
    fixture.pump.init();
    fixture.pump.on();
    gpio_stub_set_level_result = ESP_FAIL;
    gpio_stub_released_level = 1;
    fixture.pump.off();
    CHECK(fixture.pump.is_on());
    CHECK(fixture.pump.is_faulted());
    CHECK(faults.active(fault_definitions::PUMP_SWITCH_FAILED.code));
}

TEST_CASE("a pump whose pin will neither switch off nor release stays on and faults") {
    Fixture fixture{};
    const FaultFixture faults{};
    fixture.pump.init();
    fixture.pump.on();
    REQUIRE(fixture.pump.is_on());
    gpio_stub_set_level_result = ESP_FAIL;
    gpio_stub_set_direction_result = ESP_FAIL;
    fixture.pump.off();
    CHECK(fixture.pump.is_on());
    CHECK(fixture.pump.is_faulted());
    CHECK(faults.active(fault_definitions::PUMP_SWITCH_FAILED.code));
}

TEST_CASE("a pump that failed to switch off switches off on a retry and stays faulted") {
    Fixture fixture{};
    const FaultFixture faults{};
    fixture.pump.init();
    fixture.pump.on();
    gpio_stub_set_level_result = ESP_FAIL;
    gpio_stub_set_direction_result = ESP_FAIL;
    fixture.pump.off();
    gpio_stub_set_level_result = ESP_OK;
    fixture.pump.off();
    CHECK_FALSE(fixture.pump.is_on());
    CHECK(gpio_stub_level == 0);
    CHECK(fixture.pump.is_faulted());
    CHECK(faults.active(fault_definitions::PUMP_SWITCH_FAILED.code));
}
