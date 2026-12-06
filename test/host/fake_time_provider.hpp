#pragma once

#include <optional>
#include <utility>

#include "time/time_provider.hpp"
#include "time/time_source.hpp"

class FakeTimeProvider : public TimeProvider {
public:
    void start() override {
        ++start_count;
    }

    void resync() override {
        ++resync_count;
    }

    [[nodiscard]] std::optional<TimeSample> poll() override {
        return std::exchange(sample, std::nullopt);
    }

    TimeSource source() const override {
        return TimeSource::Sntp;
    }

    int start_count{0};
    int resync_count{0};
    // What the next poll() takes
    std::optional<TimeSample> sample;
};
