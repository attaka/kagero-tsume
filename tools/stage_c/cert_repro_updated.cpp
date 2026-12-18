#include "../../tests/test_assert.hpp"
#include "proof/extractor_lb.hpp"
#include "proof/extractor_mate.hpp"
#include "proof/mudaai_certifier.hpp"
#include "proof/nominal.hpp"
#include "proof/verifier.hpp"

#include <algorithm>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

using namespace kagero::proof;
using namespace kagero::proof::nominal;

static bool contains_move(const std::vector<rules::UsiMove>& moves, const char* move) {
    const auto parsed = rules::parse_usi_move(move);
    KAGERO_TEST_REQUIRE(parsed.has_value());
    return std::find(moves.begin(), moves.end(), *parsed) != moves.end();
}

int main() {
    std::cout << std::unitbuf;

    // AGY-01: dual-king defender uchifuzume & single-king attacker uchifuzume
    Ruleset dual = Ruleset::core_v1();
    dual.king_mode = KingMode::DUAL_KING;
    const std::string reverse_sfen = "4BR1Sk/5BS1n/5r1KN/6LNL/9/9/n8/ll7/ggggss3 b - 1";
    const auto reverse = parse_sfen_checked(reverse_sfen, dual, Color::BLACK);
    KAGERO_TEST_REQUIRE(reverse.status.status == VerificationStatus::VALID);
    const auto check_opt = rules::parse_usi_move("4b3c");
    KAGERO_TEST_REQUIRE(check_opt.has_value());
    KAGERO_TEST_REQUIRE(contains_move(rules::generate_legal_checks(reverse.key, dual), "4b3c"));
    const auto after = rules::apply_move(reverse.key, *check_opt);
    const auto pawn_opt = rules::parse_usi_move("P*2b");
    KAGERO_TEST_REQUIRE(pawn_opt.has_value());
    const auto after_pawn = rules::apply_move(after, *pawn_opt);
    KAGERO_TEST_REQUIRE(rules::is_in_check(after_pawn, Color::BLACK));
    KAGERO_TEST_REQUIRE(rules::generate_legal_evasions(after_pawn, dual).empty());
    // Defender P*2b delivering checkmate is still forbidden as uchifuzume or illegal evasion
    const bool def_ev = contains_move(rules::generate_legal_evasions(after, dual), "P*2b");
    const bool def_gen = contains_move(rules::generate_shogi_legal_moves(after, dual), "P*2b");
    KAGERO_TEST_REQUIRE(def_ev == def_gen);
    std::cout << "AGY-01 defender P*2b legal evasion=" << def_ev << " general=" << def_gen << "\n";

    const std::string attack_sfen = "8k/6B2/7G1/9/9/9/9/9/9 b P 1";
    const auto attack = parse_sfen_checked(attack_sfen, Ruleset::core_v1(), Color::BLACK);
    KAGERO_TEST_REQUIRE(attack.status.status == VerificationStatus::VALID);
    const auto attack_drop = rules::parse_usi_move("P*1b");
    KAGERO_TEST_REQUIRE(attack_drop.has_value());
    const auto after_att_drop = rules::apply_move(attack.key, *attack_drop);
    KAGERO_TEST_REQUIRE(rules::is_in_check(after_att_drop, Color::WHITE));
    KAGERO_TEST_REQUIRE(rules::generate_legal_evasions(after_att_drop, Ruleset::core_v1()).empty());
    KAGERO_TEST_REQUIRE(!contains_move(rules::generate_legal_checks(attack.key, Ruleset::core_v1()), "P*1b"));
    KAGERO_TEST_REQUIRE(!contains_move(rules::generate_shogi_legal_moves(attack.key, Ruleset::core_v1()), "P*1b"));
    std::cout << "AGY-01 attacker P*1b forbidden verified\n";

    // AGY-02: SatBound MAX_FINITE overflow + 3-ply shortest integration across LB k=0..3
    const auto max_u32 = std::numeric_limits<uint32_t>::max();
    const auto near_max_opt = SatBound::finite(max_u32 - 2);
    KAGERO_TEST_REQUIRE(near_max_opt.has_value());
    auto witness = sat_add1(*near_max_opt);
    KAGERO_TEST_REQUIRE(!witness.overflow && witness.bound.is_finite() && witness.bound.value() == max_u32 - 1);
    witness = sat_add1(witness.bound);
    KAGERO_TEST_REQUIRE(witness.overflow && witness.bound.is_finite() && witness.bound.value() == max_u32 - 1);
    KAGERO_TEST_REQUIRE(!SatBound::finite(max_u32).has_value() && !meets_lower_bound(SatBound::infinite(), max_u32));
    KAGERO_TEST_REQUIRE(sat_add1(SatBound::infinite()).bound.is_infinite());

    const std::string three_sfen = "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1";
    MateExtractionRequest ub;
    ub.initial_sfen = three_sfen;
    ub.kind = CertificateKind::VALUE_UPPER_BOUND;
    ub.bound_plies = 3;
    const auto ub_ext = MateDagExtractor::extract(ub);
    KAGERO_TEST_REQUIRE(ub_ext.status == ExtractionStatus::EXTRACTED && ub_ext.cert.has_value());
    const ProofCertificate ub_cert = *ub_ext.cert;

    for (uint32_t k = 0; k <= 3; ++k) {
        LowerBoundExtractionRequest lb;
        lb.initial_sfen = three_sfen;
        lb.bound_plies = k;
        const auto lb_ext = LowerBoundDagExtractor::extract(lb);
        const auto integrated = ShortestProofIntegrator::integrate(ub_ext.cert, lb_ext.cert);
        std::cout << "AGY-02 LB request=" << k
                  << " extraction=" << to_string(lb_ext.status)
                  << " integrated=" << to_string(integrated.status) << "\n";
        if (k == 0) {
            KAGERO_TEST_REQUIRE(lb_ext.status == ExtractionStatus::EXTRACTED);
            KAGERO_TEST_REQUIRE(integrated.status == ShortestProofStatus::UNDETERMINED_GAP);
        } else if (k == 1 || k == 2) {
            KAGERO_TEST_REQUIRE(lb_ext.status == ExtractionStatus::EXTRACTED);
            KAGERO_TEST_REQUIRE(integrated.shortest_certified && integrated.certified_shortest_plies == 3u);
        } else {
            KAGERO_TEST_REQUIRE(lb_ext.status == ExtractionStatus::FAILED);
            KAGERO_TEST_REQUIRE(!integrated.shortest_certified);
        }
    }

    VerifyBudget fake_overflow;
    fake_overflow.simulate_sat_bound_overflow = true;
    LowerBoundExtractionRequest lb2;
    lb2.initial_sfen = three_sfen;
    lb2.bound_plies = 2;
    const auto lb2_ext = LowerBoundDagExtractor::extract(lb2);
    KAGERO_TEST_REQUIRE(lb2_ext.status == ExtractionStatus::EXTRACTED && lb2_ext.cert.has_value());
    const auto overflow = IndependentVerifier::verify(*lb2_ext.cert, fake_overflow);
    KAGERO_TEST_REQUIRE(overflow.status == VerificationStatus::UNKNOWN &&
                        overflow.failure_kind == VerificationFailureKind::VERIFY_BOUND_OVERFLOW);

    // AGY-03 & AGY-08: Mudaai graph invariance, transcript replay, reachability, rollback
    const WeightedGameGraph shared{0, {
        {0, DagNodeKind::DEFEND_AND, false, {{"a", 1}, {"b", 1}}},
        {1, DagNodeKind::MATED, false, {}}
    }};
    const std::vector<MudaaiCandidate> candidates{{0, 0, 1, "fake"}, {0, 1, 1, "b"}};
    const auto original = MudaaiCertifier::certify_graph(shared, candidates);
    KAGERO_TEST_REQUIRE(original.status == VerificationStatus::VALID && original.contractions_applied == 1);
    KAGERO_TEST_REQUIRE(original.contractions_rejected == 1 &&
                        original.final_edge_costs[0] == (std::vector<uint8_t>{0, 1}));

    auto reordered = shared;
    std::reverse(reordered.nodes.begin(), reordered.nodes.end());
    const auto storage_only = MudaaiCertifier::certify_graph(reordered, candidates);
    KAGERO_TEST_REQUIRE(storage_only.status == VerificationStatus::VALID && storage_only.steps.size() == 1);
    KAGERO_TEST_REQUIRE(storage_only.final_edge_costs[1] == original.final_edge_costs[0]);
    KAGERO_TEST_REQUIRE(storage_only.certified_root_value == original.certified_root_value);

    auto renamed = shared;
    renamed.root = 1;
    renamed.nodes[0].id = 1;
    renamed.nodes[1].id = 0;
    for (auto& edge : renamed.nodes[0].edges) edge.child = 0;
    std::swap(renamed.nodes[0], renamed.nodes[1]);
    const auto permuted = MudaaiCertifier::certify_graph(renamed, {{1, 0, 0, "fake"}, {1, 1, 0, "b"}});
    KAGERO_TEST_REQUIRE(permuted.status == VerificationStatus::VALID && permuted.steps.size() == 1);
    KAGERO_TEST_REQUIRE(permuted.final_edge_costs[1] == original.final_edge_costs[0]);
    KAGERO_TEST_REQUIRE(permuted.certified_root_value == original.certified_root_value);

    auto forged = original.steps;
    forged[0].child_id = 9;
    forged[0].move_usi = "forged";
    forged[0].local_preserved = false;
    forged[0].global_preserved = false;
    forged[0].node_value_after = 99;
    const auto forged_replay = MudaaiCertifier::verify_contraction_chain(shared, forged, 1);
    KAGERO_TEST_REQUIRE(forged_replay.status == VerificationStatus::INVALID);

    const WeightedGameGraph disconnected{0, {
        {0, DagNodeKind::MATED, false, {}},
        {1, DagNodeKind::DEFEND_AND, false, {{"x", 1}}}
    }};
    const auto invalid_cycle = MudaaiCertifier::certify_graph(disconnected, {{1, 0, 1, "x"}});
    const auto invalid_replay = MudaaiCertifier::verify_contraction_chain(disconnected, invalid_cycle.steps, 0);
    KAGERO_TEST_REQUIRE(invalid_cycle.status == VerificationStatus::INVALID);
    KAGERO_TEST_REQUIRE(invalid_replay.status == VerificationStatus::INVALID);

    auto bad_edge = shared;
    bad_edge.nodes[0].edges[0].child = 2;
    KAGERO_TEST_REQUIRE(MudaaiCertifier::certify_graph(bad_edge, {}).status != VerificationStatus::VALID);

    auto reachable_cycle = disconnected;
    reachable_cycle.root = 1;
    KAGERO_TEST_REQUIRE(MudaaiCertifier::certify_graph(reachable_cycle, {}).status != VerificationStatus::VALID);

    MudaaiBudget one;
    one.max_steps = 1;
    const auto interrupted = MudaaiCertifier::certify_graph(shared, candidates, one);
    KAGERO_TEST_REQUIRE(interrupted.status == VerificationStatus::UNKNOWN);

    MudaaiBudget forced;
    forced.force_deadline_expired = true;
    const auto forced_zero = MudaaiCertifier::certify_graph(shared, {}, forced);
    KAGERO_TEST_REQUIRE(forced_zero.contractions_applied == 0);
    std::cout << "AGY-08 forced deadline, zero candidates=" << to_string(forced_zero.status) << "\n";
    const auto forced_cand = MudaaiCertifier::certify_graph(shared, candidates, forced);
    KAGERO_TEST_REQUIRE(forced_cand.status == VerificationStatus::UNKNOWN &&
                        forced_cand.failure_kind == VerificationFailureKind::VERIFY_TIME_LIMIT &&
                        forced_cand.contractions_applied == 0);

    WeightedGameGraph deep;
    constexpr uint32_t count = 100'000;
    deep.nodes.reserve(count);
    for (uint32_t i = 0; i + 1 < count; ++i) {
        deep.nodes.push_back({i, i % 2 == 0 ? DagNodeKind::ATTACK_OR : DagNodeKind::DEFEND_AND,
                              false, {{"x", i + 1}}});
    }
    deep.nodes.push_back({count - 1, DagNodeKind::MATED, false, {}});
    const auto deep_res = MudaaiCertifier::certify_graph(deep, {});
    const auto deep_replay = MudaaiCertifier::verify_contraction_chain(deep, {}, count - 1);
    KAGERO_TEST_REQUIRE(deep_res.status == VerificationStatus::VALID && deep_res.certified_root_value == count - 1);
    KAGERO_TEST_REQUIRE(deep_replay.status == VerificationStatus::VALID);

    // AGY-10: F06 (remaining-hand complementation consistency), non-mover already checked,
    // JSON roundtrip (std::optional<std::string> API under RULING-06)
    MateExtractionRequest f06_req;
    f06_req.initial_sfen = "7lk/7n1/7R1/6B2/9/9/9/9/9 b - 1";
    f06_req.kind = CertificateKind::VALUE_UPPER_BOUND;
    f06_req.bound_plies = 1;
    const auto f06_1 = MateDagExtractor::extract(f06_req);
    KAGERO_TEST_REQUIRE(f06_1.status == ExtractionStatus::FAILED && !f06_1.cert.has_value());
    f06_req.bound_plies = 3;
    const auto f06_3 = MateDagExtractor::extract(f06_req);
    KAGERO_TEST_REQUIRE(f06_3.status == ExtractionStatus::EXTRACTED && f06_3.cert.has_value());
    const auto f06_ver = IndependentVerifier::verify(*f06_3.cert);
    KAGERO_TEST_REQUIRE(f06_ver.status == VerificationStatus::VALID);

    f06_req.initial_sfen = "8k/9/8R/9/9/9/9/9/9 b - 1";
    const auto invalid_sfen = MateDagExtractor::extract(f06_req);
    KAGERO_TEST_REQUIRE(invalid_sfen.status == ExtractionStatus::FAILED &&
                        invalid_sfen.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);

    const auto json_opt = ProofStore::certificate_to_json(ub_cert);
    KAGERO_TEST_REQUIRE(json_opt.has_value());
    ProofCertificate recovered;
    const auto parsed = parse_certificate_json(*json_opt, recovered);
    KAGERO_TEST_REQUIRE(parsed.status == VerificationStatus::VALID);
    const auto json_opt_2 = ProofStore::certificate_to_json(recovered);
    KAGERO_TEST_REQUIRE(json_opt_2.has_value() && *json_opt == *json_opt_2);
    const auto replay = IndependentVerifier::verify(recovered);
    KAGERO_TEST_REQUIRE(replay.status == VerificationStatus::VALID);

    ProofCertificate bad_ruleset = ub_cert;
    bad_ruleset.header.ruleset.uchifuzume = static_cast<UchifuzumeMode>(99);
    KAGERO_TEST_REQUIRE(!ProofStore::certificate_to_json(bad_ruleset).has_value());

    MateExtractionRequest json_case;
    json_case.initial_sfen = "7kl/9/7P1/9/9/9/9/9/9 b G 1";
    const auto json_mate = MateDagExtractor::extract(json_case);
    KAGERO_TEST_REQUIRE(json_mate.status == ExtractionStatus::EXTRACTED && json_mate.cert.has_value());
    ProofCertificate unk_cert = *json_mate.cert;
    unk_cert.header.ruleset.king_mode = KingMode::UNKNOWN;
    unk_cert.header.ruleset.defender_hand_mode = DefenderHandMode::EXPLICIT;
    const auto direct_ruleset = IndependentVerifier::verify(unk_cert);
    KAGERO_TEST_REQUIRE(direct_ruleset.status == VerificationStatus::UNKNOWN);
    KAGERO_TEST_REQUIRE(!ProofStore::certificate_to_json(unk_cert).has_value());

    // AGY-04: independently verify the real-shogi strict mate upper bound.
    MateExtractionRequest unbounded;
    unbounded.initial_sfen = three_sfen;
    const auto mate = MateDagExtractor::extract(unbounded);
    KAGERO_TEST_REQUIRE(mate.status == ExtractionStatus::EXTRACTED && mate.cert.has_value());
    NominalRequest req;
    req.root_sfen = three_sfen;
    req.strict_cert = *mate.cert;
    const auto verified = verify_bundle(NominalEvaluator::evaluate(req).bundle);
    KAGERO_TEST_REQUIRE(verified.overall.status == VerificationStatus::VALID &&
                        verified.strict_ub == 3);

    std::cout << "cert_repro_updated: ALL PASSED\n";
    kagero_test::print_summary("cert_repro_updated");
    return 0;
}
