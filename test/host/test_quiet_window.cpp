#include <doctest.h>

#include <cstdint>
#include <optional>

#include "quiet_window.hpp"

TEST_CASE("a window within one day holds its start and not its end") {
    const QuietWindow window{.enabled = true, .start_s = 3600, .end_s = 7200};
    CHECK_FALSE(window.contains(3599));
    CHECK(window.contains(3600));
    CHECK(window.contains(7199));
    CHECK_FALSE(window.contains(7200));
}

TEST_CASE("a window crossing midnight holds the evening and the morning") {
    const QuietWindow window{.enabled = true, .start_s = 79200, .end_s = 21600};
    CHECK_FALSE(window.contains(79199));
    CHECK(window.contains(79200));
    CHECK(window.contains(86399));
    CHECK(window.contains(0));
    CHECK(window.contains(21599));
    CHECK_FALSE(window.contains(21600));
    CHECK_FALSE(window.contains(43200));  // Noon
}

TEST_CASE("contains judges the span alone, enabled or not") {
    const QuietWindow window{.enabled = false, .start_s = 3600, .end_s = 7200};
    CHECK(window.contains(5000));
}

TEST_CASE("active_at holds inside an enabled window and nowhere else") {
    const QuietWindow window{.enabled = true, .start_s = 79200, .end_s = 21600};
    CHECK(window.active_at(0));
    CHECK_FALSE(window.active_at(43200));  // Noon
    CHECK_FALSE(window.active_at(std::optional<std::int64_t>{}));
}

TEST_CASE("active_at never holds in a disabled window") {
    const QuietWindow window{.enabled = false, .start_s = 79200, .end_s = 21600};
    CHECK_FALSE(window.active_at(0));
}
