#include "network/ip_stack.hpp"

#include <esp_err.h>
#include <esp_event.h>
#include <esp_log.h>
#include <esp_netif.h>

#include <atomic>
#include <cstdint>

namespace {

constexpr char TAG[]{"IP_STACK"};

// Written by ESP-IDF's event task, read by the caller of address_count()
std::atomic<std::uint32_t> address_counter{0};

void on_ip_event(void* /*arg*/, esp_event_base_t /*base*/, std::int32_t id, void* /*data*/) {
    switch (id) {
        case IP_EVENT_STA_GOT_IP:
        case IP_EVENT_ETH_GOT_IP:
        case IP_EVENT_PPP_GOT_IP:
        case IP_EVENT_GOT_IP6:
            address_counter.fetch_add(1, std::memory_order_relaxed);
            break;
        default:
            break;
    }
}

}  // namespace

bool ip_stack::up() {
    return esp_netif_get_nr_of_ifs() > 0;
}

void ip_stack::count_addresses() {
    if (!up()) {
        return;
    }
    const esp_err_t err{
        esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, on_ip_event, nullptr)
    };
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "IP event registration failed: %s", esp_err_to_name(err));
    }
}

std::uint32_t ip_stack::address_count() {
    return address_counter.load(std::memory_order_relaxed);
}
