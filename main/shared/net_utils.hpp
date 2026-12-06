#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "shared/string_utils.hpp"

// Text forms of link-layer and IPv4 addresses
namespace net_utils {

inline constexpr std::size_t MAC_TEXT_BUFFER_SIZE{std::string_view{"aa:bb:cc:dd:ee:ff"}.size() + 1};
inline constexpr std::size_t IPV4_TEXT_BUFFER_SIZE{std::string_view{"255.255.255.255"}.size() + 1};

using MacAddress = std::array<std::uint8_t, 6>;
using Ipv4Address = std::array<std::uint8_t, 4>;
using MacText = std::array<char, MAC_TEXT_BUFFER_SIZE>;
using Ipv4Text = std::array<char, IPV4_TEXT_BUFFER_SIZE>;

// Six octets as lowercase hex pairs joined by colons, the IEEE 802 form
constexpr MacText format_mac(const MacAddress& mac) {
    constexpr std::string_view digits{"0123456789abcdef"};
    MacText text{};
    std::size_t next{0};
    for (const std::uint8_t octet : mac) {
        if (next > 0) {
            text[next++] = ':';
        }
        text[next++] = digits[octet >> 4];
        text[next++] = digits[octet & 0x0F];
    }
    return text;
}

// Four octets in dotted decimal, without leading zeros
constexpr Ipv4Text format_ipv4(const Ipv4Address& address) {
    Ipv4Text text{};
    std::size_t next{0};
    for (const std::uint8_t octet : address) {
        if (next > 0) {
            text[next++] = '.';
        }
        if (octet >= 100) {
            text[next++] = static_cast<char>('0' + (octet / 100));
        }
        if (octet >= 10) {
            text[next++] = static_cast<char>('0' + ((octet / 10) % 10));
        }
        text[next++] = static_cast<char>('0' + (octet % 10));
    }
    return text;
}

// Four octets of 0 to 255 in dotted decimal. A leading zero is refused, since
// some parsers read it as octal.
constexpr bool is_ipv4_text(std::string_view text) {
    constexpr std::size_t octet_count{Ipv4Address{}.size()};
    for (std::size_t octet{0}; octet < octet_count; ++octet) {
        if (octet > 0 && !string_utils::take_leading_char(text, '.')) {
            return false;
        }
        const bool leading_zero{
            text.size() > 1 && text.front() == '0' && string_utils::is_ascii_digit(text[1])
        };
        const std::optional<std::int64_t> value{string_utils::take_leading_digits<3>(text)};
        if (leading_zero || !value || *value > 255) {
            return false;
        }
    }
    return text.empty();
}

}  // namespace net_utils
