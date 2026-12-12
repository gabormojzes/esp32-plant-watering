#pragma once

#include "hardware/pump_snapshot.hpp"

class GpioOutput;

// The device's water pump. Not thread-safe; one task owns it and makes every
// call.
//
// A pin that fails to switch faults the pump until restarted, and is released to
// the gate pull-down, which holds the pump off.
class Pump {
public:
    explicit Pump(GpioOutput& gpio_output);
    void init();
    void on();
    void off();
    bool is_on() const;
    bool is_faulted() const;
    PumpSnapshot snapshot() const;

private:
    GpioOutput& gpio_output_;
    bool on_{false};
    bool faulted_{false};
};
