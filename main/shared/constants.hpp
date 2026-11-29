#pragma once

#include <cstdint>

namespace constants {

inline constexpr std::int64_t US_PER_S{1000000};
inline constexpr std::int64_t US_PER_MS{1000};
inline constexpr std::int64_t MS_PER_S{1000};
inline constexpr std::int64_t S_PER_MIN{60};
inline constexpr std::int64_t S_PER_HOUR{60 * S_PER_MIN};
inline constexpr std::int64_t S_PER_DAY{24 * S_PER_HOUR};

}  // namespace constants
