#include <doctest.h>

#include <cstdint>
#include <limits>
#include <string_view>

#include "shared/time_utils.hpp"

using constants::S_PER_DAY;
using constants::S_PER_HOUR;
using constants::S_PER_MIN;
using constants::US_PER_S;

namespace {

// The most whole seconds a microsecond value can carry. Past it the conversion
// leaves int64 either way it is made.
constexpr std::int64_t MAX_WHOLE_S{std::numeric_limits<std::int64_t>::max() / US_PER_S};
// Neither end divides evenly, leaving a partial second to round at both
constexpr std::int64_t WIDEST_US{std::numeric_limits<std::int64_t>::max()};
constexpr std::int64_t NARROWEST_US{std::numeric_limits<std::int64_t>::min()};
constexpr std::int64_t WIDEST_S{std::numeric_limits<std::int64_t>::max()};
constexpr std::int64_t NARROWEST_S{std::numeric_limits<std::int64_t>::min()};

constexpr double NOT_A_NUMBER{std::numeric_limits<double>::quiet_NaN()};
constexpr double INFINITY_S{std::numeric_limits<double>::infinity()};

}  // namespace

TEST_CASE("to_seconds_floor returns the whole seconds of an exact multiple") {
    CHECK(time_utils::to_seconds_floor(0) == 0);
    CHECK(time_utils::to_seconds_floor(US_PER_S) == 1);
    CHECK(time_utils::to_seconds_floor(90 * US_PER_S) == 90);
}

TEST_CASE("to_seconds_floor drops the partial second") {
    CHECK(time_utils::to_seconds_floor(1) == 0);                   // Just started
    CHECK(time_utils::to_seconds_floor(US_PER_S - 1) == 0);        // Just short of one
    CHECK(time_utils::to_seconds_floor(US_PER_S / 2) == 0);        // Half
    CHECK(time_utils::to_seconds_floor((2 * US_PER_S) + 1) == 2);  // Just past two
    CHECK(time_utils::to_seconds_floor((3 * US_PER_S) - 1) == 2);  // Just short of three
}

TEST_CASE("to_seconds_floor rounds a negative span down, not toward zero") {
    CHECK(time_utils::to_seconds_floor(-US_PER_S) == -1);              // Exact multiple
    CHECK(time_utils::to_seconds_floor(-1) == -1);                     // The smallest partial
    CHECK(time_utils::to_seconds_floor(-(US_PER_S / 2)) == -1);        // Half
    CHECK(time_utils::to_seconds_floor((-US_PER_S) - 1) == -2);        // Just past one
    CHECK(time_utils::to_seconds_floor((-(3 * US_PER_S)) / 2) == -2);  // One and a half
    CHECK(time_utils::to_seconds_floor((-(2 * US_PER_S)) + 1) == -2);  // Just short of two
}

TEST_CASE("to_seconds_floor carries the whole range") {
    CHECK(time_utils::to_seconds_floor(MAX_WHOLE_S * US_PER_S) == MAX_WHOLE_S);  // Exact multiple
    CHECK(time_utils::to_seconds_floor(WIDEST_US) == MAX_WHOLE_S);
    CHECK(time_utils::to_seconds_floor(NARROWEST_US) == (-MAX_WHOLE_S) - 1);  // Away from zero
}

TEST_CASE("to_seconds_ceil returns the whole seconds of an exact multiple") {
    CHECK(time_utils::to_seconds_ceil(0) == 0);  // Nothing to round up
    CHECK(time_utils::to_seconds_ceil(US_PER_S) == 1);
    CHECK(time_utils::to_seconds_ceil(90 * US_PER_S) == 90);
}

TEST_CASE("to_seconds_ceil counts any partial second as one") {
    CHECK(time_utils::to_seconds_ceil(1) == 1);                   // The smallest partial
    CHECK(time_utils::to_seconds_ceil(US_PER_S / 2) == 1);        // Half
    CHECK(time_utils::to_seconds_ceil(US_PER_S - 1) == 1);        // Just short of one
    CHECK(time_utils::to_seconds_ceil(US_PER_S + 1) == 2);        // Just past one
    CHECK(time_utils::to_seconds_ceil((2 * US_PER_S) + 1) == 3);  // Just past two
}

TEST_CASE("to_seconds_ceil reads zero only when nothing is left") {
    // The other side of counting any partial second as one, where only an empty
    // span rounds to nothing.
    CHECK(time_utils::to_seconds_ceil(0) == 0);
    CHECK(time_utils::to_seconds_ceil(1) != 0);
}

TEST_CASE("to_seconds_ceil rounds a negative span up, toward zero") {
    CHECK(time_utils::to_seconds_ceil(-US_PER_S) == -1);              // Exact multiple
    CHECK(time_utils::to_seconds_ceil(-1) == 0);                      // The smallest partial
    CHECK(time_utils::to_seconds_ceil(-(US_PER_S / 2)) == 0);         // Half
    CHECK(time_utils::to_seconds_ceil((-(3 * US_PER_S)) / 2) == -1);  // One and a half
    CHECK(time_utils::to_seconds_ceil((-(2 * US_PER_S)) - 1) == -2);  // Just past two
}

TEST_CASE("to_seconds_ceil carries the whole range") {
    CHECK(time_utils::to_seconds_ceil(MAX_WHOLE_S * US_PER_S) == MAX_WHOLE_S);  // Exact multiple
    CHECK(time_utils::to_seconds_ceil(WIDEST_US) == MAX_WHOLE_S + 1);  // Rounded away from zero
    CHECK(time_utils::to_seconds_ceil(NARROWEST_US) == -MAX_WHOLE_S);
}

TEST_CASE("whole_seconds_to_us converts an integral value") {
    CHECK(time_utils::whole_seconds_to_us(0.0).value() == 0);
    CHECK(time_utils::whole_seconds_to_us(1.0).value() == US_PER_S);
    CHECK(time_utils::whole_seconds_to_us(3600.0).value() == 3600 * US_PER_S);
    CHECK(
        time_utils::whole_seconds_to_us(-5.0).value() == (-5) * US_PER_S
    );  // Negatives convert too
}

TEST_CASE("whole_seconds_to_us reports nothing for a fractional value") {
    // Truncating would apply a different setting than the one sent.
    CHECK_FALSE(time_utils::whole_seconds_to_us(0.5).has_value());
    CHECK_FALSE(time_utils::whole_seconds_to_us(1.5).has_value());
    CHECK_FALSE(time_utils::whole_seconds_to_us(-0.5).has_value());
    CHECK_FALSE(time_utils::whole_seconds_to_us(3600.000001).has_value());  // Barely fractional
}

TEST_CASE("whole_seconds_to_us reports nothing past the microsecond range") {
    CHECK(
        time_utils::whole_seconds_to_us(static_cast<double>(MAX_WHOLE_S)).value() ==
        MAX_WHOLE_S * US_PER_S
    );
    CHECK_FALSE(time_utils::whole_seconds_to_us(static_cast<double>(MAX_WHOLE_S) + 1).has_value());
    // Refused at the same distance either side.
    CHECK(
        time_utils::whole_seconds_to_us(-static_cast<double>(MAX_WHOLE_S)).value() ==
        (-MAX_WHOLE_S) * US_PER_S
    );
    CHECK_FALSE(
        time_utils::whole_seconds_to_us((-static_cast<double>(MAX_WHOLE_S)) - 1).has_value()
    );
}

TEST_CASE("whole_seconds_to_us reports nothing for a non-finite value") {
    CHECK_FALSE(time_utils::whole_seconds_to_us(NOT_A_NUMBER).has_value());
    CHECK_FALSE(time_utils::whole_seconds_to_us(INFINITY_S).has_value());
    CHECK_FALSE(time_utils::whole_seconds_to_us(-INFINITY_S).has_value());
}

TEST_CASE("a value through whole_seconds_to_us comes back out of to_seconds_floor") {
    // Whole seconds round to themselves both ways.
    for (const double seconds : {0.0, 1.0, 60.0, 900.0, 3600.0, 2592000.0, -1.0, -3600.0}) {
        CAPTURE(seconds);
        const std::int64_t us{time_utils::whole_seconds_to_us(seconds).value()};
        CHECK(time_utils::to_seconds_floor(us) == static_cast<std::int64_t>(seconds));
        CHECK(time_utils::to_seconds_ceil(us) == static_cast<std::int64_t>(seconds));
    }
}

TEST_CASE("to_days_floor counts whole days and puts a time before the epoch in its own day") {
    CHECK(time_utils::to_days_floor(0) == 0);
    CHECK(time_utils::to_days_floor(S_PER_DAY - 1) == 0);
    CHECK(time_utils::to_days_floor(S_PER_DAY) == 1);
    CHECK(time_utils::to_days_floor(-1) == -1);  // 1969-12-31 23:59:59
    CHECK(time_utils::to_days_floor(-S_PER_DAY) == -1);
    CHECK(time_utils::to_days_floor((-S_PER_DAY) - 1) == -2);
}

TEST_CASE("to_days_floor carries the whole range") {
    CHECK(time_utils::to_days_floor(WIDEST_S) == WIDEST_S / S_PER_DAY);
    CHECK(time_utils::to_days_floor(NARROWEST_S) == (NARROWEST_S / S_PER_DAY) - 1);
}

TEST_CASE("time_of_day counts the seconds since midnight") {
    CHECK(time_utils::time_of_day(0) == 0);
    CHECK(time_utils::time_of_day((22 * S_PER_HOUR) + 30) == (22 * S_PER_HOUR) + 30);
    CHECK(time_utils::time_of_day(S_PER_DAY - 1) == S_PER_DAY - 1);
    CHECK(time_utils::time_of_day(S_PER_DAY) == 0);
    CHECK(time_utils::time_of_day((3 * S_PER_DAY) + S_PER_HOUR) == S_PER_HOUR);
}

TEST_CASE("time_of_day counts a time before the epoch from its own midnight") {
    CHECK(time_utils::time_of_day(-1) == S_PER_DAY - 1);
    CHECK(time_utils::time_of_day(-S_PER_HOUR) == 23 * S_PER_HOUR);
    CHECK(time_utils::time_of_day(-S_PER_DAY) == 0);
}

TEST_CASE("time_of_day carries the whole range") {
    CHECK(time_utils::time_of_day(WIDEST_S) == WIDEST_S % S_PER_DAY);
    CHECK(time_utils::time_of_day(NARROWEST_S) == (NARROWEST_S % S_PER_DAY) + S_PER_DAY);
}

TEST_CASE("is_leap_year follows the four, hundred and four hundred year rules") {
    CHECK(time_utils::is_leap_year(2024));
    CHECK_FALSE(time_utils::is_leap_year(2026));
    CHECK_FALSE(time_utils::is_leap_year(1900));
    CHECK(time_utils::is_leap_year(2000));
    CHECK(time_utils::is_leap_year(0));
    CHECK(time_utils::is_leap_year(-4));
    CHECK_FALSE(time_utils::is_leap_year(-100));
}

TEST_CASE("days_in_month gives February its leap day only in a leap year") {
    CHECK(time_utils::days_in_month(2026, 1) == 31);
    CHECK(time_utils::days_in_month(2026, 2) == 28);
    CHECK(time_utils::days_in_month(2024, 2) == 29);
    CHECK(time_utils::days_in_month(1900, 2) == 28);
    CHECK(time_utils::days_in_month(2026, 4) == 30);
    CHECK(time_utils::days_in_month(2026, 12) == 31);
}

TEST_CASE("days_from_civil counts days from 1970-01-01") {
    CHECK(time_utils::days_from_civil({.year = 1970, .month = 1, .day = 1}) == 0);
    CHECK(time_utils::days_from_civil({.year = 1969, .month = 12, .day = 31}) == -1);
    CHECK(time_utils::days_from_civil({.year = 2000, .month = 2, .day = 29}) == 11016);
    CHECK(time_utils::days_from_civil({.year = 2000, .month = 3, .day = 1}) == 11017);
    CHECK(time_utils::days_from_civil({.year = 1900, .month = 3, .day = 1}) == -25508);
    CHECK(time_utils::days_from_civil({.year = 2026, .month = 11, .day = 22}) == 20779);
    CHECK(time_utils::days_from_civil({.year = 9999, .month = 12, .day = 31}) == 2932896);
    CHECK(time_utils::days_from_civil({.year = 1, .month = 1, .day = 1}) == -719162);
}

TEST_CASE("civil_from_days is the inverse of days_from_civil") {
    for (const time_utils::CivilDate date :
         {time_utils::CivilDate{.year = 1970, .month = 1, .day = 1},
          time_utils::CivilDate{.year = 1969, .month = 12, .day = 31},
          time_utils::CivilDate{.year = 2000, .month = 2, .day = 29},
          time_utils::CivilDate{.year = 2100, .month = 2, .day = 28},
          time_utils::CivilDate{.year = 2100, .month = 3, .day = 1},
          time_utils::CivilDate{.year = 1600, .month = 2, .day = 29},
          time_utils::CivilDate{.year = 9999, .month = 12, .day = 31},
          time_utils::CivilDate{.year = -1, .month = 12, .day = 31}}) {
        CAPTURE(date.year);
        CAPTURE(date.month);
        CAPTURE(date.day);
        const time_utils::CivilDate back{
            time_utils::civil_from_days(time_utils::days_from_civil(date))
        };
        CHECK(back.year == date.year);
        CHECK(back.month == date.month);
        CHECK(back.day == date.day);
    }
}

TEST_CASE("civil_from_days walks every day of four centuries without a gap") {
    // 1600 to 2000 holds every leap-year case: 4-year, 100-year and 400-year.
    time_utils::CivilDate expected{.year = 1600, .month = 1, .day = 1};
    const std::int64_t first{time_utils::days_from_civil(expected)};
    for (std::int64_t days{first}; days < first + 146097; ++days) {
        const time_utils::CivilDate date{time_utils::civil_from_days(days)};
        REQUIRE(date.year == expected.year);
        REQUIRE(date.month == expected.month);
        REQUIRE(date.day == expected.day);
        REQUIRE(time_utils::days_from_civil(date) == days);
        ++expected.day;
        if (expected.day > time_utils::days_in_month(expected.year, expected.month)) {
            expected.day = 1;
            ++expected.month;
        }
        if (expected.month > 12) {
            expected.month = 1;
            ++expected.year;
        }
    }
}

TEST_CASE("civil_from_days carries the whole range of a count of seconds") {
    for (const std::int64_t days : {WIDEST_S / S_PER_DAY, (NARROWEST_S / S_PER_DAY) - 1}) {
        CAPTURE(days);
        CHECK(time_utils::days_from_civil(time_utils::civil_from_days(days)) == days);
    }
}

TEST_CASE("weekday_from_days counts from Sunday") {
    CHECK(time_utils::weekday_from_days(0) == 4);        // 1970-01-01, a Thursday
    CHECK(time_utils::weekday_from_days(-1) == 3);       // 1969-12-31
    CHECK(time_utils::weekday_from_days(20779) == 0);    // 2026-11-22, a Sunday
    CHECK(time_utils::weekday_from_days(-719162) == 1);  // 0001-01-01, a Monday
}

TEST_CASE("the time span runs from the epoch to the last second of 9999") {
    CHECK(time_utils::MIN_TIME_S == 0);
    CHECK(time_utils::MAX_TIME_S == 253402300799);
}

TEST_CASE("parse_time_of_day reads HH:MM as seconds since midnight") {
    CHECK(time_utils::parse_time_of_day("00:00") == 0);
    CHECK(time_utils::parse_time_of_day("06:00") == 6 * S_PER_HOUR);
    CHECK(time_utils::parse_time_of_day("22:30") == (22 * S_PER_HOUR) + (30 * S_PER_MIN));
    CHECK(time_utils::parse_time_of_day("23:59") == S_PER_DAY - S_PER_MIN);
}

TEST_CASE("parse_time_of_day refuses any other text") {
    for (const std::string_view text :
         {"",
          "6:00",
          "06:0",
          "06.00",
          "0600",
          "24:00",
          "23:60",
          " 06:00",
          "06:00 ",
          "-1:00",
          "0a:00",
          "06:00:00"}) {
        CAPTURE(text);
        CHECK_FALSE(time_utils::parse_time_of_day(text).has_value());
    }
}

TEST_CASE("is_whole_minute_of_day admits every minute from midnight to 23:59") {
    CHECK(time_utils::is_whole_minute_of_day(0));
    CHECK(time_utils::is_whole_minute_of_day(22 * S_PER_HOUR));
    CHECK(time_utils::is_whole_minute_of_day(S_PER_DAY - S_PER_MIN));
}

TEST_CASE("is_whole_minute_of_day refuses a partial minute and anything outside the day") {
    for (const std::int64_t seconds :
         {std::int64_t{1},
          S_PER_MIN + 30,
          S_PER_DAY - 1,
          S_PER_DAY,
          -S_PER_MIN,
          WIDEST_S,
          NARROWEST_S}) {
        CAPTURE(seconds);
        CHECK_FALSE(time_utils::is_whole_minute_of_day(seconds));
    }
}

TEST_CASE("format_time_of_day writes HH:MM, dropping the seconds") {
    CHECK(std::string_view{time_utils::format_time_of_day(0).data()} == "00:00");
    CHECK(
        std::string_view{time_utils::format_time_of_day((22 * S_PER_HOUR) + 59).data()} == "22:00"
    );
    CHECK(std::string_view{time_utils::format_time_of_day(S_PER_DAY - 1).data()} == "23:59");
}

TEST_CASE("format_time_of_day reads any count of seconds as its time of day") {
    CHECK(std::string_view{time_utils::format_time_of_day(S_PER_DAY + 60).data()} == "00:01");
    CHECK(std::string_view{time_utils::format_time_of_day(-60).data()} == "23:59");
    const std::int64_t lowest{std::numeric_limits<std::int64_t>::min()};
    const std::int64_t of_day{time_utils::time_of_day(lowest)};
    CHECK(
        time_utils::parse_time_of_day(time_utils::format_time_of_day(lowest).data()) ==
        of_day - (of_day % S_PER_MIN)
    );
}

TEST_CASE("format_time_of_day and parse_time_of_day round-trip every minute of the day") {
    for (std::int64_t minute{0}; minute < S_PER_DAY / S_PER_MIN; ++minute) {
        const std::int64_t seconds{minute * S_PER_MIN};
        CHECK(
            time_utils::parse_time_of_day(time_utils::format_time_of_day(seconds).data()) == seconds
        );
    }
}
