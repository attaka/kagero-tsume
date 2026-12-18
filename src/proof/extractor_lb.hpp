#pragma once

#include "extractor_mate.hpp"
#include "types.hpp"
#include "verifier.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace kagero::proof {

// Optional solver-supplied refutation move ordering hints (USI strings) at DEFEND_CHOICE nodes.
// Hints are used strictly for move ordering; all moves and terminals are independently verified
// against exact rules before inclusion in the ProofDag.
using LowerBoundHintProvider = std::function<std::vector<std::string>(const ExactBoardKey& key, uint32_t rem_plies)>;

struct LowerBoundExtractionRequest {
    Ruleset ruleset = Ruleset::core_v1();
    std::string initial_sfen;
    std::vector<std::string> initial_history_moves;
    Color attacker = Color::BLACK;
    uint32_t bound_plies = 0; // Required lower bound d (0 <= d <= SatBound::MAX_FINITE)
    ExtractionBudget budget{};
    LowerBoundHintProvider hint_fn{};
    bool strict_hint_only = false; // If true, only try hinted moves at DEFEND_CHOICE
    // Phase 3: price spec S. NONE -> kagero.cert.v1 (unit costs). Otherwise the bound is proven for
    // V_S (0-cost captures of interpositions in S) and the certificate is kagero.cert.v2.
    PriceSpec price{};
    // Phase 4: restrict the root attacker node to this single first move (USI). Requires a priced
    // (kagero.cert.v2) request; the certificate then carries header.root_move.
    std::optional<std::string> root_move{};
};

struct LowerBoundExtractionResult {
    ExtractionStatus status = ExtractionStatus::FAILED;
    VerificationFailureKind failure_kind = VerificationFailureKind::NONE;
    std::string message;
    std::optional<ProofCertificate> cert;
    uint64_t nodes_built = 0;
    uint64_t edges_built = 0;
    SatBound proven_lower_bound = SatBound::zero();
};

class LowerBoundDagExtractor {
public:
    static LowerBoundExtractionResult extract(const LowerBoundExtractionRequest& req);
};

enum class ShortestProofStatus : uint8_t {
    UB_ONLY = 0,
    LB_ONLY = 1,
    SHORTEST_CERTIFIED = 2,
    UNDETERMINED_GAP = 3,
    REJECTED_CONTRADICTION = 4,
    UNDETERMINED_VERIFICATION_FAILED = 5
};

inline constexpr const char* to_string(ShortestProofStatus s) {
    switch (s) {
        case ShortestProofStatus::UB_ONLY: return "UB_ONLY";
        case ShortestProofStatus::LB_ONLY: return "LB_ONLY";
        case ShortestProofStatus::SHORTEST_CERTIFIED: return "SHORTEST_CERTIFIED";
        case ShortestProofStatus::UNDETERMINED_GAP: return "UNDETERMINED_GAP";
        case ShortestProofStatus::REJECTED_CONTRADICTION: return "REJECTED_CONTRADICTION";
        case ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED: return "UNDETERMINED_VERIFICATION_FAILED";
    }
    return "UNKNOWN";
}

struct ShortestProofResult {
    ShortestProofStatus status = ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED;
    bool shortest_certified = false;
    std::optional<uint32_t> certified_shortest_plies;
    std::optional<uint32_t> proven_upper_bound;
    std::optional<SatBound> proven_lower_bound;
    VerificationResult ub_verification;
    VerificationResult lb_verification;
    std::string message;
};

// Pure bound-classification helper under SatBound Option 1 (Finite(k) <=> L*(P) >= k + 1).
ShortestProofStatus classify_shortest_bounds(uint32_t ub, SatBound lb);

class ShortestProofIntegrator {
public:
    static ShortestProofResult integrate(
        const std::optional<ProofCertificate>& ub_cert,
        const std::optional<ProofCertificate>& lb_cert,
        const VerifyBudget& budget = VerifyBudget{},
        ProfileScope scope = ProfileScope::KAGERO_INTERNAL);

    static ShortestProofResult integrate_json(
        const std::optional<std::string>& ub_json,
        const std::optional<std::string>& lb_json,
        const VerifyBudget& budget = VerifyBudget{},
        ProfileScope scope = ProfileScope::KAGERO_INTERNAL);
};

} // namespace kagero::proof
