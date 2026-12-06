// SPDX-FileCopyrightText: 2015-2024 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
//
// Changed from the original: cut down to what the host tests use, with host
// behavior added.

#pragma once

// Host stub for the ESP-IDF network interface layer. One interface always
// exists.

#include <esp_event.h>

#include <cstddef>

// As ESP-IDF 5.5.6 declares them in esp_netif_types.h
typedef enum {
    IP_EVENT_STA_GOT_IP,
    IP_EVENT_STA_LOST_IP,
    IP_EVENT_AP_STAIPASSIGNED,
    IP_EVENT_GOT_IP6,
    IP_EVENT_ETH_GOT_IP,
    IP_EVENT_ETH_LOST_IP,
    IP_EVENT_PPP_GOT_IP,
    IP_EVENT_PPP_LOST_IP,
    IP_EVENT_TX_RX,
} ip_event_t;

inline constexpr esp_event_base_t IP_EVENT{"IP_EVENT"};

inline std::size_t esp_netif_get_nr_of_ifs() {
    return 1;
}
