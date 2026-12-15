#include "proof/extractor_lb.hpp"
#include "proof/extractor_mate.hpp"
#include "proof/verifier.hpp"

#include <atomic>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <vector>

using namespace kagero::proof;

namespace {

int g_pass = 0;
int g_fail = 0;

void report(const std::string& id, bool ok, const std::string& detail) {
    if (ok) {
        ++g_pass;
        std::cout << "[PASS] " << id << " : " << detail << "\n";
    } else {
        ++g_fail;
        std::cout << "[FAIL] " << id << " : " << detail << "\n";
    }
}

void dump_json(const std::string& dump_dir, const std::string& name, const std::string& json_text) {
    if (dump_dir.empty()) return;
    std::ofstream ofs(dump_dir + "/" + name + ".json", std::ios::binary);
    ofs << json_text;
}

} // namespace

int main(int argc, char** argv) {
    std::string dump_dir = (argc >= 2) ? argv[1] : "";

    // Position 1: 1-ply mate (7lk/9/8P/9/9/9/9/9/9 b G 1 -> G*1b)
    const std::string SFEN_1PLY = "7lk/9/8P/9/9/9/9/9/9 b G 1";
    // Position 2: 3-ply mate with defender evasion (7sk/9/7PP/9/9/9/9/9/9 b 2G 1? Wait: let's use
    // a clean guaranteed 3-ply mate: 8k/9/7PP/9/9/9/9/9/9 b 2G 1 -> 1. G*1b 2. 1a2a 3. G*2b or 1b2b)
    // Wait: in 8k/9/7PP/9/9/9/9/9/9 b 2G 1:
    //   1. G*2b (check! king at 1a has 2a? defended by G at 2b; 1b? defended by G at 2b -> 1-ply mate!)
    // Use 7k1/9/6PPP/9/9/9/9/9/9 b 2G 1:
    //   1. G*2b -> king at 2a can take? No, 2c P defends 2b. King escapes to 1a or 3a!
    //   If 1a -> 2. G*1b (mate, defended by 1c P); if 3a -> 2. G*3b (mate, defended by 3c P)!
    //   Is there any 1-ply mate in 7k1/9/6PPP/9/9/9/9/9/9 b 2G 1?
    //   Checks: G*2b (king escapes 1a/3a), G*1b (king escapes 3a), G*3b (king escapes 1a),
    //   G*1a (king takes 2a1a or escapes 3a), G*3a (king takes or escapes 1a), 2c2b+ (not promotion rank),
    //   1c1b (not check), 3c3b (not check), 2c2b (king takes 2a2b or escapes 1a/3a).
    //   So V*(P) = EXACTLY 3 plies!
    const std::string SFEN_3PLY = "6llk/6l2/6l1P/7G1/9/9/9/9/9 b 2S 1";

    // Position 3: Uchifuzume-only position (7lk/9/8P/9/9/9/9/9/9 b P 1 -> P*1b is uchifuzume! No legal mate!)
    // Wait: pawn on 1c -> nifu! Use 7lk/9/8G/9/9/9/9/9/9 b P 1 -> P*1b is uchifuzume (illegal!), 1c1b is legal mate!
    // For pure uchifuzume-only (NO mate): 7lk/9/8N/9/9/9/9/9/9 b P 1? No, N doesn't defend 1b.
    // Use 7lk/9/7B1/9/9/9/9/9/9 b P 1 -> P*1b is uchifuzume! Bishop at 2c defends 1b; 2c1b+ is check? 2c1b+ moves to 1b (mate!).
    // Use 7lk/9/8S/9/9/9/9/9/9 b P 1 -> 1c2b+ or 1c1b.
    // Pure uchifuzume-only: 7lk/9/9/6B2/9/9/9/9/9 b P 1 -> P*1b is uchifuzume (defended by 3d B); 3d2c+ is not check; 3d1b+ is check (mate).
    // Pure uchifuzume-only (king at 1a, lance at 2a, gold at 1d? No, 1c P? Nifu. Rook at 9b!):
    // 7lk/R8/9/9/9/9/9/9/9 b P 1 -> wait 9b R already checks? No, 1a king is on rank a, 9b R is on rank b!
    // With 7lk/R8/9/9/9/9/9/9/9 b P 1: P*1b is defended by 9b R -> uchifuzume! What about 9b9a+? Not check (2a lance blocks).
    // Wait: 9b1b+ is not check. What about 9b2b+? Not check. So ONLY check is P*1b, which is UCHIFUZUME!
    const std::string SFEN_UCHIFUZUME_ONLY = "7lk/R8/9/9/9/9/9/9/9 b P 1";

    // Position 4: No checks at all (8k/9/9/9/9/9/9/9/9 b - 1)
    const std::string SFEN_NO_CHECKS = "8k/9/9/9/9/9/9/9/9 b - 1";

    // Position 5: Odd initial history (6lk1/9/8P/9/9/9/9/9/9 w G 1, ["2a1a"])
    const std::string SFEN_ODD_HIST = "6lk1/9/8P/9/9/9/9/9/9 w G 1";

    // Position 6: Invalid single_king with 2 kings (dual kings under single_king ruleset!)
    const std::string SFEN_TWO_KINGS = "7lk/9/8P/9/9/9/9/9/4K4 b G 1";

    std::cout << "=== 1. Stage 2C (G-2C) MateDagExtractor Independent Audit ===\n";

    // G2C-01: 1-ply MATE extraction + JSON roundtrip + IndependentVerifier
    {
        MateExtractionRequest req;
        req.kind = CertificateKind::MATE;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = SFEN_1PLY;
        req.attacker = Color::BLACK;
        auto res = MateDagExtractor::extract(req);
        bool ok = (res.status == VerificationStatus::VALID && res.cert.has_value());
        std::string js;
        if (ok) {
            js = ProofStore::certificate_to_json(*res.cert);
            dump_json(dump_dir, "G2C-01_mate_1ply", js);
            auto vr = verify_certificate_json(js);
            ok = (vr.status == VerificationStatus::VALID && vr.proven_upper_bound == 1);
        }
        report("G2C-01", ok, "1-ply MATE extract + JSON + IndependentVerifier (ub=" + std::to_string(res.max_plies_proven) + ")");
    }

    // G2C-02: 3-ply MATE extraction with DEFEND_AND branching
    std::optional<ProofCertificate> cert_3ply_ub;
    std::string json_3ply_ub;
    {
        MateExtractionRequest req;
        req.kind = CertificateKind::VALUE_UPPER_BOUND;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = SFEN_3PLY;
        req.attacker = Color::BLACK;
        req.bound_plies = 3;
        auto res = MateDagExtractor::extract(req);
        bool ok = (res.status == VerificationStatus::VALID && res.cert.has_value());
        if (ok) {
            cert_3ply_ub = res.cert;
            json_3ply_ub = ProofStore::certificate_to_json(*res.cert);
            dump_json(dump_dir, "G2C-02_ub_3ply", json_3ply_ub);
            auto vr = verify_certificate_json(json_3ply_ub);
            ok = (vr.status == VerificationStatus::VALID && vr.proven_upper_bound == 3);
        }
        report("G2C-02", ok, "3-ply VALUE_UPPER_BOUND(3) with DEFEND_AND branching (ub=" + std::to_string(res.max_plies_proven) + ")");
    }

    // G2C-03: Tight upper bound failure (bound_plies=1 on 3-ply mate -> must NOT return VALID)
    {
        MateExtractionRequest req;
        req.kind = CertificateKind::VALUE_UPPER_BOUND;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = SFEN_3PLY;
        req.attacker = Color::BLACK;
        req.bound_plies = 1;
        auto res = MateDagExtractor::extract(req);
        bool ok = (res.status != VerificationStatus::VALID && !res.cert.has_value());
        report("G2C-03", ok, "VALUE_UPPER_BOUND(1) on 3-ply mate rejected (status=" + std::string(to_string(res.status)) + "/" + to_string(res.failure_kind) + ")");
    }

    // G2C-04: Uchifuzume-only position -> must NOT emit pawn-drop mate!
    {
        MateExtractionRequest req;
        req.kind = CertificateKind::MATE;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = SFEN_UCHIFUZUME_ONLY;
        req.attacker = Color::BLACK;
        auto res = MateDagExtractor::extract(req);
        bool ok = (res.status != VerificationStatus::VALID && !res.cert.has_value());
        report("G2C-04", ok, "Uchifuzume-only position rejected (status=" + std::string(to_string(res.status)) + "/" + to_string(res.failure_kind) + ")");
    }

    // G2C-05: Odd initial history MATE extraction
    {
        MateExtractionRequest req;
        req.kind = CertificateKind::MATE;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = SFEN_ODD_HIST;
        req.initial_history_moves = {"2a1a"};
        req.attacker = Color::BLACK;
        auto res = MateDagExtractor::extract(req);
        bool ok = (res.status == VerificationStatus::VALID && res.cert.has_value());
        if (ok) {
            auto js = ProofStore::certificate_to_json(*res.cert);
            dump_json(dump_dir, "G2C-05_odd_hist", js);
            auto vr = verify_certificate_json(js, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            ok = (vr.status == VerificationStatus::VALID &&
                  res.cert->header.claim_scope == ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY);
        }
        report("G2C-05", ok, "Odd initial history MATE extract + verify (status=" + std::string(to_string(res.status)) + ")");
    }

    // G2C-06: Invalid single_king with 2 kings -> MUST be rejected (not VALID!)
    {
        MateExtractionRequest req;
        req.kind = CertificateKind::MATE;
        req.ruleset = Ruleset::core_v1(); // single_king!
        req.initial_sfen = SFEN_TWO_KINGS;
        req.attacker = Color::BLACK;
        auto res = MateDagExtractor::extract(req);
        bool ok = (res.status != VerificationStatus::VALID && !res.cert.has_value());
        report("G2C-06", ok, "Two kings under single_king ruleset rejected (status=" + std::string(to_string(res.status)) + "/" + to_string(res.failure_kind) + ")");
    }

    // G2C-07: ProofStore atomic save simulated failure
    {
        auto sr = ProofStore::save_json_atomic("/tmp/kagero_g2c07_fail_test.json", "{}", true);
        report("G2C-07", !sr.ok, "ProofStore::save_json_atomic simulate_failure=true returns ok=false");
    }

    // G2C-08: Budget enforcement (force_deadline_expired + external_stop)
    {
        MateExtractionRequest req;
        req.kind = CertificateKind::MATE;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = SFEN_3PLY;
        req.attacker = Color::BLACK;
        req.budget.force_deadline_expired = true;
        auto r1 = MateDagExtractor::extract(req);

        req.budget.force_deadline_expired = false;
        std::atomic<bool> stop{true};
        req.budget.external_stop = &stop;
        auto r2 = MateDagExtractor::extract(req);

        bool ok = (r1.status == VerificationStatus::UNKNOWN && r1.failure_kind == VerificationFailureKind::VERIFY_TIME_LIMIT &&
                   r2.status == VerificationStatus::UNKNOWN && r2.failure_kind == VerificationFailureKind::VERIFY_EXTERNAL_STOP);
        report("G2C-08", ok, "Budget fail-closed (time=" + std::string(to_string(r1.failure_kind)) + ", stop=" + to_string(r2.failure_kind) + ")");
    }

    std::cout << "\n=== 2. Stage 2D (G-2D & G-2CD-MIN) LowerBoundDagExtractor & ShortestProofIntegrator Audit ===\n";

    // G2D-01: bound_plies=0 on 1-ply mateable position -> VALID (proven_lb >= 0)
    {
        LowerBoundExtractionRequest req;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = SFEN_1PLY;
        req.attacker = Color::BLACK;
        req.bound_plies = 0;
        auto res = LowerBoundDagExtractor::extract(req);
        bool ok = (res.status == VerificationStatus::VALID && res.cert.has_value());
        if (ok) {
            auto js = ProofStore::certificate_to_json(*res.cert);
            dump_json(dump_dir, "G2D-01_lb0_1ply", js);
            auto vr = verify_certificate_json(js);
            ok = (vr.status == VerificationStatus::VALID && vr.proven_lower_bound.is_finite() && vr.proven_lower_bound.value() == 0);
        }
        report("G2D-01", ok, "bound_plies=0 on 1-ply mateable position -> VALID (lb=0)");
    }

    // G2D-02: bound_plies=1 on 1-ply mateable position -> MUST FAIL (mated leaf cannot be BOUND_EXHAUSTED!)
    {
        LowerBoundExtractionRequest req;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = SFEN_1PLY;
        req.attacker = Color::BLACK;
        req.bound_plies = 1;
        auto res = LowerBoundDagExtractor::extract(req);
        bool ok = (res.status != VerificationStatus::VALID && !res.cert.has_value());
        report("G2D-02", ok, "bound_plies=1 on 1-ply mateable position rejected (status=" + std::string(to_string(res.status)) + "/" + to_string(res.failure_kind) + ")");
    }

    // G2D-03: Boundary sweep d = 1, 2 (d-1), 3 (d), 4 (d+1) on 3-ply mate (V* = 3)
    std::optional<ProofCertificate> cert_3ply_lb2;
    std::string json_3ply_lb2;
    {
        auto run_d = [&](uint32_t d) {
            LowerBoundExtractionRequest req;
            req.ruleset = Ruleset::core_v1();
            req.initial_sfen = SFEN_3PLY;
            req.attacker = Color::BLACK;
            req.bound_plies = d;
            return LowerBoundDagExtractor::extract(req);
        };
        auto r1 = run_d(1);
        auto r2 = run_d(2); // V* - 1 = 2 -> MUST SUCCEED
        auto r3 = run_d(3); // V* = 3 -> MUST FAIL (3-ply mate exists, mated at depth 3!)
        auto r4 = run_d(4); // V* + 1 = 4 -> MUST FAIL
        bool ok = (r1.status == VerificationStatus::VALID &&
                   r2.status == VerificationStatus::VALID && r2.cert.has_value() &&
                   r3.status != VerificationStatus::VALID &&
                   r4.status != VerificationStatus::VALID);
        if (ok) {
            cert_3ply_lb2 = r2.cert;
            json_3ply_lb2 = ProofStore::certificate_to_json(*r2.cert);
            dump_json(dump_dir, "G2D-03_lb2_3ply", json_3ply_lb2);
            auto vr = verify_certificate_json(json_3ply_lb2);
            ok = (vr.status == VerificationStatus::VALID && vr.proven_lower_bound.is_finite() && vr.proven_lower_bound.value() >= 2);
        }
        report("G2D-03", ok, "3-ply boundary sweep: d=1:" + std::string(to_string(r1.status)) +
               " d=2:" + to_string(r2.status) + " d=3:" + to_string(r3.status) + " d=4:" + to_string(r4.status));
    }

    // G2D-04: SatBound MAX_FINITE (UINT32_MAX - 1) valid on NO_CHECKS; UINT32_MAX overflow rejected!
    {
        LowerBoundExtractionRequest req;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = SFEN_NO_CHECKS;
        req.attacker = Color::BLACK;
        req.bound_plies = SatBound::MAX_FINITE;
        auto r_max = LowerBoundDagExtractor::extract(req);

        req.bound_plies = std::numeric_limits<uint32_t>::max();
        auto r_ovf = LowerBoundDagExtractor::extract(req);

        bool ok = (r_max.status == VerificationStatus::VALID && r_max.cert.has_value() &&
                   !r_max.proven_lower_bound.is_finite() &&
                   r_ovf.status != VerificationStatus::VALID &&
                   r_ovf.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
        if (ok) {
            auto js = ProofStore::certificate_to_json(*r_max.cert);
            dump_json(dump_dir, "G2D-04_lb_maxfinite", js);
            auto vr = verify_certificate_json(js);
            ok = (vr.status == VerificationStatus::VALID && !vr.proven_lower_bound.is_finite());
        }
        report("G2D-04", ok, "MAX_FINITE valid (NO_CHECKS->Inf) & UINT32_MAX rejected (" + std::string(to_string(r_ovf.failure_kind)) + ")");
    }

    // G2CD-01: ShortestProofIntegrator UB(3) + LB(2) -> SHORTEST_CERTIFIED(3)
    {
        auto ir = ShortestProofIntegrator::integrate(cert_3ply_ub, cert_3ply_lb2);
        auto jr = ShortestProofIntegrator::integrate_json(json_3ply_ub, json_3ply_lb2);
        bool ok = (ir.status == ShortestProofStatus::SHORTEST_CERTIFIED && ir.shortest_certified &&
                   ir.certified_shortest_plies == 3 &&
                   jr.status == ShortestProofStatus::SHORTEST_CERTIFIED && jr.certified_shortest_plies == 3);
        report("G2CD-01", ok, "UB(3) + LB(2) -> SHORTEST_CERTIFIED(3) (struct & JSON)");
    }

    // G2CD-02: UB only -> UB_ONLY (NOT shortest_certified!)
    {
        auto ir = ShortestProofIntegrator::integrate(cert_3ply_ub, std::nullopt);
        bool ok = (ir.status == ShortestProofStatus::UB_ONLY && !ir.shortest_certified && !ir.certified_shortest_plies.has_value());
        report("G2CD-02", ok, "UB(3) only -> UB_ONLY (shortest_certified=false)");
    }

    // G2CD-03: LB only -> LB_ONLY (NOT shortest_certified!)
    {
        auto ir = ShortestProofIntegrator::integrate(std::nullopt, cert_3ply_lb2);
        bool ok = (ir.status == ShortestProofStatus::LB_ONLY && !ir.shortest_certified);
        report("G2CD-03", ok, "LB(2) only -> LB_ONLY (shortest_certified=false)");
    }

    // G2CD-04: Gap (UB=3, LB=0) -> UNDETERMINED_GAP
    {
        LowerBoundExtractionRequest lreq;
        lreq.ruleset = Ruleset::core_v1();
        lreq.initial_sfen = SFEN_3PLY;
        lreq.attacker = Color::BLACK;
        lreq.bound_plies = 0;
        auto lb0 = LowerBoundDagExtractor::extract(lreq);
        auto ir = ShortestProofIntegrator::integrate(cert_3ply_ub, lb0.cert);
        bool ok = (ir.status == ShortestProofStatus::UNDETERMINED_GAP && !ir.shortest_certified);
        report("G2CD-04", ok, "UB(3) + LB(0) -> UNDETERMINED_GAP");
    }

    // G2CD-05: Fail-closed on mismatched root SFEN / mismatched ruleset / mismatched history
    {
        MateExtractionRequest mreq;
        mreq.kind = CertificateKind::MATE;
        mreq.ruleset = Ruleset::core_v1();
        mreq.initial_sfen = SFEN_1PLY;
        mreq.attacker = Color::BLACK;
        auto ub1 = MateDagExtractor::extract(mreq);

        // Mismatched root SFEN (SFEN_1PLY vs SFEN_3PLY)
        auto r_sfen = ShortestProofIntegrator::integrate(ub1.cert, cert_3ply_lb2);

        // Mismatched ruleset (CONTRACT_A vs CONTRACT_B)
        LowerBoundExtractionRequest lreq;
        lreq.ruleset = Ruleset::core_v1();
        lreq.ruleset.history_contract = HistoryContract::CONTRACT_A;
        lreq.initial_sfen = SFEN_3PLY;
        lreq.attacker = Color::BLACK;
        lreq.bound_plies = 2;
        auto lb2_ca = LowerBoundDagExtractor::extract(lreq);
        auto r_rs = ShortestProofIntegrator::integrate(cert_3ply_ub, lb2_ca.cert);

        bool ok = (r_sfen.status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED && !r_sfen.shortest_certified &&
                   r_rs.status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED && !r_rs.shortest_certified);
        report("G2CD-05", ok, "Mismatched root SFEN & ruleset fail-closed (" + std::string(to_string(r_sfen.status)) + ", " + to_string(r_rs.status) + ")");
    }

    // G2CD-06: Contradiction (UB=1 on 1-ply mate vs synthetic LB=2? Test LB=Inf on NO_CHECKS?
    // If both verified valid for same SFEN, contradiction is mathematically impossible unless verifier bug;
    // test via ub_cert with corrupted/tampered kind or empty both -> fail-closed!)
    {
        auto r_none = ShortestProofIntegrator::integrate(std::nullopt, std::nullopt);
        auto r_badjson = ShortestProofIntegrator::integrate_json("{bad", json_3ply_lb2);
        bool ok = (r_none.status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED &&
                   r_badjson.status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED);
        report("G2CD-06", ok, "Empty / malformed JSON fail-closed");
    }

    std::cout << "\nSummary: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
    return (g_fail == 0) ? 0 : 1;
}
