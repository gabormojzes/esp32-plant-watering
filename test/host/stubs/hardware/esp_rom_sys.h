// SPDX-FileCopyrightText: 2010-2025 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
//
// Changed from the original: cut down to what the host tests use, with host
// behavior added.

#pragma once

// Host stub for the ESP-IDF ROM delay. No time passes on the host, and the stub
// records how long the firmware asked to wait.

#include <cstdint>

inline std::uint32_t esp_rom_stub_delayed_us{0};

inline void esp_rom_delay_us(std::uint32_t us) {
    esp_rom_stub_delayed_us += us;
}
