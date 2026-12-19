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
// alternative into an unverified branch, never into a defect):
//   (a) bundle.root_sfen == the requested SFEN of p and bundle.attacker == the requested attacker;
//   (b) bundle.root_move == m (exact string; absent or another move is rejected);
//   (c) the re-verification (verify_bundle) is VALID (INVALID / UNKNOWN are rejected);
//   (d) lb <= ub, bundle.status == classify_interval(bundle.nominal), and the re-derived interval and
//       status equal the bundle's;
//   (e) a defect needs ub_proof = a 64-digit hex SHA-256 present in bundle.proofs (it becomes
//       Finding::cert_sha256); "no finding" needs the same of lb_proof; V* needs both;
//   (f) Finding::verified is true only because (c) passed.
// Values are compared in the oracle's unit (D_nominal, the root move included) and never converted
// to a number of plies.
//
// 未決事項 (not decided by the spec; recorded here and in the task report):
//   1. Path dependence: the oracle evaluates p with an empty history. Repetition with positions that
//      precede p on the 作意 is not taken into account.
//   2. The final attacker node is positional (the last move of `main_pv`), not derived from V*.
//   3. ub == V* without lb (shorter or same length, undecided) is left as an unverified branch.
//   4. With the default oracle an alternative that does not mate within budget.max_value has no
//      lower bound (NominalEvaluator needs a strict mate first), so it stays an unverified branch
//      (budget_exhausted) instead of "no finding".
//   5. two_kings is "both a black and a white king on the board of root_sfen" (with the attacker
//      BLACK: a black king `K`).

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
    nominal::BundleVerification verification;  // verify_bundle(bundle)
};

// (sfen of p with the attacker to move, root move m) -> answer.
using Oracle = std::function<OracleAnswer(const std::string& sfen, const std::string& root_move)>;

// NominalEvaluator::evaluate with root_move, then verify_bundle (budget.verify).
Oracle make_nominal_oracle(const Ruleset& ruleset, Color attacker, const nominal::NominalBudget& budget);

struct WalkRequest {
    Ruleset ruleset = Ruleset::core_v1();
    std::string root_sfen;                   // attacker to move, empty history
    Color attacker = Color::BLACK;
    std::vector<std::string> main_pv;        // 作意 (USI), odd length
    nominal::NominalBudget budget{};         // used by the default oracle
    Oracle oracle;                           // empty: make_nominal_oracle(ruleset, attacker, budget)
};

struct WalkResult {
    std::vector<Finding> findings;           // path = 作意 prefix up to p, move = the alternative m
    std::vector<UnknownBranch> unknown_branches;
    Coverage coverage;                       // attacker nodes examined, defender nodes left unexamined
    bool coverage_complete = false;          // always false in 4-2b-2a
    bool two_kings = false;
    std::map<std::string, std::string> evidence;  // cert_sha256 -> certificate JSON of each finding
    std::string error;                       // non-empty when the input was rejected before the walk
};

WalkResult walk(const WalkRequest& req);

// judge() on the walk result. The verdict is judge()'s alone.
Verdict walk_and_judge(const WalkRequest& req, SurplusPolicy policy);

}  // namespace kagero::proof::completeness
