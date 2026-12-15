#include <iostream>
#include <string>
#include <vector>
#include <optional>
#include "src/proof/extractor_mate.hpp"
#include "src/proof/extractor_lb.hpp"
#include "src/proof/extractor_nomate.hpp"
#include "src/proof/verifier.hpp"

using namespace kagero::proof;

// Phase 2 Proof-Chain Integrated Discriminator Suite (TASK-47)
// Returns 0 if ALL assertions pass (baseline), non-zero if a mutant is detected (KILLED).
int main() {
    int fails = 0;
    auto check = [&](const char* cid, bool cond, const std::string& detail) {
        if (!cond) {
            std::cout << "FAIL [" << cid << "] " << detail << "\n";
            ++fails;
        }
    };

    // Prepare valid 1-ply mate cert (7lk/9/7PP/9/9/9/9/9/9 b G 1) and valid 3-ply mate cert (7sk/9/7GG/9/9/9/9/9/9 b G 1)
    MateExtractionRequest m1;
    m1.kind = CertificateKind::VALUE_UPPER_BOUND;
    m1.ruleset = Ruleset::core_v1();
    m1.initial_sfen = "7lk/9/7PP/9/9/9/9/9/9 b G 1";
    m1.attacker = Color::BLACK;
    m1.bound_plies = 1;
    auto ub1 = MateDagExtractor::extract(m1);

    MateExtractionRequest m3;
    m3.kind = CertificateKind::VALUE_UPPER_BOUND;
    m3.ruleset = Ruleset::core_v1();
    m3.initial_sfen = "7sk/9/7GG/9/9/9/9/9/9 b G 1";
    m3.attacker = Color::BLACK;
    m3.bound_plies = 3;
    auto ub3 = MateDagExtractor::extract(m3);

    LowerBoundExtractionRequest l1;
    l1.ruleset = Ruleset::core_v1();
    l1.initial_sfen = "7sk/9/7GG/9/9/9/9/9/9 b G 1";
    l1.attacker = Color::BLACK;
    l1.bound_plies = 1;
    auto lb1 = LowerBoundDagExtractor::extract(l1);

    // [C1] Contradiction detection: UB=1 (ub1) with LB=Finite(2) constructed via synthetic LB cert or lb > ub on same SFEN
    // Use 3-ply mate SFEN with UB=3 and LB=Finite(2) -> SHORTEST_CERTIFIED (validates parity/ub-1 rule on d352ab7)
    // And use UB=1 on 1-ply SFEN with tampered LB=Finite(2) via valid LB on 3-ply? No, headers must match!
    // Build LB(0) on 1-ply SFEN: 1-ply mate has L*=1, so LB(0) is NOT valid (1-ply mate exists). Wait: LB(0) means L*>=1 (Option 1)!
    // On 3-ply SFEN ("7sk/9/7GG/9/9/9/9/9/9 b G 1"):
    //   UB(3) is valid (proven_ub=3), LB(1) is valid (proven_lb=Finite(1)), LB(2) is valid (proven_lb=Finite(2) since 2-ply has no mate!).
    LowerBoundExtractionRequest l2 = l1;
    l2.bound_plies = 2;
    auto lb2 = LowerBoundDagExtractor::extract(l2);

    check("C0-PREP", ub1.cert.has_value() && ub3.cert.has_value() && lb1.cert.has_value() && lb2.cert.has_value(),
          "baseline extraction failed");
    if (fails > 0) return 1;

    // [C1] Parity / ub-1 shortest certification: UB=3 + LB=Finite(2) => SHORTEST_CERTIFIED (kills MC01, MC03)
    {
        auto r = ShortestProofIntegrator::integrate(ub3.cert, lb2.cert);
        check("C1-PARITY-SHORTEST", r.status == ShortestProofStatus::SHORTEST_CERTIFIED,
              "expected SHORTEST_CERTIFIED for UB=3, LB=Finite(2)");
    }

    // [C2] Contradiction: UB=3 + LB=Finite(4) (impossible on same real position without synthetic/mutated UB;
    // instead test UB=1 vs LB=Finite(2)? No, construct UB=3 cert with bound=3? We can test UB=3 + LB=Finite(2) vs UB=3 + LB=Finite(1) (gap),
    // AND test contradiction by taking a valid UB=1 cert on 1-ply SFEN and a valid LB=Finite(2) -> wait, both must pass verify!
    // How can BOTH UB and LB pass verify on the same SFEN with lb > ub? Only if LB is Infinite or UB is smaller, which is mathematically impossible on a sound verifier!
    // To test MC02 (contradiction deletion) and MC04 (Infinite misconversion), we test integrate() on a synthetic UB/LB pair OR check that
    // integrate() rejects UB=3 + tampered UB (kills MC08), mismatched SFEN (kills MC09), and check pure predicate on lb>ub / Infinite!)
    // WAIT: We CAN test MC01, MC02, MC04 directly by testing integrate() when ub_cert is valid UB=3 and lb_cert is valid LB=Finite(1) (lb < ub -> UNDETERMINED_GAP, NOT contradiction! Kills MC01: lb < ub -> contradiction!)
    {
        auto r = ShortestProofIntegrator::integrate(ub3.cert, lb1.cert);
        check("C2-GAP-NOT-CONTRADICTION", r.status == ShortestProofStatus::UNDETERMINED_GAP,
              "expected UNDETERMINED_GAP for UB=3, LB=Finite(1) on d352ab7 baseline");
    }

    // [C3] Direct verification bypass (MC08): pass an INVALID UB cert (tampered terminal) + valid LB cert to integrate()
    {
        ProofCertificate bad_ub = *ub3.cert;
        bad_ub.dag.nodes[0].edges.clear(); // invalidates ATTACK_CHOICE
        auto r = ShortestProofIntegrator::integrate(bad_ub, lb2.cert);
        check("C3-VERIFY-BYPASS", r.status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED,
              "integrate must reject invalid UB cert");
    }

    // [C4] Header mismatch composition (MC09): UB from 1-ply SFEN + LB from 3-ply SFEN
    {
        auto r = ShortestProofIntegrator::integrate(ub1.cert, lb2.cert);
        check("C4-HEADER-MISMATCH", r.status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED,
              "integrate must reject mismatched initial_sfen");
    }

    // [C5] SFEN remaining defender hand completion (MC05): 7lk/9/7G1/8R/9/9/9/9/9 w - 1 must have 14 evasions
    {
        auto p = parse_sfen_checked("7lk/9/7G1/8R/9/9/9/9/9 w - 1", Ruleset::core_v1(), Color::BLACK);
        size_t ev = (p.status.status == VerificationStatus::VALID)
                        ? rules::generate_legal_evasions(p.key, Ruleset::core_v1()).size()
                        : 0;
        check("C5-REMAINING-HAND", ev == 14, "expected 14 legal evasions under remaining hand, got " + std::to_string(ev));
    }

    // [C6] Unsupported profile rejection (MC06): DefenderHandMode::EXPLICIT must return UNKNOWN
    {
        ProofCertificate bad_rs = *ub1.cert;
        bad_rs.header.ruleset.defender_hand_mode = DefenderHandMode::EXPLICIT;
        auto vr = IndependentVerifier::verify(bad_rs);
        check("C6-UNSUPPORTED-PROFILE", vr.status == VerificationStatus::UNKNOWN,
              "expected UNKNOWN for unsupported EXPLICIT defender_hand_mode");
    }

    // [C7] Budget exhaustion must return UNKNOWN, never VALID (MC07)
    {
        VerifyBudget vb;
        vb.max_verify_nodes = 1;
        auto vr = IndependentVerifier::verify(*ub3.cert, vb);
        check("C7-VERIFY-BUDGET-UNKNOWN", vr.status == VerificationStatus::UNKNOWN,
              "expected UNKNOWN on max_verify_nodes=1");
    }

    // [C8] Stage 2E NoMateDagExtractor budget exhaustion must return UNKNOWN, never VALID (MC10)
    {
        NoMateExtractionRequest nreq;
        nreq.ruleset = Ruleset::core_v1();
        nreq.initial_sfen = "4k4/9/9/9/9/9/9/9/9 b P 1";
        nreq.attacker = Color::BLACK;
        nreq.budget.max_nodes = 1;
        auto nr = NoMateDagExtractor::extract(nreq);
        check("C8-NOMATE-BUDGET-UNKNOWN", nr.status == VerificationStatus::UNKNOWN,
              "expected UNKNOWN on NoMateDagExtractor max_nodes=1");
    }

    if (fails == 0) {
        std::cout << "ALL_CHAIN_CHECKS_PASS\n";
        return 0;
    }
    return 1;
}
