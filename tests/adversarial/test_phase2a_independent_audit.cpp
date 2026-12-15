// Independent Stage 2A Regression & Adversarial Audit Suite (GMN-04)
// Covers:
//   1. Regression tests for P2-01, P2-02, P3-01, P3-02
//   2. Combinatorial matrix: attacker (B/W) x history parity (even/odd) x king_mode (single/dual)
//   3. Adversarial SatBound invariant, boundary, and algebraic closure tests
//
// Compile (read-only against Kagero src/):
//   clang++ -std=c++20 -Wall -Wextra -Wpedantic -fsanitize=address,undefined \
//     -I/Users/ataka/kagero-tsume/src \
//     tests/adversarial/test_phase2a_independent_audit.cpp -o /tmp/test_phase2a_independent_audit

#include "proof/board_key.hpp"
#include "proof/sat_bound.hpp"
#include "proof/types.hpp"

#include <cstdint>
#include <iostream>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>

using namespace kagero::proof;

namespace {

int g_pass = 0;
int g_fail = 0;

void check(const std::string& id, bool cond, const std::string& detail) {
    if (cond) {
        ++g_pass;
        std::cout << "[PASS] " << id << " : " << detail << "\n";
    } else {
        ++g_fail;
        std::cout << "[FAIL] " << id << " : " << detail << "\n";
    }
}

// Compile-time SFINAE probe for P3-01: checks whether SatBound::value is publicly writable
template <typename T, typename = void>
struct HasPublicWritableValue : std::false_type {};

template <typename T>
struct HasPublicWritableValue<T, std::void_t<decltype(std::declval<T&>().value = 0u)>> : std::true_type {};

template <typename T, typename = void>
struct HasPublicWritableKind : std::false_type {};

template <typename T>
struct HasPublicWritableKind<T, std::void_t<decltype(std::declval<T&>().kind = T::Kind::FINITE)>> : std::true_type {};

// ============================================================================
// 1. Regression Tests for P2-01, P2-02, P3-01, P3-02
// ============================================================================
void run_regression_suite() {
    std::cout << "\n=== 1. Stage 2A Defect Regression Suite (P2-01/02, P3-01/02) ===\n";

    // P2-01: CORE_V1 must reject non-empty initial_history_moves with UNKNOWN(UNSUPPORTED_PROFILE)
    {
        CertificateHeader h;
        h.initial_sfen = "4k4/9/4P4/9/9/9/9/9/9 b G 1";
        h.initial_history_moves = {"7g7f"};
        h.claim_scope = ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY;
        auto r = validate_header_metadata(h, ProfileScope::CORE_V1);
        check("REG-P2-01a",
              r.status == VerificationStatus::UNKNOWN &&
                  r.failure_kind == VerificationFailureKind::UNSUPPORTED_PROFILE,
              "CORE_V1 + non-empty history (len=1) -> expected UNKNOWN/UNSUPPORTED_PROFILE, got " +
                  std::string(to_string(r.status)) + "/" + to_string(r.failure_kind));
    }
    {
        CertificateHeader h;
        h.initial_sfen = "4k4/9/4P4/9/9/9/9/9/9 b G 1";
        h.initial_history_moves = {"7g7f", "3c3d"};
        h.claim_scope = ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY;
        auto r = validate_header_metadata(h, ProfileScope::CORE_V1);
        check("REG-P2-01b",
              r.status == VerificationStatus::UNKNOWN &&
                  r.failure_kind == VerificationFailureKind::UNSUPPORTED_PROFILE,
              "CORE_V1 + non-empty history (len=2) -> expected UNKNOWN/UNSUPPORTED_PROFILE, got " +
                  std::string(to_string(r.status)) + "/" + to_string(r.failure_kind));
    }

    // P2-02: Odd-length initial_history_moves => P_start turn is opp(attacker), P_0 turn is attacker
    // Current API parse_sfen_checked(sfen, ruleset, expected_attacker) conflates attacker and P_start turn.
    {
        // Attacker = BLACK, history len = 1 (odd) => P_start has WHITE to move ('w'), defender king is white 'k'
        auto r = parse_sfen_checked("4k4/9/4P4/9/9/9/9/9/9 w G 1", Ruleset::core_v1(), Color::BLACK);
        check("REG-P2-02a",
              r.status.status == VerificationStatus::VALID && r.key.turn == Color::WHITE &&
                  r.key.hand_count(Color::BLACK, PieceType::GOLD) == 1 &&
                  r.key.hand_count(Color::WHITE, PieceType::GOLD) == 3,
              "Odd history P_start (turn=w, attacker=BLACK, single_king) -> got " +
                  std::string(to_string(r.status.status)) + "/" + to_string(r.status.failure_kind) +
                  " (" + r.status.message + ")");
    }
    {
        // Symmetric: Attacker = WHITE, history len = 1 (odd) => P_start has BLACK to move ('b'), defender king is black 'K'
        auto r = parse_sfen_checked("9/9/9/9/9/9/4p4/9/4K4 b g 1", Ruleset::core_v1(), Color::WHITE);
        check("REG-P2-02b",
              r.status.status == VerificationStatus::VALID && r.key.turn == Color::BLACK &&
                  r.key.hand_count(Color::WHITE, PieceType::GOLD) == 1 &&
                  r.key.hand_count(Color::BLACK, PieceType::GOLD) == 3,
              "Odd history P_start (turn=b, attacker=WHITE, single_king) -> got " +
                  std::string(to_string(r.status.status)) + "/" + to_string(r.status.failure_kind) +
                  " (" + r.status.message + ")");
    }

    // P3-01: SatBound encapsulation (value and kind must NOT be publicly writable)
    {
        constexpr bool value_writable = HasPublicWritableValue<SatBound>::value;
        constexpr bool kind_writable = HasPublicWritableKind<SatBound>::value;
        check("REG-P3-01",
              !value_writable && !kind_writable,
              std::string("SatBound private encapsulation: value_writable=") +
                  (value_writable ? "true" : "false") + ", kind_writable=" +
                  (kind_writable ? "true" : "false"));
    }

    // P3-02: Strict lowercase turn token in SFEN ('B' / 'W' must be rejected)
    {
        auto rb = parse_sfen_checked("4k4/9/4P4/9/9/9/9/9/9 B G 1", Ruleset::core_v1(), Color::BLACK);
        check("REG-P3-02a",
              rb.status.status == VerificationStatus::INVALID &&
                  rb.status.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
              "Uppercase 'B' turn -> expected INVALID, got " + std::string(to_string(rb.status.status)));

        auto rw = parse_sfen_checked("9/9/9/9/9/9/4p4/9/4K4 W g 1", Ruleset::core_v1(), Color::WHITE);
        check("REG-P3-02b",
              rw.status.status == VerificationStatus::INVALID &&
                  rw.status.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
              "Uppercase 'W' turn -> expected INVALID, got " + std::string(to_string(rw.status.status)));
    }
}

// ============================================================================
// 2. Combinatorial Matrix: Attacker x History Parity x KingMode (16 cells)
// ============================================================================
void run_turn_king_history_matrix() {
    std::cout << "\n=== 2. Attacker x Start-Turn x Root-Turn x KingMode Matrix ===\n";

    struct Cell {
        std::string id;
        Color attacker;
        size_t hist_len;
        KingMode km;
        std::string sfen;
        Color expected_start_turn;
        bool expect_valid;
    };

    const std::vector<Cell> cells = {
        // Even history (len=0 or 2): P_start turn == attacker
        {"MAT-01", Color::BLACK, 0, KingMode::SINGLE_KING, "4k4/9/4P4/9/9/9/9/9/9 b G 1",     Color::BLACK, true},
        {"MAT-02", Color::BLACK, 2, KingMode::SINGLE_KING, "4k4/9/4P4/9/9/9/9/9/9 b G 1",     Color::BLACK, true},
        {"MAT-03", Color::WHITE, 0, KingMode::SINGLE_KING, "9/9/9/9/9/9/4p4/9/4K4 w g 1",     Color::WHITE, true},
        {"MAT-04", Color::WHITE, 2, KingMode::SINGLE_KING, "9/9/9/9/9/9/4p4/9/4K4 w g 1",     Color::WHITE, true},
        {"MAT-05", Color::BLACK, 0, KingMode::DUAL_KING,   "4k4/9/4P4/9/9/9/9/9/4K4 b G 1",   Color::BLACK, true},
        {"MAT-06", Color::BLACK, 2, KingMode::DUAL_KING,   "4k4/9/4P4/9/9/9/9/9/4K4 b G 1",   Color::BLACK, true},
        {"MAT-07", Color::WHITE, 0, KingMode::DUAL_KING,   "4k4/9/9/9/9/9/4p4/9/4K4 w g 1",   Color::WHITE, true},
        {"MAT-08", Color::WHITE, 2, KingMode::DUAL_KING,   "4k4/9/9/9/9/9/4p4/9/4K4 w g 1",   Color::WHITE, true},

        // Odd history (len=1 or 3): P_start turn == opp(attacker), P_0 turn == attacker
        {"MAT-09", Color::BLACK, 1, KingMode::SINGLE_KING, "4k4/9/4P4/9/9/9/9/9/9 w G 1",     Color::WHITE, true},
        {"MAT-10", Color::BLACK, 3, KingMode::SINGLE_KING, "4k4/9/4P4/9/9/9/9/9/9 w G 1",     Color::WHITE, true},
        {"MAT-11", Color::WHITE, 1, KingMode::SINGLE_KING, "9/9/9/9/9/9/4p4/9/4K4 b g 1",     Color::BLACK, true},
        {"MAT-12", Color::WHITE, 3, KingMode::SINGLE_KING, "9/9/9/9/9/9/4p4/9/4K4 b g 1",     Color::BLACK, true},
        {"MAT-13", Color::BLACK, 1, KingMode::DUAL_KING,   "4k4/9/4P4/9/9/9/9/9/4K4 w G 1",   Color::WHITE, true},
        {"MAT-14", Color::BLACK, 3, KingMode::DUAL_KING,   "4k4/9/4P4/9/9/9/9/9/4K4 w G 1",   Color::WHITE, true},
        {"MAT-15", Color::WHITE, 1, KingMode::DUAL_KING,   "4k4/9/9/9/9/9/4p4/9/4K4 b g 1",   Color::BLACK, true},
        {"MAT-16", Color::WHITE, 3, KingMode::DUAL_KING,   "4k4/9/9/9/9/9/4p4/9/4K4 b g 1",   Color::BLACK, true},
    };

    for (const auto& c : cells) {
        Ruleset r = Ruleset::core_v1();
        r.king_mode = c.km;
        // Note: parse_sfen_checked currently lacks a separate expected_start_turn parameter (P2-02)
        auto res = parse_sfen_checked(c.sfen, r, c.attacker, ProfileScope::KAGERO_INTERNAL);
        bool ok = c.expect_valid
                      ? (res.status.status == VerificationStatus::VALID && res.key.turn == c.expected_start_turn &&
                         res.key.is_normalized())
                      : (res.status.status == VerificationStatus::INVALID);
        check(c.id, ok,
              "atk=" + std::string(c.attacker == Color::BLACK ? "B" : "W") +
                  " hist_len=" + std::to_string(c.hist_len) +
                  " km=" + (c.km == KingMode::SINGLE_KING ? "single" : "dual") +
                  " -> " + to_string(res.status.status) + "/" + to_string(res.status.failure_kind));
    }
}

// ============================================================================
// 3. Adversarial SatBound Invariants, Boundaries & Algebraic Closure
// ============================================================================
void run_satbound_adversarial_suite() {
    std::cout << "\n=== 3. Adversarial SatBound Invariants, Boundaries & Closure ===\n";

    constexpr uint32_t UMAX = std::numeric_limits<uint32_t>::max();
    constexpr uint32_t MAXF = SatBound::MAX_FINITE;

    check("SAT-01", MAXF == UMAX - 1u, "MAX_FINITE == UINT32_MAX - 1");
    check("SAT-02", !SatBound::finite(UMAX).has_value(), "finite(UINT32_MAX) == nullopt");
    check("SAT-03", SatBound::finite(MAXF).has_value() && SatBound::finite(MAXF)->is_valid(), "finite(MAX_FINITE) valid");
    check("SAT-04", SatBound::zero().is_valid() && SatBound::infinite().is_valid(), "zero & infinite valid");

    // Overflow non-promotion & closure
    auto ov = sat_add1(SatBound::max_finite());
    check("SAT-05", ov.overflow && ov.bound.is_finite() && ov.bound == SatBound::max_finite() && ov.bound.is_valid(),
          "sat_add1(MAX_FINITE) signals overflow and never promotes to Infinite");

    auto inf_add = sat_add1(SatBound::infinite());
    check("SAT-06", !inf_add.overflow && inf_add.bound.is_infinite(), "sat_add1(Infinite) == Infinite without overflow");

    // Algebraic laws over representative boundary elements
    const std::vector<SatBound> elems = {
        SatBound::zero(),
        *SatBound::finite(1u),
        *SatBound::finite(2u),
        *SatBound::finite(MAXF - 1u),
        SatBound::max_finite(),
        SatBound::infinite()
    };

    bool total_order_ok = true;
    bool lattice_ok = true;
    bool mono_ok = true;
    for (size_t i = 0; i < elems.size(); ++i) {
        if (sat_min(elems[i], elems[i]) != elems[i] || sat_max(elems[i], elems[i]) != elems[i]) {
            lattice_ok = false;
        }
        for (size_t j = 0; j < elems.size(); ++j) {
            // Commutativity
            if (sat_min(elems[i], elems[j]) != sat_min(elems[j], elems[i])) lattice_ok = false;
            if (sat_max(elems[i], elems[j]) != sat_max(elems[j], elems[i])) lattice_ok = false;
            // Strict ordering matches index
            if ((i < j) != (elems[i] < elems[j])) total_order_ok = false;
            if ((i <= j) != (elems[i] <= elems[j])) total_order_ok = false;
            // Monotonicity of sat_add1 when neither overflows
            auto ai = sat_add1(elems[i]);
            auto aj = sat_add1(elems[j]);
            if (!ai.overflow && !aj.overflow && elems[i] <= elems[j]) {
                if (!(ai.bound <= aj.bound)) mono_ok = false;
            }
            for (size_t k = 0; k < elems.size(); ++k) {
                // Associativity
                if (sat_min(sat_min(elems[i], elems[j]), elems[k]) !=
                    sat_min(elems[i], sat_min(elems[j], elems[k]))) {
                    lattice_ok = false;
                }
                if (sat_max(sat_max(elems[i], elems[j]), elems[k]) !=
                    sat_max(elems[i], sat_max(elems[j], elems[k]))) {
                    lattice_ok = false;
                }
            }
        }
    }
    check("SAT-07", total_order_ok, "Total ordering across {0, 1, 2, MAXF-1, MAXF, Infinite}");
    check("SAT-08", lattice_ok, "sat_min/sat_max idempotence, commutativity, associativity");
    check("SAT-09", mono_ok, "sat_add1 monotonicity on non-overflowing pairs");

    // Threshold boundaries under Case B (proven_lb >= Finite(d) with P0 ¬IsMated guard)
    check("SAT-10",
          meets_lower_bound(BOUND_EXHAUSTED_LB, 0u) &&
              !meets_lower_bound(BOUND_EXHAUSTED_LB, 1u) &&
              meets_lower_bound(SatBound::max_finite(), MAXF) &&
              !meets_lower_bound(SatBound::max_finite(), UMAX) &&
              meets_lower_bound(SatBound::infinite(), MAXF) &&
              !meets_lower_bound(SatBound::infinite(), UMAX),
          "meets_lower_bound boundary checks (0, 1, MAX_FINITE, UINT32_MAX)");
}

} // namespace

int main() {
    run_regression_suite();
    run_turn_king_history_matrix();
    run_satbound_adversarial_suite();
    std::cout << "\nSummary: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
    return (g_fail == 0) ? 0 : 1;
}
