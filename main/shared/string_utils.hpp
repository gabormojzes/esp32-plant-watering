#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>

namespace string_utils {

constexpr bool is_empty(const char* text) {
    return text == nullptr || text[0] == '\0';
}

constexpr bool is_ascii_digit(char character) {
    return character >= '0' && character <= '9';
}

constexpr bool is_ascii_alpha(char character) {
    return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z');
}

constexpr bool is_ascii_alphanumeric(char character) {
    return is_ascii_digit(character) || is_ascii_alpha(character);
}

// Takes `expected` off the front of `text`. False, leaving `text` as it was,
// when it does not start with it.
constexpr bool take_leading_char(std::string_view& text, char expected) {
    if (text.empty() || text.front() != expected) {
        return false;
    }
    text.remove_prefix(1);
    return true;
}

// Takes one to `MaxDigits` decimal digits off the front of `text`
template <std::size_t MaxDigits>
constexpr std::optional<std::int64_t> take_leading_digits(std::string_view& text) {
    static_assert(
        MaxDigits >= 1 && MaxDigits <= std::numeric_limits<std::int64_t>::digits10,
        "MaxDigits must be 1 to the digits an int64 always holds"
    );
    std::int64_t value{0};
    std::size_t digits{0};
    while (digits < MaxDigits && !text.empty() && is_ascii_digit(text.front())) {
        value = (value * 10) + (text.front() - '0');
        text.remove_prefix(1);
        ++digits;
    }
    if (digits == 0) {
        return std::nullopt;
    }
    return value;
}

// Takes the next line off the front of `text`, without its line break
constexpr std::string_view take_first_line(std::string_view& text) {
    const std::size_t end{text.find('\n')};
    const std::string_view line{text.substr(0, end)};
    text.remove_prefix((end == std::string_view::npos) ? text.size() : end + 1);
    return line;
}

// Returns `text` without leading or trailing spaces and tabs. The view points
// into `text`.
constexpr std::string_view trimmed(std::string_view text) {
    constexpr std::string_view whitespace{" \t"};
    const std::size_t begin{text.find_first_not_of(whitespace)};
    if (begin == std::string_view::npos) {
        return {};
    }
    const std::size_t end{text.find_last_not_of(whitespace)};
    return text.substr(begin, end - begin + 1);
}

// True when both hold the same characters. Text of equal length is compared in
// full, which keeps the time taken from revealing how much of a secret matched.
// Text of unequal length is refused at once, since a length is no secret.
constexpr bool is_constant_time_equal(std::string_view left, std::string_view right) {
    if (left.size() != right.size()) {
        return false;
    }
    unsigned char difference{0};
    for (std::size_t i{0}; i < left.size(); ++i) {
        difference |= static_cast<unsigned char>(left[i]) ^ static_cast<unsigned char>(right[i]);
    }
    return difference == 0;
}

struct CodePoint {
    char32_t value{0};
    // Bytes its UTF-8 encoding takes, 1 to 4
    std::size_t length{0};
};

// Decodes the code point whose UTF-8 encoding starts at `offset`. Nullopt when
// the bytes there are not one of the well-formed sequences of the Unicode
// Standard's Table 3-7, which leaves out overlong forms, surrogates and
// anything past U+10FFFF. `offset` must be inside `text`.
constexpr std::optional<CodePoint> decode_utf8(std::string_view text, std::size_t offset) {
    const auto byte_at{[text](std::size_t index) {
        return static_cast<unsigned char>(text[index]);
    }};
    const unsigned char lead{byte_at(offset)};
    if (lead <= 0x7F) {
        return CodePoint{.value = lead, .length = 1};
    }

    // Each lead byte fixes the length and the range its second byte may take.
    // Every later byte runs 0x80 to 0xBF.
    std::size_t length{0};
    unsigned char second_min{0x80};
    unsigned char second_max{0xBF};
    char32_t value{0};
    if (lead >= 0xC2 && lead <= 0xDF) {
        length = 2;
        value = lead & 0x1Fu;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
        length = 3;
        value = lead & 0x0Fu;
        if (lead == 0xE0) {
            // E0 80 to E0 9F would be overlong.
            second_min = 0xA0;
        } else if (lead == 0xED) {
            // ED A0 to ED BF would encode the surrogates.
            second_max = 0x9F;
        }
    } else if (lead >= 0xF0 && lead <= 0xF4) {
        length = 4;
        value = lead & 0x07u;
        if (lead == 0xF0) {
            // F0 80 to F0 8F would be overlong.
            second_min = 0x90;
        } else if (lead == 0xF4) {
            // F4 90 and above would encode past U+10FFFF.
            second_max = 0x8F;
        }
    } else {
        // 0x80 to 0xC1 and 0xF5 to 0xFF start no well-formed sequence.
        return std::nullopt;
    }

    if (text.size() - offset < length) {
        return std::nullopt;
    }
    for (std::size_t index{1}; index < length; ++index) {
        const unsigned char byte{byte_at(offset + index)};
        const unsigned char min{index == 1 ? second_min : static_cast<unsigned char>(0x80)};
        const unsigned char max{index == 1 ? second_max : static_cast<unsigned char>(0xBF)};
        if (byte < min || byte > max) {
            return std::nullopt;
        }
        value = (value << 6) | (byte & 0x3Fu);
    }
    return CodePoint{.value = value, .length = length};
}

}  // namespace string_utils
