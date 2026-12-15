// Phase 2 trial implementation (DS-01): kagero.cert.v1 data contract types.
// Specification references:
//   reference/docs/CERTIFICATE_FORMAT.md (b4d88dc RC1 working tree snapshot)
//   reference/docs/PROOF_MODEL.md
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace kagero::proof {

using NodeId = uint32_t;

enum class CertificateKind : uint8_t {
    MATE = 0,
    NO_MATE = 1,
    VALUE_UPPER_BOUND = 2,
    VALUE_LOWER_BOUND = 3,
};

enum class KingMode : uint8_t { SINGLE_KING = 0, DUAL_KING = 1 };
enum class DefenderHandMode : uint8_t { REMAINING = 0, EXPLICIT = 1 };
enum class HistoryContract : uint8_t { CONTRACT_A = 0, CONTRACT_B = 1 };
enum class ClaimScope : uint8_t { POSITIONAL_AND_HISTORY = 0, CONDITIONAL_ON_INITIAL_HISTORY = 1 };

enum class DagNodeKind : uint8_t {
    MATED = 0,
    ATTACK_OR = 1,
    DEFEND_AND = 2,
    NO_CHECKS = 3,
    REPETITION = 4,
    BOUND_EXHAUSTED = 5,
    ATTACK_ALL = 6,
    DEFEND_CHOICE = 7,
    UNKNOWN = 255, // parser marker for UNKNOWN UNSUPPORTED_PROOF_RULE
};

struct Ruleset {
    KingMode king_mode = KingMode::SINGLE_KING;
    DefenderHandMode defender_hand_mode = DefenderHandMode::REMAINING;
    HistoryContract history_contract = HistoryContract::CONTRACT_B;
    std::string mudaai_mode = "none_base_model";
    std::string uchifuzume = "forbidden";
};

struct CertificateHeader {
    std::string format_version = "kagero.cert.v1";
    CertificateKind certificate_kind = CertificateKind::MATE;
    Ruleset ruleset;
    std::string initial_sfen;
    std::vector<std::string> initial_history_moves;
    std::string attacker = "black";
    std::optional<uint32_t> bound_plies;
    std::string claim = "forced_mate";
    ClaimScope claim_scope = ClaimScope::POSITIONAL_AND_HISTORY;
};

struct DagEdge {
    std::string move;
    NodeId child = 0;
};

struct DagNode {
    NodeId id = 0;
    DagNodeKind kind = DagNodeKind::MATED;
    bool path_dependent = false;
    std::vector<DagEdge> edges;
};

struct ProofDag {
    NodeId root = 0;
    std::vector<DagNode> nodes;
};

struct Certificate {
    CertificateHeader header;
    ProofDag dag;
};

enum class VerificationStatus : uint8_t {
    VALID = 0,
    INVALID = 1,
    UNKNOWN = 2,
};

enum class VerificationFailureKind : uint8_t {
    NONE = 0,
    // INVALID (proof obligation violation)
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
    // UNKNOWN (unsupported / budget / representation limit)
    UNSUPPORTED_FORMAT_VERSION,
    UNSUPPORTED_PROFILE,
    UNSUPPORTED_PROOF_RULE,
    VERIFY_NODE_LIMIT,
    VERIFY_TIME_LIMIT,
    VERIFY_MEMORY_LIMIT,
    VERIFY_EXTERNAL_STOP,
    VERIFY_BOUND_OVERFLOW,
};

inline const char* failure_kind_name(VerificationFailureKind k) {
    switch (k) {
        case VerificationFailureKind::NONE: return "NONE";
        case VerificationFailureKind::MALFORMED_HEADER_OR_SFEN: return "MALFORMED_HEADER_OR_SFEN";
        case VerificationFailureKind::ILLEGAL_MOVE: return "ILLEGAL_MOVE";
        case VerificationFailureKind::MISSING_BRANCH: return "MISSING_BRANCH";
        case VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH: return "EXTRA_OR_DUPLICATE_BRANCH";
        case VerificationFailureKind::INVALID_TERMINAL: return "INVALID_TERMINAL";
        case VerificationFailureKind::BOUND_VIOLATION: return "BOUND_VIOLATION";
        case VerificationFailureKind::CYCLE_DETECTED: return "CYCLE_DETECTED";
        case VerificationFailureKind::HISTORY_REVISIT: return "HISTORY_REVISIT";
        case VerificationFailureKind::PATH_DEPENDENT_SHARING: return "PATH_DEPENDENT_SHARING";
        case VerificationFailureKind::NODE_ID_OUT_OF_RANGE: return "NODE_ID_OUT_OF_RANGE";
        case VerificationFailureKind::UNREACHABLE_NODE: return "UNREACHABLE_NODE";
        case VerificationFailureKind::STATE_MISMATCH: return "STATE_MISMATCH";
        case VerificationFailureKind::FORBIDDEN_NODE_KIND: return "FORBIDDEN_NODE_KIND";
        case VerificationFailureKind::UNSUPPORTED_FORMAT_VERSION: return "UNSUPPORTED_FORMAT_VERSION";
        case VerificationFailureKind::UNSUPPORTED_PROFILE: return "UNSUPPORTED_PROFILE";
        case VerificationFailureKind::UNSUPPORTED_PROOF_RULE: return "UNSUPPORTED_PROOF_RULE";
        case VerificationFailureKind::VERIFY_NODE_LIMIT: return "VERIFY_NODE_LIMIT";
        case VerificationFailureKind::VERIFY_TIME_LIMIT: return "VERIFY_TIME_LIMIT";
        case VerificationFailureKind::VERIFY_MEMORY_LIMIT: return "VERIFY_MEMORY_LIMIT";
        case VerificationFailureKind::VERIFY_EXTERNAL_STOP: return "VERIFY_EXTERNAL_STOP";
        case VerificationFailureKind::VERIFY_BOUND_OVERFLOW: return "VERIFY_BOUND_OVERFLOW";
    }
    return "UNKNOWN_KIND";
}

inline const char* status_name(VerificationStatus s) {
    switch (s) {
        case VerificationStatus::VALID: return "VALID";
        case VerificationStatus::INVALID: return "INVALID";
        case VerificationStatus::UNKNOWN: return "UNKNOWN";
    }
    return "UNKNOWN";
}

struct VerificationResult {
    VerificationStatus status = VerificationStatus::INVALID;
    VerificationFailureKind failure_kind = VerificationFailureKind::MALFORMED_HEADER_OR_SFEN;
    uint32_t derived_plies = 0;
    std::string detail;

    bool is_valid() const { return status == VerificationStatus::VALID; }
    int exit_code() const {
        switch (status) {
            case VerificationStatus::VALID: return 0;
            case VerificationStatus::INVALID: return 1;
            case VerificationStatus::UNKNOWN: return 2;
        }
        return 2;
    }
};

struct VerifyBudget {
    uint64_t max_verify_nodes = 10'000'000ull;
    uint64_t max_verify_bytes = 512ull * 1024ull * 1024ull;
    // 0 disables wall-clock deadline checks (deterministic tests use force_deadline_expired).
    uint64_t max_verify_time_ms = 0;
    bool force_deadline_expired = false;
    bool external_stop = false;
    // Boundary probe for ADV-08D: call sat_add1(Finite(UINT32_MAX - 1)) inside
    // ValueLowerBound verification; expected UNKNOWN VERIFY_BOUND_OVERFLOW.
    bool simulate_sat_bound_overflow = false;
};

inline VerificationResult make_valid(uint32_t derived_plies = 0) {
    VerificationResult r;
    r.status = VerificationStatus::VALID;
    r.failure_kind = VerificationFailureKind::NONE;
    r.derived_plies = derived_plies;
    return r;
}

inline VerificationResult make_invalid(VerificationFailureKind k, const std::string& detail = {}) {
    VerificationResult r;
    r.status = VerificationStatus::INVALID;
    r.failure_kind = k;
    r.detail = detail;
    return r;
}

inline VerificationResult make_unknown(VerificationFailureKind k, const std::string& detail = {}) {
    VerificationResult r;
    r.status = VerificationStatus::UNKNOWN;
    r.failure_kind = k;
    r.detail = detail;
    return r;
}

} // namespace kagero::proof
