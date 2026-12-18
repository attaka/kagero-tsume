#pragma once

// Phase 3-2: candidate-B pair classification, the D_nominal interval and kagero.bundle.v1
// (docs/PHASE3_SPEC.md §2.2, §3, §5).

#include "extractor_lb.hpp"
#include "extractor_mate.hpp"
#include "mudaai_certifier.hpp"
#include "types.hpp"
#include "verifier.hpp"

#include <atomic>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace kagero::proof::nominal {

inline constexpr uint32_t INF = std::numeric_limits<uint32_t>::max();
inline constexpr const char* BUNDLE_FORMAT_V1 = "kagero.bundle.v1";

enum class PairVerdict : uint8_t { YES, NO, UNKNOWN };

// Reason vocabulary (PHASE3_SPEC.md §4.2).
enum class Reason : uint8_t {
    NONE,
    NODE_LIMIT,
    TIME_LIMIT,
    EXTERNAL_STOP,
    NOMINAL_BUDGET_EXHAUSTED,
    NOMINAL_DISABLED,
    PATH_DEPENDENT,
    OUT_OF_SCOPE,
    VERIFICATION_FAILED
};

// Interval statuses (PHASE3_SPEC.md §3.4; OPERATIONAL is never produced here).
enum class IntervalStatus : uint8_t { CERTIFIED, UB_ONLY, LB_ONLY, GAP, UNKNOWN };

const char* to_string(PairVerdict v);
const char* to_string(Reason r);
const char* to_string(IntervalStatus s);

// lb: proven V >= lb. ub: proven V <= ub. nullopt = unproven.
struct Interval {
    std::optional<uint32_t> lb;
    std::optional<uint32_t> ub;
    bool operator==(const Interval&) const = default;
};

// CERTIFIED (lb == ub), GAP (lb < ub), UB_ONLY, LB_ONLY, UNKNOWN (none, or lb > ub).
IntervalStatus classify_interval(const Interval& iv);

// Verdict of an interposition from the verdicts of all its legal captures (§2.2, D4): YES (mudaai)
// if some capture is YES, NO (valid interposition) if every capture is NO or there is none,
// UNKNOWN otherwise.
PairVerdict interposition_verdict(const std::vector<PairVerdict>& capture_verdicts);

// ===== Abstract games (PHASE3_SPEC.md §6.1) =====
// The graph is an explicit acyclic game: ATTACK_OR nodes list every attacker option (no edges = no
// mate), DEFEND_AND nodes every defender option, MATED nodes are terminal. Edge costs are ignored.
// A designated pair is (parent DEFEND_AND node, interposition edge index, capture edge index of the
// ATTACK_OR child). A pair whose parent subgraph contains a path_dependent node is Unknown.
struct AbstractPair {
    NodeId parent = 0;
    size_t interposition_edge = 0;
    size_t capture_edge = 0;
};

struct AbstractPairResult {
    PairVerdict verdict = PairVerdict::UNKNOWN;
    Reason reason = Reason::NONE;
    uint32_t v_base = INF; // V_∅(P)
    uint32_t v_pair = INF; // V_{e}(P)
};

struct AbstractNominalResult {
    bool ok = false;
    std::string message;
    uint32_t strict = INF; // V_∅(root)
    std::vector<AbstractPairResult> pairs;
    Interval nominal; // [V_{Y∪U}, V_Y]
    IntervalStatus status = IntervalStatus::UNKNOWN;
};

// V_S at node `at`, where zero[i] != 0 prices the capture of pair i at 0. nullopt on a malformed
// graph (cycle, bad index, bad pair).
std::optional<uint32_t> abstract_value(const WeightedGameGraph& g, const std::vector<AbstractPair>& pairs,
                                       const std::vector<uint8_t>& zero, NodeId at);

AbstractNominalResult evaluate_abstract(const WeightedGameGraph& g, const std::vector<AbstractPair>& pairs);

// ===== Real positions =====

struct NominalBudget {
    ExtractionBudget extract{};      // per extractor call (max_depth is set by the evaluator)
    VerifyBudget verify{};           // per certificate verification
    uint32_t max_value = 63;         // largest value tried by iterative deepening
    uint64_t max_pairs = 512;        // pairs classified at most (the rest are Unknown)
    uint64_t max_extractions = 20000;
    uint32_t lb_rounds = 4;          // LB refinement rounds (classify pairs met by the LB DAG)
    double max_time_ms = 0.0;        // overall; <= 0 means unlimited
    std::atomic<bool>* external_stop = nullptr;
};

struct ProofRef {
    std::string move;  // the evasion x the certificate is rooted at (history [x])
    std::string proof; // certificate hash
    bool operator==(const ProofRef&) const = default;
};

// Hashes of the certificates behind a verdict (PHASE3_SPEC.md §3.2, §5.2). All certificates are
// rooted at P with initial_history_moves == [x] for an evasion x of P.
struct PairProofs {
    std::vector<ProofRef> base_ub;   // unit mate certs, one per evasion: V_∅(P) <= 1 + max
    std::vector<ProofRef> pair_ub;   // ZERO_SET{e} mate certs, one per evasion: V_e(P) <= 1 + max
    std::optional<std::string> after_capture; // unit mate cert at P·a whose root move is c
    std::optional<std::string> pair_lb;       // ZERO_SET{e} lower-bound cert at some P·x
    std::optional<std::string> base_lb;       // unit lower-bound cert at some P·x
    bool operator==(const PairProofs&) const = default;
};

struct PairRecord {
    std::string pair_id;
    std::string parent_sfen;
    std::string interposition;
    std::string capture;
    Interval v_base; // V_∅(P)
    Interval v_pair; // V_{e}(P)
    PairVerdict verdict = PairVerdict::UNKNOWN;
    Reason reason = Reason::NONE;
    PairProofs proofs;
    bool operator==(const PairRecord&) const = default;
};

struct NominalBundle {
    std::string root_sfen;
    Color attacker = Color::BLACK;
    // Phase 4: the root attacker node is restricted to this first move (USI); every value is then
    // "after root_move". Absent = unrestricted (the JSON omits the field).
    std::optional<std::string> root_move;
    std::string strict_proof;               // unit mate cert at the root (empty history)
    std::optional<uint32_t> strict_ub;
    std::optional<std::string> ub_proof;    // ZERO_SET(Yes pairs) mate cert at the root
    std::optional<std::string> lb_proof;    // ONE_SET(No pairs) lower-bound cert at the root
    Interval nominal;
    IntervalStatus status = IntervalStatus::UNKNOWN;
    Reason reason = Reason::NONE;
    std::vector<PairRecord> records;
    std::map<std::string, std::string> proofs; // sha256(canonical cert JSON) -> canonical cert JSON
};

// Stable pair identifier: first 16 hex digits of sha256("kagero.pair.v1|" + sfen(P) + "|" + a + "|" + c).
std::string pair_id(const ExactBoardKey& parent, const std::string& a, const std::string& c);

struct NominalRequest {
    Ruleset ruleset = Ruleset::core_v1();
    std::string root_sfen;
    Color attacker = Color::BLACK;
    // Phase 4 (PHASE4_SPEC.md §9.2): restrict the root attacker node to this first move (USI). It
    // must be a legal check at the root; otherwise the result is UNKNOWN (out_of_scope).
    std::optional<std::string> root_move;
    std::optional<ProofCertificate> strict_cert; // unit mate cert at the root; extracted when absent
    HintProvider hint_fn{};                      // optional attacker move ordering
    NominalBudget budget{};
};

struct NominalResult {
    NominalBundle bundle;
    uint64_t pairs_yes = 0;
    uint64_t pairs_no = 0;
    uint64_t pairs_unknown = 0;
    uint64_t extractions = 0;
};

class NominalEvaluator {
public:
    static NominalResult evaluate(const NominalRequest& req);
};

std::string bundle_to_json(const NominalBundle& b);
VerificationResult parse_bundle_json(const std::string& text, NominalBundle& out,
                                     const VerifyBudget& budget = VerifyBudget{});

struct BundleVerification {
    // VALID iff every claim of the bundle was re-derived exactly. INVALID on malformed content,
    // hash mismatch, a failed proof or a claim the proofs do not support; UNKNOWN when only budget
    // limits prevented re-derivation.
    VerificationResult overall;
    std::vector<PairVerdict> verdicts; // re-derived (demoted to UNKNOWN when unsupported)
    Interval nominal;                  // re-derived
    IntervalStatus status = IntervalStatus::UNKNOWN;
    std::optional<uint32_t> strict_ub;
    uint64_t yes = 0, no = 0, unknown = 0;
};

BundleVerification verify_bundle(const NominalBundle& b, const VerifyBudget& budget = VerifyBudget{},
                                 ProfileScope scope = ProfileScope::KAGERO_INTERNAL);

// KT-INSTANT-009: presentation data only after independent verification.
struct VerifiedNominalView {
    Interval nominal;
    IntervalStatus status = IntervalStatus::UNKNOWN;
    Reason reason = Reason::NOMINAL_DISABLED;
    std::optional<uint32_t> strict_ub; // proven upper bound, not shortest certification
    uint64_t pairs_yes = 0, pairs_no = 0, pairs_unknown = 0;
    std::vector<PairRecord> evidence;
    bool can_export_bundle = false;
};

VerifiedNominalView nominal_view_from_bundle(const NominalRequest& req, const NominalBundle& bundle,
                                              const BundleVerification& verified);
VerifiedNominalView evaluate_nominal_for_cli(const std::string& root_sfen, Color attacker,
                                             const Ruleset& ruleset, const NominalBudget& budget,
                                             bool eligible = true, NominalBundle* output_bundle = nullptr);

} // namespace kagero::proof::nominal
