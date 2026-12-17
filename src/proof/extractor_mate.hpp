#pragma once

#include "types.hpp"
#include "verifier.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace kagero::proof {

struct ExtractionBudget {
    uint64_t max_nodes = 2'000'000ULL;
    uint64_t max_edges = 8'000'000ULL;
    uint32_t max_depth = 200;
    double max_time_ms = 0.0; // <= 0 means unlimited
    bool force_deadline_expired = false;
    std::atomic<bool>* external_stop = nullptr;
};

// Optional solver-supplied move ordering hints (USI strings) for a given exact state and remaining plies.
// Hints are used strictly for ordering/candidate selection; all moves and terminals are independently
// verified against exact rules before inclusion in the ProofDag.
using HintProvider = std::function<std::vector<std::string>(const ExactBoardKey& key, int rem_plies)>;

struct MateExtractionRequest {
    CertificateKind kind = CertificateKind::MATE; // MATE or VALUE_UPPER_BOUND only in Stage 2C
    Ruleset ruleset = Ruleset::core_v1();
    std::string initial_sfen;
    std::vector<std::string> initial_history_moves;
    Color attacker = Color::BLACK;
    std::optional<uint32_t> bound_plies; // Required (odd) for VALUE_UPPER_BOUND; nullopt for MATE
    ExtractionBudget budget{};
    HintProvider hint_fn{};
    bool strict_hint_only = false;       // If true, only try hinted moves at ATTACK_OR (tests hand_ge isolation)
    bool allow_unhinted_fallback = true; // If false, behaves like strict_hint_only when hint_fn is non-empty
    // Phase 3: price spec S. NONE -> kagero.cert.v1. Otherwise depth, bound_plies and the proven
    // value count cost (captures of interpositions in S cost 0) and the certificate is kagero.cert.v2.
    PriceSpec price{};
    // If set, the root ATTACK_OR node may only play this move (USI).
    std::optional<std::string> root_move;
};

struct MateExtractionResult {
    ExtractionStatus status = ExtractionStatus::FAILED;
    VerificationFailureKind failure_kind = VerificationFailureKind::NONE;
    std::string message;
    std::optional<ProofCertificate> cert;
    uint64_t nodes_built = 0;
    uint64_t edges_built = 0;
    uint32_t max_plies_proven = 0;
    bool used_unhinted_fallback = false;
};

class MateDagExtractor {
public:
    static MateExtractionResult extract(const MateExtractionRequest& req);
    static std::string exact_key_to_sfen(const ExactBoardKey& key, uint32_t move_number = 1);
};

struct ProofSaveResult {
    bool ok = false;
    std::string error;
    size_t bytes_written = 0;
};

class ProofStore {
public:
    static std::optional<std::string> certificate_to_json(const ProofCertificate& cert);
    static ProofSaveResult save_json_atomic(
        const std::string& path,
        const std::string& json_text,
        bool simulate_failure = false);
};

} // namespace kagero::proof
