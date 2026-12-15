#pragma once

#include <cstdint>
#include <limits>
#include <optional>

namespace kagero::proof {

// SatBound := Infinite | Finite(uint32_t value), where Finite range is 0 ..= UINT32_MAX - 1.
// Prevents saturating arithmetic from ever silently promoting Finite(UINT32_MAX - 1) to Infinite.
// Fields are private so invalid SatBound (value > MAX_FINITE) cannot be constructed or mutated externally.
class SatBound {
public:
    static constexpr uint32_t MAX_FINITE = std::numeric_limits<uint32_t>::max() - 1u;

    enum class Kind : uint8_t {
        FINITE = 0,
        INFINITE = 1
    };

    constexpr SatBound() = default;

    static constexpr SatBound zero() {
        return SatBound{Kind::FINITE, 0u};
    }

    static constexpr SatBound max_finite() {
        return SatBound{Kind::FINITE, MAX_FINITE};
    }

    static constexpr SatBound infinite() {
        return SatBound{Kind::INFINITE, 0u};
    }

    static constexpr std::optional<SatBound> finite(uint32_t v) {
        if (v > MAX_FINITE) return std::nullopt;
        return SatBound{Kind::FINITE, v};
    }

    constexpr Kind kind() const { return kind_; }
    constexpr uint32_t value() const { return value_; }
    constexpr bool is_infinite() const { return kind_ == Kind::INFINITE; }
    constexpr bool is_finite() const { return kind_ == Kind::FINITE; }
    constexpr bool is_valid() const { return is_infinite() || value_ <= MAX_FINITE; }

    constexpr bool operator==(const SatBound& o) const {
        if (kind_ != o.kind_) return false;
        return is_infinite() || value_ == o.value_;
    }
    constexpr bool operator!=(const SatBound& o) const { return !(*this == o); }

    constexpr bool operator<(const SatBound& o) const {
        if (is_infinite()) return false;
        if (o.is_infinite()) return true;
        return value_ < o.value_;
    }
    constexpr bool operator<=(const SatBound& o) const { return (*this < o) || (*this == o); }
    constexpr bool operator>(const SatBound& o) const { return o < *this; }
    constexpr bool operator>=(const SatBound& o) const { return !(*this < o); }

private:
    Kind kind_ = Kind::FINITE;
    uint32_t value_ = 0;

    constexpr SatBound(Kind k, uint32_t v) : kind_(k), value_(v) {}

    static constexpr SatBound finite_unchecked(uint32_t v) {
        return SatBound{Kind::FINITE, v};
    }

    friend constexpr struct SatAddResult sat_add1(SatBound b);
    friend constexpr bool meets_lower_bound(SatBound proven_lb, uint32_t required_bound_plies);
};

inline constexpr SatBound BOUND_EXHAUSTED_LB = SatBound::zero();
inline constexpr SatBound NO_CHECKS_LB = SatBound::infinite();
inline constexpr SatBound REPETITION_LB = SatBound::infinite();

struct SatAddResult {
    bool overflow = false; // true => caller must return UNKNOWN (VERIFY_BOUND_OVERFLOW)
    SatBound bound = SatBound::zero();
};

// Saturating +1 with explicit overflow detection at MAX_FINITE (UINT32_MAX - 1).
// Never promotes Finite(MAX_FINITE) to Infinite.
inline constexpr SatAddResult sat_add1(SatBound b) {
    if (b.is_infinite()) {
        return SatAddResult{false, SatBound::infinite()};
    }
    if (b.value_ >= SatBound::MAX_FINITE) {
        return SatAddResult{true, b};
    }
    return SatAddResult{false, SatBound::finite_unchecked(b.value_ + 1u)};
}

inline constexpr SatBound sat_min(SatBound a, SatBound b) {
    return (a < b) ? a : b;
}

inline constexpr SatBound sat_max(SatBound a, SatBound b) {
    return (a > b) ? a : b;
}

inline constexpr bool meets_lower_bound(SatBound proven_lb, uint32_t required_bound_plies) {
    if (required_bound_plies > SatBound::MAX_FINITE) return false;
    return proven_lb >= SatBound::finite_unchecked(required_bound_plies);
}

} // namespace kagero::proof
