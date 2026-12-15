// Phase 2 trial implementation (DS-01): strict kagero.cert.v1 JSON codec.
// Evaluation order (CERTIFICATE_FORMAT.md §2):
//   (1) JSON syntax / format_version
//   (2) unknown fields / profile / ruleset
//   (3) header syntax, SFEN, claim_scope, bound_plies, initial history
//   (4) DAG payload syntax (unknown proof rules -> UNKNOWN)
#pragma once

#include "cert_types.hpp"

#include <optional>
#include <string>

namespace kagero::proof {

struct CertificateParseResult {
    std::optional<Certificate> certificate; // set iff parse succeeded
    VerificationResult error;               // meaningful iff !certificate
};

CertificateParseResult parse_certificate_json(const std::string& text);
std::string serialize_certificate_json(const Certificate& certificate);
bool certificate_equal(const Certificate& a, const Certificate& b);

} // namespace kagero::proof
