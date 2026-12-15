// Phase 2 trial implementation (DS-01): checked integer arithmetic helpers.
// No silent wrap-around and no saturation-hiding: callers receive explicit
// failure and map it to the specification-mandated status/failure kind.
#pragma once

#include <cstdint>
#include <limits>
#include <optional>

namespace kagero::proof {

template <typename T>
struct CheckedAddResult {
    bool ok = false;
    T value = 0;
};

template <typename T>
inline CheckedAddResult<T> checked_add(T a, T b) {
    static_assert(std::numeric_limits<T>::is_integer && !std::numeric_limits<T>::is_signed,
                  "checked_add expects unsigned integer");
    const T maxv = std::numeric_limits<T>::max();
    if (b > maxv - a) return {false, 0};
    return {true, static_cast<T>(a + b)};
}

template <typename T>
inline CheckedAddResult<T> checked_mul(T a, T b) {
    static_assert(std::numeric_limits<T>::is_integer && !std::numeric_limits<T>::is_signed,
                  "checked_mul expects unsigned integer");
    if (a != 0 && b > std::numeric_limits<T>::max() / a) return {false, 0};
    return {true, static_cast<T>(a * b)};
}

// Exact non-negative decimal parse into uint64_t with overflow detection.
inline std::optional<uint64_t> parse_u64_exact(const char* first, const char* last) {
    if (first == last) return std::nullopt;
    uint64_t v = 0;
    for (const char* p = first; p != last; ++p) {
        if (*p < '0' || *p > '9') return std::nullopt;
        const uint64_t d = static_cast<uint64_t>(*p - '0');
        if (v > (std::numeric_limits<uint64_t>::max() - d) / 10) return std::nullopt;
        v = v * 10 + d;
    }
    return v;
}

} // namespace kagero::proof
