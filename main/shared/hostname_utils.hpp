#pragma once

#include <algorithm>
#include <cstddef>
#include <string_view>

#include "shared/string_utils.hpp"

// Hostname rules based on RFC 952, relaxed by RFC 1123 (section 2.1). DHCP's Host
// Name option refers to RFC 1035 for character-set restrictions (RFC 2132, section 3.14).
namespace hostname_utils {

// The longest label (RFC 1035, section 2.3.4)
inline constexpr std::size_t MAX_LABEL_LENGTH{63};
// The longest name in text, the 255 octets of RFC 1035 (section 2.3.4) less the
// first label's length octet and the root
inline constexpr std::size_t MAX_NAME_LENGTH{253};

// A hostname of one label: 1 to 63 letters, digits and hyphens (RFC 952),
// starting with a letter or digit (RFC 1123, section 2.1) and not ending with a
// hyphen (RFC 952).
constexpr bool is_valid_hostname(std::string_view hostname) {
    return !hostname.empty() && hostname.size() <= MAX_LABEL_LENGTH && hostname.front() != '-' &&
           hostname.back() != '-' && std::ranges::all_of(hostname, [](char character) {
               return string_utils::is_ascii_alphanumeric(character) || character == '-';
           });
}

// A domain name: one or more valid hostname labels separated by single dots.
// The last label is not all digits (RFC 3696, section 2), which keeps a dotted
// IPv4 address out.
constexpr bool is_valid_domain_name(std::string_view name) {
    if (name.size() > MAX_NAME_LENGTH) {
        return false;
    }
    std::string_view label{};
    while (true) {
        const std::size_t dot{name.find('.')};
        label = name.substr(0, dot);
        if (!is_valid_hostname(label)) {
            return false;
        }
        if (dot == std::string_view::npos) {
            break;
        }
        name.remove_prefix(dot + 1);
    }
    return !std::ranges::all_of(label, string_utils::is_ascii_digit);
}

}  // namespace hostname_utils
