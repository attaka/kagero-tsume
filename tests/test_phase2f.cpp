#define main kagero_cli_main
#include "../src/kagero_tsume.cpp"
#undef main

#include "proof/mudaai_certifier.hpp"
#include "proof/nominal.hpp"
#include "proof/extractor_mate.hpp"
#include "proof/verifier.hpp"

#include "test_assert.hpp"
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

using namespace kagero::proof;
using namespace kagero::proof::nominal;

namespace {

int g_pass = 0;
int g_fail = 0;

void check(bool cond, const char* name) {
    kagero_test::record_check(cond);
    if (cond) {
        ++g_pass;
    } else {
        ++g_fail;
        std::cerr << "[FAIL] " << name << "\n";
    }
}

WeightedGameGraph make_sim_game() {
    // simGame (KageroPhase2.lean):
    // Zeroing (0,1) keeps value = 2 via (0,2);
    // zeroing (0,2) keeps value = 2 via (0,1);
    // zeroing BOTH drops value to 1!
    WeightedGameGraph g;
    g.root = 0;
    g.nodes.resize(4);
    g.nodes[0] = {0, DagNodeKind::DEFEND_AND, false, {{"e01", 1}, {"e02", 2}}};
    g.nodes[1] = {1, DagNodeKind::ATTACK_OR, false, {{"e13", 3}}};
    g.nodes[2] = {2, DagNodeKind::ATTACK_OR, false, {{"e23", 3}}};
    g.nodes[3] = {3, DagNodeKind::MATED, false, {}};
    return g;
}

ProofCertificate extract_mate_cert(const std::string& sfen) {
    kagero::Position pos;
    if (!pos.parse_sfen(sfen)) std::abort();
    kagero::DfPnSolver solver;
    kagero::SolverConfig cfg;
    cfg.find_shortest = true;
    cfg.verify_proof = true;
    cfg.generate_proof_cert = true;
    cfg.proof_cert_kind = CertificateKind::MATE;
    auto res = solver.solve(pos, cfg);
    if (res.verdict != kagero::Verdict::MATE ||
        res.proof_status != VerificationStatus::VALID ||
        !res.proof_cert.has_value()) {
        std::abort();
    }
    return *res.proof_cert;
}

// Test 1: Non-confluence counterexample (simGame: thm_27_non_confluence / thm_46_no_greatest_safe_set)
void test_non_confluence_sim_game() {
    auto g = make_sim_game();
    MudaaiCandidate c1{0, 0, 1, "e01", true, false, false};
    MudaaiCandidate c2{0, 1, 2, "e02", true, false, false};

    // Order [c1, c2]: c1 contracted, c2 rejected -> root value 2 preserved
    auto r12 = MudaaiCertifier::certify_graph(g, {c1, c2});
    check(r12.status == VerificationStatus::VALID, "simGame_order_12_valid");
    check(r12.original_root_value == 2 && r12.certified_root_value == 2, "simGame_order_12_val2");
    check(r12.contractions_applied == 1 && r12.contractions_rejected == 1, "simGame_order_12_counts");
    check(r12.steps.size() == 1 && r12.steps[0].move_usi == "e01", "simGame_order_12_picked_e01");

    // Order [c2, c1]: c2 contracted, c1 rejected -> root value 2 preserved
    auto r21 = MudaaiCertifier::certify_graph(g, {c2, c1});
    check(r21.status == VerificationStatus::VALID, "simGame_order_21_valid");
    check(r21.original_root_value == 2 && r21.certified_root_value == 2, "simGame_order_21_val2");
    check(r21.contractions_applied == 1 && r21.contractions_rejected == 1, "simGame_order_21_counts");
    check(r21.steps.size() == 1 && r21.steps[0].move_usi == "e02", "simGame_order_21_picked_e02");

    // Simultaneous deletion violation: verify_contraction_chain rejects contracting both
    std::vector<MudaaiContractionStep> both_steps = {
        {0, 0, 1, "e01", 2, 2, 2, 2, true, true},
        {0, 1, 2, "e02", 2, 1, 2, 1, false, false}
    };
    auto vr = MudaaiCertifier::verify_contraction_chain(g, both_steps, 2);
    check(vr.status == VerificationStatus::INVALID &&
          vr.failure_kind == VerificationFailureKind::BOUND_VIOLATION,
          "simGame_simultaneous_deletion_rejected");
}

// Test 2: Mutually dependent candidates across nested DEFEND_AND nodes
void test_mutually_dependent_nested_candidates() {
    // 0(DEF) -> [1(ATK), 2(ATK)]
    // 1(ATK) -> [3(DEF)], 3(DEF) -> [4(MATED), 6(MATED)] (val=1)
    // 2(ATK) -> [5(DEF)], 5(DEF) -> [4(MATED), 6(MATED)] (val=1)
    // Contracting c1=(0->1) preserves val(0)=3, then c2=(0->2) must be rejected.
    // Contracting c3=(3->4) preserves val(3)=1, then c4=(3->6) must be rejected.
    WeightedGameGraph g;
    g.root = 0;
    g.nodes.resize(7);
    g.nodes[0] = {0, DagNodeKind::DEFEND_AND, false, {{"d01", 1}, {"d02", 2}}};
    g.nodes[1] = {1, DagNodeKind::ATTACK_OR, false, {{"a13", 3}}};
    g.nodes[2] = {2, DagNodeKind::ATTACK_OR, false, {{"a25", 5}}};
    g.nodes[3] = {3, DagNodeKind::DEFEND_AND, false, {{"d34", 4}, {"d36", 6}}};
    g.nodes[4] = {4, DagNodeKind::MATED, false, {}};
    g.nodes[5] = {5, DagNodeKind::DEFEND_AND, false, {{"d54", 4}, {"d56", 6}}};
    g.nodes[6] = {6, DagNodeKind::MATED, false, {}};

    MudaaiCandidate c1{0, 0, 1, "d01", true, false, false};
    MudaaiCandidate c2{0, 1, 2, "d02", true, false, false};
    MudaaiCandidate c3{3, 0, 4, "d34", true, false, false};
    MudaaiCandidate c4{3, 1, 6, "d36", true, false, false};
    auto res = MudaaiCertifier::certify_graph(g, {c1, c2, c3, c4});
    check(res.status == VerificationStatus::VALID, "nested_mutually_dep_valid");
    check(res.original_root_value == 3 && res.certified_root_value == 3, "nested_mutually_dep_val3");
    check(res.contractions_applied == 2 && res.contractions_rejected == 2, "nested_mutually_dep_counts");
}

// Test 3: Real Shogi distant-check (11-ply mate with R*1d on ply 5) with drop + moving interpositions
void test_real_shogi_drop_and_moving_interposition() {
    // Verified 11-ply mate: G*1b 2b1b 1c1b+ 1a1b R*1d ...
    // At ply 5 (R*1d checking 1b across empty 1c), both drops (*1c) and moving interposition (2a1c)
    // are extracted.
    const std::string sfen = "7nk/6pg1/5PPPP/9/9/9/9/9/9 b R2G 1";
    auto cert = extract_mate_cert(sfen);

    auto ext = MudaaiCandidateExtractor::extract(cert);
    check(ext.status == VerificationStatus::VALID, "shogi_distant_extract_valid");
    check(!ext.candidates.empty(), "shogi_distant_has_interpose_candidates");

    bool has_drop = false;
    bool has_moving = false;
    for (const auto& c : ext.candidates) {
        if (c.is_drop) has_drop = true;
        if (c.is_moving_interposition) has_moving = true;
    }
    check(has_drop, "shogi_distant_has_drop_candidate");
    check(has_moving, "shogi_distant_has_moving_candidate");

    // Verify deterministic ordering: node_id DFS order, then move_usi lexicographical
    auto ext2 = MudaaiCandidateExtractor::extract(cert);
    check(ext.candidates.size() == ext2.candidates.size(), "shogi_extract_deterministic_size");
    bool same_order = true;
    for (size_t i = 0; i < ext.candidates.size(); ++i) {
        if (ext.candidates[i].node_id != ext2.candidates[i].node_id ||
            ext.candidates[i].move_usi != ext2.candidates[i].move_usi) {
            same_order = false;
            break;
        }
    }
    check(same_order, "shogi_extract_deterministic_order");

    NominalRequest req;
    req.root_sfen = cert.header.initial_sfen;
    req.strict_cert = cert;
    req.budget.max_pairs = 0;
    req.budget.max_extractions = 0;
    const auto verified = verify_bundle(NominalEvaluator::evaluate(req).bundle);
    check(verified.overall.status == VerificationStatus::VALID, "shogi_distant_bundle_valid");
    check(verified.strict_ub == 11, "shogi_distant_strict_ub_11");
}

// Test 4: Genuine effective interposition must NOT be misclassified as mudaai
void test_genuine_effective_interposition_not_contracted() {
    // Single-node DEFEND_AND with only ONE child (the genuine effective interposition):
    // 0(ATK) -> [1(DEF)], 1(DEF) -> [2(ATK)], 2(ATK) -> [3(MATED)].
    // Contracting (1->2) would drop root value from 3 to 2 -> MUST be rejected!
    WeightedGameGraph g;
    g.root = 0;
    g.nodes.resize(4);
    g.nodes[0] = {0, DagNodeKind::ATTACK_OR, false, {{"a01", 1}}};
    g.nodes[1] = {1, DagNodeKind::DEFEND_AND, false, {{"P*1b", 2}}};
    g.nodes[2] = {2, DagNodeKind::ATTACK_OR, false, {{"a23", 3}}};
    g.nodes[3] = {3, DagNodeKind::MATED, false, {}};

    MudaaiCandidate c{1, 0, 2, "P*1b", true, false, false};
    auto res = MudaaiCertifier::certify_graph(g, {c});
    check(res.status == VerificationStatus::VALID, "genuine_interpose_cert_valid");
    check(res.contractions_applied == 0, "genuine_interpose_never_contracted");
    check(res.contractions_rejected == 1, "genuine_interpose_rejected");
    check(res.certified_root_value == 3, "genuine_interpose_value_preserved");
}

// Test 5: Moving interposition & consecutive interposition graph handling
void test_moving_interposition_classification() {
    // Consecutive interposition (中合/連続合) graph: 0(ATK)->1(DEF: interpose on check 1),
    // 1(DEF) has futile drop P*1b -> 2(ATK)->3(DEF: interpose on check 2)->4(MATED),
    // and effective evasion -> 5(ATK)->6(DEF)->7(ATK)->8(MATED) (longer).
    WeightedGameGraph g;
    g.root = 0;
    g.nodes.resize(9);
    g.nodes[0] = {0, DagNodeKind::ATTACK_OR, false, {{"R*1e", 1}}};
    g.nodes[1] = {1, DagNodeKind::DEFEND_AND, false, {{"P*1b", 2}, {"2a1c", 5}}};
    g.nodes[2] = {2, DagNodeKind::ATTACK_OR, false, {{"1e1b+", 3}}};
    g.nodes[3] = {3, DagNodeKind::DEFEND_AND, false, {{"P*1a", 4}}};
    g.nodes[4] = {4, DagNodeKind::MATED, false, {}};
    g.nodes[5] = {5, DagNodeKind::ATTACK_OR, false, {{"1e1c+", 6}}};
    g.nodes[6] = {6, DagNodeKind::DEFEND_AND, false, {{"L*1b", 7}}};
    g.nodes[7] = {7, DagNodeKind::ATTACK_OR, false, {{"1c1b+", 8}}};
    g.nodes[8] = {8, DagNodeKind::MATED, false, {}};

    // ExactPrice(1 via P*1b) = 3; ExactPrice(1 via 2a1c) = 4 -> root = 5.
    // Contracting P*1b preserves val(1)=4 and root=5;
    // Contracting P*1a on node 3 (only child) drops val(3) -> rejected.
    MudaaiCandidate c_drop{1, 0, 2, "P*1b", true, false, false};
    MudaaiCandidate c_move{1, 1, 5, "2a1c", false, true, false};
    MudaaiCandidate c_consec{3, 0, 4, "P*1a", true, false, false};
    auto cres = MudaaiCertifier::certify_graph(g, {c_drop, c_move, c_consec});
    check(cres.status == VerificationStatus::VALID, "consec_interpose_cert_valid");
    check(cres.original_root_value == 5 && cres.certified_root_value == 5,
          "consec_interpose_value_preserved");
    check(cres.contractions_applied == 1 && cres.contractions_rejected == 2,
          "consec_interpose_only_futile_contracted");
}

// Test 6: Uchifuzume interaction (legal pawn drop check vs forbidden uchifuzume)
void test_uchifuzume_interaction() {
    const std::string sfen = "7lk/7p1/8P/9/9/9/9/9/9 b PG 1";
    auto cert = extract_mate_cert(sfen);
    NominalRequest req;
    req.root_sfen = cert.header.initial_sfen;
    req.strict_cert = cert;
    const auto verified = verify_bundle(NominalEvaluator::evaluate(req).bundle);
    check(verified.overall.status == VerificationStatus::VALID, "uchifuzume_bundle_valid");
    check(verified.strict_ub == 1, "uchifuzume_mate1_preserved");
}

// Test 7: Cycle & path-dependent non-deletion + Fail-closed budget/stop degradation
void test_cycle_history_and_budget_fail_closed() {
    // 7a: Cyclic graph rejected
    WeightedGameGraph cyc;
    cyc.root = 0;
    cyc.nodes.resize(2);
    cyc.nodes[0] = {0, DagNodeKind::DEFEND_AND, false, {{"a", 1}}};
    cyc.nodes[1] = {1, DagNodeKind::ATTACK_OR, false, {{"b", 0}}};
    auto rcyc = MudaaiCertifier::certify_graph(cyc, {{0, 0, 1, "a", true, false, false}});
    check(rcyc.status == VerificationStatus::INVALID &&
          rcyc.failure_kind == VerificationFailureKind::CYCLE_DETECTED &&
          rcyc.degraded_safely,
          "cycle_graph_rejected_safely");

    // 7b: path_dependent DEFEND_AND node never contracted (non-deletion principle)
    auto g = make_sim_game();
    g.nodes[0].path_dependent = true;
    MudaaiCandidate c1{0, 0, 1, "e01", true, false, true};
    auto rpdep = MudaaiCertifier::certify_graph(g, {c1});
    check(rpdep.status == VerificationStatus::VALID, "path_dep_cert_valid");
    check(rpdep.contractions_applied == 0 && rpdep.contractions_rejected == 1,
          "path_dep_never_deleted");

    // 7c: Budget exhaustion (max_steps = 0) -> UNKNOWN, 0 contractions, degraded_safely
    g.nodes[0].path_dependent = false;
    MudaaiBudget b_steps;
    b_steps.max_steps = 0;
    auto r_steps = MudaaiCertifier::certify_graph(g, {c1}, b_steps);
    check(r_steps.status == VerificationStatus::UNKNOWN &&
          r_steps.failure_kind == VerificationFailureKind::VERIFY_NODE_LIMIT &&
          r_steps.contractions_applied == 0 &&
          r_steps.degraded_safely,
          "budget_max_steps_fail_closed");

    // 7d: Deadline expired -> UNKNOWN(VERIFY_TIME_LIMIT), 0 contractions
    MudaaiBudget b_time;
    b_time.force_deadline_expired = true;
    auto r_time = MudaaiCertifier::certify_graph(g, {c1}, b_time);
    check(r_time.status == VerificationStatus::UNKNOWN &&
          r_time.failure_kind == VerificationFailureKind::VERIFY_TIME_LIMIT &&
          r_time.contractions_applied == 0 &&
          r_time.degraded_safely,
          "budget_deadline_fail_closed");

    // 7e: external_stop -> UNKNOWN(VERIFY_EXTERNAL_STOP), 0 contractions
    std::atomic<bool> stop_flag{true};
    MudaaiBudget b_stop;
    b_stop.external_stop = &stop_flag;
    auto r_stop = MudaaiCertifier::certify_graph(g, {c1}, b_stop);
    check(r_stop.status == VerificationStatus::UNKNOWN &&
          r_stop.failure_kind == VerificationFailureKind::VERIFY_EXTERNAL_STOP &&
          r_stop.contractions_applied == 0 &&
          r_stop.degraded_safely,
          "external_stop_fail_closed");
}

// Test 8: Unsupported certificate kinds (NO_MATE / VALUE_LOWER_BOUND) rejected cleanly
void test_unsupported_cert_kinds_rejected() {
    ProofCertificate nm;
    nm.header.certificate_kind = CertificateKind::NO_MATE;
    nm.header.claim = ClaimKind::UNBOUNDED_NO_MATE;
    nm.header.initial_sfen = "8k/9/7P1/9/9/9/9/9/9 b R 1";
    auto ext = MudaaiCandidateExtractor::extract(nm);
    check(ext.status == VerificationStatus::INVALID &&
          ext.failure_kind == VerificationFailureKind::FORBIDDEN_NODE_KIND,
          "nomate_rejected_by_mudaai_extractor");
}

// Test 9: KT vs Independent Oracle comparable-region consistency check
void test_oracle_comparable_region_consistency() {
    if (kagero_test::oracle_skip_requested("oracle_comparable_region_consistency")) return;
    const char* env_oracle = std::getenv("KAGERO_ORACLE_BIN");
    if (!env_oracle || env_oracle[0] == '\0') {
        std::cerr << "Error: KAGERO_ORACLE_BIN is not set (host path fallback removed)\n";
        check(false, "oracle_bin_env_configured");
        return;
    }
    const std::string oracle_bin(env_oracle);
    if (access(oracle_bin.c_str(), X_OK) != 0) {
        std::cerr << "Error: KAGERO_ORACLE_BIN is not executable: " << oracle_bin << "\n";
        check(false, "oracle_bin_executable");
        return;
    }

    struct Case { const char* sfen; uint32_t expected_plies; };
    const Case cases[] = {
        {"7lk/7p1/9/6B2/9/9/9/9/9 b R 1", 1},
        {"7lk/7p1/8P/9/9/9/9/9/9 b PG 1", 1},
    };
    for (const auto& tc : cases) {
        auto cert = extract_mate_cert(tc.sfen);
        NominalRequest req;
        req.root_sfen = cert.header.initial_sfen;
        req.strict_cert = cert;
        const auto verified = verify_bundle(NominalEvaluator::evaluate(req).bundle);
        check(verified.overall.status == VerificationStatus::VALID, "oracle_interop_bundle_valid");
        check(verified.strict_ub == tc.expected_plies, "oracle_interop_kt_plies");

        int pipefd[2] = {-1, -1};
        const bool pipe_ok = (pipe(pipefd) == 0);
        check(pipe_ok, "oracle_interop_pipe");
        if (!pipe_ok) continue;

        pid_t pid = fork();
        check(pid >= 0, "oracle_interop_fork");
        if (pid < 0) {
            close(pipefd[0]);
            close(pipefd[1]);
            continue;
        }
        if (pid == 0) {
            close(pipefd[0]);
            if (dup2(pipefd[1], STDOUT_FILENO) < 0) _exit(126);
            close(pipefd[1]);
            std::string a0 = oracle_bin;
            std::string a1 = "--sfen";
            std::string a2 = tc.sfen;
            std::string a3 = "--max-plies";
            std::string a4 = "3";
            char* argv[] = {a0.data(), a1.data(), a2.data(), a3.data(), a4.data(), nullptr};
            execv(oracle_bin.c_str(), argv);
            _exit(127);
        }
        close(pipefd[1]);
        std::string out;
        char buf[512];
        for (;;) {
            ssize_t n = read(pipefd[0], buf, sizeof(buf));
            if (n > 0) {
                out.append(buf, static_cast<size_t>(n));
            } else if (n == 0) {
                break;
            } else if (errno != EINTR) {
                break;
            }
        }
        close(pipefd[0]);
        int status = 0;
        pid_t w = -1;
        do {
            w = waitpid(pid, &status, 0);
        } while (w < 0 && errno == EINTR);
        const bool exited_ok = (w == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
        check(exited_ok, "oracle_interop_exit0");
        check(out.find("\"verdict\":\"MATE\"") != std::string::npos, "oracle_interop_verdict_mate");
        check(out.find("\"plies\":" + std::to_string(tc.expected_plies)) != std::string::npos,
              "oracle_interop_plies_match");
    }
}

} // namespace

int main() {
    test_non_confluence_sim_game();
    test_mutually_dependent_nested_candidates();
    test_real_shogi_drop_and_moving_interposition();
    test_genuine_effective_interposition_not_contracted();
    test_moving_interposition_classification();
    test_uchifuzume_interaction();
    test_cycle_history_and_budget_fail_closed();
    test_unsupported_cert_kinds_rejected();
    test_oracle_comparable_region_consistency();

    std::cout << "test_phase2f: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
    kagero_test::print_summary("test_phase2f", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
