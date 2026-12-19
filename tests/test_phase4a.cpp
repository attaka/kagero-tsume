// Phase 4-2b-1: finding classifier and four-way verdict judge (docs/PHASE4_SPEC.md §3, §4, §7).
// Synthetic data only; no positions, no search.
#include "proof/completeness.hpp"

#include "test_assert.hpp"
#include <iostream>
#include <string>
#include <vector>

using namespace kagero::proof::completeness;

namespace {

int g_pass = 0;
int g_fail = 0;

void check(bool cond, const std::string& name, const std::string& detail = "") {
    kagero_test::record_check(cond);
    if (cond) {
        ++g_pass;
        std::cout << "[PASS] " << name << "\n";
    } else {
        ++g_fail;
        std::cout << "[FAIL] " << name;
        if (!detail.empty()) std::cout << " (" << detail << ")";
        std::cout << "\n";
    }
}

Finding finding(FindingKind kind, bool verified, bool with_sha = true) {
    Finding f;
    f.path = {"7g7f", "3c3d"};
    f.move = "2b2a";
    f.kind = kind;
    if (with_sha) f.cert_sha256 = std::string(64, 'a');
    f.verified = verified;
    return f;
}

UnknownBranch branch(UnknownReason r) { return UnknownBranch{{"7g7f"}, r}; }

constexpr SurplusPolicy POLICIES[] = {SurplusPolicy::defect, SurplusPolicy::note};

Verdict J(const std::vector<Finding>& fs, const std::vector<UnknownBranch>& us, bool cov = true,
          SurplusPolicy p = SurplusPolicy::defect, bool two = false) {
    return judge(fs, us, cov, p, two);
}

bool is_complete_family(Status s) { return s == Status::Complete || s == Status::CompleteWithNotes; }

}  // namespace

int main() {
    // §3 classification table: 8 kinds x 2 policies.
    {
        struct Row { FindingKind kind; const char* name; Severity defect_policy; Severity note_policy; };
        const Row rows[] = {
            {FindingKind::shorter_yozume, "shorter_yozume", Severity::defect, Severity::defect},
            {FindingKind::same_length_yozume, "same_length_yozume", Severity::defect, Severity::defect},
            {FindingKind::final_move_non_unique, "final_move_non_unique", Severity::defect, Severity::defect},
            {FindingKind::variable_length_defence, "variable_length_defence", Severity::defect, Severity::defect},
            {FindingKind::better_surplus, "better_surplus", Severity::defect, Severity::defect},
            {FindingKind::surplus, "surplus", Severity::defect, Severity::note},
            {FindingKind::same_length_surplus, "same_length_surplus", Severity::defect, Severity::note},
            {FindingKind::promotion_equivalent, "promotion_equivalent", Severity::note, Severity::note},
        };
        check(sizeof(ALL_FINDING_KINDS) / sizeof(ALL_FINDING_KINDS[0]) == 8, "kinds_count_is_8");
        for (const auto& r : rows) {
            check(classify(r.kind, SurplusPolicy::defect) == r.defect_policy,
                  std::string("classify_") + r.name + "_policy_defect");
            check(classify(r.kind, SurplusPolicy::note) == r.note_policy,
                  std::string("classify_") + r.name + "_policy_note");
            check(std::string(to_string(r.kind)) == r.name, std::string("to_string_") + r.name);
        }
        check(std::string(to_string(Status::Complete)) == "Complete" &&
              std::string(to_string(Status::CompleteWithNotes)) == "CompleteWithNotes" &&
              std::string(to_string(Status::Incomplete)) == "Incomplete" &&
              std::string(to_string(Status::Unknown)) == "Unknown", "to_string_status");
        check(std::string(to_string(UnknownReason::none)) == "none" &&
              std::string(to_string(UnknownReason::budget_exhausted)) == "budget_exhausted" &&
              std::string(to_string(UnknownReason::nominal_gap)) == "nominal_gap" &&
              std::string(to_string(UnknownReason::unsupported_ruleset)) == "unsupported_ruleset" &&
              std::string(to_string(UnknownReason::proof_missing)) == "proof_missing" &&
              std::string(to_string(UnknownReason::verification_failed)) == "verification_failed",
              "to_string_reason");
        check(std::string(to_string(SurplusPolicy::defect)) == "defect" &&
              std::string(to_string(SurplusPolicy::note)) == "note" &&
              std::string(to_string(Severity::defect)) == "defect" &&
              std::string(to_string(Severity::note)) == "note", "to_string_policy_severity");
    }

    // §4 branches 1-4.
    {
        auto v = J({}, {});
        check(v.status == Status::Complete && v.reason == UnknownReason::none &&
              v.defects == 0 && v.notes == 0 && v.unknown == 0, "judge_4_empty_is_Complete");

        v = J({finding(FindingKind::surplus, true)}, {}, true, SurplusPolicy::note);
        check(v.status == Status::CompleteWithNotes && v.notes == 1 && v.defects == 0 &&
              v.reason == UnknownReason::none, "judge_3_note_is_CompleteWithNotes");

        v = J({}, {branch(UnknownReason::nominal_gap)});
        check(v.status == Status::Unknown && v.reason == UnknownReason::nominal_gap && v.unknown == 1,
              "judge_2_unverified_branch_is_Unknown");

        v = J({finding(FindingKind::shorter_yozume, true)}, {});
        check(v.status == Status::Incomplete && v.defects == 1 && v.reason == UnknownReason::none,
              "judge_1_verified_defect_is_Incomplete");

        // Surplus: Incomplete by default, CompleteWithNotes under the note policy.
        v = J({finding(FindingKind::surplus, true)}, {});
        check(v.status == Status::Incomplete, "surplus_default_Incomplete");
        v = J({finding(FindingKind::same_length_surplus, true)}, {}, true, SurplusPolicy::note);
        check(v.status == Status::CompleteWithNotes, "same_length_surplus_note_policy_CompleteWithNotes");
    }

    // Priority: defect > unverified > note > complete.
    {
        auto v = J({finding(FindingKind::final_move_non_unique, true)}, {branch(UnknownReason::budget_exhausted)});
        check(v.status == Status::Incomplete && v.unknown == 1 && v.defects == 1, "defect_beats_unverified");

        v = J({finding(FindingKind::surplus, true)}, {branch(UnknownReason::budget_exhausted)}, true,
              SurplusPolicy::note);
        check(v.status == Status::Unknown && v.notes == 1, "unverified_beats_note");

        v = J({finding(FindingKind::variable_length_defence, true), finding(FindingKind::surplus, true)}, {},
              true, SurplusPolicy::note);
        check(v.status == Status::Incomplete && v.defects == 1 && v.notes == 1, "defect_beats_note");

        // Unsupported rules take precedence even when a defect is reported.
        v = J({finding(FindingKind::better_surplus, true)}, {}, false, SurplusPolicy::defect, true);
        check(v.status == Status::Unknown && v.reason == UnknownReason::unsupported_ruleset, "two_kings_beats_defect");
    }

    // Unverified defects never give Incomplete.
    {
        for (FindingKind k : ALL_FINDING_KINDS) {
            for (SurplusPolicy p : POLICIES) {
                if (classify(k, p) != Severity::defect) continue;
                auto v = J({finding(k, false, true)}, {}, true, p);
                check(v.status == Status::Unknown && v.defects == 0 && v.unknown == 1 &&
                      v.reason == UnknownReason::verification_failed,
                      std::string("unverified_defect_with_cert_") + to_string(k) + "_" + to_string(p));
                v = J({finding(k, false, false)}, {}, true, p);
                check(v.status == Status::Unknown && v.defects == 0 && v.unknown == 1 &&
                      v.reason == UnknownReason::proof_missing,
                      std::string("unverified_defect_without_cert_") + to_string(k) + "_" + to_string(p));
            }
        }
        // An unverified defect next to a verified one: still Incomplete, counted separately.
        auto v = J({finding(FindingKind::shorter_yozume, false), finding(FindingKind::same_length_yozume, true)}, {});
        check(v.status == Status::Incomplete && v.defects == 1 && v.unknown == 1, "unverified_defect_not_counted_as_defect");
    }

    // Fail-closed.
    {
        auto v = J({}, {}, false);
        check(v.status == Status::Unknown && v.reason == UnknownReason::proof_missing && v.unknown == 1,
              "coverage_incomplete_is_Unknown_proof_missing");
        v = J({finding(FindingKind::surplus, true)}, {}, false, SurplusPolicy::note);
        check(v.status == Status::Unknown, "coverage_incomplete_blocks_CompleteWithNotes");
        v = J({}, {}, true, SurplusPolicy::defect, true);
        check(v.status == Status::Unknown && v.reason == UnknownReason::unsupported_ruleset && v.unknown == 1,
              "two_kings_is_Unknown_unsupported_ruleset");
        v = J({}, {branch(UnknownReason::budget_exhausted), branch(UnknownReason::verification_failed)}, false,
              SurplusPolicy::defect, true);
        check(v.status == Status::Unknown && v.reason == UnknownReason::unsupported_ruleset,
              "two_kings_reason_wins_over_other_reasons");
        v = J({}, {branch(UnknownReason::none)});
        check(v.status == Status::Unknown && v.reason == UnknownReason::proof_missing,
              "reason_none_branch_treated_as_proof_missing");
    }

    // Reason priority is fixed and independent of input order:
    // unsupported_ruleset > verification_failed > budget_exhausted > nominal_gap > proof_missing.
    {
        const UnknownReason order[] = {UnknownReason::unsupported_ruleset, UnknownReason::verification_failed,
                                       UnknownReason::budget_exhausted, UnknownReason::nominal_gap,
                                       UnknownReason::proof_missing};
        bool ok = true;
        for (size_t i = 0; i < 5; ++i) {
            for (size_t j = i; j < 5; ++j) {
                auto a = J({}, {branch(order[i]), branch(order[j])});
                auto b = J({}, {branch(order[j]), branch(order[i])});
                ok = ok && a.reason == order[i] && b.reason == order[i] && a.unknown == 2;
            }
        }
        check(ok, "reason_priority_fixed_and_order_independent");
        auto v = J({}, {branch(UnknownReason::nominal_gap), branch(UnknownReason::budget_exhausted),
                        branch(UnknownReason::proof_missing)});
        check(v.reason == UnknownReason::budget_exhausted, "reason_budget_over_nominal_gap_over_proof_missing");
    }

    // §7: budget exhaustion, two kings, R0.
    {
        auto v = J({}, {branch(UnknownReason::budget_exhausted)});
        check(v.status == Status::Unknown && !is_complete_family(v.status) &&
              v.reason == UnknownReason::budget_exhausted, "s7_budget_exhausted_is_Unknown");

        v = J({}, {}, true, SurplusPolicy::defect, true);
        check(v.status == Status::Unknown && v.reason == UnknownReason::unsupported_ruleset, "s7_two_kings_Unknown");

        // R0 (promotion_equivalent) is a note in §3 but does not hinder Complete: it is not counted
        // as a note, so the status is Complete, not CompleteWithNotes.
        for (SurplusPolicy p : POLICIES) {
            for (bool verified : {true, false}) {
                v = J({finding(FindingKind::promotion_equivalent, verified)}, {}, true, p);
                check(v.status == (verified ? Status::Complete : Status::Unknown) && v.notes == 0 &&
                      v.defects == 0 && v.unknown == (verified ? 0u : 1u),
                      std::string("s7_R0_evidence_") + to_string(p) + (verified ? "_verified" : "_unverified"));
            }
        }
        v = J({finding(FindingKind::promotion_equivalent, true), finding(FindingKind::promotion_equivalent, true),
               finding(FindingKind::surplus, true)}, {}, true, SurplusPolicy::note);
        check(v.status == Status::CompleteWithNotes && v.notes == 1, "R0_not_counted_among_notes");
        v = J({finding(FindingKind::promotion_equivalent, true)}, {}, false);
        check(v.status == Status::Unknown, "R0_does_not_override_coverage_gap");
    }

    // Evidence is required for both defects and notes; a SHA must be well formed.
    {
        for (auto kind : {FindingKind::shorter_yozume, FindingKind::same_length_surplus, FindingKind::promotion_equivalent}) {
            const auto policy = SurplusPolicy::note;
            for (bool verified : {false, true}) {
                auto f = finding(kind, verified, false);
                auto v = J({f}, {}, true, policy);
                check(v.status == Status::Unknown && v.reason == UnknownReason::proof_missing &&
                      v.defects == 0 && v.notes == 0, "missing_evidence_fails_closed");
                f.cert_sha256 = "not-a-sha";
                v = J({f}, {}, true, policy);
                check(v.status == Status::Unknown && v.reason == UnknownReason::proof_missing,
                      "malformed_sha_fails_closed");
                f.cert_sha256 = std::string(63, 'a') + 'z';
                v = J({f}, {}, true, policy);
                check(v.status == Status::Unknown && v.reason == UnknownReason::proof_missing,
                      "non_hex_sha_fails_closed");
            }
            auto v = J({finding(kind, false)}, {}, true, policy);
            check(v.status == Status::Unknown && v.reason == UnknownReason::verification_failed,
                  "unverified_evidence_fails_closed");
        }
    }

    // Coverage counts are passed through.
    {
        auto v = judge({}, {}, true, SurplusPolicy::defect, false, Coverage{12, 34});
        check(v.coverage.attacker_nodes == 12 && v.coverage.defender_nodes == 34, "coverage_counts_passed_through");
    }

    // Exhaustive property: kind (8) x verified (2) x policy (2) x unverified branch 0/1 x coverage (2) x
    // two_kings (2). Complete / CompleteWithNotes appear iff there is no verified defect, no unverified
    // item, coverage is complete and there is a single king.
    {
        size_t combos = 0;
        bool property_ok = true;
        bool incomplete_ok = true;
        bool seen_complete = false, seen_notes = false;
        std::string first_bad;
        for (FindingKind k : ALL_FINDING_KINDS) {
            for (bool verified : {false, true}) {
                for (SurplusPolicy p : POLICIES) {
                    for (bool has_branch : {false, true}) {
                        for (bool cov : {false, true}) {
                            for (bool two : {false, true}) {
                                ++combos;
                                std::vector<UnknownBranch> us;
                                if (has_branch) us.push_back(branch(UnknownReason::budget_exhausted));
                                Finding f = finding(k, verified);
                                Verdict v = J({f}, us, cov, p, two);
                                bool verified_defect = classify(k, p) == Severity::defect && verified;
                                bool unverified_defect = !verified;
                                bool expected_family = !verified_defect && !unverified_defect && !has_branch &&
                                                       cov && !two;
                                bool got_family = is_complete_family(v.status);
                                if (got_family != expected_family) {
                                    property_ok = false;
                                    if (first_bad.empty()) first_bad = std::string(to_string(k));
                                }
                                if ((v.status == Status::Incomplete) != (verified_defect && !two)) incomplete_ok = false;
                                if (v.status == Status::Unknown && v.reason == UnknownReason::none) property_ok = false;
                                if (v.status != Status::Unknown && v.reason != UnknownReason::none) property_ok = false;
                                if (v.status == Status::Complete) seen_complete = true;
                                if (v.status == Status::CompleteWithNotes) seen_notes = true;
                            }
                        }
                    }
                }
            }
        }
        check(combos == 8 * 2 * 2 * 2 * 2 * 2, "exhaustive_combo_count_256");
        check(property_ok, "exhaustive_Complete_iff_clean", first_bad);
        check(incomplete_ok, "exhaustive_Incomplete_iff_verified_defect");
        check(seen_complete && seen_notes, "exhaustive_both_Complete_forms_reachable");
    }

    std::cout << "Summary: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
    kagero_test::print_summary("test_phase4a", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
