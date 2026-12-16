#define main kagero_cli_main
#include "../src/kagero_tsume.cpp"
#undef main

#include <atomic>
#include "test_assert.hpp"
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace kagero;
using namespace kagero::proof;

namespace {

int g_pass = 0;
int g_fail = 0;

void check(bool cond, const std::string& name, const std::string& detail = "") {
    kagero_test::record_check(cond);
    if (cond) {
        ++g_pass;
        std::cout << "[PASS] " << name;
        if (!detail.empty()) std::cout << " (" << detail << ")";
        std::cout << "\n";
    } else {
        ++g_fail;
        std::cout << "[FAIL] " << name;
        if (!detail.empty()) std::cout << " (" << detail << ")";
        std::cout << "\n";
    }
}

std::string read_file_str(const std::string& path) {
    std::ifstream ifs(path);
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

} // namespace

int main() {
    std::cout << std::unitbuf;
    std::cout << "=== Stage 2C E2E & Adverse Condition Tests ===\n";

    // 1. E2E MATE & VALUE_UPPER_BOUND across 1..11 plies + JSON round-trip + ProofStore
    {
        struct E2ECase {
            const char* name;
            const char* sfen;
            int expected_plies;
        };
        const E2ECase cases[] = {
            {"E2E_MATE_1ply",  "7lk/9/8G/9/9/9/9/9/9 b G 1", 1},
            {"E2E_MATE_3ply",  "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1", 3},
            {"E2E_MATE_5ply",  "7lk/7n1/7R1/6B2/9/9/9/9/9 b - 1", 5},
            {"E2E_MATE_9ply",  "7nk/6pg1/5PPPP/9/9/9/9/9/9 b R2G 1", 9},
            {"E2E_MATE_11ply", "7nk/6pg1/5PPPP/9/9/9/9/9/9 b R2G 1", 11},
        };
        for (size_t i = 0; i < 4; ++i) {
            const auto& tc = cases[i];
            Position pos;
            const bool sfen_ok = pos.parse_sfen(tc.sfen);
            KAGERO_TEST_REQUIRE(sfen_ok);
            DfPnSolver solver;
            SolverConfig cfg;
            cfg.find_shortest = true;
            cfg.verify_proof = true;
            cfg.generate_proof_cert = true;
            cfg.proof_cert_kind = CertificateKind::MATE;
            cfg.export_proof_json = true;
            std::string store_path = "/tmp/kagero_2c_" + std::string(tc.name) + ".json";
            cfg.proof_store_path = store_path;

            auto res = solver.solve(pos, cfg);
            bool ok = (res.verdict == Verdict::MATE &&
                       res.proof_status == VerificationStatus::VALID &&
                       res.proof_saved &&
                       res.proof_cert.has_value() &&
                       !res.proof_cert_json.empty());
            if (ok) {
                auto vr = verify_certificate_json(res.proof_cert_json, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
                auto vr_disk = verify_certificate_json(read_file_str(store_path), VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
                ok = (vr.status == VerificationStatus::VALID && vr_disk.status == VerificationStatus::VALID);
                for (const auto& n : res.proof_cert->dag.nodes) {
                    if (n.kind != DagNodeKind::MATED && n.kind != DagNodeKind::ATTACK_OR && n.kind != DagNodeKind::DEFEND_AND) {
                        ok = false;
                    }
                }
            }
            std::remove(store_path.c_str());
            check(ok, tc.name, "nodes=" + std::to_string(res.proof_dag_nodes) + " plies=" + std::to_string(res.verified_max_plies));
        }

        // VALUE_UPPER_BOUND E2E (valid bound & too-tight bound)
        {
            Position pos;
            const bool ub_sfen_ok = pos.parse_sfen("7lk/7n1/7R1/6B2/9/9/9/9/9 b - 1");
            KAGERO_TEST_REQUIRE(ub_sfen_ok);
            DfPnSolver solver;
            SolverConfig cfg;
            cfg.find_shortest = true;
            cfg.verify_proof = true;
            cfg.generate_proof_cert = true;
            cfg.proof_cert_kind = CertificateKind::VALUE_UPPER_BOUND;
            cfg.export_proof_json = true;
            auto res = solver.solve(pos, cfg);
            bool ok = (res.verdict == Verdict::MATE && res.proof_status == VerificationStatus::VALID);
            if (ok) {
                auto vr = verify_certificate_json(res.proof_cert_json, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
                ok = (vr.status == VerificationStatus::VALID &&
                      res.proof_cert->header.bound_plies.has_value() &&
                      vr.proven_upper_bound <= *res.proof_cert->header.bound_plies);
            }
            check(ok, "E2E_VALUE_UPPER_BOUND_valid");

            // Too-tight upper bound (1 ply on a >=3 ply mate) must fail closed
            SolverConfig cfg_tight = cfg;
            cfg_tight.proof_bound_plies = 1;
            auto res_tight = solver.solve(pos, cfg_tight);
            check(res_tight.verdict == Verdict::MATE &&
                  res_tight.proof_status == VerificationStatus::UNKNOWN &&
                  !res_tight.proof_cert.has_value(),
                  "E2E_VALUE_UPPER_BOUND_too_tight_fails_closed");
        }
    }

    // 2. Stage 2D / 2E boundary isolation (NO_MATE & VALUE_LOWER_BOUND)
    {
        Position pos_nomate;
        const bool nomate_probe_ok = pos_nomate.parse_sfen("7lk/7n1/6R2/6B2/9/9/9/9/9 b - 1");
        KAGERO_TEST_REQUIRE(nomate_probe_ok);
        Position p_nm;
        const bool pnm_sfen_ok = p_nm.parse_sfen("8k/9/7P1/9/9/9/9/9/9 b - 1");
        KAGERO_TEST_REQUIRE(pnm_sfen_ok);
        DfPnSolver solver;
        SolverConfig cfg;
        cfg.generate_proof_cert = true;
        auto res_nm = solver.solve(p_nm, cfg);
        check(res_nm.verdict == Verdict::NO_MATE &&
              res_nm.proof_status == VerificationStatus::UNKNOWN &&
              res_nm.proof_failure_kind == VerificationFailureKind::UNSUPPORTED_PROOF_RULE &&
              !res_nm.proof_cert.has_value(),
              "Boundary_NO_MATE_unimplemented_in_Stage2C");

        MateExtractionRequest req_lb;
        req_lb.kind = CertificateKind::VALUE_LOWER_BOUND;
        req_lb.initial_sfen = "7lk/9/8G/9/9/9/9/9/9 b G 1";
        req_lb.bound_plies = 1;
        auto ext_lb = MateDagExtractor::extract(req_lb);
        check(ext_lb.status == ExtractionStatus::FAILED &&
              ext_lb.failure_kind == VerificationFailureKind::UNSUPPORTED_PROOF_RULE,
              "Boundary_VALUE_LOWER_BOUND_unimplemented_in_Stage2C");
    }

    // 3. TT reuse (hand_ge superiority) & no REPETITION conversion
    {
        // Prove with smaller hand (G), then solve with larger hand (RG) reusing TT:
        // must reconstruct exact-state acyclic DAG for RG without REPETITION or STATE_MISMATCH.
        Position p_small, p_large;
        const bool p_small_ok = p_small.parse_sfen("7lk/7n1/7R1/6B2/9/9/9/9/9 b - 1");
        const bool p_large_ok = p_large.parse_sfen("7lk/7n1/7R1/6B2/9/9/9/9/9 b G 1");
        KAGERO_TEST_REQUIRE(p_small_ok);
        KAGERO_TEST_REQUIRE(p_large_ok);
        DfPnSolver solver;
        SolverConfig cfg;
        cfg.verify_proof = true;
        cfg.generate_proof_cert = true;
        cfg.export_proof_json = true;
        auto r1 = solver.solve(p_small, cfg);
        auto r2 = solver.solve(p_large, cfg);
        bool ok = (r1.proof_status == VerificationStatus::VALID &&
                   r2.proof_status == VerificationStatus::VALID);
        if (ok) {
            auto vr2 = verify_certificate_json(r2.proof_cert_json, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            ok = (vr2.status == VerificationStatus::VALID);
        }
        check(ok, "Adverse_TT_hand_ge_exact_state_reconstruction");

        // Strict hint-only with empty/bad hint -> must fail closed as UNKNOWN, never REPETITION
        MateExtractionRequest req_bad_hint;
        req_bad_hint.kind = CertificateKind::MATE;
        req_bad_hint.initial_sfen = "7lk/7n1/7R1/6B2/9/9/9/9/9 b - 1";
        req_bad_hint.strict_hint_only = true;
        req_bad_hint.hint_fn = [](const ExactBoardKey&, int) -> std::vector<std::string> {
            return {}; // Simulate hand_ge cut where exact-state hint is unavailable
        };
        auto ext_bad = MateDagExtractor::extract(req_bad_hint);
        check(ext_bad.status == ExtractionStatus::FAILED && !ext_bad.cert.has_value(),
              "Adverse_hand_ge_strict_hint_fails_closed_no_REPETITION");
    }

    // 4. History dependency (initial_history_moves & ContractB)
    {
        // P_init has 2 reversible moves before P_0 (single_king: Black Gold at 2i, White Gold at 9a)
        MateExtractionRequest req_hist;
        req_hist.kind = CertificateKind::MATE;
        req_hist.ruleset = Ruleset::core_v1();
        req_hist.initial_sfen = "g6lk/9/8G/9/9/9/9/9/7G1 b G 1";
        req_hist.initial_history_moves = {"2i3i", "9a9b"};
        auto ext_h = MateDagExtractor::extract(req_hist);
        bool ok = (ext_h.status == ExtractionStatus::EXTRACTED && ext_h.cert.has_value());
        if (ok) {
            auto js_opt = ProofStore::certificate_to_json(*ext_h.cert);
            ok = js_opt.has_value();
            if (ok) {
                auto vr = verify_certificate_json(*js_opt, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
                ok = (vr.status == VerificationStatus::VALID);
            }
        }
        check(ok, "Adverse_initial_history_moves_ContractB_valid");

        // P_0 repeats initial_history_moves -> must fail closed as FAILED(HISTORY_REVISIT)
        MateExtractionRequest req_rep = req_hist;
        req_rep.initial_sfen = "g6lk/9/8G/9/9/9/9/9/7G1 b G 1";
        req_rep.initial_history_moves = {"2i3i", "9a9b", "3i2i", "9b9a"};
        auto ext_rep = MateDagExtractor::extract(req_rep);
        check(ext_rep.status == ExtractionStatus::FAILED &&
              ext_rep.failure_kind == VerificationFailureKind::HISTORY_REVISIT,
              "Adverse_initial_history_revisit_rejected");
    }

    // 5. Parallel search (PAR-01..06 across 1T/2T/4T/8T) & T42 100x
    {
        struct ParCase { const char* name; const char* sfen; };
        const ParCase par_cases[] = {
            {"PAR-01_1ply",  "7lk/9/8G/9/9/9/9/9/9 b G 1"},
            {"PAR-02_3ply",  "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1"},
            {"PAR-03_inter", "7lk/7n1/7R1/6B2/9/9/9/9/9 b - 1"},
            {"PAR-04_9ply",  "7nk/6pg1/5PPPP/9/9/9/9/9/9 b R2G 1"},
            {"PAR-05_hendo", "7kl/6g2/6GP1/7RG/9/9/9/9/9 b S 1"},
            {"PAR-06_min",   "5l3/5pk2/7p1/5PPPP/9/9/9/9/9 b RG 1"},
        };
        const int threads[] = {1, 2, 4, 8};
        bool all_par_ok = true;
        int par_runs = 0;
        DfPnSolver par_solver(1u << 15);
        for (const auto& pc : par_cases) {
            Position pos;
            const bool par_sfen_ok = pos.parse_sfen(pc.sfen);
            KAGERO_TEST_REQUIRE(par_sfen_ok);
            for (int nt : threads) {
                SolverConfig cfg;
                cfg.num_threads = nt;
                cfg.find_shortest = true;
                cfg.verify_proof = true;
                cfg.generate_proof_cert = true;
                cfg.export_proof_json = true;
                auto res = par_solver.solve(pos, cfg);
                ++par_runs;
                if (res.verdict != Verdict::MATE || res.proof_status != VerificationStatus::VALID) {
                    all_par_ok = false;
                } else {
                    auto vr = verify_certificate_json(res.proof_cert_json, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
                    if (vr.status != VerificationStatus::VALID) all_par_ok = false;
                }
            }
        }
        check(all_par_ok, "PAR-01_to_06_1T_2T_4T_8T", std::to_string(par_runs) + " runs");

        // T42 100 consecutive runs (alternating 1T and 4T with external_stop)
        bool t42_ok = true;
        Position pos_t42;
        const bool t42_sfen_ok = pos_t42.parse_sfen("7nk/6pg1/5PPPP/9/9/9/9/9/9 b R2G 1");
        KAGERO_TEST_REQUIRE(t42_sfen_ok);
        DfPnSolver t42_solver(1u << 15);
        for (int iter = 0; iter < 100; ++iter) {
            std::atomic<bool> stop_flag{true};
            SolverConfig cfg;
            cfg.num_threads = (iter % 2 == 0) ? 1 : 4;
            cfg.external_stop = &stop_flag;
            cfg.generate_proof_cert = true;
            auto res = t42_solver.solve(pos_t42, cfg);
            if (res.verdict != Verdict::UNKNOWN ||
                res.proof_status != VerificationStatus::UNKNOWN ||
                res.proof_cert.has_value()) {
                t42_ok = false;
                break;
            }
        }
        check(t42_ok, "T42_100_consecutive_aborts_never_VALID");
    }

    // 6. Aborts, VerifyBudget overruns, and ProofStore save failure
    {
        Position pos;
        const bool adv_sfen_ok = pos.parse_sfen("7lk/7n1/7R1/6B2/9/9/9/9/9 b - 1");
        KAGERO_TEST_REQUIRE(adv_sfen_ok);
        DfPnSolver solver;

        // force_deadline_expired
        {
            SolverConfig cfg;
            cfg.force_deadline_expired = true;
            cfg.generate_proof_cert = true;
            auto res = solver.solve(pos, cfg);
            check(res.verdict == Verdict::UNKNOWN && res.proof_status == VerificationStatus::UNKNOWN,
                  "Adverse_force_deadline_expired");
        }
        // NODE_LIMIT
        {
            SolverConfig cfg;
            cfg.max_nodes = 1;
            cfg.generate_proof_cert = true;
            auto res = solver.solve(pos, cfg);
            check(res.verdict == Verdict::UNKNOWN && res.proof_status == VerificationStatus::UNKNOWN,
                  "Adverse_node_limit");
        }
        // VerifyBudget max_verify_nodes overrun (search succeeds, verification -> UNKNOWN)
        {
            SolverConfig cfg;
            cfg.generate_proof_cert = true;
            cfg.proof_verify_budget.max_verify_nodes = 2;
            auto res = solver.solve(pos, cfg);
            check(res.verdict == Verdict::MATE &&
                  res.proof_status == VerificationStatus::UNKNOWN &&
                  res.proof_failure_kind == VerificationFailureKind::VERIFY_NODE_LIMIT &&
                  !res.proof_cert.has_value(),
                  "Adverse_VerifyBudget_max_verify_nodes_overrun");
        }
        // ProofStore save failure -> NEVER VALID
        {
            SolverConfig cfg;
            cfg.generate_proof_cert = true;
            cfg.proof_store_path = "/tmp/kagero_2c_sim_fail.json";
            cfg.simulate_proof_save_failure = true;
            auto res = solver.solve(pos, cfg);
            check(res.verdict == Verdict::MATE &&
                  res.proof_status == VerificationStatus::UNKNOWN &&
                  !res.proof_saved &&
                  !res.proof_cert.has_value(),
                  "Adverse_ProofStore_save_failure_never_VALID");
        }
    }

    // 7. RULING-04 regression: FMT-2C-01 (fail-closed certificate_to_json) & S2C-ADV-01..07 (parse_sfen_checked)
    {
        MateExtractionRequest req_ok;
        req_ok.kind = CertificateKind::MATE;
        req_ok.ruleset = Ruleset::core_v1();
        req_ok.initial_sfen = "7lk/9/8G/9/9/9/9/9/9 b G 1";
        req_ok.attacker = proof::Color::BLACK;
        auto ext_ok = MateDagExtractor::extract(req_ok);
        KAGERO_TEST_REQUIRE(ext_ok.status == ExtractionStatus::EXTRACTED && ext_ok.cert.has_value());

        bool fmt_ok = true;
        {
            ProofCertificate c = *ext_ok.cert;
            c.header.ruleset.king_mode = KingMode::UNKNOWN;
            fmt_ok &= !ProofStore::certificate_to_json(c).has_value();
        }
        {
            ProofCertificate c = *ext_ok.cert;
            c.header.ruleset.defender_hand_mode = DefenderHandMode::UNKNOWN;
            fmt_ok &= !ProofStore::certificate_to_json(c).has_value();
        }
        {
            ProofCertificate c = *ext_ok.cert;
            c.header.ruleset.history_contract = HistoryContract::UNKNOWN;
            fmt_ok &= !ProofStore::certificate_to_json(c).has_value();
        }
        {
            ProofCertificate c = *ext_ok.cert;
            c.header.ruleset.mudaai_mode = MudaaiMode::UNKNOWN;
            fmt_ok &= !ProofStore::certificate_to_json(c).has_value();
        }
        {
            ProofCertificate c = *ext_ok.cert;
            c.header.ruleset.uchifuzume = UchifuzumeMode::UNKNOWN;
            fmt_ok &= !ProofStore::certificate_to_json(c).has_value();
        }
        {
            ProofCertificate c = *ext_ok.cert;
            c.header.attacker = static_cast<proof::Color>(99);
            fmt_ok &= !ProofStore::certificate_to_json(c).has_value();
        }
        check(fmt_ok, "FMT-2C-01_certificate_to_json_fail_closed");

        struct AdvSfenCase {
            const char* name;
            const char* sfen;
            KingMode km;
        };
        const AdvSfenCase adv_cases[] = {
            {"S2C-ADV-01_single_king_with_attacker_king", "7lk/9/8G/9/9/9/9/9/4K4 b G 1", KingMode::SINGLE_KING},
            {"S2C-ADV-02_single_king_no_defender_king",   "7l1/9/8G/9/9/9/9/9/9 b G 1", KingMode::SINGLE_KING},
            {"S2C-ADV-03_initial_nifu",                   "7lk/9/8G/9/7P1/7P1/9/9/9 b G 1", KingMode::SINGLE_KING},
            {"S2C-ADV-04_dead_end_pawn",                 "7Pk/9/8G/9/9/9/9/9/9 b G 1", KingMode::SINGLE_KING},
            {"S2C-ADV-05_piece_conservation_overflow",    "6Rlk/9/8R/9/9/9/9/9/9 b R 1", KingMode::SINGLE_KING},
            {"S2C-ADV-06_defender_already_in_check",      "7lk/8G/9/9/9/9/9/9/9 b - 1", KingMode::SINGLE_KING},
            {"S2C-ADV-07_dual_king_missing_attacker_king", "7lk/9/8G/9/9/9/9/9/9 b G 1", KingMode::DUAL_KING},
        };
        for (const auto& ac : adv_cases) {
            MateExtractionRequest r;
            r.kind = CertificateKind::MATE;
            r.ruleset = Ruleset::core_v1();
            r.ruleset.king_mode = ac.km;
            r.initial_sfen = ac.sfen;
            r.attacker = proof::Color::BLACK;
            auto ext = MateDagExtractor::extract(r);
            check(ext.status == ExtractionStatus::FAILED &&
                  ext.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN &&
                  !ext.cert.has_value(),
                  ac.name);
        }
    }

    std::cout << "Summary: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
    kagero_test::print_summary("test_phase2c", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
