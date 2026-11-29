#include "irrigation_policy.hpp"

#include <cstdint>

IrrigationPolicy::IrrigationPolicy(
    const RuntimeSettings& runtime_settings, const TimeManager& time_manager, const Config& config
)
    : runtime_settings_{runtime_settings}, time_manager_{time_manager}, config_{config} {}

bool IrrigationPolicy::should_start(
    const SensorSnapshot& sensor_snapshot, std::int64_t now_us
) const {
    return permits_start(sensor_snapshot, now_us) && demands(sensor_snapshot);
}

bool IrrigationPolicy::should_stop(
    const SensorSnapshot& sensor_snapshot,
    const IrrigationState& irrigation_state,
    std::int64_t now_us
) const {
    return tripped(sensor_snapshot, irrigation_state, now_us) || demand_met(sensor_snapshot);
}

bool IrrigationPolicy::should_stop_manual_run(const IrrigationState& irrigation_state) const {
    return run_length_reached(irrigation_state);
}

bool IrrigationPolicy::in_quiet_window() const {
    return runtime_settings_.quiet_window().active_at(time_manager_.local_time_of_day());
}

bool IrrigationPolicy::permits_start(
    const SensorSnapshot& sensor_snapshot, std::int64_t now_us
) const {
    return runtime_settings_.automatic_irrigation() && !in_quiet_window() &&
           trusted(sensor_snapshot, now_us);
}

bool IrrigationPolicy::tripped(
    const SensorSnapshot& sensor_snapshot,
    const IrrigationState& irrigation_state,
    std::int64_t now_us
) const {
    return !runtime_settings_.automatic_irrigation() || in_quiet_window() ||
           !trusted(sensor_snapshot, now_us) || run_length_reached(irrigation_state);
}

bool IrrigationPolicy::run_length_reached(const IrrigationState& irrigation_state) const {
    return irrigation_state.current_run_time_us >= runtime_settings_.irrigation_run_length();
}

bool IrrigationPolicy::demands(const SensorSnapshot& sensor_snapshot) const {
    return sensor_snapshot.smoothed <
           runtime_settings_.moisture_target() - runtime_settings_.moisture_deadband();
}

bool IrrigationPolicy::demand_met(const SensorSnapshot& sensor_snapshot) const {
    return sensor_snapshot.smoothed >=
           runtime_settings_.moisture_target() + runtime_settings_.moisture_deadband();
}

bool IrrigationPolicy::trusted(const SensorSnapshot& sensor_snapshot, std::int64_t now_us) const {
    return sensor_snapshot.ready && !sensor_snapshot.faulted && !stale(sensor_snapshot, now_us);
}

bool IrrigationPolicy::stale(const SensorSnapshot& sensor_snapshot, std::int64_t now_us) const {
    return (now_us - sensor_snapshot.sampled_at_us) > config_.max_reading_age_us;
}
