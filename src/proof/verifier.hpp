// Phase 2 trial implementation (DS-01): TT-independent certificate verifier.
// TCB layer 2/3 per docs/PHASE2_TCB.md.  Does not include or call the solver/TT.
#pragma once

#include "cert_types.hpp"
#include "shogi_position.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace kagero::proof {

// Root position = initial_sfen after replaying initial_history_moves.
struct DerivedRoot {
    Position position;
    std::vector<ExactBoardKey> prefix_keys; // Q0 .. Q_{r-1}
    ExactBoardKey root_key;
};

bool derive_root_position(const CertificateHeader& header, DerivedRoot& out, std::string& err);

VerificationResult verify_certificate(const Certificate& certificate, const VerifyBudget& budget);

} // namespace kagero::proof
