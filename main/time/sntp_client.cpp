#include "time/sntp_client.hpp"

#include <esp_err.h>
#include <esp_log.h>
#include <esp_netif_sntp.h>
#include <esp_sntp.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <sys/time.h>

#include <array>
#include <cstdint>
#include <optional>

#include "fault/fault_definitions.hpp"
#include "fault/faults.hpp"
#include "network/ip_stack.hpp"
#include "shared/constants.hpp"

namespace {

constexpr char TAG[]{"SNTP_CLIENT"};

// One slot, because xQueueOverwrite requires a queue of length 1
constexpr UBaseType_t QUEUE_LENGTH{1};

StaticQueue_t sync_queue_buffer{};
std::array<std::uint8_t, QUEUE_LENGTH * sizeof(TimeSample)> sync_queue_storage{};
QueueHandle_t sync_queue{nullptr};

}  // namespace

// Replaces ESP-IDF's weak definition, which would set the system clock from
// lwIP's task. The sync waits for poll() instead, stamped with its arrival.
extern "C" void sntp_sync_time(struct timeval* tv) {
    const TimeSample sample{
        // lwIP fills `tv` from 32-bit seconds, which keeps the product in range.
        .utc_us = (static_cast<std::int64_t>(tv->tv_sec) * constants::US_PER_S) + tv->tv_usec,
        .received_us = esp_timer_get_time(),
    };
    // An overwrite always succeeds.
    xQueueOverwrite(sync_queue, &sample);
}

SntpClient::SntpClient(const Config& config) : config_{config} {}

void SntpClient::start() {
    if (started_) {
        return;
    }
    started_ = bring_up();
    if (!started_) {
        faults::raise(fault_definitions::SNTP_CLIENT_START_FAILED);
    }
}

bool SntpClient::bring_up() {
    if (!ip_stack::up()) {
        ESP_LOGE(TAG, "No network interface, staying off");
        return false;
    }
    // Before the client starts, which may sync at once
    if (sync_queue == nullptr) {
        sync_queue = xQueueCreateStatic(
            QUEUE_LENGTH, sizeof(TimeSample), sync_queue_storage.data(), &sync_queue_buffer
        );
    }
    if (sync_queue == nullptr) {
        ESP_LOGE(TAG, "Sync queue creation failed");
        return false;
    }
    esp_sntp_config_t sntp_config = ESP_NETIF_SNTP_DEFAULT_CONFIG(config_.server);
    // Each sync reaches poll() rather than a waiting caller.
    sntp_config.wait_for_sync = false;
    // Nothing is sent until resync().
    sntp_config.start = false;
    const esp_err_t err{esp_netif_sntp_init(&sntp_config)};
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Client init failed: %s", esp_err_to_name(err));
        return false;
    }
    return true;
}

void SntpClient::resync() {
    if (!started_) {
        return;
    }
    const esp_err_t err{esp_netif_sntp_start()};
    if (err != ESP_OK) {
        faults::raise(fault_definitions::SNTP_CLIENT_START_FAILED);
        ESP_LOGE(TAG, "Client start failed: %s", esp_err_to_name(err));
    } else {
        faults::clear(fault_definitions::SNTP_CLIENT_START_FAILED);
    }
}

std::optional<TimeSample> SntpClient::poll() {
    TimeSample sample{};
    if (sync_queue == nullptr || xQueueReceive(sync_queue, &sample, 0) != pdTRUE) {
        return std::nullopt;
    }
    return sample;
}

TimeSource SntpClient::source() const {
    return TimeSource::Sntp;
}
