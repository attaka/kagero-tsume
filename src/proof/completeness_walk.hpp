#pragma once

// Phase 4-2b-2c: full solution-tree walk with surplus findings (docs/PHASE4_SPEC.md §2, §3, §4, §5).
// Follows the 作意 `main_pv` and, at every attacker node p (作意 or branch move m*), asks an oracle
// for the D_nominal interval after every legal check m != m* and collects §3 attacker findings
// (shorter_yozume / same_length_yozume / final_move_non_unique / promotion_equivalent /
// better_surplus / same_length_surplus), plus `surplus` at the terminal mate of `main_pv` when the
// attacker still holds pieces in hand.
// At every defender node q = p·m* (remaining r plies), enumerates all legal evasions d, skips
// interpositions proven mudaai (PairVerdict::YES under D_nominal from the verified bundle of (p, m*)),
// evaluates every other non-mudaai evasion d != d* via the unrestricted oracle D_nominal(q·d) against
// target r - 1, collects `variable_length_defence` when lb > r - 1 with verified ub_proof and lb_proof,
// and recursively expands q·d when certified ub == lb <= r - 1 using the verified ub_proof root move.
// Duplicate positions are shared by (ExactBoardKey, rem) with an active-stack cycle guard.
//
// `coverage_complete` is set to true iff the full walk completed without input rejection, visited
// at least one certified attacker node, and recorded zero unverified branches (`unknown_branches`).
// Only then can `judge()` emit `Complete` or `CompleteWithNotes`.
//
// Acceptance of an oracle answer for (p, m_opt), checked on every use (fail-closed: any failure turns
// the branch into an unverified branch, never into a defect). The oracle returns only a bundle; its
// own verification claims are never trusted:
//   (a)-(c) view = view_fn(NominalRequest{ruleset, sfen of p, attacker, root_move = m_opt, budget}, bundle).
//       The default view_fn is nominal_view_from_bundle(req, bundle, verify_bundle(bundle, budget.verify)):
//       it checks root_sfen / attacker / root_move == m_opt (exact), re-runs verify_bundle and
//       requires the strict certificate's ruleset to be the requested one. The answer is used only
//       when view.can_export_bundle (set only after every check passed); otherwise budget-type view
//       reasons give budget_exhausted, anything else verification_failed;
//   (d) the view's lb <= ub, view.status == classify_interval(view.nominal), and the view's interval
//       and status equal the bundle's claims. Only the view's values are used for classification;
//   (e) a finding needs ub_proof = a 64-digit hex SHA-256 present in bundle.proofs (it becomes
//       Finding::cert_sha256); same_length_yozume / final_move_non_unique / promotion_equivalent /
//       surplus / better_surplus / same_length_surplus / variable_length_defence, and V* need both
//       ub_proof and lb_proof; "no finding" (lb > V*) needs lb_proof; missing -> proof_missing;
//   (f) Finding::verified is true only because (a)-(c) passed.
// Values are compared in the oracle's unit (D_nominal, the root move included) and never converted
// to a number of plies.
//
// V* and the 作意: at attacker node p (remaining rem plies), V* must equal rem to judge p's
// alternatives. If V* != rem (e.g., 作意 contains mudaai or a defender evasion is longer than rem - 2),
// p's alternatives are not judged and p is recorded as an unverified branch (nominal_gap); defender
// node q = p·m* is still examined against r = rem - 1 so variable_length_defence is surfaced.
// The final-move rules (final_move_non_unique / promotion_equivalent / final-node surplus comparisons)
// apply only when V* == rem == 1 and both m* and m mate immediately (0 legal evasions).
//
// Coverage: attacker_nodes = attacker nodes whose V* was accepted and whose alternatives were all
// asked; defender_nodes = non-terminal defender nodes whose legal evasions were examined.
//
// 未決事項 (not decided by the spec; recorded here and in the task report):
//   1. Path dependence (remediation in 4-2b-2c): `kagero.bundle.v1` evaluates each queried position
//      with empty `initial_history_moves`. To prevent empty-history upper bounds from masking
//      perpetual-check repetitions (and missing `variable_length_defence` or emitting false
//      `Complete`), every `MATE` / `VALUE_UPPER_BOUND` certificate referenced by an accepted bundle
//      is checked against the active ancestor stack `on_stack_`; any ancestor revisit fails closed
//      with `UnknownReason::nominal_gap`. Similarly, any defender reply `q·d` that immediately
//      revisits `on_stack_` fails closed without trusting the empty-history oracle.
//   2. Side-branch final move canonicalization (confirmed in docs/PHASE4_SPEC.md §2): at a
//      side-branch attacker node (`!spine_idx`) with `D_nominal == 1`, `π_d`'s reference move is
//      fixed to the immediate-mate check with the minimum attacker hand count (surplus), breaking
//      ties by lexicographically smallest USI string, rather than whichever root move the solver
//      happened to emit in `ub_proof`. This makes `same_length_surplus` vs `better_surplus`
//      deterministic and solver-independent.
//   3. A 作意 that contains mudaai (V* < rem) is not examined for attacker alternatives at affected
//      nodes; whether such a node can be judged against V* instead of rem is left to a later stage.
//   4. ub == V* without lb (shorter or same length, undecided) is left as an unverified branch.
//   5. With the default oracle an alternative that does not mate within budget.max_value has no
//      lower bound (NominalEvaluator needs a strict mate first), so it stays an unverified branch
//      instead of "no finding".
//   6. two_kings is "root_sfen is a well-formed position with one black and one white king" (it
//      parses under dual_king). A SFEN that does not parse is rejected as input (proof_missing).
//   7. Non-final `same_length_surplus`: at non-final nodes (rem > 1), a single verified `ub_proof`
//      DAG can soundly prove `better_surplus` (when every MATED leaf has hand count < main_pv
//      surplus), but cannot prove that no equal-or-less-surplus line exists in the alternative's
//      subtree. To avoid false CompleteWithNotes under SurplusPolicy::note, non-final same-length
//      alternatives that do not prove `better_surplus` remain `same_length_yozume` (fail-closed).
//   8. `surplus` scope: per §3 ("π の終局時に攻方の持駒が残る"), `surplus` is emitted only at the
//      terminal mate of `main_pv` (backed by its certified final-move bundle), not on side branches.

#include "completeness.hpp"
#include "nominal.hpp"
#include "types.hpp"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace kagero::proof::completeness {

struct OracleAnswer {
    nominal::NominalBundle bundle;
};

// (sfen of p with the attacker to move, optional root move m; nullopt = unrestricted D_nominal(p)) -> answer.
using Oracle = std::function<OracleAnswer(const std::string& sfen, const std::optional<std::string>& root_move)>;

// NominalEvaluator::evaluate with optional root_move.
Oracle make_nominal_oracle(const Ruleset& ruleset, Color attacker, const nominal::NominalBudget& budget);

// Independent verification of an answer (see (a)-(c) above).
using ViewFn = std::function<nominal::VerifiedNominalView(const nominal::NominalRequest& req,
                                                          const nominal::NominalBundle& bundle)>;

// nominal_view_from_bundle(req, bundle, verify_bundle(bundle, req.budget.verify)).
nominal::VerifiedNominalView verified_view(const nominal::NominalRequest& req, const nominal::NominalBundle& bundle);

struct WalkRequest {
    Ruleset ruleset = Ruleset::core_v1();
    std::string root_sfen;                   // attacker to move, empty history
    Color attacker = Color::BLACK;
    std::vector<std::string> main_pv;        // 作意 (USI), odd length
    nominal::NominalBudget budget{};         // default oracle and verification
    Oracle oracle;                           // empty: make_nominal_oracle(ruleset, attacker, budget)
    ViewFn view_fn;                          // empty: verified_view
    bool strict_history_parse = true;        // false only for synthetic stub tests with non-cert JSON
};

struct WalkResult {
    std::vector<Finding> findings;           // path = prefix up to node, move = alternative m or evasion d
    std::vector<std::string> finding_bundles;  // bundle_to_json of the bundle behind findings[i]
    std::vector<UnknownBranch> unknown_branches;
    Coverage coverage;                       // see "Coverage" above
    bool coverage_complete = false;          // true iff full walk finished with >=1 attacker node and 0 unknowns
    bool two_kings = false;
    std::map<std::string, std::string> evidence;  // cert_sha256 -> certificate JSON of each finding
    // Phase 4-3: all accepted NominalBundles keyed by (canonical sfen, optional root_move) for kagero.completeness.v1.
    std::map<std::pair<std::string, std::optional<std::string>>, nominal::NominalBundle> verified_bundles;
    std::string error;                       // non-empty when the input was rejected before the walk
};

WalkResult walk(const WalkRequest& req);

// judge() on the walk result. The verdict is judge()'s alone.
Verdict walk_and_judge(const WalkRequest& req, SurplusPolicy policy);

}  // namespace kagero::proof::completeness
