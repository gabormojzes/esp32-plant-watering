#include <doctest.h>
#include <driver/gpio.h>
#include <esp_rom_sys.h>

#include <cstdint>

#include "hardware/gpio_output.hpp"
#include "shared/constants.hpp"

namespace {

constexpr gpio_num_t PIN{GPIO_NUM_22};
constexpr std::int64_t SETTLE_TIME_US{1 * constants::US_PER_MS};

// A claimable pin, with the recorded level set high for a write of low to show up.
struct Fixture {
    Fixture() {
        gpio_stub_config_result = ESP_OK;
        gpio_stub_level = 1;
        gpio_stub_set_level_calls = 0;
        gpio_stub_set_level_result = ESP_OK;
        gpio_stub_read_level.reset();
        gpio_stub_set_direction_result = ESP_OK;
        gpio_stub_input_enabled = false;
        gpio_stub_released = false;
        gpio_stub_released_level = 0;
        gpio_stub_lagging_reads = 0;
        gpio_stub_lagging_level = 0;
        esp_rom_stub_delayed_us = 0;
    }

    GpioOutput output{GpioOutput::Config{.pin = PIN, .settle_time_us = SETTLE_TIME_US}};
};

}  // namespace

TEST_CASE("init claims the pin and drives it low when told low") {
    const Fixture fixture{};
    CHECK(fixture.output.init(GpioOutput::Level::Low));
    CHECK(gpio_stub_level == 0);
}

TEST_CASE("init drives high for a load that rests there") {
    const Fixture fixture{};
    // Start low, letting the write of high show.
    gpio_stub_level = 0;
    CHECK(fixture.output.init(GpioOutput::Level::High));
    CHECK(gpio_stub_level == 1);
}

TEST_CASE("init reports a pin it cannot claim and drives nothing") {
    const Fixture fixture{};
    gpio_stub_config_result = ESP_FAIL;
    CHECK_FALSE(fixture.output.init(GpioOutput::Level::Low));
    CHECK(gpio_stub_set_level_calls == 0);
}

TEST_CASE("init refuses a pin no output can be driven on") {
    // The fixture only resets the recorded pin state. The output under test is
    // its own, on a pin the device does not have.
    const Fixture fixture{};
    const GpioOutput unfitted{
        GpioOutput::Config{.pin = GPIO_NUM_NC, .settle_time_us = SETTLE_TIME_US}
    };
    // Not even attempted, because the pin bit mask is built by shifting by the
    // pin number, which this one lacks.
    CHECK_FALSE(unfitted.init(GpioOutput::Level::Low));
    CHECK(gpio_stub_set_level_calls == 0);
}

TEST_CASE("high and low drive the pin") {
    const Fixture fixture{};
    REQUIRE(fixture.output.init(GpioOutput::Level::Low));
    CHECK(fixture.output.set_high());
    CHECK(gpio_stub_level == 1);
    CHECK(fixture.output.set_low());
    CHECK(gpio_stub_level == 0);
}

TEST_CASE("every call reaches the pin") {
    const Fixture fixture{};
    REQUIRE(fixture.output.init(GpioOutput::Level::Low));
    gpio_stub_set_level_calls = 0;
    CHECK(fixture.output.set_high());
    CHECK(fixture.output.set_high());
    CHECK(gpio_stub_set_level_calls == 2);
}

TEST_CASE("init reports a pin it claims but cannot drive") {
    const Fixture fixture{};
    gpio_stub_set_level_result = ESP_FAIL;
    CHECK_FALSE(fixture.output.init(GpioOutput::Level::Low));
}

TEST_CASE("high and low report a write the driver refuses") {
    const Fixture fixture{};
    REQUIRE(fixture.output.init(GpioOutput::Level::Low));
    gpio_stub_set_level_result = ESP_FAIL;
    CHECK_FALSE(fixture.output.set_high());
    CHECK_FALSE(fixture.output.set_low());
}

TEST_CASE("a read follows the pin and not the level last set") {
    const Fixture fixture{};
    REQUIRE(fixture.output.init(GpioOutput::Level::Low));
    CHECK(fixture.output.reads(GpioOutput::Level::Low));
    CHECK_FALSE(fixture.output.reads(GpioOutput::Level::High));
    gpio_stub_read_level = 1;
    CHECK(fixture.output.reads(GpioOutput::Level::High));
    CHECK_FALSE(fixture.output.reads(GpioOutput::Level::Low));
}

TEST_CASE("release stops driving the pin and leaves it to its pull") {
    const Fixture fixture{};
    REQUIRE(fixture.output.init(GpioOutput::Level::High));
    CHECK(fixture.output.release());
    CHECK(gpio_stub_released);
    CHECK(fixture.output.reads(GpioOutput::Level::Low));
    gpio_stub_released_level = 1;
    CHECK(fixture.output.reads(GpioOutput::Level::High));
}

TEST_CASE("release reports a direction change the driver refuses") {
    const Fixture fixture{};
    REQUIRE(fixture.output.init(GpioOutput::Level::High));
    gpio_stub_set_direction_result = ESP_FAIL;
    CHECK_FALSE(fixture.output.release());
}

TEST_CASE("a slow pin is waited for until it reaches the level") {
    const Fixture fixture{};
    REQUIRE(fixture.output.init(GpioOutput::Level::Low));
    REQUIRE(fixture.output.set_high());
    gpio_stub_lagging_reads = 50;
    gpio_stub_lagging_level = 0;
    CHECK(fixture.output.reads(GpioOutput::Level::High));
    CHECK(gpio_stub_lagging_reads == 0);
    CHECK(esp_rom_stub_delayed_us > 0);
}

TEST_CASE("a pin that has reached the level is not waited for") {
    const Fixture fixture{};
    REQUIRE(fixture.output.init(GpioOutput::Level::Low));
    CHECK(fixture.output.reads(GpioOutput::Level::Low));
    CHECK(esp_rom_stub_delayed_us == 0);
}

TEST_CASE("a pin that never reaches the level is given up on") {
    const Fixture fixture{};
    REQUIRE(fixture.output.init(GpioOutput::Level::Low));
    REQUIRE(fixture.output.set_high());
    gpio_stub_lagging_reads = 1000000;
    gpio_stub_lagging_level = 0;
    CHECK_FALSE(fixture.output.reads(GpioOutput::Level::High));
    CHECK(gpio_stub_lagging_reads > 0);
}

TEST_CASE("a pin is given up on after its own settle time") {
    // The fixture only resets the recorded pin state. The output under test is
    // its own, with a longer settle time.
    const Fixture fixture{};
    const GpioOutput slow{GpioOutput::Config{.pin = PIN, .settle_time_us = 5 * SETTLE_TIME_US}};
    REQUIRE(slow.init(GpioOutput::Level::Low));
    gpio_stub_lagging_reads = 1000000;
    gpio_stub_lagging_level = 0;
    CHECK_FALSE(slow.reads(GpioOutput::Level::High));
    CHECK(esp_rom_stub_delayed_us == 5 * SETTLE_TIME_US);
}

TEST_CASE("a released pin is waited for while its load discharges") {
    const Fixture fixture{};
    REQUIRE(fixture.output.init(GpioOutput::Level::High));
    REQUIRE(fixture.output.release());
    gpio_stub_lagging_reads = 80;
    gpio_stub_lagging_level = 1;
    CHECK(fixture.output.reads(GpioOutput::Level::Low));
}
