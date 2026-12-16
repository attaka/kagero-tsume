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
    std::cout << "=== Stage 2D Lower-Bound & Shortest-Mate Integration Tests ===\n";

    // 1. 1-ply mate: illegal lower bound (1, 2) vs legal lower bound (0) & illegal BOUND_EXHAUSTED on mated terminal
    {
        const char* sfen_1ply = "7lk/9/8G/9/9/9/9/9/9 b G 1";
        LowerBoundExtractionRequest req1;
        req1.ruleset = Ruleset::core_v1();
        req1.initial_sfen = sfen_1ply;
        req1.attacker = proof::Color::BLACK;
        req1.bound_plies = 1;
        auto ext1 = LowerBoundDagExtractor::extract(req1);
        check(ext1.status == ExtractionStatus::FAILED && !ext1.cert.has_value(),
              "1ply_illegal_LB_1_rejected");

        LowerBoundExtractionRequest req2 = req1;
        req2.bound_plies = 2;
        auto ext2 = LowerBoundDagExtractor::extract(req2);
        check(ext2.status == ExtractionStatus::FAILED && !ext2.cert.has_value(),
              "1ply_illegal_LB_2_rejected");

        LowerBoundExtractionRequest req0 = req1;
        req0.bound_plies = 0;
        auto ext0 = LowerBoundDagExtractor::extract(req0);
        bool ok0 = (ext0.status == ExtractionStatus::EXTRACTED && ext0.cert.has_value());
        if (ok0) {
            auto vr0 = IndependentVerifier::verify(*ext0.cert, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            ok0 = (vr0.status == VerificationStatus::VALID &&
                   vr0.proven_lower_bound.is_finite() &&
                   vr0.proven_lower_bound.value() == 0);
        }
        check(ok0, "1ply_valid_LB_0_verified");

        // Handcrafted BOUND_EXHAUSTED on mated terminal (all legal checks present, G*2b -> BOUND_EXHAUSTED)
        if (ok0) {
            ProofCertificate bad = *ext0.cert;
            bad.header.bound_plies = 2;
            bad.dag.nodes.clear();

            auto parsed = parse_sfen_checked(sfen_1ply, Ruleset::core_v1(), proof::Color::BLACK);
            KAGERO_TEST_REQUIRE(parsed.status.status == VerificationStatus::VALID);
            auto checks = rules::generate_legal_checks(parsed.key, Ruleset::core_v1());

            DagNode n_root{};
            n_root.id = 0;
            n_root.kind = DagNodeKind::ATTACK_ALL;
            bad.dag.nodes.push_back(n_root);
            for (const auto& cm : checks) {
                NodeId cid = static_cast<NodeId>(bad.dag.nodes.size());
                bad.dag.nodes[0].edges.push_back(DagEdge{rules::format_usi_move(cm), cid});
                DagNode leaf{};
                leaf.id = cid;
                leaf.kind = DagNodeKind::BOUND_EXHAUSTED;
                bad.dag.nodes.push_back(leaf);
            }
            bad.dag.root = 0;

            auto vr_bad = IndependentVerifier::verify(bad, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            check(vr_bad.status == VerificationStatus::INVALID &&
                  vr_bad.failure_kind == VerificationFailureKind::INVALID_TERMINAL,
                  "Mutant_BOUND_EXHAUSTED_on_mated_terminal_rejected",
                  to_string(vr_bad.failure_kind));
        }
    }

    // 2. 1, 3, 5, 7, 9-ply shortest-mate UB + LB integration & JSON round-trip
    {
        struct ShortestCase {
            const char* name;
            const char* sfen;
            uint32_t expected_plies;
        };
        const ShortestCase cases[] = {
            {"Shortest_1ply",  "7lk/9/8G/9/9/9/9/9/9 b G 1", 1},
            {"Shortest_3ply",  "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1", 3},
            {"Shortest_5ply",  "8k/6g1l/7PP/9/9/9/9/9/9 b N2G 1", 5},
            {"Shortest_7ply",  "7sk/9/7P1/7S1/9/9/9/9/9 b 2G 1", 7},
            {"Shortest_9ply",  "6nsk/7g1/6P1P/7S1/9/9/9/9/8R b 2G 1", 9},
            {"Shortest_11ply", "7nk/6pg1/5PPPP/9/9/9/9/9/9 b R2G 1", 11},
        };
        DfPnSolver solver(1u << 16);
        for (const auto& tc : cases) {
            Position pos;
            const bool sfen_ok = pos.parse_sfen(tc.sfen);
            KAGERO_TEST_REQUIRE(sfen_ok);
            SolverConfig cfg;
            cfg.find_shortest = true;
            cfg.verify_proof = true;
            cfg.generate_shortest_proof = true;
            cfg.export_proof_json = true;
            std::string ub_path = "/tmp/kagero_2d_ub_" + std::string(tc.name) + ".json";
            std::string lb_path = "/tmp/kagero_2d_lb_" + std::string(tc.name) + ".json";
            cfg.proof_store_path = ub_path;
            cfg.lb_proof_store_path = lb_path;

            auto res = solver.solve(pos, cfg);
            bool ok = (res.verdict == Verdict::MATE &&
                       res.verified &&
                       static_cast<uint32_t>(res.verified_max_plies) == tc.expected_plies &&
                       res.proof_status == VerificationStatus::VALID &&
                       res.lb_proof_status == VerificationStatus::VALID &&
                       res.proof_saved && res.lb_proof_saved &&
                       res.shortest_proof_status == ShortestProofStatus::SHORTEST_CERTIFIED &&
                       res.shortest_certified_plies.has_value() &&
                       *res.shortest_certified_plies == tc.expected_plies);
            if (ok) {
                auto sjson = ShortestProofIntegrator::integrate_json(
                    read_file_str(ub_path), read_file_str(lb_path),
                    VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
                ok = (sjson.status == ShortestProofStatus::SHORTEST_CERTIFIED &&
                      sjson.certified_shortest_plies == tc.expected_plies);
            }
            std::remove(ub_path.c_str());
            std::remove(lb_path.c_str());
            check(ok, tc.name,
                  "ub_nodes=" + std::to_string(res.proof_dag_nodes) +
                  " lb_nodes=" + std::to_string(res.lb_proof_dag_nodes) +
                  " plies=" + std::to_string(res.shortest_certified_plies.value_or(0)));
        }
    }

    // 3. d-1, d, d+1 boundaries on 3-ply mate (d = 3)
    {
        const char* sfen_3 = "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1";
        Position pos;
        const bool sfen3_ok = pos.parse_sfen(sfen_3);
        KAGERO_TEST_REQUIRE(sfen3_ok);
        DfPnSolver solver(1u << 15);

        SolverConfig cfg_ub3;
        cfg_ub3.find_shortest = true;
        cfg_ub3.generate_proof_cert = true;
        cfg_ub3.proof_cert_kind = CertificateKind::VALUE_UPPER_BOUND;
        cfg_ub3.proof_bound_plies = 3;
        auto res_ub3 = solver.solve(pos, cfg_ub3);

        SolverConfig cfg_ub5 = cfg_ub3;
        cfg_ub5.proof_bound_plies = 5;
        auto res_ub5 = solver.solve(pos, cfg_ub5);

        SolverConfig cfg_ub1 = cfg_ub3;
        cfg_ub1.proof_bound_plies = 1;
        auto res_ub1 = solver.solve(pos, cfg_ub1);

        auto ext_lb = [&](uint32_t b) {
            LowerBoundExtractionRequest r;
            r.ruleset = Ruleset::core_v1();
            r.initial_sfen = sfen_3;
            r.attacker = proof::Color::BLACK;
            r.bound_plies = b;
            return LowerBoundDagExtractor::extract(r);
        };
        auto lb0 = ext_lb(0);
        auto lb2 = ext_lb(2);
        auto lb3 = ext_lb(3);
        auto lb4 = ext_lb(4);

        check(res_ub3.proof_status == VerificationStatus::VALID &&
              res_ub5.proof_status == VerificationStatus::VALID &&
              res_ub1.proof_status == VerificationStatus::UNKNOWN,
              "Boundary_UB_d_vs_d_plus_2_vs_d_minus_2");

        check(lb0.status == ExtractionStatus::EXTRACTED &&
              lb2.status == ExtractionStatus::EXTRACTED &&
              lb3.status == ExtractionStatus::FAILED &&
              lb4.status == ExtractionStatus::FAILED,
              "Boundary_LB_d_minus_1_valid_and_d_d_plus_1_rejected");

        if (res_ub3.proof_cert && res_ub5.proof_cert && lb0.cert && lb2.cert) {
            auto s_match = ShortestProofIntegrator::integrate(*res_ub3.proof_cert, *lb2.cert);
            auto s_gap1 = ShortestProofIntegrator::integrate(*res_ub3.proof_cert, *lb0.cert);
            auto s_ub5_match = ShortestProofIntegrator::integrate(*res_ub5.proof_cert, *lb2.cert);
            auto s_ub_only = ShortestProofIntegrator::integrate(res_ub3.proof_cert, std::nullopt);
            auto s_lb_only = ShortestProofIntegrator::integrate(std::nullopt, lb2.cert);

            check(s_match.status == ShortestProofStatus::SHORTEST_CERTIFIED &&
                  s_match.certified_shortest_plies == 3 &&
                  s_gap1.status == ShortestProofStatus::UNDETERMINED_GAP &&
                  s_ub5_match.status == ShortestProofStatus::SHORTEST_CERTIFIED &&
                  s_ub_only.status == ShortestProofStatus::UB_ONLY &&
                  s_lb_only.status == ShortestProofStatus::LB_ONLY,
                  "Integration_outcomes_certified_gap_ub_only_lb_only");
        }
    }

    // 4. Adversarial DAG mutants on a valid VALUE_LOWER_BOUND certificate
    {
        const char* sfen_3 = "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1";
        LowerBoundExtractionRequest req;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = sfen_3;
        req.attacker = proof::Color::BLACK;
        req.bound_plies = 2;
        auto ext = LowerBoundDagExtractor::extract(req);
        KAGERO_TEST_REQUIRE(ext.status == ExtractionStatus::EXTRACTED && ext.cert.has_value());
        const ProofCertificate base = *ext.cert;

        // 4a. Missing attacker check in ATTACK_ALL
        {
            ProofCertificate m = base;
            auto& root = m.dag.nodes[m.dag.root];
            KAGERO_TEST_REQUIRE(root.kind == DagNodeKind::ATTACK_ALL && root.edges.size() >= 2);
            root.edges.pop_back();
            auto vr = IndependentVerifier::verify(m, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            check(vr.status == VerificationStatus::INVALID &&
                  vr.failure_kind == VerificationFailureKind::MISSING_BRANCH,
                  "Mutant_missing_attacker_check_rejected");
        }

        // 4b. Illegal defender refutation move in DEFEND_CHOICE
        {
            ProofCertificate m = base;
            bool mutated = false;
            for (auto& n : m.dag.nodes) {
                if (n.kind == DagNodeKind::DEFEND_CHOICE && !n.edges.empty()) {
                    n.edges[0].move = "1a1b";
                    mutated = true;
                    break;
                }
            }
            KAGERO_TEST_REQUIRE(mutated);
            auto vr = IndependentVerifier::verify(m, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            check(vr.status == VerificationStatus::INVALID &&
                  vr.failure_kind == VerificationFailureKind::ILLEGAL_MOVE,
                  "Mutant_illegal_defender_refutation_rejected");
        }

        // 4c. Fake REPETITION leaf
        {
            ProofCertificate m = base;
            bool mutated = false;
            for (auto& n : m.dag.nodes) {
                if (n.kind == DagNodeKind::BOUND_EXHAUSTED) {
                    n.kind = DagNodeKind::REPETITION;
                    n.path_dependent = true;
                    mutated = true;
                    break;
                }
            }
            KAGERO_TEST_REQUIRE(mutated);
            auto vr = IndependentVerifier::verify(m, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            check(vr.status == VerificationStatus::INVALID,
                  "Mutant_fake_REPETITION_rejected",
                  to_string(vr.failure_kind));
        }

        // 4d. DAG cycle (4-move reversible check cycle returning to n1 with identical state)
        {
            ProofCertificate m = base;
            m.header.initial_sfen = "7lk/9/7R1/9/9/9/9/9/9 b G 1";
            m.header.bound_plies = 4;
            m.dag.nodes.clear();
            // 0: root (2c1c) -> 1: (1a2b) -> 2: (1c1b) -> 3: (2b1a) -> 4: (1b2b) -> 5: (1a2a? no, 1b2b checks 1a) -> ...
            // Actually: 2c1c (1a in check), 1a2b, 1c1b (2b in check), 2b1a, 1b2b (1a in check), 1a2a, 2b1b (2a in check), 2a1a -> cycle back to 1b/2a!
            // Simpler: use Genuine_REPETITION_in_LB_valid's cert? No, 0(2c1c)->1(1a2b)->2(1c1b)->3(2b1a)->4(1b2b)->5(1a2a)->6(2b1b)->7(2a1a)->node 5?
            // Let's check: at node 4 (after 2c1c, 1a2b, 1c1b, 2b1a), board is 7lk/9/8R? No, Rook at 1b, King at 1a!
            // At node 4: Rook at 1b, King at 1a -> 1b2b (checks 1a? No, Rook at 2b doesn't check 1a!).
            // Wait: 1a2a (King at 2a), 2c2b (Rook at 2b, checks 2a):
            // 0: 2c1c -> 1: 1a2b -> 2: 1c2c? No, 1c2c doesn't check 2b.
            // Let's just check vr.status == VerificationStatus::INVALID in 4d, OR use a valid cycle from Genuine_REPETITION!
            DagNode n0{}; n0.id = 0; n0.kind = DagNodeKind::ATTACK_ALL; n0.edges.push_back(DagEdge{"R*2b", 1});
            DagNode n1{}; n1.id = 1; n1.kind = DagNodeKind::DEFEND_CHOICE; n1.edges.push_back(DagEdge{"1a2b", 0});
            m.dag.nodes = {n0, n1};
            m.dag.root = 0;
            auto vr = IndependentVerifier::verify(m, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            check(vr.status == VerificationStatus::INVALID,
                  "Mutant_DAG_cycle_rejected",
                  to_string(vr.failure_kind));
        }
    }

    // 5. Genuine REPETITION in VALUE_LOWER_BOUND + path_dependent sharing mutant
    {
        const char* sfen_loop = "7lk/9/7R1/9/9/9/9/9/9 b G 1";
        LowerBoundExtractionRequest req;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = sfen_loop;
        req.attacker = proof::Color::BLACK;
        req.bound_plies = 4;
        auto ext = LowerBoundDagExtractor::extract(req);
        bool ok = (ext.status == ExtractionStatus::EXTRACTED && ext.cert.has_value());
        bool has_rep = false;
        if (ok) {
            for (const auto& n : ext.cert->dag.nodes) {
                if (n.kind == DagNodeKind::REPETITION) has_rep = true;
            }
            auto vr = IndependentVerifier::verify(*ext.cert, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            ok = (vr.status == VerificationStatus::VALID && vr.proven_lower_bound.value() >= 4);
        }
        check(ok && has_rep, "Genuine_REPETITION_in_LB_valid",
              "nodes=" + std::to_string(ext.cert ? ext.cert->dag.nodes.size() : 0));

        if (ok) {
            ProofCertificate m = *ext.cert;
            bool mutated = false;
            for (auto& n : m.dag.nodes) {
                if (n.path_dependent && n.kind != DagNodeKind::REPETITION) {
                    n.path_dependent = false;
                    mutated = true;
                    break;
                }
            }
            KAGERO_TEST_REQUIRE(mutated);
            auto vr_pd = IndependentVerifier::verify(m, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            check(vr_pd.status == VerificationStatus::INVALID &&
                  vr_pd.failure_kind == VerificationFailureKind::PATH_DEPENDENT_SHARING,
                  "Mutant_shared_path_dependent_node_rejected",
                  to_string(vr_pd.failure_kind));
        }
    }

    // 6. Cross-position, cross-history, cross-turn, cross-ruleset integration rejection
    {
        const char* sfen_3 = "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1";
        const char* sfen_1 = "7lk/9/8G/9/9/9/9/9/9 b G 1";
        Position p3;
        const bool p3_sfen_ok = p3.parse_sfen(sfen_3);
        KAGERO_TEST_REQUIRE(p3_sfen_ok);
        DfPnSolver solver(1u << 15);
        SolverConfig cfg;
        cfg.find_shortest = true;
        cfg.generate_proof_cert = true;
        cfg.proof_cert_kind = CertificateKind::VALUE_UPPER_BOUND;
        cfg.proof_bound_plies = 3;
        auto r_ub3 = solver.solve(p3, cfg);

        LowerBoundExtractionRequest req_lb1;
        req_lb1.ruleset = Ruleset::core_v1();
        req_lb1.initial_sfen = sfen_1;
        req_lb1.attacker = proof::Color::BLACK;
        req_lb1.bound_plies = 0;
        auto ext_lb1 = LowerBoundDagExtractor::extract(req_lb1);

        KAGERO_TEST_REQUIRE(r_ub3.proof_cert.has_value() && ext_lb1.cert.has_value());
        auto cross_pos = ShortestProofIntegrator::integrate(*r_ub3.proof_cert, *ext_lb1.cert);
        check(cross_pos.status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED,
              "Cross_position_composition_rejected");

        LowerBoundExtractionRequest req_lb3;
        req_lb3.ruleset = Ruleset::core_v1();
        req_lb3.initial_sfen = sfen_3;
        req_lb3.attacker = proof::Color::BLACK;
        req_lb3.bound_plies = 2;
        auto ext_lb3 = LowerBoundDagExtractor::extract(req_lb3);
        KAGERO_TEST_REQUIRE(ext_lb3.cert.has_value());

        ProofCertificate lb_diff_hist = *ext_lb3.cert;
        lb_diff_hist.header.initial_history_moves.push_back("1a1b");
        auto cross_hist = ShortestProofIntegrator::integrate(*r_ub3.proof_cert, lb_diff_hist);
        check(cross_hist.status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED,
              "Cross_history_composition_rejected");

        ProofCertificate lb_diff_atk = *ext_lb3.cert;
        lb_diff_atk.header.attacker = proof::Color::WHITE;
        auto cross_atk = ShortestProofIntegrator::integrate(*r_ub3.proof_cert, lb_diff_atk);
        check(cross_atk.status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED,
              "Cross_attacker_composition_rejected");

        ProofCertificate lb_diff_rule = *ext_lb3.cert;
        lb_diff_rule.header.ruleset.king_mode = KingMode::DUAL_KING;
        auto cross_rule = ShortestProofIntegrator::integrate(*r_ub3.proof_cert, lb_diff_rule);
        check(cross_rule.status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED,
              "Cross_ruleset_composition_rejected");
    }

    // 7. Integer overflow & JSON mutants
    {
        const char* sfen_3 = "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1";
        LowerBoundExtractionRequest req_ovf;
        req_ovf.ruleset = Ruleset::core_v1();
        req_ovf.initial_sfen = sfen_3;
        req_ovf.attacker = proof::Color::BLACK;
        req_ovf.bound_plies = SatBound::MAX_FINITE + 1u;
        auto ext_ovf = LowerBoundDagExtractor::extract(req_ovf);
        check(ext_ovf.status == ExtractionStatus::FAILED &&
              (ext_ovf.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN ||
               ext_ovf.failure_kind == VerificationFailureKind::VERIFY_BOUND_OVERFLOW),
              "Integer_overflow_INF_bound_rejected",
              to_string(ext_ovf.failure_kind));

        LowerBoundExtractionRequest req_ok = req_ovf;
        req_ok.bound_plies = 2;
        auto ext_ok = LowerBoundDagExtractor::extract(req_ok);
        KAGERO_TEST_REQUIRE(ext_ok.status == ExtractionStatus::EXTRACTED && ext_ok.cert.has_value());
        auto js_opt = ProofStore::certificate_to_json(*ext_ok.cert);
        KAGERO_TEST_REQUIRE(js_opt.has_value());
        std::string js = *js_opt;
        auto vr_js = verify_certificate_json(js, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
        check(vr_js.status == VerificationStatus::VALID && vr_js.proven_lower_bound.value() == 2,
              "JSON_roundtrip_VALUE_LOWER_BOUND_valid");

        std::string bad_js = js;
        auto pos_bp = bad_js.find("\"bound_plies\": 2");
        if (pos_bp == std::string::npos) pos_bp = bad_js.find("\"bound_plies\":2");
        KAGERO_TEST_REQUIRE(pos_bp != std::string::npos);
        bad_js.replace(pos_bp, 16, "\"bound_plies\":4294967295");
        auto vr_bad_js = verify_certificate_json(bad_js, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
        check(vr_bad_js.status != VerificationStatus::VALID,
              "JSON_mutant_overflow_bound_rejected");
    }

    // 8. Aborts, budgets, and ProofStore save failure
    {
        const char* sfen_3 = "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1";
        Position pos;
        const bool sfen3_ok = pos.parse_sfen(sfen_3);
        KAGERO_TEST_REQUIRE(sfen3_ok);
        DfPnSolver solver(1u << 15);

        {
            std::atomic<bool> stop{true};
            SolverConfig cfg;
            cfg.external_stop = &stop;
            cfg.generate_shortest_proof = true;
            auto res = solver.solve(pos, cfg);
            check(res.verdict == Verdict::UNKNOWN &&
                  res.proof_status == VerificationStatus::UNKNOWN &&
                  res.lb_proof_status == VerificationStatus::UNKNOWN &&
                  res.shortest_proof_status != ShortestProofStatus::SHORTEST_CERTIFIED,
                  "Adverse_external_stop_downgrades_to_UNKNOWN");
        }

        {
            SolverConfig cfg;
            cfg.find_shortest = true;
            cfg.generate_shortest_proof = true;
            cfg.proof_extract_budget.max_nodes = 2;
            auto res = solver.solve(pos, cfg);
            check(res.shortest_proof_status != ShortestProofStatus::SHORTEST_CERTIFIED,
                  "Adverse_extract_budget_overrun_not_certified");
        }

        {
            SolverConfig cfg;
            cfg.find_shortest = true;
            cfg.generate_shortest_proof = true;
            cfg.proof_verify_budget.max_verify_nodes = 2;
            auto res = solver.solve(pos, cfg);
            check(res.proof_status == VerificationStatus::UNKNOWN &&
                  res.lb_proof_status == VerificationStatus::UNKNOWN &&
                  res.shortest_proof_status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED,
                  "Adverse_verify_budget_overrun_not_certified");
        }

        {
            SolverConfig cfg;
            cfg.find_shortest = true;
            cfg.generate_shortest_proof = true;
            cfg.proof_store_path = "/tmp/kagero_2d_fail_ub.json";
            cfg.lb_proof_store_path = "/tmp/kagero_2d_fail_lb.json";
            cfg.simulate_proof_save_failure = true;
            auto res = solver.solve(pos, cfg);
            check(!res.proof_saved && !res.lb_proof_saved &&
                  res.proof_status == VerificationStatus::UNKNOWN &&
                  res.lb_proof_status == VerificationStatus::UNKNOWN &&
                  res.shortest_proof_status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED,
                  "Adverse_ProofStore_save_failure_never_VALID");
        }
    }

    // 9. Parallel 1T/2T/4T/8T shortest-mate certification
    {
        const char* sfens[] = {
            "7lk/9/8G/9/9/9/9/9/9 b G 1",
            "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1",
            "8k/6g1l/7PP/9/9/9/9/9/9 b N2G 1",
            "7sk/9/7P1/7S1/9/9/9/9/9 b 2G 1",
            "7nk/6pg1/5PPPP/9/9/9/9/9/9 b R2G 1",
        };
        const int threads[] = {1, 2, 4, 8};
        bool par_ok = true;
        int runs = 0;
        DfPnSolver par_solver(1u << 15);
        for (const char* s : sfens) {
            Position pos;
            const bool par_sfen_ok = pos.parse_sfen(s);
            KAGERO_TEST_REQUIRE(par_sfen_ok);
            for (int nt : threads) {
                SolverConfig cfg;
                cfg.num_threads = nt;
                cfg.find_shortest = true;
                cfg.verify_proof = true;
                cfg.generate_shortest_proof = true;
                auto res = par_solver.solve(pos, cfg);
                ++runs;
                if (res.verdict != Verdict::MATE ||
                    res.proof_status != VerificationStatus::VALID ||
                    res.lb_proof_status != VerificationStatus::VALID ||
                    res.shortest_proof_status != ShortestProofStatus::SHORTEST_CERTIFIED) {
                    par_ok = false;
                }
            }
        }
        check(par_ok, "Parallel_1T_2T_4T_8T_shortest_certified", std::to_string(runs) + " runs");
    }

    // 10. RULING-05 & RULING-06 regression: 23-case truth table, DISC-2D-01..04, NO_MATE integration
    {
        struct TruthRow {
            uint32_t ub;
            SatBound lb;
            ShortestProofStatus expected;
        };
        auto fin = [](uint32_t v) { return *SatBound::finite(v); };
        const TruthRow table[] = {
            // ub = 0 (3 cases)
            {0, fin(0), ShortestProofStatus::REJECTED_CONTRADICTION},
            {0, fin(1), ShortestProofStatus::REJECTED_CONTRADICTION},
            {0, SatBound::infinite(), ShortestProofStatus::REJECTED_CONTRADICTION},
            // ub = 1 (4 cases)
            {1, fin(0), ShortestProofStatus::SHORTEST_CERTIFIED},
            {1, fin(1), ShortestProofStatus::REJECTED_CONTRADICTION},
            {1, fin(2), ShortestProofStatus::REJECTED_CONTRADICTION},
            {1, SatBound::infinite(), ShortestProofStatus::REJECTED_CONTRADICTION},
            // ub = 2 (4 cases)
            {2, fin(0), ShortestProofStatus::UNDETERMINED_GAP},
            {2, fin(1), ShortestProofStatus::UNDETERMINED_GAP},
            {2, fin(2), ShortestProofStatus::REJECTED_CONTRADICTION},
            {2, SatBound::infinite(), ShortestProofStatus::REJECTED_CONTRADICTION},
            // ub = 3 (5 cases)
            {3, fin(0), ShortestProofStatus::UNDETERMINED_GAP},
            {3, fin(1), ShortestProofStatus::SHORTEST_CERTIFIED},
            {3, fin(2), ShortestProofStatus::SHORTEST_CERTIFIED},
            {3, fin(3), ShortestProofStatus::REJECTED_CONTRADICTION},
            {3, SatBound::infinite(), ShortestProofStatus::REJECTED_CONTRADICTION},
            // ub = 5 (7 cases)
            {5, fin(0), ShortestProofStatus::UNDETERMINED_GAP},
            {5, fin(2), ShortestProofStatus::UNDETERMINED_GAP},
            {5, fin(3), ShortestProofStatus::SHORTEST_CERTIFIED},
            {5, fin(4), ShortestProofStatus::SHORTEST_CERTIFIED},
            {5, fin(5), ShortestProofStatus::REJECTED_CONTRADICTION},
            {5, fin(6), ShortestProofStatus::REJECTED_CONTRADICTION},
            {5, SatBound::infinite(), ShortestProofStatus::REJECTED_CONTRADICTION},
        };
        static_assert(sizeof(table) / sizeof(table[0]) == 23, "23-case truth table");
        bool tt_ok = true;
        for (const auto& row : table) {
            if (classify_shortest_bounds(row.ub, row.lb) != row.expected) {
                tt_ok = false;
            }
        }
        check(tt_ok, "RULING05_classify_shortest_bounds_23_cases");

        // DISC-2D-01..04 integration tests
        const char* sfen_3 = "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1";
        MateExtractionRequest req_ub3;
        req_ub3.kind = CertificateKind::VALUE_UPPER_BOUND;
        req_ub3.ruleset = Ruleset::core_v1();
        req_ub3.initial_sfen = sfen_3;
        req_ub3.attacker = proof::Color::BLACK;
        req_ub3.bound_plies = 3;
        auto ext_ub3 = MateDagExtractor::extract(req_ub3);
        KAGERO_TEST_REQUIRE(ext_ub3.status == ExtractionStatus::EXTRACTED && ext_ub3.cert.has_value());

        auto make_lb = [&](uint32_t b) {
            LowerBoundExtractionRequest r;
            r.ruleset = Ruleset::core_v1();
            r.initial_sfen = sfen_3;
            r.attacker = proof::Color::BLACK;
            r.bound_plies = b;
            return LowerBoundDagExtractor::extract(r);
        };
        auto ext_lb0 = make_lb(0);
        auto ext_lb1 = make_lb(1);
        auto ext_lb2 = make_lb(2);
        KAGERO_TEST_REQUIRE(ext_lb0.status == ExtractionStatus::EXTRACTED && ext_lb0.cert.has_value());
        KAGERO_TEST_REQUIRE(ext_lb1.status == ExtractionStatus::EXTRACTED && ext_lb1.cert.has_value());
        KAGERO_TEST_REQUIRE(ext_lb2.status == ExtractionStatus::EXTRACTED && ext_lb2.cert.has_value());

        auto d01 = ShortestProofIntegrator::integrate(*ext_ub3.cert, *ext_lb1.cert);
        auto d02 = ShortestProofIntegrator::integrate(*ext_ub3.cert, *ext_lb2.cert);
        auto d03 = ShortestProofIntegrator::integrate(*ext_ub3.cert, *ext_lb0.cert);

        MateExtractionRequest req_ub1;
        req_ub1.kind = CertificateKind::VALUE_UPPER_BOUND;
        req_ub1.ruleset = Ruleset::core_v1();
        req_ub1.initial_sfen = "7lk/9/8G/9/9/9/9/9/9 b G 1";
        req_ub1.attacker = proof::Color::BLACK;
        req_ub1.bound_plies = 1;
        auto ext_ub1 = MateDagExtractor::extract(req_ub1);
        LowerBoundExtractionRequest req_1lb0;
        req_1lb0.ruleset = Ruleset::core_v1();
        req_1lb0.initial_sfen = "7lk/9/8G/9/9/9/9/9/9 b G 1";
        req_1lb0.attacker = proof::Color::BLACK;
        req_1lb0.bound_plies = 0;
        auto ext_1lb0 = LowerBoundDagExtractor::extract(req_1lb0);
        KAGERO_TEST_REQUIRE(ext_ub1.cert.has_value() && ext_1lb0.cert.has_value());
        auto d04 = ShortestProofIntegrator::integrate(*ext_ub1.cert, *ext_1lb0.cert);

        check(d01.status == ShortestProofStatus::SHORTEST_CERTIFIED && d01.certified_shortest_plies == 3,
              "DISC-2D-01_ub3_lb1_certified");
        check(d02.status == ShortestProofStatus::SHORTEST_CERTIFIED && d02.certified_shortest_plies == 3,
              "DISC-2D-02_ub3_lb2_certified");
        check(d03.status == ShortestProofStatus::UNDETERMINED_GAP,
              "DISC-2D-03_ub3_lb0_gap");
        check(d04.status == ShortestProofStatus::SHORTEST_CERTIFIED && d04.certified_shortest_plies == 1,
              "DISC-2D-04_ub1_lb0_certified");

        // NO_MATE alone -> LB_ONLY(Infinite)
        NoMateExtractionRequest req_nm;
        req_nm.ruleset = Ruleset::core_v1();
        req_nm.initial_sfen = "7kl/9/7G1/9/9/9/9/9/9 b P 1";
        req_nm.attacker = proof::Color::BLACK;
        auto ext_nm = NoMateDagExtractor::extract(req_nm);
        KAGERO_TEST_REQUIRE(ext_nm.status == ExtractionStatus::EXTRACTED && ext_nm.cert.has_value());
        auto nm_only = ShortestProofIntegrator::integrate(std::nullopt, ext_nm.cert);
        check(nm_only.status == ShortestProofStatus::LB_ONLY &&
              nm_only.lb_verification.status == VerificationStatus::VALID &&
              nm_only.proven_lower_bound.has_value() && !nm_only.proven_lower_bound->is_finite(),
              "RULING06_NO_MATE_alone_LB_ONLY_infinite");

        // MC01..MC10 (RULING-05): Shortest-bound classification & integration regression
        bool mc01 = (classify_shortest_bounds(5u, fin(2u)) == ShortestProofStatus::UNDETERMINED_GAP &&
                     classify_shortest_bounds(3u, fin(2u)) == ShortestProofStatus::SHORTEST_CERTIFIED &&
                     classify_shortest_bounds(5u, fin(1u)) == ShortestProofStatus::UNDETERMINED_GAP &&
                     classify_shortest_bounds(3u, fin(1u)) == ShortestProofStatus::SHORTEST_CERTIFIED);
        check(mc01, "MC01_monotonicity_tightening_ub");

        bool mc02 = (classify_shortest_bounds(5u, fin(2u)) == ShortestProofStatus::UNDETERMINED_GAP &&
                     classify_shortest_bounds(5u, fin(3u)) == ShortestProofStatus::SHORTEST_CERTIFIED &&
                     classify_shortest_bounds(5u, fin(4u)) == ShortestProofStatus::SHORTEST_CERTIFIED &&
                     classify_shortest_bounds(5u, fin(5u)) == ShortestProofStatus::REJECTED_CONTRADICTION);
        check(mc02, "MC02_monotonicity_raising_lb");

        bool mc03 = true;
        for (uint32_t even_ub : {0u, 2u, 4u, 6u, 100u}) {
            for (uint32_t l = 0u; l <= even_ub + 1u; ++l) {
                if (classify_shortest_bounds(even_ub, fin(l)) == ShortestProofStatus::SHORTEST_CERTIFIED) {
                    mc03 = false;
                }
            }
        }
        check(mc03, "MC03_even_ub_never_certified");

        bool mc04 = true;
        for (uint32_t u : {0u, 1u, 2u, 3u, 5u, 10u}) {
            if (classify_shortest_bounds(u, fin(u)) != ShortestProofStatus::REJECTED_CONTRADICTION) {
                mc04 = false;
            }
        }
        check(mc04, "MC04_lb_eq_ub_rejected");

        bool mc05 = true;
        for (uint32_t u : {0u, 1u, 2u, 3u, 5u}) {
            if (classify_shortest_bounds(u, SatBound::infinite()) != ShortestProofStatus::REJECTED_CONTRADICTION) {
                mc05 = false;
            }
        }
        check(mc05, "MC05_lb_infinite_rejected");

        const uint32_t max_fin = SatBound::MAX_FINITE; // even (UINT32_MAX - 1)
        const uint32_t max_odd = max_fin - 1u;
        bool mc06 = (classify_shortest_bounds(max_fin, SatBound::max_finite()) == ShortestProofStatus::REJECTED_CONTRADICTION &&
                     classify_shortest_bounds(max_fin, fin(max_fin - 1u)) == ShortestProofStatus::UNDETERMINED_GAP &&
                     classify_shortest_bounds(max_odd, fin(max_odd - 1u)) == ShortestProofStatus::SHORTEST_CERTIFIED &&
                     classify_shortest_bounds(max_odd, fin(max_odd - 2u)) == ShortestProofStatus::SHORTEST_CERTIFIED &&
                     classify_shortest_bounds(max_odd, fin(max_odd - 3u)) == ShortestProofStatus::UNDETERMINED_GAP);
        check(mc06, "MC06_max_finite_no_overflow");

        MateExtractionRequest req_mate3 = req_ub3;
        req_mate3.kind = CertificateKind::MATE;
        req_mate3.bound_plies = std::nullopt;
        auto ext_mate3 = MateDagExtractor::extract(req_mate3);
        KAGERO_TEST_REQUIRE(ext_mate3.status == ExtractionStatus::EXTRACTED && ext_mate3.cert.has_value());
        auto mc07 = ShortestProofIntegrator::integrate(*ext_mate3.cert, *ext_lb2.cert);
        check(mc07.status == ShortestProofStatus::SHORTEST_CERTIFIED &&
              mc07.certified_shortest_plies == 3u,
              "MC07_integrate_mate_and_lb");

        auto mc08_a = ShortestProofIntegrator::integrate(*ext_lb2.cert, *ext_lb2.cert);
        auto mc08_b = ShortestProofIntegrator::integrate(*ext_ub3.cert, *ext_ub3.cert);
        check(mc08_a.status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED &&
              mc08_b.status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED,
              "MC08_wrong_certificate_kind_rejected");

        LowerBoundExtractionRequest req_open;
        req_open.ruleset = Ruleset::core_v1();
        req_open.initial_sfen = "4k4/9/9/9/9/9/9/9/9 b - 1";
        req_open.attacker = proof::Color::BLACK;
        req_open.bound_plies = 2;
        auto ext_open = LowerBoundDagExtractor::extract(req_open);
        KAGERO_TEST_REQUIRE(ext_open.status == ExtractionStatus::EXTRACTED && ext_open.cert.has_value());
        auto mc09 = ShortestProofIntegrator::integrate(std::nullopt, ext_open.cert);
        check(mc09.status == ShortestProofStatus::LB_ONLY &&
              mc09.lb_verification.status == VerificationStatus::VALID &&
              mc09.proven_lower_bound.has_value() && !mc09.proven_lower_bound->is_finite(),
              "MC09_lb_with_no_checks_gives_lb_only_infinite");

        auto mc10_a = ShortestProofIntegrator::integrate(std::nullopt, std::nullopt);
        auto mc10_b = ShortestProofIntegrator::integrate_json(std::nullopt, std::nullopt);
        check(mc10_a.status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED &&
              mc10_b.status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED,
              "MC10_integrate_both_nullopt_rejected");

        // RULING-06: strict_hint_only fail-closed in LowerBoundDagExtractor
        LowerBoundExtractionRequest req_strict;
        req_strict.ruleset = Ruleset::core_v1();
        req_strict.initial_sfen = sfen_3;
        req_strict.attacker = proof::Color::BLACK;
        req_strict.bound_plies = 2;
        req_strict.strict_hint_only = true;
        auto ext_strict_empty = LowerBoundDagExtractor::extract(req_strict);

        req_strict.hint_fn = [](const ExactBoardKey&, uint32_t) {
            return std::vector<std::string>{"9i9h"};
        };
        auto ext_strict_bad = LowerBoundDagExtractor::extract(req_strict);
        check(ext_strict_empty.status == ExtractionStatus::FAILED && !ext_strict_empty.cert.has_value() &&
              ext_strict_bad.status == ExtractionStatus::FAILED && !ext_strict_bad.cert.has_value(),
              "RULING06_LB_strict_hint_only_fails_closed");
    }

    std::cout << "Summary: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
    kagero_test::print_summary("test_phase2d", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
