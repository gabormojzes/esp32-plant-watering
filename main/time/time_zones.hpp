#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

#include "shared/string_utils.hpp"
#include "shared/time_zone_utils.hpp"
#include "time_zones_text.hpp"

// The time zones of data/time_zones.txt, which the build hands over as
// time_zones::TEXT and these declarations read and check at compile time.
namespace time_zones {

struct TimeZone {
    std::string_view name;
    // The POSIX TZ rule
    std::string_view rule;

    bool operator==(const TimeZone&) const = default;
};

constexpr bool holds_zone(std::string_view line) {
    return !line.empty() && line.front() != '#';
}

// A name, one space and a rule, each of printable ASCII without spaces.
// Nullopt for a line of any other shape.
constexpr std::optional<TimeZone> read_zone(std::string_view line) {
    const std::size_t space{line.find(' ')};
    if (space == std::string_view::npos || space == 0 || space + 1 == line.size()) {
        return std::nullopt;
    }
    for (const char character : line) {
        if (character < ' ' || character > '~') {
            return std::nullopt;
        }
    }
    const std::string_view rule{line.substr(space + 1)};
    if (rule.contains(' ')) {
        return std::nullopt;
    }
    return TimeZone{.name = line.substr(0, space), .rule = rule};
}

constexpr bool is_well_formed(std::string_view text) {
    while (!text.empty()) {
        const std::string_view line{string_utils::take_first_line(text)};
        if (holds_zone(line) && !read_zone(line)) {
            return false;
        }
    }
    return true;
}

constexpr std::size_t zone_count(std::string_view text) {
    std::size_t count{0};
    while (!text.empty()) {
        if (holds_zone(string_utils::take_first_line(text))) {
            ++count;
        }
    }
    return count;
}

// The zones of `text` in its order. `text` is well formed and holds `Count` of them.
template <std::size_t Count>
constexpr std::array<TimeZone, Count> read_zones(std::string_view text) {
    std::array<TimeZone, Count> zones{};
    std::size_t next{0};
    while (!text.empty() && next < Count) {
        const std::string_view line{string_utils::take_first_line(text)};
        if (holds_zone(line)) {
            zones[next++] = read_zone(line).value_or(TimeZone{});
        }
    }
    return zones;
}

constexpr std::size_t longest_name(std::span<const TimeZone> zones) {
    std::size_t longest{0};
    for (const TimeZone& zone : zones) {
        longest = std::max(longest, zone.name.size());
    }
    return longest;
}

static_assert(is_well_formed(TEXT), "data/time_zones.txt has a line that is not 'name rule'");
static_assert(zone_count(TEXT) > 0, "data/time_zones.txt holds no zone");

inline constexpr std::array<TimeZone, zone_count(TEXT)> ALL{read_zones<zone_count(TEXT)>(TEXT)};

static_assert(
    std::ranges::adjacent_find(
        ALL, [](const TimeZone& left, const TimeZone& right) { return left.name >= right.name; }
    ) == ALL.end(),
    "data/time_zones.txt is not sorted by name in byte order, or names a zone twice"
);
static_assert(
    std::ranges::all_of(
        ALL,
        [](const TimeZone& zone) { return time_zone_utils::parse_posix_tz(zone.rule).has_value(); }
    ),
    "data/time_zones.txt has a rule that does not parse"
);

inline constexpr std::size_t MAX_NAME_LENGTH{longest_name(ALL)};

constexpr std::optional<TimeZone> find(std::string_view name) {
    const TimeZone* const match{std::ranges::lower_bound(ALL, name, {}, &TimeZone::name)};
    if (match == ALL.end() || match->name != name) {
        return std::nullopt;
    }
    return *match;
}

}  // namespace time_zones
