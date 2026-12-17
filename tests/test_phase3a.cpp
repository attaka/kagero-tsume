// Phase 3-1: edge prices (kagero.cert.v2) in the independent verifier, the JSON format and the
// lower-bound extractor (PHASE3_SPEC.md §2.1, §3.1, §5.1). Synthetic positions only.
#include "proof/extractor_lb.hpp"
#include "proof/extractor_mate.hpp"
#include "proof/verifier.hpp"

#include "test_assert.hpp"
#include <iostream>
#include <string>
#include <vector>

using namespace kagero::proof;

namespace {

int g_pass = 0;
int g_fail = 0;

void check(bool cond, const std::string& name, const std::string& detail = "") {
    kagero_test::record_check(cond);
    if (cond) {
        ++g_pass;
        std::cout << "[PASS] " << name << "\n";
    } else {
        ++g_fail;
        std::cout << "[FAIL] " << name;
        if (!detail.empty()) std::cout << " (" << detail << ")";
        std::cout << "\n";
    }
}

// White king 1a, black silver 3b (covers 2a), black gold 2c (covers 1b, 2b). After R*1c the only
// evasions are drops at 1b, and 1c1b / 1c1b+ / 2c1b capture the interposed piece with mate.
const char* ROOT_SFEN = "8k/6S2/7G1/9/9/9/9/9/9 b R 1";

ExactBoardKey parse_key(const std::string& sfen, Color turn) {
    auto r = parse_sfen_checked(sfen, Ruleset::core_v1(), Color::BLACK, ProfileScope::KAGERO_INTERNAL, turn);
    KAGERO_TEST_REQUIRE(r.status.status == VerificationStatus::VALID);
    return r.key;
}

// P = root after R*1c (defender to move).
ExactBoardKey parent_key() {
    return rules::apply_move(parse_key(ROOT_SFEN, Color::BLACK), *rules::parse_usi_move("R*1c"));
}

std::string parent_sfen() {
    return MateDagExtractor::exact_key_to_sfen(parent_key(), 2);
}

std::vector<std::string> interposition_drops() {
    std::vector<std::string> out;
    const ExactBoardKey p = parent_key();
    for (const auto& m : rules::generate_legal_evasions(p, Ruleset::core_v1())) {
        if (pricing::is_interposition(p, m, Ruleset::core_v1())) out.push_back(rules::format_usi_move(m));
    }
    return out;
}

// Unit-cost mate certificate: R*1c, every interposition at 1b, then 1c1b mates.
ProofCertificate mate_cert_3ply() {
    MateExtractionRequest req;
    req.kind = CertificateKind::MATE;
    req.initial_sfen = ROOT_SFEN;
    req.attacker = Color::BLACK;
    req.strict_hint_only = true;
    req.hint_fn = [](const ExactBoardKey& k, int) -> std::vector<std::string> {
        if (k.hand_count(Color::BLACK, PieceType::ROOK) > 0) return {"R*1c"};
        return {"1c1b"};
    };
    auto ext = MateDagExtractor::extract(req);
    KAGERO_TEST_REQUIRE(ext.status == ExtractionStatus::EXTRACTED && ext.cert.has_value());
    return *ext.cert;
}

PriceSpec zero_set_for(const std::vector<std::string>& drops, const std::string& capture) {
    PriceSpec s;
    s.mode = PriceMode::ZERO_SET;
    for (const auto& d : drops) s.pairs.push_back({parent_sfen(), d, capture});
    return s;
}

VerificationResult reprice_and_verify(ProofCertificate cert, const PriceSpec& spec, ProofCertificate* out = nullptr) {
    cert.header.price = spec;
    auto ar = pricing::assign_edge_costs(cert);
    if (ar.status != VerificationStatus::VALID) return ar;
    if (out) *out = cert;
    return IndependentVerifier::verify(cert);
}

LowerBoundExtractionResult lb_after_interposition(const PriceSpec& spec, uint32_t d) {
    LowerBoundExtractionRequest req;
    req.initial_sfen = ROOT_SFEN;
    req.initial_history_moves = {"R*1c", "P*1b"};
    req.attacker = Color::BLACK;
    req.bound_plies = d;
    req.price = spec;
    return LowerBoundDagExtractor::extract(req);
}

} // namespace

int main() {
    const auto drops = interposition_drops();
    check(drops.size() >= 6 && pricing::is_interposition(parent_key(), *rules::parse_usi_move("P*1b"), Ruleset::core_v1()),
          "Fixture_only_interpositions_at_1b", std::to_string(drops.size()));
    check(!pricing::is_interposition(parse_key(ROOT_SFEN, Color::BLACK), *rules::parse_usi_move("R*1c"), Ruleset::core_v1()),
          "Fixture_attacker_move_is_not_interposition");

    const ProofCertificate base = mate_cert_3ply();
    {
        auto v = IndependentVerifier::verify(base);
        check(v.status == VerificationStatus::VALID && v.proven_upper_bound == 3, "V1_unit_mate_value_3");
    }

    // 1. Priced UB: zeroing every (P, X*1b, 1c1b) lowers the strategy cost to 2.
    {
        ProofCertificate priced;
        auto v = reprice_and_verify(base, zero_set_for(drops, "1c1b"), &priced);
        check(v.status == VerificationStatus::VALID && v.proven_upper_bound == 2 &&
              priced.header.format_version == CERT_FORMAT_V2, "V2_all_pairs_zero_ub_2");
    }
    // 2. Max over defences: zeroing only P*1b keeps the other branches at 3.
    {
        auto v = reprice_and_verify(base, zero_set_for({"P*1b"}, "1c1b"));
        check(v.status == VerificationStatus::VALID && v.proven_upper_bound == 3, "V2_single_pair_zero_keeps_max_3");
    }
    // 3. ONE_SET with an empty list zeroes every designated pair.
    {
        PriceSpec s;
        s.mode = PriceMode::ONE_SET;
        auto v = reprice_and_verify(base, s);
        check(v.status == VerificationStatus::VALID && v.proven_upper_bound == 2, "V2_one_set_empty_all_zero");
    }
    // 4. JSON round trip.
    {
        ProofCertificate priced;
        reprice_and_verify(base, zero_set_for(drops, "1c1b"), &priced);
        auto json = ProofStore::certificate_to_json(priced);
        auto v = json ? verify_certificate_json(*json) : VerificationResult{};
        check(json.has_value() && json->find("\"cost\": 0") != std::string::npos &&
              v.status == VerificationStatus::VALID && v.proven_upper_bound == 2, "V2_json_round_trip");
        // Mutant: flip one 0-cost edge to 1 -> PRICE_MISMATCH.
        std::string mut = *json;
        mut.replace(mut.find("\"cost\": 0"), 9, "\"cost\": 1");
        auto vm = verify_certificate_json(mut);
        check(vm.status == VerificationStatus::INVALID && vm.failure_kind == VerificationFailureKind::PRICE_MISMATCH,
              "Mutant_v2_cost_flip_rejected");
    }
    // 5. Mutants on in-memory certificates.
    {
        ProofCertificate m = base;
        m.dag.nodes[1].edges[0].cost = 0; // v1 with a 0-cost edge
        auto v1 = IndependentVerifier::verify(m);
        ProofCertificate priced;
        reprice_and_verify(base, zero_set_for({"P*1b"}, "1c1b"), &priced);
        for (auto& n : priced.dag.nodes)
            for (auto& e : n.edges) e.cost = 0; // claim every edge free
        auto v2 = IndependentVerifier::verify(priced);
        check(v1.failure_kind == VerificationFailureKind::PRICE_MISMATCH &&
              v2.failure_kind == VerificationFailureKind::PRICE_MISMATCH, "Mutant_unpriced_zero_edges_rejected");
    }
    // 6. Header / JSON fail-closed rules.
    {
        ProofCertificate m = base;
        m.header.format_version = CERT_FORMAT_V2; // v2 without price spec
        auto a = IndependentVerifier::verify(m);
        ProofCertificate n = base;
        n.header.price = zero_set_for({"P*1b"}, "1c1b"); // price spec under v1
        auto b = IndependentVerifier::verify(n);
        PriceSpec bogus;
        bogus.mode = PriceMode::ZERO_SET;
        bogus.pairs.push_back({parent_sfen(), "1a2b", "1c1b"}); // king move, not an interposition
        auto c = reprice_and_verify(base, bogus);
        check(a.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN &&
              b.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN &&
              c.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, "Header_v2_price_consistency");

        auto json = *ProofStore::certificate_to_json(base);
        std::string with_cost = json;
        with_cost.replace(with_cost.find("\"child\": "), 9, "\"cost\": 1, \"child\": ");
        auto r1 = verify_certificate_json(with_cost);
        check(r1.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, "Json_v1_rejects_cost_field");
    }
    // 7. Priced lower bound from P·a (root context = interposition P*1b).
    {
        PriceSpec ones;
        ones.mode = PriceMode::ONE_SET; // S = all pairs except the listed capturing checks
        for (const char* c : {"1c1b", "1c1b+", "2c1b"}) ones.pairs.push_back({parent_sfen(), "P*1b", c});
        auto ok = lb_after_interposition(ones, 0);
        auto v = ok.cert ? IndependentVerifier::verify(*ok.cert) : VerificationResult{};
        check(ok.status == ExtractionStatus::EXTRACTED && v.status == VerificationStatus::VALID,
              "LB_v2_no_zero_capture_proves_d0");

        PriceSpec rook_only = ones;
        rook_only.pairs.pop_back(); // 2c1b stays free and mates at cost 0
        auto bad = lb_after_interposition(rook_only, 0);
        check(bad.status == ExtractionStatus::FAILED && !bad.cert.has_value(), "LB_v2_zero_capture_mate_fails_closed");

        // Forge: reuse the valid certificate under the weaker price spec.
        ProofCertificate forged = *ok.cert;
        forged.header.price = rook_only;
        auto vf = IndependentVerifier::verify(forged);
        check(vf.status == VerificationStatus::INVALID && vf.failure_kind == VerificationFailureKind::INVALID_TERMINAL,
              "Mutant_LB_bound_exhausted_with_zero_mate_rejected");

        auto unit = lb_after_interposition(PriceSpec{}, 0);
        check(unit.status == ExtractionStatus::EXTRACTED && unit.cert->header.format_version == CERT_FORMAT_V1,
              "LB_v1_unchanged_without_price");
    }
    // 8. Priced LB through ATTACK_ALL with 0-cost edges: from the root, with every pair free the
    //    lower bound d = 1 (no mate within 1) is refuted by R*1b; d = 0 holds.
    {
        LowerBoundExtractionRequest req;
        req.initial_sfen = ROOT_SFEN;
        req.attacker = Color::BLACK;
        req.bound_plies = 0;
        req.price.mode = PriceMode::ONE_SET;
        auto r = LowerBoundDagExtractor::extract(req);
        auto v = r.cert ? IndependentVerifier::verify(*r.cert) : VerificationResult{};
        check(r.status == ExtractionStatus::EXTRACTED && v.status == VerificationStatus::VALID, "LB_v2_root_d0");
    }

    // 9. Priced ATTACK_ALL recursion: without the gold, 1c1b after P*1b is check but not mate (Kx1b).
    //    With every pair free, L*_S(P·a) >= 2 is proven through a 0-cost ATTACK_ALL edge.
    {
        const char* sfen2 = "8k/6S2/9/9/9/9/9/9/9 b R 1";
        LowerBoundExtractionRequest req;
        req.initial_sfen = sfen2;
        req.initial_history_moves = {"R*1c", "P*1b"};
        req.attacker = Color::BLACK;
        req.bound_plies = 1;
        req.price.mode = PriceMode::ONE_SET;
        auto r = LowerBoundDagExtractor::extract(req);
        auto v = r.cert ? IndependentVerifier::verify(*r.cert) : VerificationResult{};
        bool has_zero = false;
        if (r.cert) {
            const auto& root = r.cert->dag.nodes[r.cert->dag.root];
            for (const auto& e : root.edges) has_zero = has_zero || e.cost == 0;
        }
        check(r.status == ExtractionStatus::EXTRACTED && v.status == VerificationStatus::VALID && has_zero &&
              v.proven_lower_bound == *SatBound::finite(1), "LB_v2_attack_all_zero_edge_d1");
        if (r.cert) {
            ProofCertificate m = *r.cert;
            for (auto& e : m.dag.nodes[m.dag.root].edges) e.cost = 1;
            auto vm = IndependentVerifier::verify(m);
            ProofCertificate n = *r.cert;
            n.header.price = PriceSpec{PriceMode::ZERO_SET, {}};
            auto vn = IndependentVerifier::verify(n);
            check(vm.failure_kind == VerificationFailureKind::PRICE_MISMATCH &&
                  vn.failure_kind == VerificationFailureKind::PRICE_MISMATCH, "Mutant_LB_price_spec_swap_rejected");
        }
    }

    std::cout << "Summary: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
    kagero_test::print_summary("test_phase3a", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
