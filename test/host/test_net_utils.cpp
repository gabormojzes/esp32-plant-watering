#include <doctest.h>

#include <string_view>

#include "shared/net_utils.hpp"

TEST_CASE("format_mac writes lowercase hex pairs joined by colons") {
    CHECK(
        std::string_view{net_utils::format_mac({0x00, 0x00, 0x5E, 0x00, 0x53, 0xAF}).data()} ==
        "00:00:5e:00:53:af"
    );
}

TEST_CASE("format_mac keeps the leading zero of every octet") {
    CHECK(
        std::string_view{net_utils::format_mac({0x00, 0x01, 0x0A, 0x10, 0x00, 0x00}).data()} ==
        "00:01:0a:10:00:00"
    );
}

TEST_CASE("format_mac fills the buffer at the widest address") {
    const net_utils::MacText text{net_utils::format_mac({0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF})};
    CHECK(std::string_view{text.data()} == "ff:ff:ff:ff:ff:ff");
    CHECK(text.back() == '\0');
}

TEST_CASE("format_ipv4 writes dotted decimal without leading zeros") {
    CHECK(std::string_view{net_utils::format_ipv4({192, 168, 1, 5}).data()} == "192.168.1.5");
    CHECK(std::string_view{net_utils::format_ipv4({10, 0, 0, 1}).data()} == "10.0.0.1");
    CHECK(std::string_view{net_utils::format_ipv4({0, 0, 0, 0}).data()} == "0.0.0.0");
}

TEST_CASE("format_ipv4 writes the two- and three-digit octets whole") {
    CHECK(std::string_view{net_utils::format_ipv4({100, 99, 10, 9}).data()} == "100.99.10.9");
    CHECK(
        std::string_view{net_utils::format_ipv4({109, 190, 200, 250}).data()} == "109.190.200.250"
    );
}

TEST_CASE("format_ipv4 fills the buffer at the widest address") {
    const net_utils::Ipv4Text text{net_utils::format_ipv4({255, 255, 255, 255})};
    CHECK(std::string_view{text.data()} == "255.255.255.255");
    CHECK(text.back() == '\0');
}

TEST_CASE("is_ipv4_text takes four octets of 0 to 255") {
    CHECK(net_utils::is_ipv4_text("192.168.1.1"));
    CHECK(net_utils::is_ipv4_text("0.0.0.0"));
    CHECK(net_utils::is_ipv4_text("255.255.255.255"));
    CHECK(net_utils::is_ipv4_text("10.0.100.9"));
}

TEST_CASE("is_ipv4_text refuses an octet above 255 or of more than three digits") {
    CHECK_FALSE(net_utils::is_ipv4_text("256.0.0.1"));
    CHECK_FALSE(net_utils::is_ipv4_text("1.2.3.999"));
    CHECK_FALSE(net_utils::is_ipv4_text("1.2.3.1000"));
}

TEST_CASE("is_ipv4_text refuses a leading zero") {
    CHECK_FALSE(net_utils::is_ipv4_text("192.168.01.1"));
    CHECK_FALSE(net_utils::is_ipv4_text("010.0.0.1"));
    CHECK_FALSE(net_utils::is_ipv4_text("1.2.3.00"));
}

TEST_CASE("is_ipv4_text refuses any other shape") {
    CHECK_FALSE(net_utils::is_ipv4_text(""));
    CHECK_FALSE(net_utils::is_ipv4_text("1.2.3"));
    CHECK_FALSE(net_utils::is_ipv4_text("1.2.3.4.5"));
    CHECK_FALSE(net_utils::is_ipv4_text("1.2.3.4."));
    CHECK_FALSE(net_utils::is_ipv4_text(".1.2.3.4"));
    CHECK_FALSE(net_utils::is_ipv4_text("1..2.3"));
    CHECK_FALSE(net_utils::is_ipv4_text("1.2.3.-4"));
    CHECK_FALSE(net_utils::is_ipv4_text("1.2.3.4 "));
    CHECK_FALSE(net_utils::is_ipv4_text("a.b.c.d"));
    CHECK_FALSE(net_utils::is_ipv4_text("0x7f.0.0.1"));
}
