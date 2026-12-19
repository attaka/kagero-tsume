#pragma once

// Phase 4-3: kagero.completeness.v1 certificate serialization, strict JSON parsing,
// and Zero-Trust independent verification (docs/PHASE4_SPEC.md §2, §3, §4, §5, §6).
//
// Design:
// - `kagero.completeness.v1` is emitted as a standalone file (never modifies kagero.bundle.v1
//   or kagero.cert.v2).
// - All referenced `kagero.cert.v2` canonical JSON strings are deduplicated in top-level `proofs`
//   keyed by lowercase 64-hex SHA-256, so any third party can extract `proofs[sha]` and run
//   `--verify-cert` directly on it.
// - Each node/branch evaluation is stored in `evaluations` (keyed by SHA-256 of its canonical
//   dehydrated bundle JSON), referencing certificates in `proofs` by SHA-256.
// - `verify_completeness()` never initializes TT or DfPnSolver. It verifies all proof hashes,
//   hydrates and independently verifies every evaluation bundle via `nominal::verify_bundle()`,
//   re-runs the §2 solution-tree walk strictly against those verified evaluations, re-derives
//   every finding, unknown branch, coverage counter, and four-way verdict, and rejects any
//   mismatch as INVALID (and any budget/version/profile limit as UNKNOWN).

#include "completeness.hpp"
#include "completeness_walk.hpp"
#include "nominal.hpp"
#include "types.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace kagero::proof::completeness {

inline constexpr const char* COMPLETENESS_FORMAT_V1 = "kagero.completeness.v1";

struct CompletenessCertificate {
    std::string root_sfen;
    Color attacker = Color::BLACK;
    Ruleset ruleset = Ruleset::core_v1();
    SurplusPolicy surplus_policy = SurplusPolicy::defect;
    std::vector<std::string> main_pv;

    // Claimed summary (never trusted by verify_completeness; must match re-derivation).
    Verdict verdict;
    bool coverage_complete = false;
    bool two_kings = false;
    std::vector<Finding> findings;
    std::vector<UnknownBranch> unknown_branches;

    // Content-addressed dehydrated NominalBundles: sha256(canonical eval JSON) -> bundle (proofs empty).
    std::map<std::string, nominal::NominalBundle> evaluations;
    // Content-addressed canonical kagero.cert.v2 JSONs: sha256(cert JSON) -> cert JSON.
    std::map<std::string, std::string> proofs;
};

struct CompletenessVerification {
    VerificationResult overall;
    Verdict verdict;
    bool coverage_complete = false;
    bool two_kings = false;
    std::vector<Finding> findings;
    std::vector<UnknownBranch> unknown_branches;
    uint64_t bundles_verified = 0;
    uint64_t proofs_verified = 0;
};

// Builds a kagero.completeness.v1 certificate from a WalkRequest and its WalkResult.
CompletenessCertificate build_completeness_certificate(const WalkRequest& req,
                                                       const WalkResult& walk_result,
                                                       SurplusPolicy policy);

// Deterministic canonical JSON serialization for kagero.completeness.v1.
std::string completeness_to_json(const CompletenessCertificate& cert);

// Strict, budgeted JSON parser for kagero.completeness.v1.
// Rejects unknown/duplicate keys and malformed fields with INVALID(MALFORMED_HEADER_OR_SFEN),
// unsupported format_version with UNKNOWN(UNSUPPORTED_FORMAT_VERSION),
// unsupported ruleset/profile with UNKNOWN(UNSUPPORTED_PROFILE),
// and budget exhaustion with UNKNOWN(VERIFY_*_LIMIT).
VerificationResult parse_completeness_json(const std::string& text,
                                           CompletenessCertificate& out,
                                           const VerifyBudget& budget = VerifyBudget{});

// Independent Zero-Trust verifier for kagero.completeness.v1 (no TT, no DfPnSolver).
CompletenessVerification verify_completeness(const CompletenessCertificate& cert,
                                             const VerifyBudget& budget = VerifyBudget{},
                                             ProfileScope scope = ProfileScope::KAGERO_INTERNAL);

}  // namespace kagero::proof::completeness
