// Phase 2 trial implementation (DS-01): SatBound with checked arithmetic.
// SatBound := Infinite | Finite(0 .. UINT32_MAX - 1), per PROOF_MODEL §4.2.
// sat_add1(Finite(UINT32_MAX - 1)) is an explicit overflow (never Infinite).
#pragma once

#include <cstdint>
#include <limits>

namespace kagero::proof {

class SatBound {
public:
    static constexpr uint32_t kMaxFinite = std::numeric_limits<uint32_t>::max() - 1u;

    constexpr SatBound() : infinite_(true), value_(0) {}
    static constexpr SatBound Infinite() { return SatBound(true, 0); }
    static constexpr SatBound Finite(uint32_t v) { return SatBound(false, v); }

    constexpr bool is_infinite() const { return infinite_; }
    constexpr uint32_t finite_value() const { return value_; }

    // Comparison where Infinite is larger than every Finite value.
    constexpr bool operator>=(const SatBound& other) const {
        if (infinite_) return true;
        if (other.infinite_) return false;
        return value_ >= other.value_;
    }
    constexpr bool operator==(const SatBound& other) const {
        return infinite_ == other.infinite_ && (infinite_ || value_ == other.value_);
    }

    // Returns true and writes out on success; returns false on representation
    // overflow (Finite(UINT32_MAX-1) -> caller must return UNKNOWN VERIFY_BOUND_OVERFLOW).
    static constexpr bool sat_add1(const SatBound& in, SatBound& out) {
        if (in.is_infinite()) {
            out = Infinite();
            return true;
        }
        if (in.value_ >= kMaxFinite) return false; // explicit overflow, not Infinite
        out = Finite(in.value_ + 1u);
        return true;
    }

private:
    constexpr SatBound(bool inf, uint32_t v) : infinite_(inf), value_(v) {}
    bool infinite_;
    uint32_t value_;
};

// Compare proven_lb against an exclusive lower-bound offset d + 1 without
// wrapping: "NoMate_{<= d}" means L* > d, i.e. L* >= d + 1.
// NOTE: RC1 reference/docs/PROOF_MODEL.md §4.2 still states >= Finite(d);
// /Users/ataka/kagero-tsume/SPEC_DIFF_FINAL_AUDIT.md §3 (final audit) requires
// >= Finite(d+1) and the final acceptance report makes that offset a condition
// of adoption.  The stricter d+1 rule is implemented here (never weaker).
inline bool sat_ge_offset(const SatBound& b, uint32_t d) {
    if (b.is_infinite()) return true;
    const uint64_t threshold = static_cast<uint64_t>(d) + 1u;
    return static_cast<uint64_t>(b.finite_value()) >= threshold;
}

inline SatBound sat_min(const SatBound& a, const SatBound& b) {
    return (a >= b) ? b : a;
}

} // namespace kagero::proof
