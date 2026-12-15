#pragma once

#include "types.hpp"

#include <optional>
#include <string>
#include <vector>

namespace kagero::proof {

struct DagEdge {
    std::string move;
    NodeId child = 0;
};

struct DagNode {
    NodeId id = 0;
    DagNodeKind kind = DagNodeKind::MATED;
    bool path_dependent = false;
    std::vector<DagEdge> edges;
    bool is_known_kind = true;
};

struct ProofDag {
    NodeId root = 0;
    std::vector<DagNode> nodes;
};

struct ProofCertificate {
    CertificateHeader header;
    ProofDag dag;
};

namespace rules {

struct UsiMove {
    bool is_drop = false;
    bool promote = false;
    uint8_t from_sq = 0; // y * 9 + x (when !is_drop)
    uint8_t to_sq = 0;   // y * 9 + x
    PieceType drop_pt = PieceType::PT_NONE;

    bool operator==(const UsiMove& o) const = default;
    auto operator<=>(const UsiMove& o) const = default;
};

std::optional<UsiMove> parse_usi_move(const std::string& s);
std::string format_usi_move(const UsiMove& m);

bool is_in_check(const ExactBoardKey& k, Color defender);
ExactBoardKey apply_move(const ExactBoardKey& k, const UsiMove& m);

// All legal general-Shogi moves (allows non-checks; used for initial_history_moves).
std::vector<UsiMove> generate_shogi_legal_moves(const ExactBoardKey& k, const Ruleset& r);

// All legal defender evasions (valid when turn == defender && is_in_check(k, defender)).
std::vector<UsiMove> generate_legal_evasions(const ExactBoardKey& k, const Ruleset& r);

// All legal attacker checks (includes uchifuzume filtering when r.uchifuzume == FORBIDDEN).
std::vector<UsiMove> generate_legal_checks(const ExactBoardKey& k, const Ruleset& r);

} // namespace rules

class IndependentVerifier {
public:
    static VerificationResult verify(
        const ProofCertificate& cert,
        const VerifyBudget& budget = VerifyBudget{},
        ProfileScope scope = ProfileScope::KAGERO_INTERNAL);
};

// Strict JSON parser for `kagero.cert.v1` enforcing CERTIFICATE_FORMAT.md §2:
// - Step 1: JSON syntax & format_version -> UNKNOWN(UNSUPPORTED_FORMAT_VERSION)
// - Step 2: Unknown fields (additionalProperties: false) -> INVALID(MALFORMED_HEADER_OR_SFEN)
//           & ruleset/profile -> UNKNOWN(UNSUPPORTED_PROFILE)
// - Step 3: Header & SFEN consistency -> INVALID(MALFORMED_HEADER_OR_SFEN)
// - Step 4: DAG node kinds -> UNKNOWN(UNSUPPORTED_PROOF_RULE) if unknown
VerificationResult parse_certificate_json(
    const std::string& json_text,
    ProofCertificate& out_cert,
    ProfileScope scope = ProfileScope::KAGERO_INTERNAL,
    const VerifyBudget& budget = VerifyBudget{});

VerificationResult verify_certificate_json(
    const std::string& json_text,
    const VerifyBudget& budget = VerifyBudget{},
    ProfileScope scope = ProfileScope::KAGERO_INTERNAL);

} // namespace kagero::proof
