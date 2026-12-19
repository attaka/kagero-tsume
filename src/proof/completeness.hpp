#pragma once

// Phase 4-2b-1: finding classifier and four-way verdict judge (docs/PHASE4_SPEC.md §3, §4, §6).
// Pure logic: no search, no certificate extraction, no positions. The tree walk that collects the
// findings (4-2b-2) and the kagero.completeness.v1 output come later.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace kagero::proof::completeness {

// §3. Names are the spec names.
enum class FindingKind : uint8_t {
    shorter_yozume,
    same_length_yozume,
    final_move_non_unique,
    variable_length_defence,
    better_surplus,
    surplus,
    same_length_surplus,
    promotion_equivalent
};

inline constexpr FindingKind ALL_FINDING_KINDS[] = {
    FindingKind::shorter_yozume,   FindingKind::same_length_yozume,
    FindingKind::final_move_non_unique, FindingKind::variable_length_defence,
    FindingKind::better_surplus,   FindingKind::surplus,
    FindingKind::same_length_surplus, FindingKind::promotion_equivalent};

// `--surplus-policy`: only `surplus` and `same_length_surplus` change with it.
enum class SurplusPolicy : uint8_t { defect, note };  // defect is the default

enum class Severity : uint8_t { defect, note };

// §3 table.
Severity classify(FindingKind kind, SurplusPolicy policy);

struct Finding {
    std::vector<std::string> path;  // USI moves from the root to the node holding the finding
    std::string move;               // USI move the finding is about
    FindingKind kind = FindingKind::shorter_yozume;
    std::optional<std::string> cert_sha256;  // SHA-256 of the evidence certificate, if any
    bool verified = false;  // true only when the independent verifier returned VALID on the evidence
};

// §6 `reason`. `none` is the only value for statuses other than Unknown.
enum class UnknownReason : uint8_t {
    none,
    budget_exhausted,
    nominal_gap,
    unsupported_ruleset,
    proof_missing,
    verification_failed
};

struct UnknownBranch {
    std::vector<std::string> path;
    UnknownReason reason = UnknownReason::proof_missing;  // `none` is invalid and is treated as proof_missing
};

enum class Status : uint8_t { Complete, CompleteWithNotes, Incomplete, Unknown };

// Number of nodes the tree walk examined (§6 `coverage`). Reported only; the judge does not
// derive completeness from it (that is `coverage_complete`).
struct Coverage {
    uint64_t attacker_nodes = 0;
    uint64_t defender_nodes = 0;
};

struct Verdict {
    Status status = Status::Unknown;
    UnknownReason reason = UnknownReason::proof_missing;  // none unless status == Unknown
    size_t defects = 0;   // verified defects only
    size_t notes = 0;     // notes, excluding promotion_equivalent
    size_t unknown = 0;   // unverified branches (see judge())
    Coverage coverage;
};

// Strings: FindingKind / SurplusPolicy / Severity are the §3 names, Status is the §4 name,
// UnknownReason is the §6 `reason`.
const char* to_string(FindingKind kind);
const char* to_string(SurplusPolicy policy);
const char* to_string(Severity severity);
const char* to_string(UnknownReason reason);
const char* to_string(Status status);

// D5 takes precedence: two_kings always gives Unknown / unsupported_ruleset.
// Otherwise §4 applies in order: a verified defect gives Incomplete, then any
// unverified item gives Unknown, then a verified note gives CompleteWithNotes,
// otherwise Complete. Evidence must have a 64-character hexadecimal SHA-256
// reference and be verified. Missing or malformed references give proof_missing;
// rejected evidence gives verification_failed. promotion_equivalent (R0) is
// informational after verification and is not counted as a note.
// Incomplete coverage and two_kings each add an implicit unverified item.
// This count includes these markers and is not necessarily a distinct branch count.
//
// `reason` (only for Unknown, otherwise none) is the highest-priority reason among all unverified
// branches, independent of input order. Priority, highest first:
//   unsupported_ruleset > verification_failed > budget_exhausted > nominal_gap > proof_missing
// (structural limits and rejected evidence outrank a mere shortage of budget or evidence).
// An UnknownBranch with reason none is treated as proof_missing.
Verdict judge(const std::vector<Finding>& findings,
              const std::vector<UnknownBranch>& unknown_branches,
              bool coverage_complete,
              SurplusPolicy policy,
              bool two_kings,
              Coverage coverage = {});

}  // namespace kagero::proof::completeness
