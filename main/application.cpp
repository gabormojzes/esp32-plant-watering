#include "application.hpp"

#include <esp_log.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "fault/fault_definitions.hpp"
#include "fault/faults.hpp"
#include "messaging/messaging_info.hpp"
#include "network/ip_stack.hpp"
#include "system_info.hpp"

namespace {

constexpr char TAG[]{"APPLICATION"};

// Enough to drain a full inbox burst, and few enough that a flooded topic
// cannot delay the irrigation decision.
constexpr int MAX_COMMANDS_PER_TICK{4};

}  // namespace

Application::Application(const Config& config, const Components& components)
    : sensor_sampler_{components.sensor_sampler},
      pump_{components.pump},
      indicator_{components.indicator},

      network_provider_{components.network_provider},
      messaging_{components.messaging},
      web_host_{components.web_host},

      sensor_task_{components.sensor_task},
      irrigation_controller_{components.irrigation_controller},
      command_handler_{components.command_handler},
      runtime_settings_{components.runtime_settings},
      runtime_settings_store_{components.runtime_settings_store},
      time_manager_{components.time_manager},

      telemetry_assembler_{components.telemetry_assembler},
      fault_store_{components.fault_store},

      telemetry_timer_{config.telemetry_interval_us} {}

void Application::init() {
    ESP_LOGI(TAG, "Initialization started");

    indicator_.init();

    // Mounts NVS, where a network driver may keep its own data too.
    runtime_settings_store_.init();
    // The sensor task reads its first count through the stored calibration.
    sensor_sampler_.set_sensor_calibration(runtime_settings_.sensor_calibration());

    network_provider_.init();
    ip_stack::count_addresses();
    messaging_.start();

    // A transport claims its routes in start(), and the host registers them as it starts.
    web_host_.start();

    if (!sensor_task_.start()) {
        faults::raise(fault_definitions::SENSOR_TASK_START_FAILED);
    }
    pump_.init();

    // A time provider may wait on the network stack as it starts.
    time_manager_.start();

    ESP_LOGI(TAG, "Initialization finished");
}

void Application::tick(std::int64_t now_us) {
    indicator_.update(now_us);

    const std::uint32_t address_count{ip_stack::address_count()};
    if (address_count != address_count_) {
        address_count_ = address_count;
        time_manager_.resync();
    }

    // A time a command sets later in this tick stands over the sync.
    time_manager_.tick(now_us);

    if (process_commands(now_us)) {
        runtime_settings_store_.mark_dirty();
        sensor_sampler_.set_sensor_calibration(runtime_settings_.sensor_calibration());
    }

    const SensorSnapshot sensor_snapshot{sensor_sampler_.snapshot()};
    irrigation_controller_.update(sensor_snapshot, now_us);

    // A flash write must never land between the reading and the pump.
    runtime_settings_store_.save_if_dirty();

    if (telemetry_timer_.ready(now_us)) {
        send_telemetry(sensor_snapshot, now_us);
    }

    if (system_info_timer_.ready(now_us)) {
        system_info::log_memory_stats();
    }

    web_host_.tick(now_us);
}

bool Application::process_commands(std::int64_t now_us) {
    bool changed{false};

    for (int i{0}; i < MAX_COMMANDS_PER_TICK; ++i) {
        const std::optional<Command> command{messaging_.poll()};
        if (!command) {
            break;
        }

        // handle() first, since || skips it once `changed` is true.
        changed = command_handler_.handle(*command, now_us) || changed;
    }

    return changed;
}

void Application::send_telemetry(const SensorSnapshot& sensor_snapshot, std::int64_t now_us) {
    std::array<FaultEntry, Telemetry::MAX_FAULTS> faults{};
    const std::size_t fault_count{fault_store_.snapshot(faults)};

    MessagingInfo messaging_info{};
    messaging_.describe(messaging_info);

    messaging_.send(telemetry_assembler_.assemble(
        runtime_settings_,
        sensor_snapshot,
        pump_.snapshot(),
        irrigation_controller_.state(now_us),
        network_provider_.info(),
        messaging_info,
        time_manager_.info(),
        system_info::chip_temperature(),
        system_info::heap(),
        std::span{faults}.first(fault_count),
        now_us
    ));
}
