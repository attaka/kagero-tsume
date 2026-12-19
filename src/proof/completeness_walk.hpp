#pragma once

// Phase 4-2b-2a: walk of the solution tree, attacker side only (docs/PHASE4_SPEC.md §2, §3, §4).
// Follows the 作意 `main_pv` and, at every attacker node p (作意 move m*), asks an oracle for the
// D_nominal interval after every legal check m != m* and collects §3 findings
// (shorter_yozume / same_length_yozume / final_move_non_unique / promotion_equivalent).
//
// LIMITATION OF THIS STAGE (fixed by tests/test_phase4b.cpp):
//   Defender nodes are NOT examined. Only the 作意 reply is followed; every defender node is recorded
//   as an unverified branch (reason proof_missing, path = moves up to that node) and
//   `coverage_complete` is always false. The verdict of this stage is therefore Incomplete or
//   Unknown, never Complete / CompleteWithNotes. Defender coverage (variable_length_defence) is
//   4-2b-2b, the surplus findings are 4-2b-2c.
//
// Acceptance of an oracle answer for (p, m), checked on every use (fail-closed: any failure turns the
// alternative into an unverified branch, never into a defect). The oracle returns only a bundle; its
// own verification claims are never trusted:
//   (a)-(c) view = view_fn(NominalRequest{ruleset, sfen of p, attacker, root_move = m, budget}, bundle).
//       The default view_fn is nominal_view_from_bundle(req, bundle, verify_bundle(bundle, budget.verify)):
//       it checks root_sfen / attacker / root_move == m (exact; absent is rejected), re-runs
//       verify_bundle and requires the strict certificate's ruleset to be the requested one. The
//       answer is used only when view.can_export_bundle (set only after every check passed);
//       otherwise budget-type view reasons give budget_exhausted, anything else verification_failed;
//   (d) the view's lb <= ub, view.status == classify_interval(view.nominal), and the view's interval
//       and status equal the bundle's claims. Only the view's values are used for classification;
//   (e) a defect needs ub_proof = a 64-digit hex SHA-256 present in bundle.proofs (it becomes
//       Finding::cert_sha256); same_length_yozume / final_move_non_unique / promotion_equivalent
//       and V* need both ub_proof and lb_proof; "no finding" (lb > V*) needs lb_proof; missing
//       -> proof_missing;
//   (f) Finding::verified is true only because (a)-(c) passed.
// Values are compared in the oracle's unit (D_nominal, the root move included) and never converted
// to a number of plies.
//
// V* and the 作意: at the 作意 node p_i (rem = main_pv.size() - i plies left), V* must equal rem.
// Otherwise the 作意 may contain mudaai (V* < rem) or disagree with the oracle, the alternatives are
// not asked and p_i is an unverified branch (nominal_gap). The final-move rules (final_move_non_unique
// / promotion_equivalent) apply only at the last 作意 move with V* == rem == 1.
//
// Coverage: attacker_nodes = attacker nodes whose V* was accepted and whose alternatives were all
// asked (a rejected V* is only an unverified branch); defender_nodes = defender nodes recorded as
// unexamined.
//
// 未決事項 (not decided by the spec; recorded here and in the task report):
//   1. Path dependence: the oracle evaluates p with an empty history. Repetition with positions that
//      precede p on the 作意 is not taken into account.
//   2. A 作意 that contains mudaai (V* != rem) is not examined at the affected nodes; whether such a
//      node can be judged against V* instead of rem is left to a later stage.
//   3. ub == V* without lb (shorter or same length, undecided) is left as an unverified branch.
//   4. With the default oracle an alternative that does not mate within budget.max_value has no
//      lower bound (NominalEvaluator needs a strict mate first), so it stays an unverified branch
//      instead of "no finding".
//   5. two_kings is "root_sfen is a well-formed position with one black and one white king" (it
//      parses under dual_king). A SFEN that does not parse is rejected as input (proof_missing).

#include "completeness.hpp"
#include "nominal.hpp"
#include "types.hpp"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace kagero::proof::completeness {

struct OracleAnswer {
    nominal::NominalBundle bundle;
};

// (sfen of p with the attacker to move, root move m) -> answer.
using Oracle = std::function<OracleAnswer(const std::string& sfen, const std::string& root_move)>;

// NominalEvaluator::evaluate with root_move.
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
};

struct WalkResult {
    std::vector<Finding> findings;           // path = 作意 prefix up to p, move = the alternative m
    std::vector<std::string> finding_bundles;  // bundle_to_json of the bundle behind findings[i]
    std::vector<UnknownBranch> unknown_branches;
    Coverage coverage;                       // see "Coverage" above
    bool coverage_complete = false;          // always false in 4-2b-2a
    bool two_kings = false;
    std::map<std::string, std::string> evidence;  // cert_sha256 -> certificate JSON of each finding
    std::string error;                       // non-empty when the input was rejected before the walk
};

WalkResult walk(const WalkRequest& req);

// judge() on the walk result. The verdict is judge()'s alone.
Verdict walk_and_judge(const WalkRequest& req, SurplusPolicy policy);

}  // namespace kagero::proof::completeness
