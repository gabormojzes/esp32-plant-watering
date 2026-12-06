#include <doctest.h>

#include <array>
#include <cstddef>
#include <string_view>

#include "shared/hostname_utils.hpp"

TEST_CASE("is_valid_hostname takes letters, digits and inner hyphens") {
    CHECK(hostname_utils::is_valid_hostname("a"));
    CHECK(hostname_utils::is_valid_hostname("plant-watering"));
    CHECK(hostname_utils::is_valid_hostname("Plant-Watering-2"));
    CHECK(hostname_utils::is_valid_hostname("a--b"));
}

TEST_CASE("is_valid_hostname takes a leading digit, as RFC 1123 allows") {
    CHECK(hostname_utils::is_valid_hostname("2nd-pot"));
    CHECK(hostname_utils::is_valid_hostname("42"));
}

TEST_CASE("is_valid_hostname refuses an empty name") {
    CHECK_FALSE(hostname_utils::is_valid_hostname(""));
}

TEST_CASE("is_valid_hostname refuses a hyphen at either end") {
    CHECK_FALSE(hostname_utils::is_valid_hostname("-pot"));
    CHECK_FALSE(hostname_utils::is_valid_hostname("pot-"));
    CHECK_FALSE(hostname_utils::is_valid_hostname("-"));
}

TEST_CASE("is_valid_hostname refuses any other character") {
    CHECK_FALSE(hostname_utils::is_valid_hostname("plant watering"));
    CHECK_FALSE(hostname_utils::is_valid_hostname("plant_watering"));
    CHECK_FALSE(hostname_utils::is_valid_hostname("plant.local"));
    CHECK_FALSE(hostname_utils::is_valid_hostname("caf\xC3\xA9"));
}

TEST_CASE("is_valid_hostname takes 63 characters and refuses 64") {
    std::array<char, hostname_utils::MAX_LABEL_LENGTH + 1> name{};
    name.fill('a');
    CHECK(hostname_utils::is_valid_hostname({name.data(), hostname_utils::MAX_LABEL_LENGTH}));
    CHECK_FALSE(hostname_utils::is_valid_hostname({name.data(), name.size()}));
}

TEST_CASE("is_valid_domain_name takes one label or several joined by dots") {
    CHECK(hostname_utils::is_valid_domain_name("router"));
    CHECK(hostname_utils::is_valid_domain_name("pool.ntp.org"));
    CHECK(hostname_utils::is_valid_domain_name("0.europe.pool.ntp.org"));
    CHECK(hostname_utils::is_valid_domain_name("time-1.example.com"));
}

TEST_CASE("is_valid_domain_name refuses an empty name or an empty label") {
    CHECK_FALSE(hostname_utils::is_valid_domain_name(""));
    CHECK_FALSE(hostname_utils::is_valid_domain_name("."));
    CHECK_FALSE(hostname_utils::is_valid_domain_name(".pool.ntp.org"));
    CHECK_FALSE(hostname_utils::is_valid_domain_name("pool..ntp.org"));
    CHECK_FALSE(hostname_utils::is_valid_domain_name("pool.ntp.org."));
}

TEST_CASE("is_valid_domain_name refuses a label the hostname rule refuses") {
    CHECK_FALSE(hostname_utils::is_valid_domain_name("pool.-ntp.org"));
    CHECK_FALSE(hostname_utils::is_valid_domain_name("pool.ntp-.org"));
    CHECK_FALSE(hostname_utils::is_valid_domain_name("pool.n_tp.org"));
    CHECK_FALSE(hostname_utils::is_valid_domain_name("ntp://pool.ntp.org"));
    CHECK_FALSE(hostname_utils::is_valid_domain_name("pool.ntp.org:123"));
}

TEST_CASE("is_valid_domain_name refuses a last label of digits only") {
    CHECK_FALSE(hostname_utils::is_valid_domain_name("192.168.1.1"));
    CHECK_FALSE(hostname_utils::is_valid_domain_name("123"));
    CHECK(hostname_utils::is_valid_domain_name("123.example.com"));
    CHECK(hostname_utils::is_valid_domain_name("example.c0m"));
}

TEST_CASE("is_valid_domain_name takes a label of 63 characters and refuses 64") {
    std::array<char, hostname_utils::MAX_LABEL_LENGTH + 5> name{};
    name.fill('a');
    name[hostname_utils::MAX_LABEL_LENGTH] = '.';
    CHECK(hostname_utils::is_valid_domain_name({name.data(), name.size()}));

    name[hostname_utils::MAX_LABEL_LENGTH] = 'a';
    CHECK_FALSE(hostname_utils::is_valid_domain_name({name.data(), name.size()}));
}

TEST_CASE("is_valid_domain_name takes 253 characters and refuses 254") {
    // Labels of 49 letters and a dot, the last one without a dot
    std::array<char, hostname_utils::MAX_NAME_LENGTH + 1> name{};
    name.fill('a');
    for (std::size_t dot{49}; dot < name.size(); dot += 50) {
        name[dot] = '.';
    }
    CHECK(hostname_utils::is_valid_domain_name({name.data(), hostname_utils::MAX_NAME_LENGTH}));
    CHECK_FALSE(hostname_utils::is_valid_domain_name({name.data(), name.size()}));
}
