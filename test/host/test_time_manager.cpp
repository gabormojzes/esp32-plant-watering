#include <doctest.h>

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>

#include "fake_system_time.hpp"
#include "fake_time_provider.hpp"
#include "shared/constants.hpp"
#include "shared/time_utils.hpp"
#include "shared/time_zone_utils.hpp"
#include "time/time_info.hpp"
#include "time/time_manager.hpp"
#include "time/time_provider.hpp"

using constants::S_PER_DAY;
using constants::S_PER_HOUR;
using constants::S_PER_MIN;
using constants::US_PER_S;

namespace {

constexpr std::int64_t at(
    std::int64_t year,
    std::int64_t month,
    std::int64_t day,
    std::int64_t hour,
    std::int64_t minute,
    std::int64_t second
) {
    return (time_utils::days_from_civil({.year = year, .month = month, .day = day}) * S_PER_DAY) +
           (hour * S_PER_HOUR) + (minute * S_PER_MIN) + second;
}

// Zones as the time zone list spells them, the name a C string as TimeManager::Config takes it
struct Zone {
    const char* name;
    const char* rule;
};
constexpr Zone BERLIN{.name = "Europe/Berlin", .rule = "CET-1CEST,M3.5.0,M10.5.0/3"};
constexpr Zone NEW_YORK{.name = "America/New_York", .rule = "EST5EDT,M3.2.0,M11.1.0"};

constexpr TimeManager::Config config_of(const Zone& zone) {
    return {
        .zone = zone.name,
        .rule =
            time_zone_utils::parse_posix_tz(zone.rule).value_or(time_zone_utils::TimeZoneRule{}),
    };
}

// A clock that has run since an unset boot, as the device's has
struct TimeManagerFixture {
    TimeManagerFixture() {
        fake_system_time::now_us = 5 * US_PER_S;
    }

    TimeManager time_manager{config_of(BERLIN), {}};
};

// The same, with one provider whose samples a test hands over
struct ProvidedTimeFixture {
    ProvidedTimeFixture() {
        fake_system_time::now_us = 5 * US_PER_S;
    }

    FakeTimeProvider time_provider{};
    std::array<TimeProvider*, 1> time_providers{&time_provider};
    TimeManager time_manager{config_of(BERLIN), time_providers};
};

}  // namespace

TEST_CASE("a time manager starts with no time") {
    fake_system_time::now_us = 5 * US_PER_S;
    const TimeManager time_manager{config_of(BERLIN), {}};
    const TimeInfo info{time_manager.info()};
    CHECK(std::string_view{info.source} == "none");
    CHECK_FALSE(info.utc_s.has_value());
    CHECK_FALSE(info.local_s.has_value());
    CHECK_FALSE(time_manager.local_time_of_day().has_value());
}

TEST_CASE_FIXTURE(TimeManagerFixture, "the zone is reported before the time is set") {
    CHECK(std::string_view{time_manager.info().zone} == "Europe/Berlin");
    CHECK(std::string_view{time_manager.info().source} == "none");
}

TEST_CASE_FIXTURE(TimeManagerFixture, "a manual set converts the local time with the zone") {
    time_manager.set_local(at(2026, 11, 22, 9, 30, 0));
    CHECK(fake_system_time::now_us == at(2026, 11, 22, 8, 30, 0) * US_PER_S);

    const TimeInfo info{time_manager.info()};
    CHECK(std::string_view{info.source} == "manual");
    CHECK(info.utc_s == at(2026, 11, 22, 8, 30, 0));
    CHECK(info.local_s == at(2026, 11, 22, 9, 30, 0));
    CHECK(time_manager.local_time_of_day() == (9 * S_PER_HOUR) + (30 * S_PER_MIN));
}

TEST_CASE_FIXTURE(TimeManagerFixture, "the time runs on with the system clock") {
    time_manager.set_local(at(2026, 11, 22, 23, 59, 0));
    fake_system_time::now_us += 90 * US_PER_S;
    CHECK(time_manager.info().local_s == at(2026, 11, 23, 0, 0, 30));
    CHECK(time_manager.local_time_of_day() == 30);
}

TEST_CASE_FIXTURE(TimeManagerFixture, "a later manual set replaces an earlier one") {
    time_manager.set_local(at(2026, 11, 22, 9, 30, 0));
    time_manager.set_local(at(2030, 6, 1, 12, 0, 0));
    CHECK(time_manager.info().local_s == at(2030, 6, 1, 12, 0, 0));
    CHECK(time_manager.info().utc_s == at(2030, 6, 1, 10, 0, 0));  // Summer time
}

TEST_CASE_FIXTURE(TimeManagerFixture, "a local time the clock skips changes nothing") {
    time_manager.set_local(at(2026, 3, 29, 2, 30, 0));
    CHECK(std::string_view{time_manager.info().source} == "none");
    CHECK(fake_system_time::now_us == 5 * US_PER_S);

    time_manager.set_local(at(2026, 1, 1, 12, 0, 0));
    time_manager.set_local(at(2026, 3, 29, 2, 30, 0));
    CHECK(time_manager.info().local_s == at(2026, 1, 1, 12, 0, 0));
}

TEST_CASE_FIXTURE(
    TimeManagerFixture, "a local time the clock passes twice takes the earlier instant"
) {
    time_manager.set_local(at(2026, 10, 25, 2, 30, 0));
    CHECK(time_manager.info().utc_s == at(2026, 10, 25, 0, 30, 0));
}

TEST_CASE_FIXTURE(TimeManagerFixture, "a local time outside the span changes nothing") {
    time_manager.set_local(time_utils::MIN_TIME_S - 1);
    time_manager.set_local(time_utils::MAX_TIME_S + 1);
    CHECK(std::string_view{time_manager.info().source} == "none");
}

TEST_CASE_FIXTURE(TimeManagerFixture, "a local time whose UTC leaves the span changes nothing") {
    // Midnight on 1970-01-01 in Berlin is an hour before the epoch.
    time_manager.set_local(time_utils::MIN_TIME_S);
    CHECK(std::string_view{time_manager.info().source} == "none");

    // The last second of 9999 west of UTC falls in the year 10000 in UTC.
    TimeManager new_york{config_of(NEW_YORK), {}};
    new_york.set_local(time_utils::MAX_TIME_S);
    CHECK(std::string_view{new_york.info().source} == "none");
}

TEST_CASE_FIXTURE(TimeManagerFixture, "the span's ends are accepted where UTC stays inside") {
    time_manager.set_local(time_utils::MAX_TIME_S);  // East of UTC, an hour before the end
    CHECK(time_manager.info().utc_s == time_utils::MAX_TIME_S - S_PER_HOUR);

    TimeManager new_york{config_of(NEW_YORK), {}};
    new_york.set_local(time_utils::MIN_TIME_S);  // West of UTC, five hours after the epoch
    CHECK(new_york.info().utc_s == time_utils::MIN_TIME_S + (5 * S_PER_HOUR));
}

TEST_CASE_FIXTURE(TimeManagerFixture, "accepts_local agrees with what set_local takes") {
    CHECK(time_manager.accepts_local(at(2026, 11, 22, 9, 30, 0)));
    CHECK(time_manager.accepts_local(at(2026, 10, 25, 2, 30, 0)));       // Passed twice
    CHECK_FALSE(time_manager.accepts_local(at(2026, 3, 29, 2, 30, 0)));  // Skipped
    CHECK_FALSE(time_manager.accepts_local(time_utils::MAX_TIME_S + 1));
    CHECK_FALSE(time_manager.accepts_local(time_utils::MIN_TIME_S));  // Before the epoch in UTC
}

TEST_CASE_FIXTURE(ProvidedTimeFixture, "start starts every provider") {
    time_manager.start();
    CHECK(time_provider.start_count == 1);
}

TEST_CASE_FIXTURE(ProvidedTimeFixture, "resync asks every provider for the time") {
    time_manager.resync();
    CHECK(time_provider.resync_count == 1);
}

TEST_CASE_FIXTURE(ProvidedTimeFixture, "a tick without a sample changes nothing") {
    time_manager.tick(7 * US_PER_S);
    CHECK(std::string_view{time_manager.info().source} == "none");
    CHECK(fake_system_time::now_us == 5 * US_PER_S);
}

TEST_CASE_FIXTURE(ProvidedTimeFixture, "a sample sets the time and names its provider") {
    time_provider.sample = {.utc_us = at(2026, 12, 5, 10, 0, 0) * US_PER_S, .received_us = 7};
    time_manager.tick(7);
    CHECK(fake_system_time::now_us == at(2026, 12, 5, 10, 0, 0) * US_PER_S);

    const TimeInfo info{time_manager.info()};
    CHECK(std::string_view{info.source} == "sntp");
    CHECK(info.local_s == at(2026, 12, 5, 11, 0, 0));
}

TEST_CASE_FIXTURE(ProvidedTimeFixture, "a sample is carried forward by the time it waited") {
    time_provider.sample = {
        .utc_us = (at(2026, 12, 5, 10, 0, 0) * US_PER_S) + 100,
        .received_us = 7 * US_PER_S,
    };
    time_manager.tick((7 * US_PER_S) + 250000);
    CHECK(fake_system_time::now_us == (at(2026, 12, 5, 10, 0, 0) * US_PER_S) + 250100);
}

TEST_CASE_FIXTURE(ProvidedTimeFixture, "a sample stamped outside 0..now changes nothing") {
    time_provider.sample = {.utc_us = at(2026, 12, 5, 10, 0, 0) * US_PER_S, .received_us = 8};
    time_manager.tick(7);
    CHECK(std::string_view{time_manager.info().source} == "none");
    CHECK(fake_system_time::now_us == 5 * US_PER_S);

    time_provider.sample = {
        .utc_us = at(2026, 12, 5, 10, 0, 0) * US_PER_S,
        .received_us = std::numeric_limits<std::int64_t>::min(),
    };
    time_manager.tick(std::numeric_limits<std::int64_t>::max());
    CHECK(std::string_view{time_manager.info().source} == "none");
}

TEST_CASE_FIXTURE(ProvidedTimeFixture, "a sample carried past the int64 range changes nothing") {
    time_provider.sample = {
        .utc_us = std::numeric_limits<std::int64_t>::max(),
        .received_us = 0,
    };
    time_manager.tick(1);
    CHECK(std::string_view{time_manager.info().source} == "none");
}

TEST_CASE_FIXTURE(ProvidedTimeFixture, "a sample outside the span changes nothing") {
    time_provider.sample = {.utc_us = -1, .received_us = 7};
    time_manager.tick(7);
    CHECK(std::string_view{time_manager.info().source} == "none");

    time_provider.sample = {.utc_us = (time_utils::MAX_TIME_S + 1) * US_PER_S, .received_us = 7};
    time_manager.tick(7);
    CHECK(std::string_view{time_manager.info().source} == "none");
}

TEST_CASE_FIXTURE(ProvidedTimeFixture, "a sample replaces a manual time") {
    time_manager.set_local(at(2026, 12, 5, 9, 0, 0));
    time_provider.sample = {.utc_us = at(2026, 12, 5, 10, 0, 0) * US_PER_S, .received_us = 7};
    time_manager.tick(7);
    CHECK(std::string_view{time_manager.info().source} == "sntp");
    CHECK(time_manager.info().utc_s == at(2026, 12, 5, 10, 0, 0));
}

TEST_CASE_FIXTURE(ProvidedTimeFixture, "a manual set replaces a synced time") {
    time_provider.sample = {.utc_us = at(2026, 12, 5, 10, 0, 0) * US_PER_S, .received_us = 7};
    time_manager.tick(7);
    time_manager.set_local(at(2026, 12, 5, 9, 0, 0));
    CHECK(std::string_view{time_manager.info().source} == "manual");
    CHECK(time_manager.info().local_s == at(2026, 12, 5, 9, 0, 0));
}

TEST_CASE_FIXTURE(TimeManagerFixture, "a time manager without providers only ticks") {
    time_manager.start();
    time_manager.resync();
    time_manager.tick(7 * US_PER_S);
    CHECK(std::string_view{time_manager.info().source} == "none");
}
