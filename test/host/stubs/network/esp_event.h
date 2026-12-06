// SPDX-FileCopyrightText: 2018-2024 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
//
// Changed from the original: cut down to what the host tests use, with host
// behavior added.

#pragma once

// Host stub for the ESP-IDF event loop: the types esp-mqtt spells its event
// handler in, and a registration that keeps the handler for a test to call.

#include <esp_err.h>

#include <cstdint>

// As ESP-IDF 5.5.6 declares them in esp_event_base.h
typedef const char* esp_event_base_t;
typedef void (*esp_event_handler_t)(
    void* event_handler_arg, esp_event_base_t event_base, std::int32_t event_id, void* event_data
);

// As ESP-IDF 5.5.6 declares it in esp_event_base.h
#define ESP_EVENT_ANY_ID -1

// The handler registered last, which a test calls as the event task would
inline esp_event_handler_t esp_event_stub_handler{nullptr};

inline esp_err_t esp_event_handler_register(
    esp_event_base_t /*event_base*/,
    std::int32_t /*event_id*/,
    esp_event_handler_t event_handler,
    void* /*event_handler_arg*/
) {
    esp_event_stub_handler = event_handler;
    return ESP_OK;
}
