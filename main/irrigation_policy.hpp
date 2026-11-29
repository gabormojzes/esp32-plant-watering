#pragma once

#include <cstdint>

#include "irrigation_state.hpp"
#include "runtime_settings.hpp"
#include "sensor_snapshot.hpp"
#include "time/time_manager.hpp"

class IrrigationPolicy {
public:
    struct Config {
        std::int64_t max_reading_age_us;
    };

    IrrigationPolicy(
        const RuntimeSettings& runtime_settings,
        const TimeManager& time_manager,
        const Config& config
    );

    bool should_start(const SensorSnapshot& sensor_snapshot, std::int64_t now_us) const;
    bool should_stop(
        const SensorSnapshot& sensor_snapshot,
        const IrrigationState& irrigation_state,
        std::int64_t now_us
    ) const;
    bool should_stop_manual_run(const IrrigationState& irrigation_state) const;

private:
    bool in_quiet_window() const;
    bool permits_start(const SensorSnapshot& sensor_snapshot, std::int64_t now_us) const;
    bool tripped(
        const SensorSnapshot& sensor_snapshot,
        const IrrigationState& irrigation_state,
        std::int64_t now_us
    ) const;
    bool run_length_reached(const IrrigationState& irrigation_state) const;
    // The band around the target keeps a reading near it from toggling the run
    bool demands(const SensorSnapshot& sensor_snapshot) const;
    bool demand_met(const SensorSnapshot& sensor_snapshot) const;
    // Both a permissive and a trip. The device never waters on a reading it
    // cannot trust.
    bool trusted(const SensorSnapshot& sensor_snapshot, std::int64_t now_us) const;
    bool stale(const SensorSnapshot& sensor_snapshot, std::int64_t now_us) const;

    const RuntimeSettings& runtime_settings_;
    const TimeManager& time_manager_;
    Config config_{};
};
