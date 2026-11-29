#include <doctest.h>

#include <cstdint>
#include <optional>
#include <string_view>

#include "shared/constants.hpp"
#include "shared/time_utils.hpp"
#include "shared/time_zone_utils.hpp"

using constants::S_PER_DAY;
using constants::S_PER_HOUR;
using constants::S_PER_MIN;
using time_zone_utils::TimeZoneRule;
using time_zone_utils::TransitionRule;

namespace {

// Seconds from the epoch of a date and time, read as UTC or as a local clock alike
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

TimeZoneRule parsed(std::string_view text) {
    const std::optional<TimeZoneRule> rule{time_zone_utils::parse_posix_tz(text)};
    REQUIRE(rule.has_value());
    return *rule;
}

// The footers of the tzdata zone files these tests are named after
constexpr std::string_view BERLIN{"CET-1CEST,M3.5.0,M10.5.0/3"};
constexpr std::string_view SYDNEY{"AEST-10AEDT,M10.1.0,M4.1.0/3"};
constexpr std::string_view LORD_HOWE{"<+1030>-10:30<+11>-11,M10.1.0,M4.1.0"};
constexpr std::string_view NUUK{"<-02>2<-01>,M3.5.0/-1,M10.5.0/0"};
constexpr std::string_view GAZA{"EET-2EEST,M3.4.4/50,M10.4.4/50"};
// Dublin's two spellings: the main tzdata form, whose standard time is the
// summer one, and the rearguard form, which turns it around
constexpr std::string_view DUBLIN_MAIN{"IST-1GMT0,M10.5.0,M3.5.0/1"};
constexpr std::string_view DUBLIN_REARGUARD{"GMT0IST,M3.5.0/1,M10.5.0"};
constexpr std::string_view KIRITIMATI{"<+14>-14"};
constexpr std::string_view GMT_PLUS_12{"<-12>12"};
// The POSIX example of a zone on daylight time all year
constexpr std::string_view ALL_YEAR_DST{"EST5EDT,0/0,J365/25"};
// Both changes land in the week after New Year: daylight time ends on 4 January
// and starts again on 6 January
constexpr std::string_view NEW_YEAR_WEEK{"AAA0BBB,J365/150,J365/100"};

}  // namespace

TEST_CASE("parse_posix_tz reads a zone without daylight time") {
    const TimeZoneRule utc{parsed("UTC0")};
    CHECK(utc.std_offset_s == 0);
    CHECK_FALSE(utc.has_dst);

    const TimeZoneRule kathmandu{parsed("<+0545>-5:45")};
    CHECK(kathmandu.std_offset_s == (5 * S_PER_HOUR) + (45 * S_PER_MIN));
    CHECK(kathmandu.dst_offset_s == kathmandu.std_offset_s);
    CHECK_FALSE(kathmandu.has_dst);

    CHECK(parsed(GMT_PLUS_12).std_offset_s == -12 * S_PER_HOUR);  // West of UTC
    CHECK(parsed("EST+5").std_offset_s == -5 * S_PER_HOUR);       // An explicit plus
    CHECK(parsed("XXX-1:02:03").std_offset_s == S_PER_HOUR + (2 * S_PER_MIN) + 3);
}

TEST_CASE("parse_posix_tz reads both transitions and their times") {
    const TimeZoneRule berlin{parsed(BERLIN)};
    CHECK(berlin.std_offset_s == S_PER_HOUR);
    CHECK(berlin.dst_offset_s == 2 * S_PER_HOUR);  // An hour on when left out
    CHECK(berlin.has_dst);
    CHECK(berlin.dst_start.kind == TransitionRule::Kind::MonthWeekDay);
    CHECK(berlin.dst_start.month == 3);
    CHECK(berlin.dst_start.week == 5);
    CHECK(berlin.dst_start.weekday == 0);
    CHECK(berlin.dst_start.time_s == 2 * S_PER_HOUR);  // 02:00 when left out
    CHECK(berlin.dst_end.month == 10);
    CHECK(berlin.dst_end.time_s == 3 * S_PER_HOUR);
}

TEST_CASE("parse_posix_tz reads an explicit daylight offset") {
    const TimeZoneRule lord_howe{parsed(LORD_HOWE)};
    CHECK(lord_howe.std_offset_s == (10 * S_PER_HOUR) + (30 * S_PER_MIN));
    CHECK(lord_howe.dst_offset_s == 11 * S_PER_HOUR);  // Half an hour on

    const TimeZoneRule dublin{parsed(DUBLIN_MAIN)};
    CHECK(dublin.std_offset_s == S_PER_HOUR);
    CHECK(dublin.dst_offset_s == 0);  // Behind standard time
}

TEST_CASE("parse_posix_tz reads Julian and zero-based days") {
    const TimeZoneRule rule{parsed(ALL_YEAR_DST)};
    CHECK(rule.dst_start.kind == TransitionRule::Kind::ZeroBased);
    CHECK(rule.dst_start.day == 0);
    CHECK(rule.dst_start.time_s == 0);
    CHECK(rule.dst_end.kind == TransitionRule::Kind::Julian);
    CHECK(rule.dst_end.day == 365);
    CHECK(rule.dst_end.time_s == 25 * S_PER_HOUR);
}

TEST_CASE("parse_posix_tz reads transition times below 0 h and past 24 h") {
    CHECK(parsed(NUUK).dst_start.time_s == -S_PER_HOUR);
    CHECK(parsed(GAZA).dst_start.time_s == 50 * S_PER_HOUR);
    CHECK(parsed("XXX0YYY,M3.5.0/-167,M10.5.0/167").dst_end.time_s == 167 * S_PER_HOUR);
}

TEST_CASE("parse_posix_tz refuses a malformed name or offset") {
    CHECK_FALSE(time_zone_utils::parse_posix_tz("").has_value());
    CHECK_FALSE(time_zone_utils::parse_posix_tz("UT0").has_value());  // Fewer than three letters
    CHECK_FALSE(time_zone_utils::parse_posix_tz("CET").has_value());  // No offset
    CHECK_FALSE(time_zone_utils::parse_posix_tz("<>0").has_value());
    CHECK_FALSE(time_zone_utils::parse_posix_tz("<+03-3").has_value());  // Unclosed
    CHECK_FALSE(time_zone_utils::parse_posix_tz("<+0_3>-3").has_value());
    CHECK_FALSE(time_zone_utils::parse_posix_tz("XXX25").has_value());     // Past 24 h
    CHECK_FALSE(time_zone_utils::parse_posix_tz("XXX-1:60").has_value());  // Past 59 minutes
    CHECK_FALSE(time_zone_utils::parse_posix_tz("XXX-1:").has_value());
    CHECK_FALSE(time_zone_utils::parse_posix_tz("XXX-").has_value());
    CHECK_FALSE(time_zone_utils::parse_posix_tz("UTC0 ").has_value());  // Trailing text
}

TEST_CASE("parse_posix_tz refuses daylight time without both transitions") {
    CHECK_FALSE(time_zone_utils::parse_posix_tz("CET-1CEST").has_value());
    CHECK_FALSE(time_zone_utils::parse_posix_tz("CET-1CEST-2").has_value());
    CHECK_FALSE(time_zone_utils::parse_posix_tz("CET-1CEST,M3.5.0").has_value());
    CHECK_FALSE(time_zone_utils::parse_posix_tz("CET-1CEST,M3.5.0,").has_value());
    CHECK_FALSE(time_zone_utils::parse_posix_tz("CET-1CEST,M3.5.0,M10.5.0,").has_value());
}

TEST_CASE("parse_posix_tz refuses a transition out of its range") {
    for (const std::string_view text :
         {"XXX0YYY,M0.5.0,M10.5.0",
          "XXX0YYY,M13.5.0,M10.5.0",
          "XXX0YYY,M3.0.0,M10.5.0",
          "XXX0YYY,M3.6.0,M10.5.0",
          "XXX0YYY,M3.5.7,M10.5.0",
          "XXX0YYY,M3.5,M10.5.0",
          "XXX0YYY,J0,J300",
          "XXX0YYY,J366,J300",
          "XXX0YYY,366,300",
          "XXX0YYY,M3.5.0/168,M10.5.0",
          "XXX0YYY,M3.5.0/,M10.5.0",
          "XXX0YYY,X,M10.5.0"}) {
        CAPTURE(text);
        CHECK_FALSE(time_zone_utils::parse_posix_tz(text).has_value());
    }
}

TEST_CASE("transition_day finds the last weekday of a month in week 5") {
    TransitionRule last_sunday{};
    last_sunday.week = 5;
    last_sunday.weekday = 0;

    last_sunday.month = 3;  // March 2026 has five Sundays
    CHECK(
        time_zone_utils::transition_day(last_sunday, 2026) ==
        time_utils::days_from_civil({.year = 2026, .month = 3, .day = 29})
    );
    last_sunday.month = 2;  // February 2026 has four
    CHECK(
        time_zone_utils::transition_day(last_sunday, 2026) ==
        time_utils::days_from_civil({.year = 2026, .month = 2, .day = 22})
    );
}

TEST_CASE("transition_day finds the first weekday of a month in week 1") {
    TransitionRule first_sunday{};
    first_sunday.month = 10;
    first_sunday.week = 1;
    first_sunday.weekday = 0;
    CHECK(
        time_zone_utils::transition_day(first_sunday, 2026) ==
        time_utils::days_from_civil({.year = 2026, .month = 10, .day = 4})
    );
}

TEST_CASE("transition_day never counts 29 February in a Julian day") {
    TransitionRule julian{};
    julian.kind = TransitionRule::Kind::Julian;
    julian.day = 60;
    CHECK(
        time_zone_utils::transition_day(julian, 2024) ==
        time_utils::days_from_civil({.year = 2024, .month = 3, .day = 1})
    );
    CHECK(
        time_zone_utils::transition_day(julian, 2026) ==
        time_utils::days_from_civil({.year = 2026, .month = 3, .day = 1})
    );
    julian.day = 59;
    CHECK(
        time_zone_utils::transition_day(julian, 2024) ==
        time_utils::days_from_civil({.year = 2024, .month = 2, .day = 28})
    );
}

TEST_CASE("transition_day counts 29 February in a zero-based day") {
    TransitionRule zero_based{};
    zero_based.kind = TransitionRule::Kind::ZeroBased;
    zero_based.day = 59;
    CHECK(
        time_zone_utils::transition_day(zero_based, 2024) ==
        time_utils::days_from_civil({.year = 2024, .month = 2, .day = 29})
    );
    CHECK(
        time_zone_utils::transition_day(zero_based, 2026) ==
        time_utils::days_from_civil({.year = 2026, .month = 3, .day = 1})
    );
}

TEST_CASE("to_local follows Berlin across both of its changes") {
    const TimeZoneRule berlin{parsed(BERLIN)};
    // Forward at 01:00 UTC on 29 March 2026, back at 01:00 UTC on 25 October
    CHECK(
        time_zone_utils::to_local(at(2026, 3, 29, 0, 59, 59), berlin) == at(2026, 3, 29, 1, 59, 59)
    );
    CHECK(time_zone_utils::to_local(at(2026, 3, 29, 1, 0, 0), berlin) == at(2026, 3, 29, 3, 0, 0));
    CHECK(
        time_zone_utils::to_local(at(2026, 10, 25, 0, 59, 59), berlin) ==
        at(2026, 10, 25, 2, 59, 59)
    );
    CHECK(
        time_zone_utils::to_local(at(2026, 10, 25, 1, 0, 0), berlin) == at(2026, 10, 25, 2, 0, 0)
    );
}

TEST_CASE("to_local follows the southern hemisphere, where daylight time spans New Year") {
    const TimeZoneRule sydney{parsed(SYDNEY)};
    // Daylight time ends at 16:00 UTC on 4 April 2026 and starts at 16:00 UTC on 3 October
    CHECK(time_zone_utils::offset_at(at(2026, 1, 1, 0, 0, 0), sydney) == 11 * S_PER_HOUR);
    CHECK(time_zone_utils::offset_at(at(2026, 4, 4, 15, 59, 59), sydney) == 11 * S_PER_HOUR);
    CHECK(time_zone_utils::offset_at(at(2026, 4, 4, 16, 0, 0), sydney) == 10 * S_PER_HOUR);
    CHECK(time_zone_utils::offset_at(at(2026, 10, 3, 15, 59, 59), sydney) == 10 * S_PER_HOUR);
    CHECK(time_zone_utils::offset_at(at(2026, 10, 3, 16, 0, 0), sydney) == 11 * S_PER_HOUR);
}

TEST_CASE("to_local follows a half-hour change of daylight time") {
    const TimeZoneRule lord_howe{parsed(LORD_HOWE)};
    // Back at 15:00 UTC on 4 April 2026, forward at 15:30 UTC on 3 October
    CHECK(time_zone_utils::offset_at(at(2026, 4, 4, 14, 59, 59), lord_howe) == 11 * S_PER_HOUR);
    CHECK(
        time_zone_utils::offset_at(at(2026, 4, 4, 15, 0, 0), lord_howe) ==
        (10 * S_PER_HOUR) + (30 * S_PER_MIN)
    );
    CHECK(
        time_zone_utils::offset_at(at(2026, 10, 3, 15, 29, 59), lord_howe) ==
        (10 * S_PER_HOUR) + (30 * S_PER_MIN)
    );
    CHECK(time_zone_utils::offset_at(at(2026, 10, 3, 15, 30, 0), lord_howe) == 11 * S_PER_HOUR);
}

TEST_CASE("to_local follows Dublin alike in both of its spellings") {
    // Summer time from 01:00 UTC on 29 March 2026 to 01:00 UTC on 25 October
    for (const std::string_view text : {DUBLIN_MAIN, DUBLIN_REARGUARD}) {
        CAPTURE(text);
        const TimeZoneRule dublin{parsed(text)};
        CHECK(time_zone_utils::offset_at(at(2026, 1, 15, 12, 0, 0), dublin) == 0);
        CHECK(time_zone_utils::offset_at(at(2026, 3, 29, 0, 59, 59), dublin) == 0);
        CHECK(time_zone_utils::offset_at(at(2026, 3, 29, 1, 0, 0), dublin) == S_PER_HOUR);
        CHECK(time_zone_utils::offset_at(at(2026, 10, 25, 0, 59, 59), dublin) == S_PER_HOUR);
        CHECK(time_zone_utils::offset_at(at(2026, 10, 25, 1, 0, 0), dublin) == 0);
    }
}

TEST_CASE("to_local places a change whose time is below 0 h on the day before") {
    const TimeZoneRule nuuk{parsed(NUUK)};
    // 23:00 on Saturday 28 March 2026 by the -02 clock, 01:00 UTC on the 29th
    CHECK(time_zone_utils::offset_at(at(2026, 3, 29, 0, 59, 59), nuuk) == -2 * S_PER_HOUR);
    CHECK(time_zone_utils::offset_at(at(2026, 3, 29, 1, 0, 0), nuuk) == -S_PER_HOUR);
    CHECK(time_zone_utils::offset_at(at(2026, 10, 25, 0, 59, 59), nuuk) == -S_PER_HOUR);
    CHECK(time_zone_utils::offset_at(at(2026, 10, 25, 1, 0, 0), nuuk) == -2 * S_PER_HOUR);
}

TEST_CASE("to_local places a change whose time is past 24 h on a later day") {
    const TimeZoneRule gaza{parsed(GAZA)};
    // 50 h after Thursday 26 March 2026 by the EET clock, 00:00 UTC on the 28th
    CHECK(time_zone_utils::offset_at(at(2026, 3, 27, 23, 59, 59), gaza) == 2 * S_PER_HOUR);
    CHECK(time_zone_utils::offset_at(at(2026, 3, 28, 0, 0, 0), gaza) == 3 * S_PER_HOUR);
    CHECK(time_zone_utils::offset_at(at(2026, 10, 23, 22, 59, 59), gaza) == 3 * S_PER_HOUR);
    CHECK(time_zone_utils::offset_at(at(2026, 10, 23, 23, 0, 0), gaza) == 2 * S_PER_HOUR);
}

TEST_CASE("to_local keeps a zone on daylight time all year") {
    const TimeZoneRule rule{parsed(ALL_YEAR_DST)};
    for (const std::int64_t utc_s :
         {at(2026, 1, 1, 0, 0, 0),
          at(2026, 1, 1, 4, 59, 59),
          at(2026, 1, 1, 5, 0, 0),
          at(2026, 7, 1, 12, 0, 0),
          at(2026, 12, 31, 23, 59, 59),
          at(2024, 12, 31, 12, 0, 0)}) {
        CAPTURE(utc_s);
        CHECK(time_zone_utils::offset_at(utc_s, rule) == -4 * S_PER_HOUR);
    }
}

TEST_CASE("to_local reaches back two years when both of last year's changes come after it") {
    const TimeZoneRule rule{parsed(NEW_YEAR_WEEK)};
    // Daylight time started on 6 January 2026 and holds until 4 January 2027
    CHECK(time_zone_utils::offset_at(at(2027, 1, 1, 12, 0, 0), rule) == S_PER_HOUR);
    CHECK(time_zone_utils::offset_at(at(2027, 1, 4, 2, 59, 59), rule) == S_PER_HOUR);
    CHECK(time_zone_utils::offset_at(at(2027, 1, 4, 3, 0, 0), rule) == 0);
    CHECK(time_zone_utils::offset_at(at(2027, 1, 6, 5, 59, 59), rule) == 0);
    CHECK(time_zone_utils::offset_at(at(2027, 1, 6, 6, 0, 0), rule) == S_PER_HOUR);
}

TEST_CASE("to_local crosses midnight and New Year at the widest offsets") {
    const TimeZoneRule kiritimati{parsed(KIRITIMATI)};
    CHECK(
        time_zone_utils::to_local(at(2026, 12, 31, 9, 59, 59), kiritimati) ==
        at(2026, 12, 31, 23, 59, 59)
    );
    CHECK(
        time_zone_utils::to_local(at(2026, 12, 31, 10, 0, 0), kiritimati) == at(2027, 1, 1, 0, 0, 0)
    );

    const TimeZoneRule gmt_plus_12{parsed(GMT_PLUS_12)};
    CHECK(
        time_zone_utils::to_local(at(2027, 1, 1, 11, 59, 59), gmt_plus_12) ==
        at(2026, 12, 31, 23, 59, 59)
    );
    CHECK(
        time_zone_utils::to_local(at(2027, 1, 1, 12, 0, 0), gmt_plus_12) == at(2027, 1, 1, 0, 0, 0)
    );
}

TEST_CASE("to_local crosses New Year in a leap year") {
    const TimeZoneRule berlin{parsed(BERLIN)};
    CHECK(
        time_zone_utils::to_local(at(2024, 12, 31, 22, 59, 59), berlin) ==
        at(2024, 12, 31, 23, 59, 59)
    );
    CHECK(time_zone_utils::to_local(at(2024, 12, 31, 23, 0, 0), berlin) == at(2025, 1, 1, 0, 0, 0));
    CHECK(
        time_zone_utils::to_local(at(2024, 2, 29, 12, 0, 0), berlin) == at(2024, 2, 29, 13, 0, 0)
    );
}

TEST_CASE("to_local holds at both ends of the time span") {
    const TimeZoneRule berlin{parsed(BERLIN)};
    CHECK(time_zone_utils::to_local(time_utils::MIN_TIME_S, berlin) == S_PER_HOUR);
    CHECK(
        time_zone_utils::to_local(time_utils::MAX_TIME_S, berlin) ==
        time_utils::MAX_TIME_S + S_PER_HOUR
    );
    const TimeZoneRule gmt_plus_12{parsed(GMT_PLUS_12)};
    CHECK(time_zone_utils::to_local(time_utils::MIN_TIME_S, gmt_plus_12) == -12 * S_PER_HOUR);
}

TEST_CASE("to_utc converts a local time outside any change") {
    const TimeZoneRule berlin{parsed(BERLIN)};
    CHECK(time_zone_utils::to_utc(at(2026, 1, 15, 12, 0, 0), berlin) == at(2026, 1, 15, 11, 0, 0));
    CHECK(time_zone_utils::to_utc(at(2026, 7, 15, 12, 0, 0), berlin) == at(2026, 7, 15, 10, 0, 0));
    CHECK(
        time_zone_utils::to_utc(at(2026, 7, 15, 12, 0, 0), parsed("UTC0")) ==
        at(2026, 7, 15, 12, 0, 0)
    );
}

TEST_CASE("to_utc refuses a local time the clock skips") {
    const TimeZoneRule berlin{parsed(BERLIN)};
    CHECK(
        time_zone_utils::to_utc(at(2026, 3, 29, 1, 59, 59), berlin) == at(2026, 3, 29, 0, 59, 59)
    );
    CHECK_FALSE(time_zone_utils::to_utc(at(2026, 3, 29, 2, 0, 0), berlin).has_value());
    CHECK_FALSE(time_zone_utils::to_utc(at(2026, 3, 29, 2, 30, 0), berlin).has_value());
    CHECK_FALSE(time_zone_utils::to_utc(at(2026, 3, 29, 2, 59, 59), berlin).has_value());
    CHECK(time_zone_utils::to_utc(at(2026, 3, 29, 3, 0, 0), berlin) == at(2026, 3, 29, 1, 0, 0));
}

TEST_CASE("to_utc takes the earlier of two instants where the clock repeats") {
    const TimeZoneRule berlin{parsed(BERLIN)};
    CHECK(
        time_zone_utils::to_utc(at(2026, 10, 25, 1, 59, 59), berlin) == at(2026, 10, 24, 23, 59, 59)
    );
    CHECK(time_zone_utils::to_utc(at(2026, 10, 25, 2, 0, 0), berlin) == at(2026, 10, 25, 0, 0, 0));
    CHECK(
        time_zone_utils::to_utc(at(2026, 10, 25, 2, 30, 0), berlin) == at(2026, 10, 25, 0, 30, 0)
    );
    CHECK(
        time_zone_utils::to_utc(at(2026, 10, 25, 2, 59, 59), berlin) == at(2026, 10, 25, 0, 59, 59)
    );
    CHECK(time_zone_utils::to_utc(at(2026, 10, 25, 3, 0, 0), berlin) == at(2026, 10, 25, 2, 0, 0));
}

TEST_CASE("to_utc finds the gap and the repeat of a zone behind its standard time") {
    // Dublin's main form: the clock skips 01:00..02:00 in March and repeats it in October
    const TimeZoneRule dublin{parsed(DUBLIN_MAIN)};
    CHECK_FALSE(time_zone_utils::to_utc(at(2026, 3, 29, 1, 30, 0), dublin).has_value());
    CHECK(
        time_zone_utils::to_utc(at(2026, 10, 25, 1, 30, 0), dublin) == at(2026, 10, 25, 0, 30, 0)
    );
}

TEST_CASE("to_utc reverses to_local for every hour of a year") {
    for (const std::string_view text :
         {BERLIN, SYDNEY, LORD_HOWE, NUUK, GAZA, DUBLIN_MAIN, ALL_YEAR_DST}) {
        CAPTURE(text);
        const TimeZoneRule rule{parsed(text)};
        for (std::int64_t utc_s{at(2026, 1, 1, 0, 0, 0)}; utc_s < at(2027, 1, 1, 0, 0, 0);
             utc_s += S_PER_HOUR / 2) {
            const std::int64_t local_s{time_zone_utils::to_local(utc_s, rule)};
            const std::optional<std::int64_t> back_s{time_zone_utils::to_utc(local_s, rule)};
            REQUIRE(back_s.has_value());
            // A repeated local time comes back as its first instant
            CHECK(*back_s <= utc_s);
            CHECK(time_zone_utils::to_local(*back_s, rule) == local_s);
        }
    }
}
