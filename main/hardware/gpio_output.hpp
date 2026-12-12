#pragma once

#include <soc/gpio_num.h>

#include <cstdint>

// One pin driven as a push-pull output and read back from its pad
class GpioOutput {
public:
    enum class Level : std::uint8_t {
        Low = 0,
        High = 1
    };

    struct Config {
        gpio_num_t pin;
        std::int64_t settle_time_us;
    };

    explicit GpioOutput(const Config& config);
    // Claims the pin and sets it to `level`. Returns false when either fails.
    [[nodiscard]] bool init(Level level) const;
    [[nodiscard]] bool set_level(Level level) const;
    [[nodiscard]] bool set_high() const;
    [[nodiscard]] bool set_low() const;
    bool reads(Level level) const;
    // Stops driving the pin, leaving it to the board's pull
    bool release() const;

private:
    [[nodiscard]] bool configure_pin() const;

    Config config_{};
};
