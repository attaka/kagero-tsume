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
// against exact rules before inclusion in the cyclic NO_MATE ProofDag.
using NoMateHintProvider = std::function<std::vector<std::string>(const ExactBoardKey& key)>;

struct NoMateExtractionRequest {
    Ruleset ruleset = Ruleset::core_v1();
    std::string initial_sfen;
    Color attacker = Color::BLACK;
    ExtractionBudget budget{};
    NoMateHintProvider hint_fn{};
    bool strict_hint_only = false; // If true, only try hinted moves at DEFEND_CHOICE
};

struct NoMateExtractionResult {
    VerificationStatus status = VerificationStatus::UNKNOWN;
    VerificationFailureKind failure_kind = VerificationFailureKind::NONE;
    std::string message;
    std::optional<ProofCertificate> cert;
    uint64_t nodes_built = 0;
    uint64_t edges_built = 0;
};

class NoMateDagExtractor {
public:
    static NoMateExtractionResult extract(const NoMateExtractionRequest& req);
};

} // namespace kagero::proof
