#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>

#include "shared/constants.hpp"
#include "shared/string_utils.hpp"

namespace time_utils {

constexpr std::int64_t to_seconds_floor(std::int64_t us) {
    const std::int64_t truncated{us / constants::US_PER_S};
    // Division truncates toward zero, leaving a negative span one above its floor.
    return ((us % constants::US_PER_S) < 0) ? (truncated - 1) : truncated;
}

constexpr std::int64_t to_seconds_ceil(std::int64_t us) {
    const std::int64_t truncated{us / constants::US_PER_S};
    // Division truncates toward zero, which is already up for a negative span.
    return ((us % constants::US_PER_S) > 0) ? (truncated + 1) : truncated;
}

// Converts whole seconds to microseconds. Nullopt when the value is not
// integral or the result would overflow int64.
inline std::optional<std::int64_t> whole_seconds_to_us(double seconds) {
    constexpr std::int64_t limit_s{std::numeric_limits<std::int64_t>::max() / constants::US_PER_S};
    if (std::floor(seconds) != seconds || std::abs(seconds) > static_cast<double>(limit_s)) {
        return std::nullopt;
    }
    return static_cast<std::int64_t>(seconds) * constants::US_PER_S;
}

// Whole days in `seconds`, rounded down, which puts a time before the epoch in the day it falls on
constexpr std::int64_t to_days_floor(std::int64_t seconds) {
    const std::int64_t truncated{seconds / constants::S_PER_DAY};
    return ((seconds % constants::S_PER_DAY) < 0) ? (truncated - 1) : truncated;
}

// Seconds since the start of the day, 0..86399
constexpr std::int64_t time_of_day(std::int64_t seconds) {
    const std::int64_t remainder{seconds % constants::S_PER_DAY};
    return (remainder < 0) ? (remainder + constants::S_PER_DAY) : remainder;
}

// Reads "HH:MM", 00:00 to 23:59, as seconds since midnight. Nullopt for any
// other text.
constexpr std::optional<std::int64_t> parse_time_of_day(std::string_view text) {
    if (text.size() != 5 || text[2] != ':') {
        return std::nullopt;
    }
    for (const std::size_t digit : {0U, 1U, 3U, 4U}) {
        if (!string_utils::is_ascii_digit(text[digit])) {
            return std::nullopt;
        }
    }
    const std::int64_t hours{((text[0] - '0') * 10) + (text[1] - '0')};
    const std::int64_t minutes{((text[3] - '0') * 10) + (text[4] - '0')};
    if (hours > 23 || minutes > 59) {
        return std::nullopt;
    }
    return (hours * constants::S_PER_HOUR) + (minutes * constants::S_PER_MIN);
}

constexpr bool is_whole_minute_of_day(std::int64_t time_of_day_s) {
    return time_of_day_s >= 0 && time_of_day_s < constants::S_PER_DAY &&
           time_of_day_s % constants::S_PER_MIN == 0;
}

// "HH:MM" and its terminator
using TimeOfDayText = std::array<char, 6>;

// Writes the time of day `seconds` falls on as "HH:MM", dropping the seconds
constexpr TimeOfDayText format_time_of_day(std::int64_t seconds) {
    const std::int64_t of_day{time_of_day(seconds)};
    const std::int64_t hours{of_day / constants::S_PER_HOUR};
    const std::int64_t minutes{(of_day % constants::S_PER_HOUR) / constants::S_PER_MIN};
    const auto digit{[](std::int64_t value) { return static_cast<char>('0' + value); }};
    return {
        digit(hours / 10), digit(hours % 10), ':', digit(minutes / 10), digit(minutes % 10), '\0'
    };
}

// A date in the proleptic Gregorian calendar. Days are counted from 1970-01-01,
// and both directions are exact for every day an int64 count of seconds reaches.
struct CivilDate {
    std::int64_t year{0};
    std::int64_t month{1};  // 1..12
    std::int64_t day{1};    // 1..31
};

constexpr bool is_leap_year(std::int64_t year) {
    return ((year % 4 == 0) && (year % 100 != 0)) || (year % 400 == 0);
}

// `month` is 1..12
constexpr std::int64_t days_in_month(std::int64_t year, std::int64_t month) {
    constexpr std::array<std::int64_t, 12> lengths{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap_february{month == 2 && is_leap_year(year)};
    return lengths[static_cast<std::size_t>(month - 1)] + (leap_february ? 1 : 0);
}

// Days from 1970-01-01 to `date`, negative before it
constexpr std::int64_t days_from_civil(const CivilDate& date) {
    const std::int64_t year{(date.month <= 2) ? (date.year - 1) : date.year};
    const std::int64_t era{((year >= 0) ? year : (year - 399)) / 400};
    const std::int64_t year_of_era{year - (era * 400)};
    const std::int64_t month_from_march{(date.month + 9) % 12};
    const std::int64_t day_of_year{(((153 * month_from_march) + 2) / 5) + date.day - 1};
    const std::int64_t day_of_era{
        (year_of_era * 365) + (year_of_era / 4) - (year_of_era / 100) + day_of_year
    };
    return (era * 146097) + day_of_era - 719468;
}

// The date `days` days after 1970-01-01
constexpr CivilDate civil_from_days(std::int64_t days) {
    const std::int64_t shifted{days + 719468};
    const std::int64_t era{((shifted >= 0) ? shifted : (shifted - 146096)) / 146097};
    const std::int64_t day_of_era{shifted - (era * 146097)};
    const std::int64_t year_of_era{
        (day_of_era - (day_of_era / 1460) + (day_of_era / 36524) - (day_of_era / 146096)) / 365
    };
    const std::int64_t day_of_year{
        day_of_era - ((year_of_era * 365) + (year_of_era / 4) - (year_of_era / 100))
    };
    const std::int64_t month_from_march{((5 * day_of_year) + 2) / 153};
    const std::int64_t month{
        (month_from_march < 10) ? (month_from_march + 3) : (month_from_march - 9)
    };
    return {
        .year = year_of_era + (era * 400) + ((month <= 2) ? 1 : 0),
        .month = month,
        .day = day_of_year - (((153 * month_from_march) + 2) / 5) + 1,
    };
}

// 0 is Sunday. 1970-01-01 was a Thursday.
constexpr std::int64_t weekday_from_days(std::int64_t days) {
    return ((days % 7) + 11) % 7;
}

// 1970-01-01 00:00:00 to 9999-12-31 23:59:59, in seconds from the epoch
inline constexpr std::int64_t MIN_TIME_S{0};
inline constexpr std::int64_t MAX_TIME_S{
    (days_from_civil({.year = 10000, .month = 1, .day = 1}) * constants::S_PER_DAY) - 1
};

}  // namespace time_utils
