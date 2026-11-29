#include "time/time_manager.hpp"

#include <esp_log.h>

#include "shared/constants.hpp"
#include "shared/time_utils.hpp"
#include "time/system_time.hpp"
#include "time/time_source.hpp"

namespace {

constexpr char TAG[]{"TIME_MANAGER"};

constexpr bool in_span(std::int64_t seconds) {
    return seconds >= time_utils::MIN_TIME_S && seconds <= time_utils::MAX_TIME_S;
}

std::int64_t utc_now_s() {
    return time_utils::to_seconds_floor(system_time::now());
}

}  // namespace

TimeManager::TimeManager(const Config& config) : config_{config} {}

void TimeManager::set_local(std::int64_t local_s) {
    if (const std::optional<std::int64_t> utc_s{utc_from_local(local_s)}) {
        set_utc(*utc_s, TimeSource::Manual);
    }
}

bool TimeManager::accepts_local(std::int64_t local_s) const {
    return utc_from_local(local_s).has_value();
}

std::optional<std::int64_t> TimeManager::local_time_of_day() const {
    if (source_ == TimeSource::None) {
        return std::nullopt;
    }
    return time_utils::time_of_day(time_zone_utils::to_local(utc_now_s(), config_.rule));
}

TimeInfo TimeManager::info() const {
    TimeInfo info{};
    info.source = source_name(source_);
    info.zone = config_.zone;
    if (source_ != TimeSource::None) {
        const std::int64_t utc_s{utc_now_s()};
        info.utc_s = utc_s;
        info.local_s = time_zone_utils::to_local(utc_s, config_.rule);
    }
    return info;
}

std::optional<std::int64_t> TimeManager::utc_from_local(std::int64_t local_s) const {
    if (!in_span(local_s)) {
        ESP_LOGW(
            TAG, "Local time %lld is outside the supported span", static_cast<long long>(local_s)
        );
        return std::nullopt;
    }
    const std::optional<std::int64_t> utc_s{time_zone_utils::to_utc(local_s, config_.rule)};
    if (!utc_s) {
        ESP_LOGW(
            TAG, "Local time %lld is skipped by a clock change", static_cast<long long>(local_s)
        );
        return std::nullopt;
    }
    if (!in_span(*utc_s)) {
        ESP_LOGW(
            TAG,
            "Local time %lld is outside the supported span in UTC",
            static_cast<long long>(local_s)
        );
        return std::nullopt;
    }
    return utc_s;
}

void TimeManager::set_utc(std::int64_t utc_s, TimeSource source) {
    if (!in_span(utc_s)) {
        ESP_LOGD(TAG, "UTC time %lld is outside the supported span", static_cast<long long>(utc_s));
        return;
    }
    system_time::set(utc_s * constants::US_PER_S);
    source_ = source;
    ESP_LOGI(TAG, "Time -> %lld s UTC", static_cast<long long>(utc_s));
}
