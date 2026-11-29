#include <doctest.h>

#include <array>
#include <optional>
#include <string_view>

#include "time/time_zones.hpp"

using time_zones::TimeZone;

namespace {

constexpr std::string_view SAMPLE{
    "# A comment\n"
    "\n"
    "Etc/UTC UTC0\n"
    "# Another comment\n"
    "Europe/Berlin CET-1CEST,M3.5.0,M10.5.0/3"
};

}  // namespace

TEST_CASE("holds_zone passes over blank lines and comments") {
    CHECK_FALSE(time_zones::holds_zone(""));
    CHECK_FALSE(time_zones::holds_zone("# Etc/UTC UTC0"));
    CHECK(time_zones::holds_zone("Etc/UTC UTC0"));
}

TEST_CASE("read_zone splits a line at its one space") {
    const std::optional<TimeZone> zone{
        time_zones::read_zone("Europe/Berlin CET-1CEST,M3.5.0,M10.5.0/3")
    };
    REQUIRE(zone.has_value());
    CHECK(zone->name == "Europe/Berlin");
    CHECK(zone->rule == "CET-1CEST,M3.5.0,M10.5.0/3");
}

TEST_CASE("read_zone refuses a line of any other shape") {
    for (const std::string_view line :
         {"Etc/UTC",
          "Etc/UTC ",
          " UTC0",
          "Etc/UTC  UTC0",
          "Etc/UTC UTC0 x",
          "Etc/UTC\tUTC0",
          "Etc/UTC UTC0\r",
          "Etc/\x7fUTC UTC0",
          "Etc/\xc3\xa9UTC UTC0"}) {
        CAPTURE(line);
        CHECK_FALSE(time_zones::read_zone(line).has_value());
    }
}

TEST_CASE("a text of zones, blank lines and comments is well formed") {
    CHECK(time_zones::is_well_formed(SAMPLE));
    CHECK(time_zones::is_well_formed(""));
    CHECK(time_zones::is_well_formed("Etc/UTC UTC0\n"));  // A closing line break
}

TEST_CASE("one line of another shape breaks a text") {
    CHECK_FALSE(time_zones::is_well_formed("Etc/UTC UTC0\nEurope/Berlin\n"));
    CHECK_FALSE(time_zones::is_well_formed("Etc/UTC UTC0\r\n"));  // Windows line breaks
    CHECK_FALSE(time_zones::is_well_formed(" # Indented comment\n"));
}

TEST_CASE("zone_count and read_zones take the zones in their order") {
    REQUIRE(time_zones::zone_count(SAMPLE) == 2);
    const std::array<TimeZone, 2> zones{time_zones::read_zones<2>(SAMPLE)};
    CHECK(zones[0].name == "Etc/UTC");
    CHECK(zones[0].rule == "UTC0");
    CHECK(zones[1].name == "Europe/Berlin");
    CHECK(zones[1].rule == "CET-1CEST,M3.5.0,M10.5.0/3");
    CHECK(time_zones::zone_count("") == 0);
}

TEST_CASE("find returns every zone in the list by its name") {
    for (const TimeZone& zone : time_zones::ALL) {
        CAPTURE(zone.name);
        const std::optional<TimeZone> found{time_zones::find(zone.name)};
        REQUIRE(found.has_value());
        CHECK(found->name == zone.name);
        CHECK(found->rule == zone.rule);
    }
}

TEST_CASE("find returns nothing for a name no list can hold") {
    CHECK_FALSE(time_zones::find("").has_value());
    CHECK_FALSE(time_zones::find(" ").has_value());     // Before every name
    CHECK_FALSE(time_zones::find("\x7f").has_value());  // After every name
}

TEST_CASE("MAX_NAME_LENGTH holds every name in the list") {
    for (const TimeZone& zone : time_zones::ALL) {
        CAPTURE(zone.name);
        CHECK(zone.name.size() <= time_zones::MAX_NAME_LENGTH);
    }
}
