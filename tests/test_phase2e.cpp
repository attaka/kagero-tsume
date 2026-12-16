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
    std::cout << "=== Stage 2E Unbounded NO_MATE Certificate Tests ===\n";

    // 1. E2E NO_MATE extraction, verification, JSON round-trip, and ProofStore
    {
        struct NmCase {
            const char* name;
            const char* sfen;
        };
        const NmCase cases[] = {
            {"E2E_NM_uchifuzume",  "7kl/9/7G1/9/9/9/9/9/9 b P 1"},
            {"E2E_NM_open_king",   "4k4/9/9/9/9/9/9/9/9 b G 1"},
            {"E2E_NM_perpetual",   "8k/9/7P1/9/9/9/9/9/9 b R 1"},
            {"E2E_NM_with_gold",   "6nsk/8l/6P1P/9/9/9/9/9/9 b 2G 1"},
        };
        DfPnSolver solver(1u << 16);
        for (const auto& tc : cases) {
            Position pos;
            const bool sfen_ok = pos.parse_sfen(tc.sfen);
            KAGERO_TEST_REQUIRE(sfen_ok);
            SolverConfig cfg;
            cfg.verify_proof = true;
            cfg.generate_proof_cert = true;
            cfg.proof_cert_kind = CertificateKind::NO_MATE;
            cfg.export_proof_json = true;
            std::string store_path = "/tmp/kagero_2e_" + std::string(tc.name) + ".json";
            cfg.proof_store_path = store_path;

            auto res = solver.solve(pos, cfg);
            bool ok = (res.verdict == Verdict::NO_MATE &&
                       res.proof_status == VerificationStatus::VALID &&
                       res.proof_saved &&
                       res.proof_cert.has_value() &&
                       !res.proof_cert_json.empty());
            if (ok) {
                auto vr = verify_certificate_json(res.proof_cert_json, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
                auto vr_disk = verify_certificate_json(read_file_str(store_path), VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
                ok = (vr.status == VerificationStatus::VALID &&
                      vr_disk.status == VerificationStatus::VALID &&
                      !vr.proven_lower_bound.is_finite());
                for (const auto& n : res.proof_cert->dag.nodes) {
                    if (n.kind != DagNodeKind::ATTACK_ALL &&
                        n.kind != DagNodeKind::DEFEND_CHOICE &&
                        n.kind != DagNodeKind::NO_CHECKS) {
                        ok = false;
                    }
                }
            }
            std::remove(store_path.c_str());
            check(ok, tc.name,
                  "nodes=" + std::to_string(res.proof_dag_nodes) +
                  " edges=" + std::to_string(res.proof_dag_edges));
        }
    }

    // 2. Strict separation: finite lower bound != unbounded NO_MATE
    {
        const char* sfen_3ply = "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1";
        LowerBoundExtractionRequest req_lb;
        req_lb.ruleset = Ruleset::core_v1();
        req_lb.initial_sfen = sfen_3ply;
        req_lb.attacker = proof::Color::BLACK;
        req_lb.bound_plies = 2;
        auto ext_lb = LowerBoundDagExtractor::extract(req_lb);

        NoMateExtractionRequest req_nm;
        req_nm.ruleset = Ruleset::core_v1();
        req_nm.initial_sfen = sfen_3ply;
        req_nm.attacker = proof::Color::BLACK;
        auto ext_nm = NoMateDagExtractor::extract(req_nm);

        Position pos;
        const bool sfen_3_ok = pos.parse_sfen(sfen_3ply);
        KAGERO_TEST_REQUIRE(sfen_3_ok);
        DfPnSolver solver(1u << 15);
        SolverConfig cfg;
        cfg.generate_proof_cert = true;
        cfg.proof_cert_kind = CertificateKind::NO_MATE;
        auto res = solver.solve(pos, cfg);

        check(ext_lb.status == ExtractionStatus::EXTRACTED &&
              ext_nm.status == ExtractionStatus::FAILED &&
              !ext_nm.cert.has_value() &&
              res.verdict == Verdict::MATE &&
              res.proof_status == VerificationStatus::UNKNOWN &&
              !res.proof_cert.has_value(),
              "Separation_finite_LB_valid_never_promoted_to_NO_MATE");
    }

    // 3. Never promote search failure / timeout / depth_limit / node_limit / budget overrun / save failure to NO_MATE
    {
        const char* sfen_nm = "6nsk/8l/6P1P/9/9/9/9/9/9 b 2G 1";
        Position pos;
        const bool sfen_nm_ok = pos.parse_sfen(sfen_nm);
        KAGERO_TEST_REQUIRE(sfen_nm_ok);
        DfPnSolver solver(1u << 15);

        {
            std::atomic<bool> stop{true};
            SolverConfig cfg;
            cfg.external_stop = &stop;
            cfg.generate_proof_cert = true;
            cfg.proof_cert_kind = CertificateKind::NO_MATE;
            auto res = solver.solve(pos, cfg);
            check(res.verdict == Verdict::UNKNOWN && res.proof_status == VerificationStatus::UNKNOWN && !res.proof_cert.has_value(),
                  "Adverse_external_stop_never_NO_MATE");
        }
        {
            SolverConfig cfg;
            cfg.force_deadline_expired = true;
            cfg.generate_proof_cert = true;
            cfg.proof_cert_kind = CertificateKind::NO_MATE;
            auto res = solver.solve(pos, cfg);
            check(res.verdict == Verdict::UNKNOWN && res.proof_status == VerificationStatus::UNKNOWN && !res.proof_cert.has_value(),
                  "Adverse_deadline_expired_never_NO_MATE");
        }
        {
            SolverConfig cfg;
            cfg.max_nodes = 1;
            cfg.generate_proof_cert = true;
            cfg.proof_cert_kind = CertificateKind::NO_MATE;
            auto res = solver.solve(pos, cfg);
            check(res.verdict == Verdict::UNKNOWN && res.proof_status == VerificationStatus::UNKNOWN && !res.proof_cert.has_value(),
                  "Adverse_node_limit_never_NO_MATE");
        }
        {
            SolverConfig cfg;
            cfg.max_depth = 1;
            cfg.generate_proof_cert = true;
            cfg.proof_cert_kind = CertificateKind::NO_MATE;
            auto res = solver.solve(pos, cfg);
            check(res.verdict == Verdict::UNKNOWN && res.proof_status == VerificationStatus::UNKNOWN && !res.proof_cert.has_value(),
                  "Adverse_depth_limit_never_NO_MATE");
        }
        {
            SolverConfig cfg;
            cfg.generate_proof_cert = true;
            cfg.proof_cert_kind = CertificateKind::NO_MATE;
            cfg.proof_extract_budget.max_nodes = 2;
            auto res = solver.solve(pos, cfg);
            check(res.proof_status == VerificationStatus::UNKNOWN && !res.proof_cert.has_value(),
                  "Adverse_extract_budget_overrun_never_VALID");
        }
        {
            SolverConfig cfg;
            cfg.generate_proof_cert = true;
            cfg.proof_cert_kind = CertificateKind::NO_MATE;
            cfg.proof_verify_budget.max_verify_nodes = 2;
            auto res = solver.solve(pos, cfg);
            check(res.proof_status == VerificationStatus::UNKNOWN && !res.proof_cert.has_value(),
                  "Adverse_verify_budget_overrun_never_VALID");
        }
        {
            SolverConfig cfg;
            cfg.generate_proof_cert = true;
            cfg.proof_cert_kind = CertificateKind::NO_MATE;
            cfg.proof_store_path = "/tmp/kagero_2e_fail.json";
            cfg.simulate_proof_save_failure = true;
            auto res = solver.solve(pos, cfg);
            check(!res.proof_saved && res.proof_status == VerificationStatus::UNKNOWN && !res.proof_cert.has_value(),
                  "Adverse_ProofStore_save_failure_never_VALID");
        }
    }

    // 4. Adversarial mutants on a valid cyclic NO_MATE certificate
    {
        NoMateExtractionRequest req;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = "8k/9/7P1/9/9/9/9/9/9 b R 1"; // perpetual loop
        req.attacker = proof::Color::BLACK;
        auto ext = NoMateDagExtractor::extract(req);
        KAGERO_TEST_REQUIRE(ext.status == ExtractionStatus::EXTRACTED && ext.cert.has_value());
        const ProofCertificate base = *ext.cert;

        // 4a. FORBIDDEN_NODE_KIND (BOUND_EXHAUSTED in NO_MATE)
        {
            ProofCertificate m = base;
            bool mutated = false;
            for (auto& n : m.dag.nodes) {
                if (n.kind == DagNodeKind::NO_CHECKS) {
                    n.kind = DagNodeKind::BOUND_EXHAUSTED;
                    mutated = true;
                    break;
                }
            }
            if (!mutated) {
                m.dag.nodes.back().kind = DagNodeKind::BOUND_EXHAUSTED;
                m.dag.nodes.back().edges.clear();
            }
            auto vr = IndependentVerifier::verify(m, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            check(vr.status == VerificationStatus::INVALID &&
                  vr.failure_kind == VerificationFailureKind::FORBIDDEN_NODE_KIND,
                  "Mutant_BOUND_EXHAUSTED_in_NOMATE_rejected");
        }

        // 4b. MISSING_BRANCH in ATTACK_ALL
        {
            ProofCertificate m = base;
            bool mutated = false;
            for (auto& n : m.dag.nodes) {
                if (n.kind == DagNodeKind::ATTACK_ALL && n.edges.size() >= 2) {
                    n.edges.pop_back();
                    mutated = true;
                    break;
                }
            }
            KAGERO_TEST_REQUIRE(mutated);
            auto vr = IndependentVerifier::verify(m, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            check(vr.status == VerificationStatus::INVALID &&
                  vr.failure_kind == VerificationFailureKind::MISSING_BRANCH,
                  "Mutant_missing_attacker_check_rejected");
        }

        // 4c. ILLEGAL_MOVE in DEFEND_CHOICE (prefer indegree-1 child so ILLEGAL_MOVE fires directly)
        {
            ProofCertificate m = base;
            std::vector<int> indeg(m.dag.nodes.size(), 0);
            for (const auto& n : m.dag.nodes) {
                for (const auto& e : n.edges) indeg[e.child]++;
            }
            bool mutated = false;
            for (auto& n : m.dag.nodes) {
                if (n.kind == DagNodeKind::DEFEND_CHOICE && !n.edges.empty() && indeg[n.edges[0].child] == 1) {
                    n.edges[0].move = "9i9h";
                    mutated = true;
                    break;
                }
            }
            if (!mutated) {
                for (auto& n : m.dag.nodes) {
                    if (n.kind == DagNodeKind::DEFEND_CHOICE && !n.edges.empty()) {
                        n.edges[0].move = "9i9h";
                        mutated = true;
                        break;
                    }
                }
            }
            KAGERO_TEST_REQUIRE(mutated);
            auto vr = IndependentVerifier::verify(m, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            check(vr.status == VerificationStatus::INVALID &&
                  (vr.failure_kind == VerificationFailureKind::ILLEGAL_MOVE ||
                   vr.failure_kind == VerificationFailureKind::STATE_MISMATCH),
                  "Mutant_illegal_defender_refutation_rejected",
                  to_string(vr.failure_kind));
        }

        // 4d. STATE_MISMATCH on corrupted back-edge
        {
            ProofCertificate m = base;
            bool mutated = false;
            for (auto& n : m.dag.nodes) {
                if (n.kind == DagNodeKind::DEFEND_CHOICE && !n.edges.empty() && n.edges[0].child != m.dag.root) {
                    n.edges[0].child = m.dag.root;
                    mutated = true;
                    break;
                }
            }
            KAGERO_TEST_REQUIRE(mutated);
            auto vr = IndependentVerifier::verify(m, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            check(vr.status == VerificationStatus::INVALID &&
                  (vr.failure_kind == VerificationFailureKind::STATE_MISMATCH ||
                   vr.failure_kind == VerificationFailureKind::UNREACHABLE_NODE),
                  "Mutant_corrupted_cycle_edge_rejected",
                  to_string(vr.failure_kind));
        }

        // 4e. UNREACHABLE_NODE
        {
            ProofCertificate m = base;
            DagNode orphan{};
            orphan.id = static_cast<NodeId>(m.dag.nodes.size());
            orphan.kind = DagNodeKind::NO_CHECKS;
            m.dag.nodes.push_back(orphan);
            auto vr = IndependentVerifier::verify(m, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            check(vr.status == VerificationStatus::INVALID &&
                  vr.failure_kind == VerificationFailureKind::UNREACHABLE_NODE,
                  "Mutant_unreachable_node_rejected");
        }

        // 4f. Non-empty initial_history_moves rejected for NO_MATE
        {
            ProofCertificate m = base;
            m.header.initial_history_moves.push_back("1a1b");
            m.header.claim_scope = ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY;
            auto vr = IndependentVerifier::verify(m, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            check(vr.status == VerificationStatus::INVALID &&
                  vr.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                  "Mutant_nonempty_history_in_NOMATE_rejected");
        }
    }

    // 5. Parallel 1T/2T/4T/8T NO_MATE certification
    {
        const char* sfens[] = {
            "7kl/9/7G1/9/9/9/9/9/9 b P 1",
            "4k4/9/9/9/9/9/9/9/9 b G 1",
            "8k/9/7P1/9/9/9/9/9/9 b R 1",
            "6nsk/8l/6P1P/9/9/9/9/9/9 b 2G 1",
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
                cfg.verify_proof = true;
                cfg.generate_proof_cert = true;
                cfg.proof_cert_kind = CertificateKind::NO_MATE;
                auto res = par_solver.solve(pos, cfg);
                ++runs;
                if (res.verdict != Verdict::NO_MATE || res.proof_status != VerificationStatus::VALID) {
                    par_ok = false;
                }
            }
        }
        check(par_ok, "Parallel_1T_2T_4T_8T_NOMATE_valid", std::to_string(runs) + " runs");
    }

    // 6. SatBound internal representation vs VALUE_LOWER_BOUND mathematical threshold boundary tests
    {
        bool sb_ok = true;
        sb_ok &= (BOUND_EXHAUSTED_LB == SatBound::zero());
        sb_ok &= (BOUND_EXHAUSTED_LB.is_finite() && BOUND_EXHAUSTED_LB.value() == 0u);
        sb_ok &= (NO_CHECKS_LB.is_infinite() && REPETITION_LB.is_infinite());

        // meets_lower_bound(proven_lb, d) <=> proven_lb >= Finite(d) <=> L*(P) >= d + 1
        auto f1 = SatBound::finite(1u);
        auto f2 = SatBound::finite(2u);
        auto f3 = SatBound::finite(3u);
        sb_ok &= (f1.has_value() && f2.has_value() && f3.has_value());
        sb_ok &= !meets_lower_bound(*f1, 2u);
        sb_ok &=  meets_lower_bound(*f2, 2u);
        sb_ok &=  meets_lower_bound(*f3, 2u);
        sb_ok &=  meets_lower_bound(SatBound::infinite(), 2u);
        sb_ok &= !meets_lower_bound(SatBound::infinite(), SatBound::MAX_FINITE + 1u);

        // Overflow guard: sat_add1(MAX_FINITE) must set overflow=true and NEVER promote to Infinite
        auto ovf = sat_add1(SatBound::max_finite());
        sb_ok &= (ovf.overflow && ovf.bound.is_finite() && ovf.bound.value() == SatBound::MAX_FINITE);
        auto inf_add = sat_add1(SatBound::infinite());
        sb_ok &= (!inf_add.overflow && inf_add.bound.is_infinite());
        sb_ok &= !SatBound::finite(SatBound::MAX_FINITE + 1u).has_value();

        check(sb_ok, "SatBound_threshold_and_overflow_boundaries");
    }

    // 7. RULING-06: BUDGET_EXHAUSTED ExtractionStatus check
    {
        NoMateExtractionRequest req;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = "6nsk/8l/6P1P/9/9/9/9/9/9 b 2G 1";
        req.attacker = proof::Color::BLACK;
        req.budget.max_nodes = 1;
        auto ext = NoMateDagExtractor::extract(req);
        check(ext.status == ExtractionStatus::BUDGET_EXHAUSTED &&
              ext.failure_kind == VerificationFailureKind::VERIFY_NODE_LIMIT &&
              !ext.cert.has_value(),
              "RULING06_NoMate_BUDGET_EXHAUSTED");
    }

    // 8. RULING-06: strict_hint_only fail-closed in NoMateDagExtractor
    {
        NoMateExtractionRequest req;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = "6nsk/8l/6P1P/9/9/9/9/9/9 b 2G 1";
        req.attacker = proof::Color::BLACK;
        req.strict_hint_only = true;
        auto ext_empty = NoMateDagExtractor::extract(req);

        req.hint_fn = [](const ExactBoardKey&) {
            return std::vector<std::string>{"9i9h"};
        };
        auto ext_bad = NoMateDagExtractor::extract(req);
        check(ext_empty.status == ExtractionStatus::FAILED && !ext_empty.cert.has_value() &&
              ext_bad.status == ExtractionStatus::FAILED && !ext_bad.cert.has_value(),
              "RULING06_NoMate_strict_hint_only_fails_closed");
    }

    std::cout << "Summary: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
    kagero_test::print_summary("test_phase2e", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
