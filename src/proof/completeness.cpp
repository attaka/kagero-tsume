#include "proof/completeness.hpp"

namespace kagero::proof::completeness {

Severity classify(FindingKind kind, SurplusPolicy policy) {
    switch (kind) {
        case FindingKind::shorter_yozume:
        case FindingKind::same_length_yozume:
        case FindingKind::final_move_non_unique:
        case FindingKind::variable_length_defence:
        case FindingKind::better_surplus:
            return Severity::defect;
        case FindingKind::surplus:
        case FindingKind::same_length_surplus:
            return policy == SurplusPolicy::note ? Severity::note : Severity::defect;
        case FindingKind::promotion_equivalent:
            return Severity::note;
    }
    return Severity::defect;  // unreachable; fail toward the stricter classification
}

const char* to_string(FindingKind kind) {
    switch (kind) {
        case FindingKind::shorter_yozume: return "shorter_yozume";
        case FindingKind::same_length_yozume: return "same_length_yozume";
        case FindingKind::final_move_non_unique: return "final_move_non_unique";
        case FindingKind::variable_length_defence: return "variable_length_defence";
        case FindingKind::better_surplus: return "better_surplus";
        case FindingKind::surplus: return "surplus";
        case FindingKind::same_length_surplus: return "same_length_surplus";
        case FindingKind::promotion_equivalent: return "promotion_equivalent";
    }
    return "unknown";
}

const char* to_string(SurplusPolicy policy) {
    return policy == SurplusPolicy::note ? "note" : "defect";
}

const char* to_string(Severity severity) {
    return severity == Severity::note ? "note" : "defect";
}

const char* to_string(UnknownReason reason) {
    switch (reason) {
        case UnknownReason::none: return "none";
        case UnknownReason::budget_exhausted: return "budget_exhausted";
        case UnknownReason::nominal_gap: return "nominal_gap";
        case UnknownReason::unsupported_ruleset: return "unsupported_ruleset";
        case UnknownReason::proof_missing: return "proof_missing";
        case UnknownReason::verification_failed: return "verification_failed";
    }
    return "unknown";
}

const char* to_string(Status status) {
    switch (status) {
        case Status::Complete: return "Complete";
        case Status::CompleteWithNotes: return "CompleteWithNotes";
        case Status::Incomplete: return "Incomplete";
        case Status::Unknown: return "Unknown";
    }
    return "Unknown";
}

namespace {

// Lower rank = higher priority (see the comment on judge()).
int reason_rank(UnknownReason r) {
    switch (r) {
        case UnknownReason::unsupported_ruleset: return 0;
        case UnknownReason::verification_failed: return 1;
        case UnknownReason::budget_exhausted: return 2;
        case UnknownReason::nominal_gap: return 3;
        case UnknownReason::proof_missing: return 4;
        case UnknownReason::none: return 4;  // invalid input: same as proof_missing
    }
    return 4;
}

UnknownReason normalise(UnknownReason r) {
    return r == UnknownReason::none ? UnknownReason::proof_missing : r;
}

}  // namespace

Verdict judge(const std::vector<Finding>& findings,
              const std::vector<UnknownBranch>& unknown_branches,
              bool coverage_complete,
              SurplusPolicy policy,
              bool two_kings,
              Coverage coverage) {
    Verdict v;
    v.coverage = coverage;

    bool have_reason = false;
    UnknownReason best = UnknownReason::proof_missing;
    auto add_unknown = [&](UnknownReason r) {
        r = normalise(r);
        ++v.unknown;
        if (!have_reason || reason_rank(r) < reason_rank(best)) best = r;
        have_reason = true;
    };

    for (const auto& f : findings) {
        const bool valid_sha = f.cert_sha256 && f.cert_sha256->size() == 64 &&
            f.cert_sha256->find_first_not_of("0123456789abcdefABCDEF") == std::string::npos;
        if (!valid_sha) {
            add_unknown(UnknownReason::proof_missing);
        } else if (!f.verified) {
            add_unknown(UnknownReason::verification_failed);
        } else if (f.kind == FindingKind::promotion_equivalent) {
            continue;  // Verified R0 findings are informational.
        } else if (classify(f.kind, policy) == Severity::defect) {
            ++v.defects;
        } else {
            ++v.notes;
        }
    }
    for (const auto& b : unknown_branches) add_unknown(b.reason);
    if (!coverage_complete) add_unknown(UnknownReason::proof_missing);
    if (two_kings) add_unknown(UnknownReason::unsupported_ruleset);

    if (two_kings) {
        v.status = Status::Unknown;
        v.reason = UnknownReason::unsupported_ruleset;
    } else if (v.defects > 0) {
        v.status = Status::Incomplete;
        v.reason = UnknownReason::none;
    } else if (v.unknown > 0) {
        v.status = Status::Unknown;
        v.reason = best;
    } else if (v.notes > 0) {
        v.status = Status::CompleteWithNotes;
        v.reason = UnknownReason::none;
    } else {
        v.status = Status::Complete;
        v.reason = UnknownReason::none;
    }
    return v;
}

}  // namespace kagero::proof::completeness
