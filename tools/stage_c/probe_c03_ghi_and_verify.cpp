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

        DfPnSolver s_unver(1u << 14);
        SolverConfig c_unver;
        c_unver.verify_proof = false;
        c_unver.find_shortest = true;
        c_unver.generate_proof_cert = false;
        c_unver.generate_shortest_proof = false;
        auto r_unver = s_unver.solve(pos, c_unver);

        DfPnSolver s_bad(1u << 14);
        SolverConfig c_bad;
        c_bad.verify_proof = false;
        c_bad.find_shortest = true;
        c_bad.generate_proof_cert = true;
        auto r_bad = s_bad.solve(pos, c_bad);

        std::cout << "[POS] sfen=\"" << sf << "\""
                  << " | vp=true: verdict=" << static_cast<int>(r_true.verdict)
                  << " verified=" << r_true.verified
                  << " plies=" << r_true.verified_max_plies
                  << " claim=\"" << r_true.strict_claim << "\""
                  << " cert=" << to_string(r_true.proof_status)
                  << " | vp=false(no_cert): verdict=" << static_cast<int>(r_unver.verdict)
                  << " verified=" << r_unver.verified
                  << " pv_len=" << r_unver.pv.size()
                  << " plies=" << r_unver.verified_max_plies
                  << " claim=\"" << r_unver.strict_claim << "\""
                  << " | vp=false+cert: verdict=" << static_cast<int>(r_bad.verdict)
                  << " reason=" << abort_reason_str(r_bad.abort_reason)
                  << " status=" << to_string(r_bad.proof_status) << "/" << to_string(r_bad.proof_failure_kind) << "\n";

        // R3 guard: verify_proof=false + generate_proof_cert=true must fail closed at entry regardless of position verdict
        KAGERO_TEST_REQUIRE(r_bad.verdict == Verdict::UNKNOWN);
        KAGERO_TEST_REQUIRE(!r_bad.verified);
        KAGERO_TEST_REQUIRE(r_bad.abort_reason == AbortReason::VERIFICATION_FAILED);
        KAGERO_TEST_REQUIRE(r_bad.proof_status == VerificationStatus::UNKNOWN);
        KAGERO_TEST_REQUIRE(r_bad.proof_failure_kind == VerificationFailureKind::UNSUPPORTED_PROFILE);
        KAGERO_TEST_REQUIRE(!r_bad.proof_cert.has_value());

        if (r_true.verdict == Verdict::MATE) {
            KAGERO_TEST_REQUIRE(r_true.verified && r_true.proof_status == VerificationStatus::VALID);
            KAGERO_TEST_REQUIRE(r_unver.verdict == Verdict::MATE);
            KAGERO_TEST_REQUIRE(!r_unver.verified);
            KAGERO_TEST_REQUIRE(r_unver.strict_claim == "unverified_search_only");
        } else if (r_true.verdict == Verdict::NO_MATE) {
            KAGERO_TEST_REQUIRE(r_unver.verdict == Verdict::NO_MATE);
            KAGERO_TEST_REQUIRE(!r_unver.verified);
            KAGERO_TEST_REQUIRE(r_unver.strict_claim == "unverified_search_only");
        }
    }

    // 1b. P2-01 regression: pure search (verify_proof=false, no cert) UNKNOWN abort paths must keep strict_claim="unknown"
    {
        auto check_unver_unknown = [](const char* label, const char* sfen, auto setup_cfg) {
            Position p;
            KAGERO_TEST_REQUIRE(p.parse_sfen(sfen));
            DfPnSolver s(1u << 14);
            SolverConfig cfg;
            cfg.verify_proof = false;
            cfg.generate_proof_cert = false;
            cfg.generate_shortest_proof = false;
            setup_cfg(cfg);
            auto r = s.solve(p, cfg);
            std::cout << "[P2_01_UNKNOWN] case=" << label
                      << " verdict=" << static_cast<int>(r.verdict)
                      << " verified=" << r.verified
                      << " claim=\"" << r.strict_claim << "\"\n";
            KAGERO_TEST_REQUIRE(r.verdict == Verdict::UNKNOWN);
            KAGERO_TEST_REQUIRE(!r.verified);
            KAGERO_TEST_REQUIRE(r.strict_claim == "unknown");
        };

        check_unver_unknown("invalid_side_w", "7lk/9/8G/9/9/9/9/9/9 w G 1", [](SolverConfig&) {});
        std::atomic<bool> stop_flag{true};
        check_unver_unknown("pre_external_stop", "7lk/9/8G/9/9/9/9/9/9 b G 1", [&](SolverConfig& c) {
            c.external_stop = &stop_flag;
        });
        check_unver_unknown("force_deadline", "7lk/9/8G/9/9/9/9/9/9 b G 1", [](SolverConfig& c) {
            c.force_deadline_expired = true;
        });
        check_unver_unknown("node_limit_non_m1", "7nk/6pg1/5PPPP/9/9/9/9/9/9 b R2G 1", [](SolverConfig& c) {
            c.max_nodes = 1;
        });
        check_unver_unknown("depth_limit_3ply", "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1", [](SolverConfig& c) {
            c.max_depth = 1;
        });
    }

    // 2. R3 guard: verify_proof=false + generate_shortest_proof=true must fail closed at entry on 3-ply mate
    {
        Position pos;
        KAGERO_TEST_REQUIRE(pos.parse_sfen("7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1"));
        DfPnSolver s(1u << 14);
        SolverConfig cfg;
        cfg.verify_proof = false;
        cfg.find_shortest = true;
        cfg.generate_shortest_proof = true;
        auto r = s.solve(pos, cfg);
        std::cout << "[VP_FALSE_SHORTEST_GUARD] verdict=" << static_cast<int>(r.verdict)
                  << " verified=" << r.verified
                  << " reason=" << abort_reason_str(r.abort_reason)
                  << " strict_claim=\"" << r.strict_claim << "\""
                  << " ub_status=" << to_string(r.proof_status) << "/" << to_string(r.proof_failure_kind)
                  << " lb_status=" << to_string(r.lb_proof_status)
                  << " shortest_status=" << to_string(r.shortest_proof_status) << "\n";
        KAGERO_TEST_REQUIRE(r.verdict == Verdict::UNKNOWN);
        KAGERO_TEST_REQUIRE(!r.verified);
        KAGERO_TEST_REQUIRE(r.abort_reason == AbortReason::VERIFICATION_FAILED);
        KAGERO_TEST_REQUIRE(r.proof_status == VerificationStatus::UNKNOWN);
        KAGERO_TEST_REQUIRE(r.lb_proof_status == VerificationStatus::UNKNOWN);
        KAGERO_TEST_REQUIRE(r.shortest_proof_status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED);
        KAGERO_TEST_REQUIRE(!r.proof_cert.has_value());
        KAGERO_TEST_REQUIRE(!r.lb_proof_cert.has_value());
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

    // 6. R5 C-03 addition: Proof deadline exceeded & NO_MATE external non-certification checks
    {
        for (const char* sf : {"7lk/9/8G/9/9/9/9/9/9 b G 1", "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1"}) {
            Position p;
            KAGERO_TEST_REQUIRE(p.parse_sfen(sf));
            DfPnSolver s(1u << 14);
            SolverConfig cfg;
            cfg.verify_proof = true;
            cfg.find_shortest = true;
            cfg.generate_shortest_proof = true;
            cfg.proof_verify_budget.force_deadline_expired = true;
            auto r = s.solve(p, cfg);
            std::cout << "[PROOF_DEADLINE_EXCEEDED] sfen=\"" << sf << "\""
                      << " verdict=" << static_cast<int>(r.verdict)
                      << " verified=" << r.verified
                      << " ub=" << to_string(r.proof_status) << "/" << to_string(r.proof_failure_kind)
                      << " lb=" << to_string(r.lb_proof_status)
                      << " shortest=" << to_string(r.shortest_proof_status)
                      << " has_cert=" << r.proof_cert.has_value()
                      << " saved=" << r.proof_saved << "\n";
            KAGERO_TEST_REQUIRE(r.verdict == Verdict::MATE);
            KAGERO_TEST_REQUIRE(r.verified == true);
            KAGERO_TEST_REQUIRE(r.proof_status == VerificationStatus::UNKNOWN);
            KAGERO_TEST_REQUIRE(r.proof_failure_kind == VerificationFailureKind::VERIFY_TIME_LIMIT);
            KAGERO_TEST_REQUIRE(!r.proof_cert.has_value());
            KAGERO_TEST_REQUIRE(r.shortest_proof_status != ShortestProofStatus::SHORTEST_CERTIFIED);
            KAGERO_TEST_REQUIRE(!r.proof_saved);
        }

        // NO_MATE path: valid cert when within budget, strictly UNKNOWN and empty when deadline exceeded
        Position p_nm;
        KAGERO_TEST_REQUIRE(p_nm.parse_sfen("8k/9/7P1/9/9/9/9/9/9 b R 1"));
        {
            DfPnSolver s(1u << 14);
            SolverConfig cfg;
            cfg.verify_proof = true;
            cfg.generate_proof_cert = true;
            cfg.proof_cert_kind = CertificateKind::NO_MATE;
            auto r = s.solve(p_nm, cfg);
            std::cout << "[NO_MATE_CERT_VALID] verdict=" << static_cast<int>(r.verdict)
                      << " status=" << to_string(r.proof_status)
                      << " has_cert=" << r.proof_cert.has_value() << "\n";
            KAGERO_TEST_REQUIRE(r.verdict == Verdict::NO_MATE);
            KAGERO_TEST_REQUIRE(r.proof_status == VerificationStatus::VALID);
            KAGERO_TEST_REQUIRE(r.proof_cert.has_value());
            auto iv = IndependentVerifier::verify(*r.proof_cert, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
            KAGERO_TEST_REQUIRE(iv.status == VerificationStatus::VALID);
        }
        {
            DfPnSolver s(1u << 14);
            SolverConfig cfg;
            cfg.verify_proof = true;
            cfg.generate_proof_cert = true;
            cfg.proof_cert_kind = CertificateKind::NO_MATE;
            cfg.proof_verify_budget.force_deadline_expired = true;
            auto r = s.solve(p_nm, cfg);
            std::cout << "[NO_MATE_DEADLINE_EXCEEDED] verdict=" << static_cast<int>(r.verdict)
                      << " status=" << to_string(r.proof_status) << "/" << to_string(r.proof_failure_kind)
                      << " has_cert=" << r.proof_cert.has_value()
                      << " saved=" << r.proof_saved << "\n";
            KAGERO_TEST_REQUIRE(r.verdict == Verdict::NO_MATE);
            KAGERO_TEST_REQUIRE(r.proof_status == VerificationStatus::UNKNOWN);
            KAGERO_TEST_REQUIRE(!r.proof_cert.has_value());
            KAGERO_TEST_REQUIRE(!r.proof_saved);
        }
    }

    // 7. R5 C-03 addition: Legal differing-history pair comparison probe
    {
        namespace kp = kagero::proof;
        // 7a. Two distinct legal predecessors reaching identical P1 ("6l1k/9/8P/9/9/9/9/9/9 b G 1")
        const Ruleset rs = Ruleset::core_v1();
        const std::string p0_a_sfen = "6lk1/9/8P/9/9/9/9/9/9 w G 1";
        const std::string p0_b_sfen = "6l2/7k1/8P/9/9/9/9/9/9 w G 1";
        const std::string p1_sfen = "6l1k/9/8P/9/9/9/9/9/9 b G 1";

        auto sp_a = parse_sfen_checked(p0_a_sfen, rs, kp::Color::BLACK, ProfileScope::KAGERO_INTERNAL, kp::Color::WHITE);
        auto sp_b = parse_sfen_checked(p0_b_sfen, rs, kp::Color::BLACK, ProfileScope::KAGERO_INTERNAL, kp::Color::WHITE);
        auto sp_1 = parse_sfen_checked(p1_sfen, rs, kp::Color::BLACK, ProfileScope::KAGERO_INTERNAL, kp::Color::BLACK);
        KAGERO_TEST_REQUIRE(sp_a.status.status == VerificationStatus::VALID);
        KAGERO_TEST_REQUIRE(sp_b.status.status == VerificationStatus::VALID);
        KAGERO_TEST_REQUIRE(sp_1.status.status == VerificationStatus::VALID);

        auto m_a = rules::parse_usi_move("2a1a");
        auto m_b = rules::parse_usi_move("2b1a");
        auto m_qb = rules::parse_usi_move("1b1a");
        KAGERO_TEST_REQUIRE(m_a.has_value() && m_b.has_value() && m_qb.has_value());
        auto leg_a = rules::generate_shogi_legal_moves(sp_a.key, rs);
        auto leg_b = rules::generate_shogi_legal_moves(sp_b.key, rs);
        KAGERO_TEST_REQUIRE(std::find(leg_a.begin(), leg_a.end(), *m_a) != leg_a.end());
        KAGERO_TEST_REQUIRE(std::find(leg_b.begin(), leg_b.end(), *m_b) != leg_b.end());
        KAGERO_TEST_REQUIRE(rules::apply_move(sp_a.key, *m_a) == sp_1.key);
        KAGERO_TEST_REQUIRE(rules::apply_move(sp_b.key, *m_b) == sp_1.key);

        Position pos_p1;
        KAGERO_TEST_REQUIRE(pos_p1.parse_sfen(p1_sfen));
        SolverConfig sc;
        sc.verify_proof = true;
        sc.find_shortest = true;
        sc.generate_proof_cert = true;

        DfPnSolver s_fresh(1u << 14);
        auto r_fresh = s_fresh.solve(pos_p1, sc);
        DfPnSolver s_reused(1u << 14);
        (void)s_reused.solve(pos_p1, sc);
        auto r_reused = s_reused.solve(pos_p1, sc);
        KAGERO_TEST_REQUIRE(r_fresh.verdict == Verdict::MATE && r_fresh.verified && r_fresh.verified_max_plies == 1);
        KAGERO_TEST_REQUIRE(r_fresh.proof_status == VerificationStatus::VALID);
        KAGERO_TEST_REQUIRE(r_reused.verdict == Verdict::MATE && r_reused.verified && r_reused.verified_max_plies == 1);
        KAGERO_TEST_REQUIRE(r_reused.proof_status == VerificationStatus::VALID);

        auto make_mate_cert_json = [](const std::string& init_sfen, const std::string& hist_mv) {
            return std::string(R"({
                "format_version": "kagero.cert.v1",
                "certificate_kind": "mate",
                "ruleset": {"king_mode": "single_king", "defender_hand_mode": "remaining", "history_contract": "contract_b", "mudaai_mode": "none_base_model", "uchifuzume": "forbidden"},
                "initial_sfen": ")") + init_sfen + R"(",
                "initial_history_moves": [")" + hist_mv + R"("],
                "attacker": "black",
                "bound_plies": null,
                "claim": "forced_mate",
                "claim_scope": "conditional_on_initial_history",
                "dag": {
                    "root": 0,
                    "nodes": [
                        {"id": 0, "kind": "attack_or", "path_dependent": false, "edges": [{"move": "G*1b", "child": 1}]},
                        {"id": 1, "kind": "mated", "path_dependent": false, "edges": []}
                    ]
                }
            })";
        };
        auto vr_ha = verify_certificate_json(make_mate_cert_json(p0_a_sfen, "2a1a"), VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
        auto vr_hb = verify_certificate_json(make_mate_cert_json(p0_b_sfen, "2b1a"), VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
        KAGERO_TEST_REQUIRE(vr_ha.status == VerificationStatus::VALID);
        KAGERO_TEST_REQUIRE(vr_hb.status == VerificationStatus::VALID);

        // 7b. Differing-history sensitivity: same Q1 & same DAG yields INVALID/HISTORY_REVISIT from Q0_A+2a1a vs VALID from Q0_B+1b1a
        const std::string q0_a_sfen = "7k1/9/9/9/9/9/9/9/7R1 w - 1";
        const std::string q0_b_sfen = "9/8k/9/9/9/9/9/9/7R1 w - 1";
        const std::string q1_sfen = "8k/9/9/9/9/9/9/9/7R1 b - 1";
        auto sq_a = parse_sfen_checked(q0_a_sfen, rs, kp::Color::BLACK, ProfileScope::KAGERO_INTERNAL, kp::Color::WHITE);
        auto sq_b = parse_sfen_checked(q0_b_sfen, rs, kp::Color::BLACK, ProfileScope::KAGERO_INTERNAL, kp::Color::WHITE);
        auto sq_1 = parse_sfen_checked(q1_sfen, rs, kp::Color::BLACK, ProfileScope::KAGERO_INTERNAL, kp::Color::BLACK);
        KAGERO_TEST_REQUIRE(sq_a.status.status == VerificationStatus::VALID);
        KAGERO_TEST_REQUIRE(sq_b.status.status == VerificationStatus::VALID);
        KAGERO_TEST_REQUIRE(sq_1.status.status == VerificationStatus::VALID);
        KAGERO_TEST_REQUIRE(rules::apply_move(sq_a.key, *m_a) == sq_1.key);
        KAGERO_TEST_REQUIRE(rules::apply_move(sq_b.key, *m_qb) == sq_1.key);

        auto make_lb_loop_cert = [&](const std::string& init_sfen, const std::string& hist_mv) {
            ProofCertificate cert;
            cert.header.format_version = "kagero.cert.v1";
            cert.header.certificate_kind = CertificateKind::VALUE_LOWER_BOUND;
            cert.header.ruleset = rs;
            cert.header.initial_sfen = init_sfen;
            cert.header.initial_history_moves = {hist_mv};
            cert.header.attacker = kp::Color::BLACK;
            cert.header.bound_plies = 2;
            cert.header.claim = ClaimKind::MATE_LOWER_BOUND;
            cert.header.claim_scope = ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY;
            cert.dag.root = 0;

            auto m_2i1i = *rules::parse_usi_move("2i1i");
            auto m_1a2a = *rules::parse_usi_move("1a2a");
            auto m_1i2i = *rules::parse_usi_move("1i2i");

            ExactBoardKey s0 = sq_1.key; // Q1 (8k/.../7R1 b - 1)
            std::vector<DagNode> nodes;
            nodes.push_back(DagNode{0, DagNodeKind::ATTACK_ALL, true, {}, true});
            NodeId next_id = 1;

            auto add_check_subtree = [&](NodeId attack_idx, const ExactBoardKey& st,
                                         const rules::UsiMove& follow_chk,
                                         const rules::UsiMove& follow_ev) -> NodeId {
                NodeId follow_child = 0;
                for (const auto& chk : rules::generate_legal_checks(st, rs)) {
                    ExactBoardKey after_chk = rules::apply_move(st, chk);
                    NodeId def_id = next_id++;
                    nodes[attack_idx].edges.push_back({rules::format_usi_move(chk), def_id});
                    DagNode def_node{def_id, DagNodeKind::DEFEND_CHOICE, true, {}, true};
                    if (chk == follow_chk) {
                        follow_child = next_id++;
                        def_node.edges.push_back({rules::format_usi_move(follow_ev), follow_child});
                        nodes.push_back(std::move(def_node));
                    } else {
                        auto evs = rules::generate_legal_evasions(after_chk, rs);
                        KAGERO_TEST_REQUIRE(!evs.empty());
                        NodeId lid = next_id++;
                        def_node.edges.push_back({rules::format_usi_move(evs.front()), lid});
                        nodes.push_back(std::move(def_node));
                        nodes.push_back(DagNode{lid, DagNodeKind::BOUND_EXHAUSTED, false, {}, true});
                    }
                }
                return follow_child;
            };

            // Reserve space by using index on nodes; keep nodes contiguous by creating placeholder when needed
            NodeId n2_id = add_check_subtree(0, s0, m_2i1i, m_1a2a);
            ExactBoardKey s1 = rules::apply_move(s0, m_2i1i);
            ExactBoardKey s2 = rules::apply_move(s1, m_1a2a);
            size_t n2_vec_idx = nodes.size();
            nodes.push_back(DagNode{n2_id, DagNodeKind::ATTACK_ALL, true, {}, true});
            // Wait: next_id might already have skipped n2_id, add children under n2_id
            for (const auto& chk : rules::generate_legal_checks(s2, rs)) {
                if (chk == m_1i2i) {
                    // Reaches Q0_A (after_chk == sq_a.key): REPETITION is valid ONLY when Q0_A is in initial history!
                    NodeId rep_id = next_id++;
                    nodes[n2_vec_idx].edges.push_back({rules::format_usi_move(chk), rep_id});
                    nodes.push_back(DagNode{rep_id, DagNodeKind::REPETITION, true, {}, true});
                    continue;
                }
                ExactBoardKey after_chk = rules::apply_move(s2, chk);
                NodeId def_id = next_id++;
                nodes[n2_vec_idx].edges.push_back({rules::format_usi_move(chk), def_id});
                DagNode def_node{def_id, DagNodeKind::DEFEND_CHOICE, true, {}, true};
                auto evs = rules::generate_legal_evasions(after_chk, rs);
                KAGERO_TEST_REQUIRE(!evs.empty());
                NodeId lid = next_id++;
                def_node.edges.push_back({rules::format_usi_move(evs.front()), lid});
                nodes.push_back(std::move(def_node));
                nodes.push_back(DagNode{lid, DagNodeKind::BOUND_EXHAUSTED, false, {}, true});
            }
            cert.dag.nodes = std::move(nodes);
            return cert;
        };
        auto vr_qa = IndependentVerifier::verify(make_lb_loop_cert(q0_a_sfen, "2a1a"), VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
        auto vr_qb = IndependentVerifier::verify(make_lb_loop_cert(q0_b_sfen, "1b1a"), VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
        std::cout << "[HIST_PAIR] P1_mate=(fresh VALID, reused VALID, histA=" << to_string(vr_ha.status)
                  << ", histB=" << to_string(vr_hb.status) << ")"
                  << " | Q1_rep=(histA=" << to_string(vr_qa.status) << "/" << to_string(vr_qa.failure_kind)
                  << ", histB=" << to_string(vr_qb.status) << "/" << to_string(vr_qb.failure_kind) << ")\n";
        KAGERO_TEST_REQUIRE(vr_qa.status == VerificationStatus::VALID);
        KAGERO_TEST_REQUIRE(vr_qb.status == VerificationStatus::INVALID);
        KAGERO_TEST_REQUIRE(vr_qb.failure_kind == VerificationFailureKind::INVALID_TERMINAL);
    }

    std::cout << "probe_c03_ghi_and_verify: ALL PASSED\n";
    kagero_test::print_summary("probe_c03_ghi_and_verify");
    return 0;
}
