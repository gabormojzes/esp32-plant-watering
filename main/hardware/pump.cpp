#include "hardware/pump.hpp"

#include <esp_log.h>

#include "fault/fault_definitions.hpp"
#include "fault/faults.hpp"
#include "hardware/gpio_output.hpp"

namespace {

constexpr char TAG[]{"PUMP"};

}  // namespace

Pump::Pump(GpioOutput& gpio_output) : gpio_output_{gpio_output} {}

void Pump::init() {
    const bool ready{
        gpio_output_.init(GpioOutput::Level::Low) && gpio_output_.reads(GpioOutput::Level::Low)
    };
    if (!ready) {
        faulted_ = true;
        faults::raise(fault_definitions::PUMP_BRING_UP_FAILED);
        gpio_output_.release();
    }
}

void Pump::on() {
    if (faulted_ || on_) {
        return;
    }
    const bool switched{gpio_output_.set_high() && gpio_output_.reads(GpioOutput::Level::High)};
    if (!switched) {
        faulted_ = true;
        faults::raise(fault_definitions::PUMP_SWITCH_FAILED);
        gpio_output_.release();
        return;
    }
    on_ = true;
    ESP_LOGI(TAG, "Switched on");
}

void Pump::off() {
    if (!on_) {
        return;
    }
    const bool switched{gpio_output_.set_low() && gpio_output_.reads(GpioOutput::Level::Low)};
    if (!switched) {
        faulted_ = true;
        faults::raise(fault_definitions::PUMP_SWITCH_FAILED);
        gpio_output_.release();
    }
    // A failed switch still ends with the pump off when the released pin settles low.
    if (gpio_output_.reads(GpioOutput::Level::Low)) {
        on_ = false;
        ESP_LOGI(TAG, "Switched off");
    }
}

bool Pump::is_on() const {
    return on_;
}

bool Pump::is_faulted() const {
    return faulted_;
}

PumpSnapshot Pump::snapshot() const {
    return {.on = on_, .faulted = faulted_};
}
