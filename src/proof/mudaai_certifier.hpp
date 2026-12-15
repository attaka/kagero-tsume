#pragma once

#include "types.hpp"
#include "verifier.hpp"

#include <atomic>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace kagero::proof {

struct MudaaiBudget {
    uint64_t max_steps = 100'000ULL;
    double max_time_ms = 0.0; // <= 0 means unlimited
    bool force_deadline_expired = false;
    std::atomic<bool>* external_stop = nullptr;
};

struct MudaaiCandidate {
    NodeId node_id = 0;
    size_t edge_index = 0;
    NodeId child_id = 0;
    std::string move_usi;
    bool is_drop = false;
    bool is_moving_interposition = false;
    bool node_path_dependent = false;
};

struct MudaaiCandidateExtractionResult {
    VerificationStatus status = VerificationStatus::UNKNOWN;
    VerificationFailureKind failure_kind = VerificationFailureKind::NONE;
    std::string message;
    std::vector<MudaaiCandidate> candidates;
};

// Separates candidate extraction from certification (TASK-2F-02).
// Extracts interposition candidates (drops and moving interpositions at DEFEND_AND nodes)
// in deterministic DFS + USI lexicographical order.
class MudaaiCandidateExtractor {
public:
    static MudaaiCandidateExtractionResult extract(
        const ProofCertificate& cert,
        const VerifyBudget& verify_budget = VerifyBudget{},
        ProfileScope scope = ProfileScope::KAGERO_INTERNAL);
};

struct MudaaiContractionStep {
    NodeId node_id = 0;
    size_t edge_index = 0;
    NodeId child_id = 0;
    std::string move_usi;
    uint32_t root_value_before = 0;
    uint32_t root_value_after = 0;
    uint32_t node_value_before = 0;
    uint32_t node_value_after = 0;
    bool local_preserved = false;
    bool global_preserved = false;
};

struct MudaaiCertificationResult {
    VerificationStatus status = VerificationStatus::UNKNOWN;
    VerificationFailureKind failure_kind = VerificationFailureKind::NONE;
    std::string message;
    bool degraded_safely = false;

    uint32_t original_root_value = 0;
    uint32_t certified_root_value = 0;
    uint64_t candidates_total = 0;
    uint64_t candidates_evaluated = 0;
    uint64_t contractions_applied = 0;
    uint64_t contractions_rejected = 0;

    std::vector<MudaaiContractionStep> steps;
    // Edge costs aligned with cert.dag.nodes[u].edges[e] (1 = kept, 0 = contracted)
    std::vector<std::vector<uint8_t>> final_edge_costs;
};

// Abstract weighted game graph for direct mathematical testing (e.g., simGame, varCookGame,
// cycle/history-dependent adversarial counterexamples) under the Lean `PriceWins`/`ExactPrice` model.
struct WeightedGameNode {
    NodeId id = 0;
    DagNodeKind kind = DagNodeKind::MATED; // MATED, ATTACK_OR, DEFEND_AND
    bool path_dependent = false;
    std::vector<DagEdge> edges;
};

struct WeightedGameGraph {
    NodeId root = 0;
    std::vector<WeightedGameNode> nodes;
};

class MudaaiCertifier {
public:
    // Certifies mudaai contractions on a verified ProofCertificate via sequential re-evaluation.
    // Never certifies on heuristic-only signals; never deletes on unproven/budget-exceeded/aborted.
    static MudaaiCertificationResult certify(
        const ProofCertificate& cert,
        const MudaaiBudget& budget = MudaaiBudget{},
        const VerifyBudget& verify_budget = VerifyBudget{},
        ProfileScope scope = ProfileScope::KAGERO_INTERNAL);

    // Certifies mudaai contractions on an explicit acyclic WeightedGameGraph given candidate edges.
    static MudaaiCertificationResult certify_graph(
        const WeightedGameGraph& graph,
        const std::vector<MudaaiCandidate>& candidates,
        const MudaaiBudget& budget = MudaaiBudget{});

    // Independently verifies a recorded contraction chain from p0 to pm.
    static VerificationResult verify_contraction_chain(
        const WeightedGameGraph& graph,
        const std::vector<MudaaiContractionStep>& steps,
        uint32_t expected_root_value);
};

} // namespace kagero::proof
