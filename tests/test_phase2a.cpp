#include "../src/proof/board_key.hpp"
#include "../src/proof/sat_bound.hpp"
#include "../src/proof/types.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <limits>
#include <unordered_map>

using namespace kagero::proof;

static void test_board_key() {
    ExactBoardKey a{};
    ExactBoardKey b{};
    assert(a == b);

    // Same 81-square board, different black hand -> distinct keys (ADV-04A / ADV-06C foundation)
    a.black_hand[static_cast<size_t>(PieceType::PAWN)] = 1;
    b.black_hand[static_cast<size_t>(PieceType::PAWN)] = 2;
    assert(a != b);

    // Same 81-square board, different white hand -> distinct keys
    b.black_hand[static_cast<size_t>(PieceType::PAWN)] = 1;
    b.white_hand[static_cast<size_t>(PieceType::GOLD)] = 1;
    assert(a != b);

    // Different turn -> distinct keys
    b.white_hand[static_cast<size_t>(PieceType::GOLD)] = 0;
    b.turn = Color::WHITE;
    assert(a != b);

    // Hash map insertion and lookup
    std::unordered_map<ExactBoardKey, int, ExactBoardKeyHash> mp;
    mp[a] = 42;
    mp[b] = 99;
    assert(mp.size() == 2);
    assert(mp[a] == 42);
    assert(mp[b] == 99);
}

static void test_sat_bound() {
    constexpr uint32_t UMAX = std::numeric_limits<uint32_t>::max();
    assert(!SatBound::finite(UMAX).has_value());
    auto max_f = SatBound::finite(SatBound::MAX_FINITE);
    assert(max_f.has_value());
    assert(!max_f->is_infinite());
    assert(max_f->value == UMAX - 1u);

    auto inf = SatBound::infinite();
    assert(inf.is_infinite());

    // sat_add1 on MAX_FINITE must overflow and NEVER promote to Infinite (ADV-08D)
    auto ov = sat_add1(*max_f);
    assert(ov.overflow);

    // sat_add1 on Infinite stays Infinite without overflow
    auto inf_plus = sat_add1(inf);
    assert(!inf_plus.overflow);
    assert(inf_plus.bound.is_infinite());

    // Normal increment
    auto three = SatBound::finite_unchecked(3u);
    auto four = sat_add1(three);
    assert(!four.overflow);
    assert(four.bound == SatBound::finite_unchecked(4u));

    // Ordering: Finite < Infinite
    assert(three < inf);
    assert(sat_min(three, inf) == three);
    assert(sat_max(three, inf) == inf);
    assert(sat_min(three, four.bound) == three);
    assert(sat_max(three, four.bound) == four.bound);

    // meets_lower_bound
    assert(meets_lower_bound(inf, 100u));
    assert(meets_lower_bound(four.bound, 4u));
    assert(meets_lower_bound(four.bound, 3u));
    assert(!meets_lower_bound(three, 4u));
}

static void test_failure_status_mapping() {
    assert(failure_status(VerificationFailureKind::NONE) == VerificationStatus::VALID);

    const VerificationFailureKind invalids[] = {
        VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
        VerificationFailureKind::ILLEGAL_MOVE,
        VerificationFailureKind::MISSING_BRANCH,
        VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH,
        VerificationFailureKind::INVALID_TERMINAL,
        VerificationFailureKind::BOUND_VIOLATION,
        VerificationFailureKind::CYCLE_DETECTED,
        VerificationFailureKind::HISTORY_REVISIT,
        VerificationFailureKind::PATH_DEPENDENT_SHARING,
        VerificationFailureKind::NODE_ID_OUT_OF_RANGE,
        VerificationFailureKind::UNREACHABLE_NODE,
        VerificationFailureKind::STATE_MISMATCH,
        VerificationFailureKind::FORBIDDEN_NODE_KIND
    };
    for (auto k : invalids) {
        assert(failure_status(k) == VerificationStatus::INVALID);
    }

    const VerificationFailureKind unknowns[] = {
        VerificationFailureKind::UNSUPPORTED_FORMAT_VERSION,
        VerificationFailureKind::UNSUPPORTED_PROFILE,
        VerificationFailureKind::UNSUPPORTED_PROOF_RULE,
        VerificationFailureKind::VERIFY_NODE_LIMIT,
        VerificationFailureKind::VERIFY_TIME_LIMIT,
        VerificationFailureKind::VERIFY_MEMORY_LIMIT,
        VerificationFailureKind::VERIFY_EXTERNAL_STOP,
        VerificationFailureKind::VERIFY_BOUND_OVERFLOW
    };
    for (auto k : unknowns) {
        assert(failure_status(k) == VerificationStatus::UNKNOWN);
    }
}

static void test_header_validation() {
    const std::string valid_sfen = "4k4/9/4P4/9/9/9/9/9/9 b G 1";

    // Valid core.v1 mate header
    {
        CertificateHeader h;
        h.initial_sfen = valid_sfen;
        auto r = validate_header_metadata(h, ProfileScope::CORE_V1);
        assert(r.status == VerificationStatus::VALID);
    }

    // Step 1 precedence: unknown format_version beats unsupported profile -> UNKNOWN(UNSUPPORTED_FORMAT_VERSION)
    {
        CertificateHeader h;
        h.format_version = "kagero.cert.v99";
        h.ruleset.defender_hand_mode = DefenderHandMode::EXPLICIT;
        h.initial_sfen = valid_sfen;
        auto r = validate_header_metadata(h, ProfileScope::CORE_V1);
        assert(r.status == VerificationStatus::UNKNOWN);
        assert(r.failure_kind == VerificationFailureKind::UNSUPPORTED_FORMAT_VERSION);
    }

    // Step 2: explicit defender_hand_mode -> UNKNOWN(UNSUPPORTED_PROFILE)
    {
        CertificateHeader h;
        h.ruleset.defender_hand_mode = DefenderHandMode::EXPLICIT;
        h.initial_sfen = valid_sfen;
        auto r = validate_header_metadata(h, ProfileScope::KAGERO_INTERNAL);
        assert(r.status == VerificationStatus::UNKNOWN);
        assert(r.failure_kind == VerificationFailureKind::UNSUPPORTED_PROFILE);
    }

    // core.v1 rejects dual_king and contract_a; kagero_internal accepts them
    {
        CertificateHeader h;
        h.ruleset.king_mode = KingMode::DUAL_KING;
        h.ruleset.history_contract = HistoryContract::CONTRACT_A;
        h.initial_sfen = valid_sfen;
        auto r1 = validate_header_metadata(h, ProfileScope::CORE_V1);
        assert(r1.status == VerificationStatus::UNKNOWN);
        assert(r1.failure_kind == VerificationFailureKind::UNSUPPORTED_PROFILE);

        auto r2 = validate_header_metadata(h, ProfileScope::KAGERO_INTERNAL);
        assert(r2.status == VerificationStatus::VALID);
    }

    // value_upper_bound bound_plies: odd 1 <= U <= UINT32_MAX - 2 (ADV-08B / ADV-08E)
    {
        CertificateHeader h;
        h.certificate_kind = CertificateKind::VALUE_UPPER_BOUND;
        h.claim = ClaimKind::MATE_UPPER_BOUND;
        h.initial_sfen = valid_sfen;

        h.bound_plies = 3u;
        assert(validate_header_metadata(h).status == VerificationStatus::VALID);

        h.bound_plies = std::numeric_limits<uint32_t>::max() - 2u; // odd
        assert(validate_header_metadata(h).status == VerificationStatus::VALID);

        h.bound_plies = 4u; // even -> INVALID
        auto r_even = validate_header_metadata(h);
        assert(r_even.status == VerificationStatus::INVALID);
        assert(r_even.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);

        h.bound_plies = 0u;
        assert(validate_header_metadata(h).status == VerificationStatus::INVALID);

        h.bound_plies = std::numeric_limits<uint32_t>::max();
        assert(validate_header_metadata(h).status == VerificationStatus::INVALID);

        h.bound_plies = std::nullopt;
        assert(validate_header_metadata(h).status == VerificationStatus::INVALID);
    }

    // value_lower_bound bound_plies: 0 <= d <= UINT32_MAX - 1
    {
        CertificateHeader h;
        h.certificate_kind = CertificateKind::VALUE_LOWER_BOUND;
        h.claim = ClaimKind::MATE_LOWER_BOUND;
        h.initial_sfen = valid_sfen;

        h.bound_plies = 0u;
        assert(validate_header_metadata(h).status == VerificationStatus::VALID);

        h.bound_plies = SatBound::MAX_FINITE;
        assert(validate_header_metadata(h).status == VerificationStatus::VALID);

        h.bound_plies = std::numeric_limits<uint32_t>::max();
        assert(validate_header_metadata(h).status == VerificationStatus::INVALID);
    }

    // claim_scope & NO_MATE history rule (ADV-11F)
    {
        CertificateHeader h;
        h.certificate_kind = CertificateKind::NO_MATE;
        h.claim = ClaimKind::UNBOUNDED_NO_MATE;
        h.initial_sfen = valid_sfen;
        h.initial_history_moves = {"G*5b"};
        h.claim_scope = ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY;
        auto r = validate_header_metadata(h);
        assert(r.status == VerificationStatus::INVALID);
        assert(r.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }

    {
        CertificateHeader h;
        h.initial_sfen = valid_sfen;
        h.claim_scope = ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY; // empty history -> INVALID
        assert(validate_header_metadata(h).status == VerificationStatus::INVALID);
    }
}

static void test_parse_sfen_pre03a() {
    Ruleset core = Ruleset::core_v1();
    Ruleset dual = core;
    dual.king_mode = KingMode::DUAL_KING;

    // 1. Valid single_king SFEN (Black attacker)
    {
        // Board: 1 white king, 1 black pawn. Hand: 1 black gold.
        // Remaining white hand: 18-1=17 pawns, 4 lances, 4 knights, 4 silvers, 4-1=3 golds, 2 bishops, 2 rooks.
        auto res = parse_sfen_checked("4k4/9/4P4/9/9/9/9/9/9 b G 1", core, Color::BLACK);
        assert(res.status.status == VerificationStatus::VALID);
        assert(res.key.turn == Color::BLACK);
        assert(res.key.black_hand[static_cast<size_t>(PieceType::GOLD)] == 1);
        assert(res.key.white_hand[static_cast<size_t>(PieceType::GOLD)] == 3);
        assert(res.key.white_hand[static_cast<size_t>(PieceType::PAWN)] == 17);
        assert(res.key.white_hand[static_cast<size_t>(PieceType::ROOK)] == 2);
    }

    // 2. Valid single_king SFEN (White attacker, symmetric!)
    {
        auto res = parse_sfen_checked("9/9/9/9/9/9/4p4/9/4K4 w g 1", core, Color::WHITE);
        assert(res.status.status == VerificationStatus::VALID);
        assert(res.key.turn == Color::WHITE);
        assert(res.key.white_hand[static_cast<size_t>(PieceType::GOLD)] == 1);
        assert(res.key.black_hand[static_cast<size_t>(PieceType::GOLD)] == 3);
        assert(res.key.black_hand[static_cast<size_t>(PieceType::PAWN)] == 17);
    }

    // 3. King mode mismatch (ADV-11C)
    {
        // Dual king SFEN under SINGLE_KING -> INVALID
        auto r1 = parse_sfen_checked("4k4/9/4P4/9/9/9/9/9/4K4 b G 1", core, Color::BLACK);
        assert(r1.status.status == VerificationStatus::INVALID);
        assert(r1.status.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);

        // Single king SFEN under DUAL_KING -> INVALID
        auto r2 = parse_sfen_checked("4k4/9/4P4/9/9/9/9/9/9 b G 1", dual, Color::BLACK);
        assert(r2.status.status == VerificationStatus::INVALID);
        assert(r2.status.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);

        // Dual king SFEN under DUAL_KING -> VALID
        auto r3 = parse_sfen_checked("4k4/9/4P4/9/9/9/9/9/4K4 b G 1", dual, Color::BLACK);
        assert(r3.status.status == VerificationStatus::VALID);
    }

    // 4. PRE-03a total piece overflow: 5 golds (1 on board + 2 black + 2 white) -> INVALID
    {
        auto r = parse_sfen_checked("4k4/9/4G4/9/9/9/9/9/9 b 2G2g 1", core, Color::BLACK);
        assert(r.status.status == VerificationStatus::INVALID);
        assert(r.status.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }

    // 5. Non-mover king already in check at P_0 -> INVALID
    {
        // Black pawn on 5b directly in front of white king on 5a
        auto r1 = parse_sfen_checked("4k4/4P4/9/9/9/9/9/9/9 b - 1", core, Color::BLACK);
        assert(r1.status.status == VerificationStatus::INVALID);

        // Black bishop on 3c giving diagonal check to white king on 5a
        auto r2 = parse_sfen_checked("4k4/9/6B2/9/9/9/9/9/9 b - 1", core, Color::BLACK);
        assert(r2.status.status == VerificationStatus::INVALID);

        // Black knight on 4c giving check to white king on 5a
        auto r3 = parse_sfen_checked("4k4/9/5N3/9/9/9/9/9/9 b - 1", core, Color::BLACK);
        assert(r3.status.status == VerificationStatus::INVALID);
    }

    // 6. Dead-end piece & initial nifu -> INVALID
    {
        assert(parse_sfen_checked("4k3P/9/9/9/9/9/9/9/9 b - 1", core, Color::BLACK).status.status == VerificationStatus::INVALID);
        assert(parse_sfen_checked("4k4/9/4P4/9/4P4/9/9/9/9 b - 1", core, Color::BLACK).status.status == VerificationStatus::INVALID);
    }
}

int main() {
    test_board_key();
    test_sat_bound();
    test_failure_status_mapping();
    test_header_validation();
    test_parse_sfen_pre03a();
    std::cout << "test_phase2a: ALL PASSED\n";
    return 0;
}
