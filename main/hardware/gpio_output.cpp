#include "hardware/gpio_output.hpp"

#include <driver/gpio.h>
#include <esp_log.h>
#include <esp_rom_sys.h>
#include <soc/soc_caps.h>

#include <cstdint>

namespace {

constexpr char TAG[]{"GPIO_OUTPUT"};

constexpr std::uint32_t POLL_INTERVAL_US{1};

}  // namespace

GpioOutput::GpioOutput(const Config& config) : config_{config} {}

bool GpioOutput::init(Level level) const {
    return configure_pin() && set_level(level);
}

bool GpioOutput::set_high() const {
    return set_level(Level::High);
}

bool GpioOutput::set_low() const {
    return set_level(Level::Low);
}

bool GpioOutput::release() const {
    const esp_err_t err{gpio_set_direction(config_.pin, GPIO_MODE_INPUT)};
    if (err != ESP_OK) {
        ESP_LOGE(
            TAG, "Pin %d release failed: %s", static_cast<int>(config_.pin), esp_err_to_name(err)
        );
        return false;
    }
    return true;
}

bool GpioOutput::configure_pin() const {
    // Rejected before the mask is built, because a negative pin would make the
    // shift undefined before gpio_config could refuse it.
    const bool drivable{GPIO_IS_VALID_OUTPUT_GPIO(config_.pin)};
    if (!drivable) {
        ESP_LOGE(TAG, "Pin %d cannot drive an output", static_cast<int>(config_.pin));
        return false;
    }
    const gpio_config_t pin_config{
        .pin_bit_mask = 1ULL << config_.pin,
        .mode = GPIO_MODE_INPUT_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
#if SOC_GPIO_SUPPORT_PIN_HYS_FILTER
        .hys_ctrl_mode = GPIO_HYS_SOFT_DISABLE,
#endif
    };
    const esp_err_t err{gpio_config(&pin_config)};
    if (err != ESP_OK) {
        ESP_LOGE(
            TAG, "Pin %d claim failed: %s", static_cast<int>(config_.pin), esp_err_to_name(err)
        );
        return false;
    }
    return true;
}

bool GpioOutput::set_level(Level level) const {
    const esp_err_t err{gpio_set_level(config_.pin, static_cast<std::uint32_t>(level))};
    if (err != ESP_OK) {
        ESP_LOGE(
            TAG,
            "Pin %d write of %d failed: %s",
            static_cast<int>(config_.pin),
            static_cast<int>(level),
            esp_err_to_name(err)
        );
        return false;
    }
    return true;
}

bool GpioOutput::reads(Level level) const {
    for (std::int64_t waited_us{0};; waited_us += POLL_INTERVAL_US) {
        if (gpio_get_level(config_.pin) == static_cast<int>(level)) {
            return true;
        }
        if (waited_us >= config_.settle_time_us) {
            return false;
        }
        esp_rom_delay_us(POLL_INTERVAL_US);
    }
}
