#pragma once

#include "board_key.hpp"
#include "sat_bound.hpp"

#include <atomic>
#include <cctype>
#include <charconv>
#include <cstdint>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

namespace kagero::proof {

using NodeId = uint32_t;

enum class ExtractionStatus : uint8_t {
    EXTRACTED = 0,       // Unverified candidate DAG extracted; MUST pass IndependentVerifier::verify
    FAILED = 1,          // Extraction failed (no valid proof candidate constructed)
    BUDGET_EXHAUSTED = 2 // Extraction stopped due to node/time/external stop budget
};

inline constexpr const char* to_string(ExtractionStatus s) {
    switch (s) {
        case ExtractionStatus::EXTRACTED:        return "EXTRACTED";
        case ExtractionStatus::FAILED:           return "FAILED";
        case ExtractionStatus::BUDGET_EXHAUSTED: return "BUDGET_EXHAUSTED";
    }
    return "FAILED";
}

enum class VerificationStatus : uint8_t {
    VALID = 0,
    INVALID = 1,
    UNKNOWN = 2
};

enum class VerificationFailureKind : uint8_t {
    NONE = 0,
    // INVALID (13 kinds: definitive proof obligation violation)
    MALFORMED_HEADER_OR_SFEN,
    ILLEGAL_MOVE,
    MISSING_BRANCH,
    EXTRA_OR_DUPLICATE_BRANCH,
    INVALID_TERMINAL,
    BOUND_VIOLATION,
    CYCLE_DETECTED,
    HISTORY_REVISIT,
    PATH_DEPENDENT_SHARING,
    NODE_ID_OUT_OF_RANGE,
    UNREACHABLE_NODE,
    STATE_MISMATCH,
    FORBIDDEN_NODE_KIND,
    // UNKNOWN (8 kinds: unsupported format/profile/rule or budget/overflow)
    UNSUPPORTED_FORMAT_VERSION,
    UNSUPPORTED_PROFILE,
    UNSUPPORTED_PROOF_RULE,
    VERIFY_NODE_LIMIT,
    VERIFY_TIME_LIMIT,
    VERIFY_MEMORY_LIMIT,
    VERIFY_EXTERNAL_STOP,
    VERIFY_BOUND_OVERFLOW,
    // INVALID (Phase 3, kagero.cert.v2): edge cost differs from the price required by the header
    PRICE_MISMATCH
};

inline constexpr VerificationStatus failure_status(VerificationFailureKind k) {
    switch (k) {
        case VerificationFailureKind::NONE:
            return VerificationStatus::VALID;
        case VerificationFailureKind::MALFORMED_HEADER_OR_SFEN:
        case VerificationFailureKind::ILLEGAL_MOVE:
        case VerificationFailureKind::MISSING_BRANCH:
        case VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH:
        case VerificationFailureKind::INVALID_TERMINAL:
        case VerificationFailureKind::BOUND_VIOLATION:
        case VerificationFailureKind::CYCLE_DETECTED:
        case VerificationFailureKind::HISTORY_REVISIT:
        case VerificationFailureKind::PATH_DEPENDENT_SHARING:
        case VerificationFailureKind::NODE_ID_OUT_OF_RANGE:
        case VerificationFailureKind::UNREACHABLE_NODE:
        case VerificationFailureKind::STATE_MISMATCH:
        case VerificationFailureKind::FORBIDDEN_NODE_KIND:
        case VerificationFailureKind::PRICE_MISMATCH:
            return VerificationStatus::INVALID;
        case VerificationFailureKind::UNSUPPORTED_FORMAT_VERSION:
        case VerificationFailureKind::UNSUPPORTED_PROFILE:
        case VerificationFailureKind::UNSUPPORTED_PROOF_RULE:
        case VerificationFailureKind::VERIFY_NODE_LIMIT:
        case VerificationFailureKind::VERIFY_TIME_LIMIT:
        case VerificationFailureKind::VERIFY_MEMORY_LIMIT:
        case VerificationFailureKind::VERIFY_EXTERNAL_STOP:
        case VerificationFailureKind::VERIFY_BOUND_OVERFLOW:
            return VerificationStatus::UNKNOWN;
    }
    return VerificationStatus::UNKNOWN;
}

inline constexpr const char* to_string(VerificationStatus s) {
    switch (s) {
        case VerificationStatus::VALID:   return "VALID";
        case VerificationStatus::INVALID: return "INVALID";
        case VerificationStatus::UNKNOWN: return "UNKNOWN";
    }
    return "UNKNOWN";
}

inline constexpr const char* to_string(VerificationFailureKind k) {
    switch (k) {
        case VerificationFailureKind::NONE:                       return "NONE";
        case VerificationFailureKind::MALFORMED_HEADER_OR_SFEN:   return "MALFORMED_HEADER_OR_SFEN";
        case VerificationFailureKind::ILLEGAL_MOVE:               return "ILLEGAL_MOVE";
        case VerificationFailureKind::MISSING_BRANCH:             return "MISSING_BRANCH";
        case VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH:  return "EXTRA_OR_DUPLICATE_BRANCH";
        case VerificationFailureKind::INVALID_TERMINAL:           return "INVALID_TERMINAL";
        case VerificationFailureKind::BOUND_VIOLATION:            return "BOUND_VIOLATION";
        case VerificationFailureKind::CYCLE_DETECTED:             return "CYCLE_DETECTED";
        case VerificationFailureKind::HISTORY_REVISIT:            return "HISTORY_REVISIT";
        case VerificationFailureKind::PATH_DEPENDENT_SHARING:     return "PATH_DEPENDENT_SHARING";
        case VerificationFailureKind::NODE_ID_OUT_OF_RANGE:       return "NODE_ID_OUT_OF_RANGE";
        case VerificationFailureKind::UNREACHABLE_NODE:           return "UNREACHABLE_NODE";
        case VerificationFailureKind::STATE_MISMATCH:             return "STATE_MISMATCH";
        case VerificationFailureKind::FORBIDDEN_NODE_KIND:        return "FORBIDDEN_NODE_KIND";
        case VerificationFailureKind::UNSUPPORTED_FORMAT_VERSION: return "UNSUPPORTED_FORMAT_VERSION";
        case VerificationFailureKind::UNSUPPORTED_PROFILE:        return "UNSUPPORTED_PROFILE";
        case VerificationFailureKind::UNSUPPORTED_PROOF_RULE:     return "UNSUPPORTED_PROOF_RULE";
        case VerificationFailureKind::VERIFY_NODE_LIMIT:          return "VERIFY_NODE_LIMIT";
        case VerificationFailureKind::VERIFY_TIME_LIMIT:          return "VERIFY_TIME_LIMIT";
        case VerificationFailureKind::VERIFY_MEMORY_LIMIT:        return "VERIFY_MEMORY_LIMIT";
        case VerificationFailureKind::VERIFY_EXTERNAL_STOP:       return "VERIFY_EXTERNAL_STOP";
        case VerificationFailureKind::VERIFY_BOUND_OVERFLOW:      return "VERIFY_BOUND_OVERFLOW";
        case VerificationFailureKind::PRICE_MISMATCH:             return "PRICE_MISMATCH";
    }
    return "UNKNOWN";
}

struct VerifyBudget {
    uint64_t max_verify_nodes = 10'000'000ULL;
    uint64_t max_verify_bytes = 512ULL * 1024ULL * 1024ULL;
    double max_time_ms = 0.0; // <= 0 means unlimited
    bool force_deadline_expired = false;
    bool simulate_sat_bound_overflow = false;
    std::atomic<bool>* external_stop = nullptr;
};

struct VerificationResult {
    VerificationStatus status = VerificationStatus::UNKNOWN;
    VerificationFailureKind failure_kind = VerificationFailureKind::NONE;
    std::string message;
    uint64_t verified_nodes = 0;
    uint64_t verified_edges = 0;
    SatBound proven_lower_bound = SatBound::zero();
    uint32_t proven_upper_bound = 0;

    static VerificationResult make_valid(uint64_t nodes = 0, uint64_t edges = 0,
                                         SatBound lb = SatBound::zero(),
                                         uint32_t ub = 0) {
        return VerificationResult{
            VerificationStatus::VALID,
            VerificationFailureKind::NONE,
            {},
            nodes,
            edges,
            lb,
            ub
        };
    }

    static VerificationResult make_failure(VerificationFailureKind kind, std::string msg = {}) {
        return VerificationResult{
            failure_status(kind),
            kind,
            std::move(msg),
            0,
            0,
            SatBound::zero(),
            0
        };
    }
};

enum class DagNodeKind : uint8_t {
    MATED = 0,
    ATTACK_OR = 1,
    DEFEND_AND = 2,
    NO_CHECKS = 3,
    REPETITION = 4,
    BOUND_EXHAUSTED = 5,
    ATTACK_ALL = 6,
    DEFEND_CHOICE = 7
};

enum class CertificateKind : uint8_t {
    MATE = 0,
    NO_MATE = 1,
    VALUE_UPPER_BOUND = 2,
    VALUE_LOWER_BOUND = 3
};

enum class ClaimKind : uint8_t {
    FORCED_MATE = 0,
    UNBOUNDED_NO_MATE = 1,
    MATE_UPPER_BOUND = 2,
    MATE_LOWER_BOUND = 3
};

enum class ClaimScope : uint8_t {
    POSITIONAL_AND_HISTORY = 0,
    CONDITIONAL_ON_INITIAL_HISTORY = 1
};

enum class KingMode : uint8_t {
    SINGLE_KING = 0,
    DUAL_KING = 1,
    UNKNOWN = 255
};

enum class DefenderHandMode : uint8_t {
    REMAINING = 0,
    EXPLICIT = 1,
    UNKNOWN = 255
};

enum class HistoryContract : uint8_t {
    CONTRACT_B = 0,
    CONTRACT_A = 1,
    UNKNOWN = 255
};

enum class MudaaiMode : uint8_t {
    NONE_BASE_MODEL = 0,
    UNKNOWN = 255
};

enum class UchifuzumeMode : uint8_t {
    FORBIDDEN = 0,
    UNKNOWN = 255
};

enum class ProfileScope : uint8_t {
    CORE_V1 = 0,
    KAGERO_INTERNAL = 1
};

struct Ruleset {
    KingMode king_mode = KingMode::SINGLE_KING;
    DefenderHandMode defender_hand_mode = DefenderHandMode::REMAINING;
    HistoryContract history_contract = HistoryContract::CONTRACT_B;
    MudaaiMode mudaai_mode = MudaaiMode::NONE_BASE_MODEL;
    UchifuzumeMode uchifuzume = UchifuzumeMode::FORBIDDEN;

    static constexpr Ruleset core_v1() {
        return Ruleset{
            KingMode::SINGLE_KING,
            DefenderHandMode::REMAINING,
            HistoryContract::CONTRACT_B,
            MudaaiMode::NONE_BASE_MODEL,
            UchifuzumeMode::FORBIDDEN
        };
    }
};

// Phase 3 (PHASE3_SPEC.md §2.1, §5.1): designated pairs e = (P, a, c) priced at 0 plies.
// a is an interposition at the defender position P, c is the attacker check capturing a.
enum class PriceMode : uint8_t {
    NONE = 0,     // kagero.cert.v1: every move costs 1
    ZERO_SET = 1, // S = listed pairs
    ONE_SET = 2   // S = every designated pair except the listed ones
};

struct PricePair {
    std::string parent_sfen;   // P (defender to move, in check)
    std::string interposition; // a (USI)
    std::string capture;       // c (USI)
    bool operator==(const PricePair&) const = default;
};

struct PriceSpec {
    PriceMode mode = PriceMode::NONE;
    std::vector<PricePair> pairs;
    bool operator==(const PriceSpec&) const = default;
};

inline constexpr const char* CERT_FORMAT_V1 = "kagero.cert.v1";
inline constexpr const char* CERT_FORMAT_V2 = "kagero.cert.v2";

struct CertificateHeader {
    std::string format_version = "kagero.cert.v1";
    CertificateKind certificate_kind = CertificateKind::MATE;
    Ruleset ruleset = Ruleset::core_v1();
    std::string initial_sfen;
    std::vector<std::string> initial_history_moves;
    Color attacker = Color::BLACK;
    std::optional<uint32_t> bound_plies;
    ClaimKind claim = ClaimKind::FORCED_MATE;
    ClaimScope claim_scope = ClaimScope::POSITIONAL_AND_HISTORY;
    PriceSpec price; // mode == NONE iff format_version == kagero.cert.v1
    // kagero.cert.v2 only: restricts the root attacker node to this single first move (USI).
    // Claim then reads "after root_move ...". The root node must have no incoming edges.
    std::optional<std::string> root_move;
};

inline VerificationFailureKind check_ruleset_support(const Ruleset& r, ProfileScope scope) {
    if (r.defender_hand_mode != DefenderHandMode::REMAINING) {
        return VerificationFailureKind::UNSUPPORTED_PROFILE;
    }
    if (r.mudaai_mode != MudaaiMode::NONE_BASE_MODEL ||
        r.uchifuzume != UchifuzumeMode::FORBIDDEN) {
        return VerificationFailureKind::UNSUPPORTED_PROFILE;
    }
    if (scope == ProfileScope::CORE_V1) {
        if (r.king_mode != KingMode::SINGLE_KING ||
            r.history_contract != HistoryContract::CONTRACT_B) {
            return VerificationFailureKind::UNSUPPORTED_PROFILE;
        }
        return VerificationFailureKind::NONE;
    }
    // KAGERO_INTERNAL
    if ((r.king_mode != KingMode::SINGLE_KING && r.king_mode != KingMode::DUAL_KING) ||
        (r.history_contract != HistoryContract::CONTRACT_B && r.history_contract != HistoryContract::CONTRACT_A)) {
        return VerificationFailureKind::UNSUPPORTED_PROFILE;
    }
    return VerificationFailureKind::NONE;
}

inline constexpr bool claim_matches_certificate_kind(CertificateKind ck, ClaimKind cl) {
    switch (ck) {
        case CertificateKind::MATE:              return cl == ClaimKind::FORCED_MATE;
        case CertificateKind::NO_MATE:           return cl == ClaimKind::UNBOUNDED_NO_MATE;
        case CertificateKind::VALUE_UPPER_BOUND: return cl == ClaimKind::MATE_UPPER_BOUND;
        case CertificateKind::VALUE_LOWER_BOUND: return cl == ClaimKind::MATE_LOWER_BOUND;
    }
    return false;
}

// Enforces CERTIFICATE_FORMAT.md §2 4-step evaluation order for header fields:
// (1) format_version -> UNKNOWN(UNSUPPORTED_FORMAT_VERSION)
// (2) ruleset/profile -> UNKNOWN(UNSUPPORTED_PROFILE)
// (3) claim/bound_plies/claim_scope consistency -> INVALID(MALFORMED_HEADER_OR_SFEN)
inline VerificationResult validate_header_metadata(
    const CertificateHeader& h,
    ProfileScope scope = ProfileScope::KAGERO_INTERNAL) {
    const bool is_v2 = (h.format_version == CERT_FORMAT_V2);
    if (h.format_version != CERT_FORMAT_V1 && !is_v2) {
        return VerificationResult::make_failure(
            VerificationFailureKind::UNSUPPORTED_FORMAT_VERSION,
            "unsupported format_version");
    }
    if (auto prof_err = check_ruleset_support(h.ruleset, scope);
        prof_err != VerificationFailureKind::NONE) {
        return VerificationResult::make_failure(prof_err, "unsupported ruleset/profile");
    }
    if (is_v2 != (h.price.mode != PriceMode::NONE)) {
        return VerificationResult::make_failure(
            VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
            "price spec required iff format_version is kagero.cert.v2");
    }
    if (is_v2 && h.certificate_kind == CertificateKind::NO_MATE) {
        return VerificationResult::make_failure(
            VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
            "no_mate is price-independent and must use kagero.cert.v1");
    }
    if (!claim_matches_certificate_kind(h.certificate_kind, h.claim)) {
        return VerificationResult::make_failure(
            VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
            "claim does not match certificate_kind");
    }
    const bool has_hist = !h.initial_history_moves.empty();
    if (scope == ProfileScope::CORE_V1 && has_hist) {
        return VerificationResult::make_failure(
            VerificationFailureKind::UNSUPPORTED_PROFILE,
            "core.v1 forbids non-empty initial_history_moves");
    }
    if (!has_hist && h.claim_scope != ClaimScope::POSITIONAL_AND_HISTORY) {
        return VerificationResult::make_failure(
            VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
            "empty initial_history_moves requires positional_and_history claim_scope");
    }
    if (has_hist && h.claim_scope != ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY) {
        return VerificationResult::make_failure(
            VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
            "non-empty initial_history_moves requires conditional_on_initial_history claim_scope");
    }
    if (has_hist && h.certificate_kind == CertificateKind::NO_MATE) {
        return VerificationResult::make_failure(
            VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
            "no_mate forbids non-empty initial_history_moves");
    }
    switch (h.certificate_kind) {
        case CertificateKind::MATE:
        case CertificateKind::NO_MATE:
            if (h.bound_plies.has_value()) {
                return VerificationResult::make_failure(
                    VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                    "mate/no_mate requires bound_plies == null");
            }
            break;
        case CertificateKind::VALUE_UPPER_BOUND:
            if (!h.bound_plies.has_value()) {
                return VerificationResult::make_failure(
                    VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                    "value_upper_bound requires bound_plies");
            }
            // Priced values change parity (a 0-cost capture removes one ply), so v2 only bounds the range.
            if ((!is_v2 && (*h.bound_plies % 2u) == 0u) ||
                *h.bound_plies > std::numeric_limits<uint32_t>::max() - 2u) {
                return VerificationResult::make_failure(
                    VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                    "value_upper_bound requires odd 1 <= U <= UINT32_MAX - 2");
            }
            break;
        case CertificateKind::VALUE_LOWER_BOUND:
            if (!h.bound_plies.has_value()) {
                return VerificationResult::make_failure(
                    VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                    "value_lower_bound requires bound_plies");
            }
            if (*h.bound_plies > SatBound::MAX_FINITE) {
                return VerificationResult::make_failure(
                    VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                    "value_lower_bound requires 0 <= d <= UINT32_MAX - 1");
            }
            break;
    }
    if (h.initial_sfen.empty()) {
        return VerificationResult::make_failure(
            VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
            "initial_sfen must not be empty");
    }
    return VerificationResult::make_valid();
}

namespace detail {

inline bool is_square_attacked_naive(const ExactBoardKey& k, int tx, int ty, Color attacker) {
    static constexpr int DX[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    static constexpr int DY[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
    static constexpr uint8_t STEP_MASK[2][15] = {
        {0x00, 0x01, 0x00, 0x00, 0xAB, 0xD7, 0x00, 0x00, 0xFF, 0xD7, 0xD7, 0xD7, 0xD7, 0x55, 0xAA},
        {0x00, 0x10, 0x00, 0x00, 0xBA, 0x7D, 0x00, 0x00, 0xFF, 0x7D, 0x7D, 0x7D, 0x7D, 0x55, 0xAA}
    };
    static constexpr uint8_t SLIDE_MASK[2][15] = {
        {0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0xAA, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0xAA, 0x55},
        {0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0xAA, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0xAA, 0x55}
    };

    const int knight_from_dy = (attacker == Color::BLACK) ? 2 : -2;
    for (int dx : {-1, 1}) {
        int fx = tx + dx;
        int fy = ty + knight_from_dy;
        if (fx >= 0 && fx < 9 && fy >= 0 && fy < 9) {
            Piece p = k.board[static_cast<size_t>(fy * 9 + fx)];
            if (p != EMPTY_PIECE && piece_color(p) == attacker && piece_type(p) == PieceType::KNIGHT) {
                return true;
            }
        }
    }

    const int ac = static_cast<int>(attacker);
    for (int d = 0; d < 8; ++d) {
        const int opp_d = (d + 4) & 7;
        const uint8_t od_bit = static_cast<uint8_t>(1u << opp_d);
        int x = tx + DX[d];
        int y = ty + DY[d];
        int dist = 1;
        while (x >= 0 && x < 9 && y >= 0 && y < 9) {
            Piece p = k.board[static_cast<size_t>(y * 9 + x)];
            if (p != EMPTY_PIECE) {
                if (piece_color(p) == attacker) {
                    const auto pt = static_cast<size_t>(piece_type(p));
                    if (dist == 1 && (STEP_MASK[ac][pt] & od_bit) != 0) return true;
                    if ((SLIDE_MASK[ac][pt] & od_bit) != 0) return true;
                }
                break;
            }
            x += DX[d];
            y += DY[d];
            ++dist;
        }
    }
    return false;
}

} // namespace detail

struct SfenParseResult {
    VerificationResult status;
    ExactBoardKey key;
};

// Parses SFEN under PRE-03a (`remaining` hand complement + total-piece conservation)
// and enforces `single_king` vs `dual_king`, turn == expected_attacker, and non-mover not in check.
inline SfenParseResult parse_sfen_checked(
    const std::string& sfen,
    const Ruleset& ruleset,
    Color expected_attacker,
    ProfileScope scope = ProfileScope::KAGERO_INTERNAL,
    std::optional<Color> expected_turn_override = std::nullopt) {
    if (auto prof_err = check_ruleset_support(ruleset, scope);
        prof_err != VerificationFailureKind::NONE) {
        return {VerificationResult::make_failure(prof_err, "unsupported ruleset/profile"), {}};
    }

    auto malformed = [&](const char* msg) -> SfenParseResult {
        return {VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, msg), {}};
    };

    std::istringstream iss(sfen);
    std::string board_str, side_str, hand_str;
    if (!(iss >> board_str >> side_str >> hand_str)) {
        return malformed("missing SFEN fields");
    }
    std::string ply_str, extra_tok;
    if (iss >> ply_str) {
        if (ply_str.empty()) return malformed("empty ply token");
        for (char ch : ply_str) {
            if (ch < '0' || ch > '9') return malformed("non-numeric ply token");
        }
        uint64_t mv = 0;
        const char* first = ply_str.data();
        const char* last = first + ply_str.size();
        auto [ptr, ec] = std::from_chars(first, last, mv);
        if (ec != std::errc() || ptr != last || mv < 1) {
            return malformed("ply token invalid or out of range");
        }
        if (iss >> extra_tok) return malformed("unexpected extra SFEN token");
    }

    ExactBoardKey key;
    int x = 0;
    int y = 0;
    bool promo = false;
    bool prev_digit = false;
    int king_cnt[2] = {0, 0};
    int king_x[2] = {-1, -1};
    int king_y[2] = {-1, -1};
    bool pawn_on_file[2][9] = {};
    int board_pt_count[9] = {};

    for (char ch : board_str) {
        if (ch == '/') {
            if (x != 9 || promo) return malformed("invalid rank width or trailing +");
            x = 0;
            ++y;
            prev_digit = false;
        } else if (ch >= '1' && ch <= '9') {
            if (promo || prev_digit) return malformed("invalid digit in SFEN board");
            x += (ch - '0');
            if (x > 9) return malformed("rank width exceeds 9");
            prev_digit = true;
        } else if (ch == '+') {
            if (promo) return malformed("double + in SFEN board");
            promo = true;
            prev_digit = false;
        } else {
            if (x >= 9 || y >= 9) return malformed("board coordinates out of range");
            Color c = (ch >= 'A' && ch <= 'Z') ? Color::BLACK : Color::WHITE;
            char u = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            PieceType pt = PieceType::PT_NONE;
            switch (u) {
                case 'P': pt = PieceType::PAWN; break;
                case 'L': pt = PieceType::LANCE; break;
                case 'N': pt = PieceType::KNIGHT; break;
                case 'S': pt = PieceType::SILVER; break;
                case 'G': pt = PieceType::GOLD; break;
                case 'B': pt = PieceType::BISHOP; break;
                case 'R': pt = PieceType::ROOK; break;
                case 'K': pt = PieceType::KING; break;
                default: return malformed("unknown piece character in SFEN board");
            }
            if (promo) {
                if (pt == PieceType::GOLD || pt == PieceType::KING) {
                    return malformed("cannot promote gold or king");
                }
                pt = promote_pt(pt);
            }
            const int ci = static_cast<int>(c);
            if (pt == PieceType::KING) {
                ++king_cnt[ci];
                king_x[ci] = x;
                king_y[ci] = y;
            } else if (pt == PieceType::PAWN) {
                if (pawn_on_file[ci][x]) return malformed("initial nifu on board");
                pawn_on_file[ci][x] = true;
                if ((c == Color::BLACK && y == 0) || (c == Color::WHITE && y == 8)) {
                    return malformed("dead-end pawn on board");
                }
            } else if (pt == PieceType::LANCE) {
                if ((c == Color::BLACK && y == 0) || (c == Color::WHITE && y == 8)) {
                    return malformed("dead-end lance on board");
                }
            } else if (pt == PieceType::KNIGHT) {
                if ((c == Color::BLACK && y <= 1) || (c == Color::WHITE && y >= 7)) {
                    return malformed("dead-end knight on board");
                }
            }
            key.board[static_cast<size_t>(y * 9 + x)] = make_piece(c, pt);
            if (pt == PieceType::KING) {
                ++board_pt_count[static_cast<size_t>(PieceType::KING)];
            } else {
                ++board_pt_count[static_cast<size_t>(unpromote_pt(pt))];
            }
            ++x;
            promo = false;
            prev_digit = false;
        }
    }
    if (y != 8 || x != 9 || promo) return malformed("incomplete SFEN board");

    // King count invariant per king_mode
    const int atk_ci = static_cast<int>(expected_attacker);
    const int def_ci = static_cast<int>(opp(expected_attacker));
    if (ruleset.king_mode == KingMode::SINGLE_KING) {
        if (king_cnt[atk_ci] != 0 || king_cnt[def_ci] != 1) {
            return malformed("single_king requires attacker_kings==0 and defender_kings==1");
        }
    } else if (ruleset.king_mode == KingMode::DUAL_KING) {
        if (king_cnt[0] != 1 || king_cnt[1] != 1) {
            return malformed("dual_king requires black_kings==1 and white_kings==1");
        }
    }

    if (side_str == "b") key.turn = Color::BLACK;
    else if (side_str == "w") key.turn = Color::WHITE;
    else return malformed("invalid turn in SFEN");

    if (expected_turn_override.has_value() && key.turn != *expected_turn_override) {
        return malformed("SFEN turn mismatch");
    }

    int explicit_black[8] = {};
    int explicit_white[8] = {};
    bool seen_hand[2][8] = {};
    if (hand_str != "-") {
        int count = 0;
        bool has_digits = false;
        for (char ch : hand_str) {
            if (ch >= '0' && ch <= '9') {
                if (!has_digits && ch == '0') return malformed("leading zero in hand string");
                has_digits = true;
                count = count * 10 + (ch - '0');
                if (count > 18) return malformed("hand piece count exceeds 18");
            } else {
                if (has_digits && count < 2) return malformed("hand count < 2 must omit digit");
                int n = has_digits ? count : 1;
                count = 0;
                has_digits = false;
                Color c = (ch >= 'A' && ch <= 'Z') ? Color::BLACK : Color::WHITE;
                char u = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                PieceType pt = PieceType::PT_NONE;
                switch (u) {
                    case 'P': pt = PieceType::PAWN; break;
                    case 'L': pt = PieceType::LANCE; break;
                    case 'N': pt = PieceType::KNIGHT; break;
                    case 'S': pt = PieceType::SILVER; break;
                    case 'G': pt = PieceType::GOLD; break;
                    case 'B': pt = PieceType::BISHOP; break;
                    case 'R': pt = PieceType::ROOK; break;
                    default: return malformed("invalid piece in hand string");
                }
                const int ci = static_cast<int>(c);
                const auto pi = static_cast<size_t>(pt);
                if (seen_hand[ci][pi]) return malformed("duplicate piece type in hand string");
                seen_hand[ci][pi] = true;
                if (c == Color::BLACK) explicit_black[pi] += n;
                else explicit_white[pi] += n;
            }
        }
        if (has_digits) return malformed("trailing digits in hand string");
    }

    // PRE-03a: remaining hand complement & total piece conservation check
    for (int pt = 1; pt <= 7; ++pt) {
        const auto pi = static_cast<size_t>(pt);
        const int sum = board_pt_count[pt] + explicit_black[pt] + explicit_white[pt];
        if (sum > TOTAL_PIECES[pi]) {
            return malformed("total piece count exceeds standard limit");
        }
        if (expected_attacker == Color::BLACK) {
            key.black_hand[pi] = static_cast<uint8_t>(explicit_black[pt]);
            key.white_hand[pi] = static_cast<uint8_t>(TOTAL_PIECES[pi] - board_pt_count[pt] - explicit_black[pt]);
        } else {
            key.white_hand[pi] = static_cast<uint8_t>(explicit_white[pt]);
            key.black_hand[pi] = static_cast<uint8_t>(TOTAL_PIECES[pi] - board_pt_count[pt] - explicit_white[pt]);
        }
    }

    // Non-mover (defender) king must not already be in check at P_0
    const Color def = opp(key.turn);
    const int di = static_cast<int>(def);
    if (king_x[di] >= 0 && detail::is_square_attacked_naive(key, king_x[di], king_y[di], key.turn)) {
        return malformed("non-mover king is already in check");
    }

    return {VerificationResult::make_valid(), key};
}

} // namespace kagero::proof
