#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "shared/constants.hpp"
#include "shared/string_utils.hpp"
#include "shared/time_utils.hpp"

// Local time under a POSIX TZ rule, the form a tzdata zone file ends with, such as
// "CET-1CEST,M3.5.0,M10.5.0/3". Times are seconds since 1970-01-01 00:00:00, UTC or local
// time. Conversions are exact for times within time_utils::MIN_TIME_S..MAX_TIME_S.
namespace time_zone_utils {

// The day and time of a year on which a zone changes its clock
struct TransitionRule {
    enum class Kind : std::uint8_t {
        MonthWeekDay,  // Mm.w.d: weekday d of week w in month m, week 5 being the last
        Julian,        // Jn: day 1..365, never counting 29 February
        ZeroBased,     // n: day 0..365, counting 29 February
    };

    Kind kind{Kind::MonthWeekDay};
    std::int64_t month{0};
    std::int64_t week{0};
    std::int64_t weekday{0};  // 0 is Sunday
    std::int64_t day{0};
    // On the clock in force before the change, from -167 h to 167 h
    std::int64_t time_s{0};
};

struct TimeZoneRule {
    // Seconds east of UTC
    std::int64_t std_offset_s{0};
    std::int64_t dst_offset_s{0};
    bool has_dst{false};
    TransitionRule dst_start{};
    TransitionRule dst_end{};
};

// Reads a zone abbreviation: three or more letters, or any run of letters,
// digits, '+' and '-' between '<' and '>'
constexpr bool read_zone_abbreviation(std::string_view& text) {
    if (string_utils::take_leading_char(text, '<')) {
        const std::size_t end{text.find('>')};
        if (end == std::string_view::npos || end == 0) {
            return false;
        }
        for (const char character : text.substr(0, end)) {
            if (!string_utils::is_ascii_alphanumeric(character) && character != '+' &&
                character != '-') {
                return false;
            }
        }
        text.remove_prefix(end + 1);
        return true;
    }
    std::size_t letters{0};
    while (letters < text.size() && string_utils::is_ascii_alpha(text[letters])) {
        ++letters;
    }
    if (letters < 3) {
        return false;
    }
    text.remove_prefix(letters);
    return true;
}

// Reads [+|-]hh[:mm[:ss]] as signed seconds, the sign as written
constexpr std::optional<std::int64_t> read_clock_time(
    std::string_view& text, std::int64_t max_hours
) {
    const bool negative{string_utils::take_leading_char(text, '-')};
    if (!negative) {
        string_utils::take_leading_char(text, '+');
    }
    const std::optional<std::int64_t> hours{string_utils::take_leading_digits<3>(text)};
    if (!hours || *hours > max_hours) {
        return std::nullopt;
    }
    std::int64_t seconds{*hours * constants::S_PER_HOUR};
    for (const std::int64_t unit : {constants::S_PER_MIN, std::int64_t{1}}) {
        if (!string_utils::take_leading_char(text, ':')) {
            break;
        }
        const std::optional<std::int64_t> count{string_utils::take_leading_digits<2>(text)};
        if (!count || *count > 59) {
            return std::nullopt;
        }
        seconds += *count * unit;
    }
    return negative ? -seconds : seconds;
}

// Reads Mm.w.d, Jn or n, and an optional /time, which is 02:00:00 when left out
constexpr std::optional<TransitionRule> read_transition_rule(std::string_view& text) {
    TransitionRule transition{};
    if (string_utils::take_leading_char(text, 'M')) {
        const std::optional<std::int64_t> month{string_utils::take_leading_digits<2>(text)};
        if (!month || *month < 1 || *month > 12 || !string_utils::take_leading_char(text, '.')) {
            return std::nullopt;
        }
        const std::optional<std::int64_t> week{string_utils::take_leading_digits<1>(text)};
        if (!week || *week < 1 || *week > 5 || !string_utils::take_leading_char(text, '.')) {
            return std::nullopt;
        }
        const std::optional<std::int64_t> weekday{string_utils::take_leading_digits<1>(text)};
        if (!weekday || *weekday > 6) {
            return std::nullopt;
        }
        transition.kind = TransitionRule::Kind::MonthWeekDay;
        transition.month = *month;
        transition.week = *week;
        transition.weekday = *weekday;
    } else {
        const bool julian{string_utils::take_leading_char(text, 'J')};
        const std::optional<std::int64_t> day{string_utils::take_leading_digits<3>(text)};
        const std::int64_t first{julian ? 1 : 0};
        if (!day || *day < first || *day > 365) {
            return std::nullopt;
        }
        transition.kind = julian ? TransitionRule::Kind::Julian : TransitionRule::Kind::ZeroBased;
        transition.day = *day;
    }
    transition.time_s = 2 * constants::S_PER_HOUR;
    if (string_utils::take_leading_char(text, '/')) {
        const std::optional<std::int64_t> time_s{read_clock_time(text, 167)};
        if (!time_s) {
            return std::nullopt;
        }
        transition.time_s = *time_s;
    }
    return transition;
}

// Parses std offset[dst[offset],start[/time],end[/time]]. Nullopt for anything
// else, a DST part without its two transitions included.
constexpr std::optional<TimeZoneRule> parse_posix_tz(std::string_view text) {
    TimeZoneRule rule{};
    if (!read_zone_abbreviation(text)) {
        return std::nullopt;
    }
    const std::optional<std::int64_t> std_clock_s{read_clock_time(text, 24)};
    if (!std_clock_s) {
        return std::nullopt;
    }
    rule.std_offset_s = -*std_clock_s;
    rule.dst_offset_s = rule.std_offset_s;
    if (text.empty()) {
        return rule;
    }

    if (!read_zone_abbreviation(text)) {
        return std::nullopt;
    }
    rule.has_dst = true;
    rule.dst_offset_s = rule.std_offset_s + constants::S_PER_HOUR;
    if (!text.empty() && text.front() != ',') {
        const std::optional<std::int64_t> dst_clock_s{read_clock_time(text, 24)};
        if (!dst_clock_s) {
            return std::nullopt;
        }
        rule.dst_offset_s = -*dst_clock_s;
    }

    if (!string_utils::take_leading_char(text, ',')) {
        return std::nullopt;
    }
    const std::optional<TransitionRule> start{read_transition_rule(text)};
    if (!start || !string_utils::take_leading_char(text, ',')) {
        return std::nullopt;
    }
    const std::optional<TransitionRule> end{read_transition_rule(text)};
    if (!end || !text.empty()) {
        return std::nullopt;
    }
    rule.dst_start = *start;
    rule.dst_end = *end;
    return rule;
}

// The day, counted from 1970-01-01, on which `transition` falls in `year`
constexpr std::int64_t transition_day(const TransitionRule& transition, std::int64_t year) {
    const std::int64_t new_year{time_utils::days_from_civil({.year = year, .month = 1, .day = 1})};
    if (transition.kind == TransitionRule::Kind::ZeroBased) {
        return new_year + transition.day;
    }
    if (transition.kind == TransitionRule::Kind::Julian) {
        // Day 60 is 1 March in every year, the leap day having no number
        const bool past_leap_day{time_utils::is_leap_year(year) && transition.day >= 60};
        return new_year + transition.day - 1 + (past_leap_day ? 1 : 0);
    }
    const std::int64_t first{
        time_utils::days_from_civil({.year = year, .month = transition.month, .day = 1})
    };
    const std::int64_t last{first + time_utils::days_in_month(year, transition.month) - 1};
    const std::int64_t first_match{
        first + ((transition.weekday - time_utils::weekday_from_days(first) + 7) % 7)
    };
    std::int64_t day{first_match + ((transition.week - 1) * 7)};
    // Week 5 is the last such weekday, the fourth in a month without a fifth
    while (day > last) {
        day -= 7;
    }
    return day;
}

constexpr std::int64_t transition_local_time(const TransitionRule& transition, std::int64_t year) {
    return (transition_day(transition, year) * constants::S_PER_DAY) + transition.time_s;
}

// Seconds east of UTC in force at `utc_s`
constexpr std::int64_t offset_at(std::int64_t utc_s, const TimeZoneRule& rule) {
    if (!rule.has_dst) {
        return rule.std_offset_s;
    }
    // The latest change at or before `utc_s` decides. A transition time below 0 h or
    // past 24 h moves a change across New Year, which brings in the year after and the
    // two before, since both of last year's changes can fall after `utc_s`.
    const std::int64_t year{
        time_utils::civil_from_days(time_utils::to_days_floor(utc_s + rule.std_offset_s)).year
    };
    std::optional<std::int64_t> latest_s{};
    bool in_dst{false};
    for (std::int64_t candidate{year - 2}; candidate <= year + 1; ++candidate) {
        // Each change happens on the clock in force before it
        const std::int64_t start_s{
            transition_local_time(rule.dst_start, candidate) - rule.std_offset_s
        };
        const std::int64_t end_s{
            transition_local_time(rule.dst_end, candidate) - rule.dst_offset_s
        };
        // A start wins a tie with an end, which keeps a zone on daylight time all year
        if (start_s <= utc_s && (!latest_s || start_s >= *latest_s)) {
            latest_s = start_s;
            in_dst = true;
        }
        if (end_s <= utc_s && (!latest_s || end_s > *latest_s)) {
            latest_s = end_s;
            in_dst = false;
        }
    }
    return in_dst ? rule.dst_offset_s : rule.std_offset_s;
}

constexpr std::int64_t to_local(std::int64_t utc_s, const TimeZoneRule& rule) {
    return utc_s + offset_at(utc_s, rule);
}

// Nullopt for a local time the clock skips when it moves forward. A local time
// it passes twice when it moves back gives the earlier of the two instants.
constexpr std::optional<std::int64_t> to_utc(std::int64_t local_s, const TimeZoneRule& rule) {
    const std::int64_t as_std_s{local_s - rule.std_offset_s};
    const std::int64_t as_dst_s{local_s - rule.dst_offset_s};
    const bool std_holds{to_local(as_std_s, rule) == local_s};
    const bool dst_holds{rule.has_dst && to_local(as_dst_s, rule) == local_s};
    if (std_holds && dst_holds) {
        return (as_std_s < as_dst_s) ? as_std_s : as_dst_s;
    }
    if (std_holds) {
        return as_std_s;
    }
    if (dst_holds) {
        return as_dst_s;
    }
    return std::nullopt;
}

}  // namespace time_zone_utils
