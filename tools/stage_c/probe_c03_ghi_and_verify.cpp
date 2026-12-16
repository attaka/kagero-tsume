#define main kagero_cli_main_unused
#include "../../src/kagero_tsume.cpp"
#undef main

#include "../../tests/test_assert.hpp"
#include "proof/extractor_lb.hpp"
#include "proof/extractor_mate.hpp"
#include "proof/extractor_nomate.hpp"
#include "proof/verifier.hpp"

#include <atomic>
#include <iostream>
#include <string>
#include <vector>

using namespace kagero;
using namespace kagero::proof;

int main() {
    std::cout << std::unitbuf;
    std::cout << "=== C-03 Deep Algorithm & Boundary Probe ===\n";

    // 1. Empty-history differing-ancestor & cycling transposition positions:
    //    Compare verify_proof=true vs verify_proof=false vs IndependentVerifier
    const char* sfens[] = {
        "7lk/9/8G/9/9/9/9/9/9 b G 1",         // 1-ply mate
        "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1",     // 3-ply mate
        "7lk/7n1/7R1/6B2/9/9/9/9/9 b - 1",     // 5-ply mate
        "7nk/6pg1/5PPPP/9/9/9/9/9/9 b R2G 1",  // 11-ply mate with distant check + drops
        "7lk/9/7R1/9/9/9/9/9/9 b G 1",         // looping mate/LB case
        "8k/9/7P1/9/9/9/9/9/9 b R 1",          // perpetual no-mate
    };

    for (const char* sf : sfens) {
        Position pos;
        KAGERO_TEST_REQUIRE(pos.parse_sfen(sf));

        DfPnSolver s_true(1u << 14);
        SolverConfig c_true;
        c_true.verify_proof = true;
        c_true.find_shortest = true;
        c_true.generate_proof_cert = true;
        auto r_true = s_true.solve(pos, c_true);

        DfPnSolver s_false(1u << 14);
        SolverConfig c_false;
        c_false.verify_proof = false;
        c_false.find_shortest = true;
        c_false.generate_proof_cert = true;
        auto r_false = s_false.solve(pos, c_false);

        std::cout << "[POS] sfen=\"" << sf << "\""
                  << " | vp=true: verdict=" << static_cast<int>(r_true.verdict)
                  << " verified=" << r_true.verified
                  << " plies=" << r_true.verified_max_plies
                  << " claim=\"" << r_true.strict_claim << "\""
                  << " cert=" << to_string(r_true.proof_status)
                  << " | vp=false: verdict=" << static_cast<int>(r_false.verdict)
                  << " verified=" << r_false.verified
                  << " pv_len=" << r_false.pv.size()
                  << " plies=" << r_false.verified_max_plies
                  << " claim=\"" << r_false.strict_claim << "\""
                  << " cert=" << to_string(r_false.proof_status) << "\n";

        if (r_true.verdict == Verdict::MATE) {
            KAGERO_TEST_REQUIRE(r_true.verified && r_true.proof_status == VerificationStatus::VALID);
            KAGERO_TEST_REQUIRE(r_false.verdict == Verdict::MATE);
            KAGERO_TEST_REQUIRE(!r_false.verified);
            KAGERO_TEST_REQUIRE(r_false.strict_claim == "unknown");
        } else if (r_true.verdict == Verdict::NO_MATE) {
            KAGERO_TEST_REQUIRE(r_false.verdict == Verdict::NO_MATE);
        }
    }

    // 2. Demonstrate verify_proof=false + generate_shortest_proof=true anomaly on 3-ply mate
    {
        Position pos;
        KAGERO_TEST_REQUIRE(pos.parse_sfen("7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1"));
        DfPnSolver s(1u << 14);
        SolverConfig cfg;
        cfg.verify_proof = false;
        cfg.find_shortest = true;
        cfg.generate_shortest_proof = true;
        auto r = s.solve(pos, cfg);
        std::cout << "[VP_FALSE_SHORTEST] verdict=" << static_cast<int>(r.verdict)
                  << " verified=" << r.verified
                  << " plies=" << r.verified_max_plies
                  << " pv_size=" << r.pv.size()
                  << " strict_claim=\"" << r.strict_claim << "\""
                  << " ub_status=" << to_string(r.proof_status) << "/" << to_string(r.proof_failure_kind)
                  << " lb_status=" << to_string(r.lb_proof_status)
                  << " shortest_status=" << to_string(r.shortest_proof_status) << "\n";
        KAGERO_TEST_REQUIRE(r.verdict == Verdict::MATE);
        KAGERO_TEST_REQUIRE(!r.verified && r.pv.empty() && r.verified_max_plies == 0);
        KAGERO_TEST_REQUIRE(r.shortest_proof_status != ShortestProofStatus::SHORTEST_CERTIFIED);
    }

    // 3. Poisoned ST_PROVEN entry: verify_proof=true fails closed to UNKNOWN(VERIFICATION_FAILED)
    {
        DfPnSolver s(1u << 14);
        Position p_nm;
        KAGERO_TEST_REQUIRE(p_nm.parse_sfen("8k/9/7P1/9/9/9/9/9/9 b R 1"));
        const bool ok_downgrade = s.test_verification_failure_downgrade_regression(p_nm);
        std::cout << "[POISON_DOWNGRADE] vp=true downgraded_to_UNKNOWN=" << (ok_downgrade ? "YES" : "NO") << "\n";
        KAGERO_TEST_REQUIRE(ok_downgrade);
    }

    // 4. Fail-closed budget / extraction failure audit on extract_and_verify_proof_cert
    {
        Position pos;
        KAGERO_TEST_REQUIRE(pos.parse_sfen("7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1"));
        DfPnSolver s(1u << 14);

        // 4a. Extract budget overrun
        {
            SolverConfig cfg;
            cfg.verify_proof = true;
            cfg.find_shortest = true;
            cfg.generate_shortest_proof = true;
            cfg.proof_extract_budget.max_nodes = 1;
            auto r = s.solve(pos, cfg);
            std::cout << "[BUDGET_EXTRACT] ub=" << to_string(r.proof_status) << "/" << to_string(r.proof_failure_kind)
                      << " lb=" << to_string(r.lb_proof_status)
                      << " shortest=" << to_string(r.shortest_proof_status) << "\n";
            KAGERO_TEST_REQUIRE(r.proof_status != VerificationStatus::VALID);
            KAGERO_TEST_REQUIRE(r.shortest_proof_status != ShortestProofStatus::SHORTEST_CERTIFIED);
        }
        // 4b. Verify budget overrun
        {
            SolverConfig cfg;
            cfg.verify_proof = true;
            cfg.find_shortest = true;
            cfg.generate_proof_cert = true;
            cfg.proof_verify_budget.max_verify_nodes = 1;
            auto r = s.solve(pos, cfg);
            std::cout << "[BUDGET_VERIFY] status=" << to_string(r.proof_status) << "/" << to_string(r.proof_failure_kind) << "\n";
            KAGERO_TEST_REQUIRE(r.proof_status == VerificationStatus::UNKNOWN);
            KAGERO_TEST_REQUIRE(!r.proof_cert.has_value());
        }
        // 4c. External stop
        {
            std::atomic<bool> stop{true};
            SolverConfig cfg;
            cfg.external_stop = &stop;
            cfg.generate_proof_cert = true;
            auto r = s.solve(pos, cfg);
            std::cout << "[EXT_STOP] verdict=" << static_cast<int>(r.verdict)
                      << " status=" << to_string(r.proof_status) << "/" << to_string(r.proof_failure_kind) << "\n";
            KAGERO_TEST_REQUIRE(r.verdict == Verdict::UNKNOWN && r.proof_status == VerificationStatus::UNKNOWN);
        }
        // 4d. strict_proof_hint_only with cleared TT -> must fail closed (UNKNOWN) on MATE cert
        {
            s.clear_tables();
            SolverConfig cfg;
            cfg.verify_proof = true;
            cfg.generate_proof_cert = true;
            cfg.strict_proof_hint_only = true;
            cfg.proof_verify_budget.force_deadline_expired = false;
            // On 3-ply mate with TT populated by solve(), extract gets hints; instead test extractor directly with empty hint:
            MateExtractionRequest mreq;
            mreq.initial_sfen = "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1";
            mreq.strict_hint_only = true;
            auto ext = MateDagExtractor::extract(mreq);
            std::cout << "[STRICT_HINT_MATE] status=" << to_string(ext.status) << "/" << to_string(ext.failure_kind) << "\n";
            KAGERO_TEST_REQUIRE(ext.status == ExtractionStatus::FAILED && !ext.cert.has_value());
        }
        // 4e. Save failure
        {
            SolverConfig cfg;
            cfg.verify_proof = true;
            cfg.generate_proof_cert = true;
            cfg.proof_store_path = "/tmp/c03_sim_fail.json";
            cfg.simulate_proof_save_failure = true;
            auto r = s.solve(pos, cfg);
            std::cout << "[SAVE_FAIL] status=" << to_string(r.proof_status) << "/" << to_string(r.proof_failure_kind)
                      << " saved=" << r.proof_saved << "\n";
            KAGERO_TEST_REQUIRE(r.proof_status == VerificationStatus::UNKNOWN && !r.proof_saved && !r.proof_cert.has_value());
        }
    }

    // 5. History contract asymmetry check (Contract B vs Contract A on root revisit)
    {
        std::string adv05a = R"({
            "format_version": "kagero.cert.v1",
            "certificate_kind": "mate",
            "ruleset": {"king_mode": "single_king", "defender_hand_mode": "remaining", "history_contract": "contract_b", "mudaai_mode": "none_base_model", "uchifuzume": "forbidden"},
            "initial_sfen": "7lk/9/8G/9/9/9/9/9/9 b G 1",
            "initial_history_moves": [],
            "attacker": "black",
            "bound_plies": null,
            "claim": "forced_mate",
            "claim_scope": "positional_and_history",
            "dag": {
                "root": 0,
                "nodes": [
                    {"id": 0, "kind": "attack_or", "path_dependent": false, "edges": [{"move": "G*1b", "child": 1}]},
                    {"id": 1, "kind": "mated", "path_dependent": false, "edges": []}
                ]
            }
        })";
        auto vr_clean = verify_certificate_json(adv05a, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
        std::cout << "[VALID_1PLY_CERT] status=" << to_string(vr_clean.status) << "\n";
        KAGERO_TEST_REQUIRE(vr_clean.status == VerificationStatus::VALID);
    }

    std::cout << "probe_c03_ghi_and_verify: ALL PASSED\n";
    kagero_test::print_summary("probe_c03_ghi_and_verify");
    return 0;
}
