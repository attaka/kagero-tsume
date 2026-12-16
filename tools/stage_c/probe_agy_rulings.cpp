#define main kagero_cli_main_unused
#include "../../src/kagero_tsume.cpp"
#undef main

#include "../../tests/test_assert.hpp"
#include "proof/extractor_lb.hpp"
#include "proof/extractor_mate.hpp"
#include "proof/extractor_nomate.hpp"
#include "proof/mudaai_certifier.hpp"
#include "proof/verifier.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

using namespace kagero;
using namespace kagero::proof;

static std::string read_text_file(const std::string& p) {
    std::ifstream ifs(p);
    KAGERO_TEST_REQUIRE(ifs.good());
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

static void probe_agy03() {
    WeightedGameGraph g{0, {
        {0, DagNodeKind::DEFEND_AND, false, {{"a", 1}, {"b", 1}}},
        {1, DagNodeKind::MATED, false, {}}
    }};
    auto r1 = MudaaiCertifier::certify_graph(g, {{0, 0, 1, "a", true, false, false}});
    KAGERO_TEST_REQUIRE(r1.status == VerificationStatus::VALID && r1.steps.size() == 1);
    auto r_replay = MudaaiCertifier::verify_contraction_chain(g, r1.steps, r1.certified_root_value);
    KAGERO_TEST_REQUIRE(r_replay.status == VerificationStatus::VALID);

    // Tamper transcript fields -> must reject
    {
        auto forged = r1.steps;
        forged[0].move_usi = "forged";
        KAGERO_TEST_REQUIRE(MudaaiCertifier::verify_contraction_chain(g, forged, r1.certified_root_value).status == VerificationStatus::INVALID);
    }
    // Unreachable component must be rejected
    WeightedGameGraph unreach{0, {
        {0, DagNodeKind::MATED, false, {}},
        {1, DagNodeKind::DEFEND_AND, false, {{"x", 1}}}
    }};
    KAGERO_TEST_REQUIRE(MudaaiCertifier::certify_graph(unreach, {}).status == VerificationStatus::INVALID);
    std::cout << "[PROBE_PASS] AGY-03\n";
}

static void probe_agy04(const std::string& root) {
    // RULING-07 + simGame non-confluence: moving interpositions never algebraically shortcutted
    WeightedGameGraph sim{0, {
        {0, DagNodeKind::DEFEND_AND, false, {{"e01", 1}, {"e02", 2}}},
        {1, DagNodeKind::ATTACK_OR, false, {{"e13", 3}}},
        {2, DagNodeKind::ATTACK_OR, false, {{"e23", 3}}},
        {3, DagNodeKind::MATED, false, {}}
    }};
    auto r = MudaaiCertifier::certify_graph(sim, {
        {0, 0, 1, "e01", true, false, false},
        {0, 1, 2, "e02", true, false, false},
    });
    KAGERO_TEST_REQUIRE(r.status == VerificationStatus::VALID && r.certified_root_value == 2);
    KAGERO_TEST_REQUIRE(r.contractions_applied == 1 && r.contractions_rejected == 1);
    std::string spec = read_text_file(root + "/docs/PHASE2F_MUDAAI_SPEC.md");
    KAGERO_TEST_REQUIRE(spec.find("RULING-07") != std::string::npos || spec.find("移動合") != std::string::npos);
    std::cout << "[PROBE_PASS] AGY-04\n";
}

static void probe_agy06() {
    // 1. Poisoned ST_PROVEN TT entry downgraded to UNKNOWN (VERIFICATION_FAILED)
    DfPnSolver s(1u << 14);
    Position p;
    KAGERO_TEST_REQUIRE(p.parse_sfen("8k/9/7P1/9/9/9/9/9/9 b R 1")); // NO_MATE position
    KAGERO_TEST_REQUIRE(s.test_verification_failure_downgrade_regression(p));

    // 2. Truncated search + post-truncation reuse on same solver must match fresh solver
    Position p3;
    KAGERO_TEST_REQUIRE(p3.parse_sfen("7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1"));
    {
        SolverConfig trunc_cfg;
        trunc_cfg.max_nodes = 1;
        trunc_cfg.find_shortest = true;
        trunc_cfg.verify_proof = true;
        auto r_trunc = s.solve(p3, trunc_cfg);
        KAGERO_TEST_REQUIRE(r_trunc.verdict == Verdict::UNKNOWN);
    }
    SolverConfig cfg;
    cfg.verify_proof = true;
    cfg.find_shortest = true;
    auto r = s.solve(p3, cfg);
    DfPnSolver fresh(1u << 14);
    auto r_fresh = fresh.solve(p3, cfg);
    KAGERO_TEST_REQUIRE(r.verdict == Verdict::MATE && r.verified && r.verified_max_plies == 3);
    KAGERO_TEST_REQUIRE(r_fresh.verdict == Verdict::MATE && r_fresh.verified && r_fresh.verified_max_plies == 3);
    KAGERO_TEST_REQUIRE(r.pv.size() == 3 && r.pv == r_fresh.pv);
    std::cout << "[PROBE_PASS] AGY-06\n";
}

static void probe_agy10() {
    // F06: remaining defender hand complemented in BOTH extractor and verifier; strict_hint_only fail-closed; certificate_to_json optional
    MateExtractionRequest f06;
    f06.initial_sfen = "7lk/7n1/7R1/6B2/9/9/9/9/9 b - 1";
    f06.kind = CertificateKind::VALUE_UPPER_BOUND;
    f06.bound_plies = 3;
    auto ext_f06 = MateDagExtractor::extract(f06);
    KAGERO_TEST_REQUIRE(ext_f06.status == ExtractionStatus::EXTRACTED && ext_f06.cert.has_value());
    KAGERO_TEST_REQUIRE(IndependentVerifier::verify(*ext_f06.cert).status == VerificationStatus::VALID);

    f06.initial_sfen = "6Rlk/9/8R/9/9/9/9/9/9 b R 1"; // piece conservation overflow
    KAGERO_TEST_REQUIRE(MateDagExtractor::extract(f06).status == ExtractionStatus::FAILED);

    MateExtractionRequest sh;
    sh.initial_sfen = "7lk/9/8G/9/9/9/9/9/9 b G 1";
    sh.kind = CertificateKind::MATE;
    sh.strict_hint_only = true;
    auto ext_sh = MateDagExtractor::extract(sh);
    KAGERO_TEST_REQUIRE(ext_sh.status == ExtractionStatus::FAILED && !ext_sh.cert.has_value());

    sh.strict_hint_only = false;
    auto ext_ok = MateDagExtractor::extract(sh);
    KAGERO_TEST_REQUIRE(ext_ok.status == ExtractionStatus::EXTRACTED && ext_ok.cert.has_value());
    auto js_ok = ProofStore::certificate_to_json(*ext_ok.cert);
    KAGERO_TEST_REQUIRE(js_ok.has_value());
    ProofCertificate bad = *ext_ok.cert;
    bad.header.ruleset.king_mode = KingMode::UNKNOWN;
    KAGERO_TEST_REQUIRE(!ProofStore::certificate_to_json(bad).has_value());
    std::cout << "[PROBE_PASS] AGY-10\n";
}

static void probe_agy11() {
    // Null btt_/bdom_ guard: solve with sakui_mode on 1-ply mate & direct path without crash
    DfPnSolver s(1u << 14);
    Position p1;
    KAGERO_TEST_REQUIRE(p1.parse_sfen("7lk/9/8G/9/9/9/9/9/9 b G 1"));
    SolverConfig cfg;
    cfg.find_shortest = true;
    cfg.verify_proof = true;
    cfg.sakui_mode = true;
    auto r = s.solve(p1, cfg);
    KAGERO_TEST_REQUIRE(r.verdict == Verdict::MATE && r.verified && r.verified_max_plies == 1);

    // Note: Per GMN-00 Stage D precondition ruling, BTT re-architecture & USI ancestor propagation
    // remain separated post-main engineering tasks; btt_/bdom_ null guards prevent UB.
    std::cout << "[PROBE_PASS] AGY-11\n";
}

static void probe_ruling_01() {
    // SatBound Option 1: Finite(k) <=> L*(P) >= k + 1
    auto fin0 = SatBound::finite(0);
    auto fin1 = SatBound::finite(1);
    auto fin2 = SatBound::finite(2);
    KAGERO_TEST_REQUIRE(fin0.has_value() && fin1.has_value() && fin2.has_value());
    KAGERO_TEST_REQUIRE(meets_lower_bound(*fin1, 1));
    KAGERO_TEST_REQUIRE(!meets_lower_bound(*fin0, 1));
    KAGERO_TEST_REQUIRE(classify_shortest_bounds(3u, *fin1) == ShortestProofStatus::SHORTEST_CERTIFIED);
    KAGERO_TEST_REQUIRE(classify_shortest_bounds(3u, *fin0) == ShortestProofStatus::UNDETERMINED_GAP);
    KAGERO_TEST_REQUIRE(classify_shortest_bounds(3u, *fin2) == ShortestProofStatus::SHORTEST_CERTIFIED);
    KAGERO_TEST_REQUIRE(classify_shortest_bounds(3u, *SatBound::finite(3)) == ShortestProofStatus::REJECTED_CONTRADICTION);
    std::cout << "[PROBE_PASS] RULING-01\n";
}

static void probe_ruling_02() {
    // Option A: VALUE_LOWER_BOUND requires path_dependent field; MATE forbids cycles via active ancestors
    const std::string j_no_pd = R"({
        "format_version":"kagero.cert.v1","certificate_kind":"value_lower_bound",
        "ruleset":{"king_mode":"single_king","defender_hand_mode":"remaining","history_contract":"contract_b","mudaai_mode":"none_base_model","uchifuzume":"forbidden"},
        "initial_sfen":"4k4/9/4P4/9/9/9/9/9/9 b G 1","initial_history_moves":[],"attacker":"black",
        "bound_plies":0,"claim":"mate_lower_bound","claim_scope":"positional_and_history",
        "dag":{"root":0,"nodes":[{"id":0,"kind":"bound_exhausted","edges":[]}]}
    })";
    auto vr = verify_certificate_json(j_no_pd);
    KAGERO_TEST_REQUIRE(vr.status == VerificationStatus::INVALID);
    std::cout << "[PROBE_PASS] RULING-02\n";
}

static void probe_ruling_03(const std::string& root) {
    std::string dec = read_text_file(root + "/docs/PHASE2_DECISIONS.md");
    KAGERO_TEST_REQUIRE(dec.find("RULING-03") != std::string::npos);
    KAGERO_TEST_REQUIRE(dec.find("5e590b6") != std::string::npos);
    KAGERO_TEST_REQUIRE(dec.find("HOLD") != std::string::npos);
    std::cout << "[PROBE_PASS] RULING-03\n";
}

static void probe_ruling_04() {
    MateExtractionRequest r;
    r.kind = CertificateKind::MATE;
    r.ruleset = Ruleset::core_v1();
    r.initial_sfen = "7Pk/9/8G/9/9/9/9/9/9 b G 1"; // dead-end pawn caught by parse_sfen_checked
    auto ext = MateDagExtractor::extract(r);
    KAGERO_TEST_REQUIRE(ext.status == ExtractionStatus::FAILED &&
                        ext.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    std::cout << "[PROBE_PASS] RULING-04\n";
}

static void probe_ruling_05() {
    auto fin = [](uint32_t v) { return *SatBound::finite(v); };
    KAGERO_TEST_REQUIRE(classify_shortest_bounds(1u, fin(0u)) == ShortestProofStatus::SHORTEST_CERTIFIED);
    KAGERO_TEST_REQUIRE(classify_shortest_bounds(2u, fin(1u)) == ShortestProofStatus::UNDETERMINED_GAP);
    KAGERO_TEST_REQUIRE(classify_shortest_bounds(2u, fin(2u)) == ShortestProofStatus::REJECTED_CONTRADICTION);
    KAGERO_TEST_REQUIRE(classify_shortest_bounds(5u, fin(3u)) == ShortestProofStatus::SHORTEST_CERTIFIED);
    KAGERO_TEST_REQUIRE(classify_shortest_bounds(5u, fin(4u)) == ShortestProofStatus::SHORTEST_CERTIFIED);
    KAGERO_TEST_REQUIRE(classify_shortest_bounds(5u, SatBound::infinite()) == ShortestProofStatus::REJECTED_CONTRADICTION);
    std::cout << "[PROBE_PASS] RULING-05\n";
}

static void probe_ruling_06() {
    // Separation of ExtractionStatus vs VerificationStatus::VALID & NO_MATE + UB contradiction
    MateExtractionRequest req_ub1;
    req_ub1.kind = CertificateKind::VALUE_UPPER_BOUND;
    req_ub1.initial_sfen = "7lk/9/8G/9/9/9/9/9/9 b G 1";
    req_ub1.bound_plies = 1;
    auto ub1 = MateDagExtractor::extract(req_ub1);
    KAGERO_TEST_REQUIRE(ub1.status == ExtractionStatus::EXTRACTED && ub1.cert.has_value());

    NoMateExtractionRequest req_nm;
    req_nm.initial_sfen = "7kl/9/7G1/9/9/9/9/9/9 b P 1";
    auto nm = NoMateDagExtractor::extract(req_nm);
    KAGERO_TEST_REQUIRE(nm.status == ExtractionStatus::EXTRACTED && nm.cert.has_value());
    auto nm_only = ShortestProofIntegrator::integrate(std::nullopt, nm.cert);
    KAGERO_TEST_REQUIRE(nm_only.status == ShortestProofStatus::LB_ONLY);
    KAGERO_TEST_REQUIRE(nm_only.proven_lower_bound.has_value() && !nm_only.proven_lower_bound->is_finite());

    // Strict hint only in LB and NO_MATE
    LowerBoundExtractionRequest lbr;
    lbr.initial_sfen = "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1";
    lbr.bound_plies = 2;
    lbr.strict_hint_only = true;
    KAGERO_TEST_REQUIRE(LowerBoundDagExtractor::extract(lbr).status == ExtractionStatus::FAILED);
    req_nm.strict_hint_only = true;
    KAGERO_TEST_REQUIRE(NoMateDagExtractor::extract(req_nm).status == ExtractionStatus::FAILED);
    std::cout << "[PROBE_PASS] RULING-06\n";
}

static void probe_ruling_07(const std::string& root) {
    // RULING-07: Moving interpositions must undergo exhaustive re-evaluation, no algebraic shortcut
    WeightedGameGraph g{0, {
        {0, DagNodeKind::ATTACK_OR, false, {{"R*1e", 1}}},
        {1, DagNodeKind::DEFEND_AND, false, {{"P*1b", 2}, {"2a1c", 5}}},
        {2, DagNodeKind::ATTACK_OR, false, {{"1e1b+", 3}}},
        {3, DagNodeKind::DEFEND_AND, false, {{"P*1a", 4}}},
        {4, DagNodeKind::MATED, false, {}},
        {5, DagNodeKind::ATTACK_OR, false, {{"1e1c+", 6}}},
        {6, DagNodeKind::DEFEND_AND, false, {{"L*1b", 7}}},
        {7, DagNodeKind::ATTACK_OR, false, {{"1c1b+", 8}}},
        {8, DagNodeKind::MATED, false, {}},
    }};
    auto r = MudaaiCertifier::certify_graph(g, {
        {1, 0, 2, "P*1b", true, false, false},
        {1, 1, 5, "2a1c", false, true, false},
    });
    KAGERO_TEST_REQUIRE(r.status == VerificationStatus::VALID && r.certified_root_value == 5);
    KAGERO_TEST_REQUIRE(r.contractions_applied == 1 && r.contractions_rejected == 1);
    std::string dec = read_text_file(root + "/docs/PHASE2_DECISIONS.md");
    KAGERO_TEST_REQUIRE(dec.find("RULING-07") != std::string::npos);
    std::cout << "[PROBE_PASS] RULING-07\n";
}

static void probe_ruling_08(const std::string& root) {
    std::string dec = read_text_file(root + "/docs/PHASE2_DECISIONS.md");
    std::string prep = read_text_file(root + "/docs/PHASE2G_SAKUI_PREP.md");
    KAGERO_TEST_REQUIRE(dec.find("RULING-08") != std::string::npos);
    KAGERO_TEST_REQUIRE(prep.find("O5") != std::string::npos);
    std::cout << "[PROBE_PASS] RULING-08\n";
}

static void probe_ruling_09(const std::string& root) {
    std::string dec = read_text_file(root + "/docs/PHASE2_DECISIONS.md");
    std::string prep = read_text_file(root + "/docs/PHASE2G_SAKUI_PREP.md");
    KAGERO_TEST_REQUIRE(dec.find("RULING-09") != std::string::npos);
    KAGERO_TEST_REQUIRE(prep.find("COMPLETE_SAKUI_CERTIFIED") != std::string::npos);
    std::cout << "[PROBE_PASS] RULING-09\n";
}

static void probe_ruling_10(const std::string& root) {
    std::string dec = read_text_file(root + "/docs/PHASE2_DECISIONS.md");
    KAGERO_TEST_REQUIRE(dec.find("RULING-10") != std::string::npos);
    KAGERO_TEST_REQUIRE(dec.find("exp/phase2d-lb-perf") != std::string::npos);
    std::cout << "[PROBE_PASS] RULING-10\n";
}

int main(int argc, char** argv) {
    std::string id = "all";
    std::string root = ".";
    for (int i = 1; i + 1 < argc; ++i) {
        std::string a = argv[i];
        if (a == "--id") id = argv[++i];
        else if (a == "--root") root = argv[++i];
    }

    auto run_id = [&](const std::string& target) -> bool {
        if (target == "AGY-03") { probe_agy03(); return true; }
        if (target == "AGY-04") { probe_agy04(root); return true; }
        if (target == "AGY-06") { probe_agy06(); return true; }
        if (target == "AGY-10") { probe_agy10(); return true; }
        if (target == "AGY-11") { probe_agy11(); return true; }
        if (target == "RULING-01") { probe_ruling_01(); return true; }
        if (target == "RULING-02") { probe_ruling_02(); return true; }
        if (target == "RULING-03") { probe_ruling_03(root); return true; }
        if (target == "RULING-04") { probe_ruling_04(); return true; }
        if (target == "RULING-05") { probe_ruling_05(); return true; }
        if (target == "RULING-06") { probe_ruling_06(); return true; }
        if (target == "RULING-07") { probe_ruling_07(root); return true; }
        if (target == "RULING-08") { probe_ruling_08(root); return true; }
        if (target == "RULING-09") { probe_ruling_09(root); return true; }
        if (target == "RULING-10") { probe_ruling_10(root); return true; }
        return false;
    };

    if (id == "all") {
        const std::vector<std::string> all_ids = {
            "AGY-03", "AGY-04", "AGY-06", "AGY-10", "AGY-11",
            "RULING-01", "RULING-02", "RULING-03", "RULING-04", "RULING-05",
            "RULING-06", "RULING-07", "RULING-08", "RULING-09", "RULING-10",
        };
        for (const auto& t : all_ids) {
            KAGERO_TEST_REQUIRE(run_id(t));
        }
    } else {
        if (!run_id(id)) {
            std::cerr << "Error: unknown probe id: " << id << "\n";
            return 2;
        }
    }
    kagero_test::print_summary("probe_agy_rulings");
    return 0;
}
