// Phase 4 prerequisite: header root_move restriction (kagero.cert.v2) in the lower-bound extractor,
// JSON round trip and the independent verifier. Synthetic positions only.
#include "proof/extractor_mate.hpp"
#include "proof/extractor_lb.hpp"
#include "proof/nominal.hpp"
#include "proof/verifier.hpp"

#include "test_assert.hpp"
#include <iostream>
#include <string>

using namespace kagero::proof;

namespace {
int g_pass = 0, g_fail = 0;
void check(bool cond, const std::string& name, const std::string& detail = "") {
    kagero_test::record_check(cond);
    if (cond) { ++g_pass; std::cout << "[PASS] " << name << "\n"; }
    else { ++g_fail; std::cout << "[FAIL] " << name << (detail.empty() ? "" : " (" + detail + ")") << "\n"; }
}
LowerBoundExtractionRequest req_for(const char* sfen, uint32_t d, std::optional<std::string> rm) {
    LowerBoundExtractionRequest r;
    r.initial_sfen = sfen;
    r.attacker = Color::BLACK;
    r.bound_plies = d;
    r.price.mode = PriceMode::ONE_SET;
    r.root_move = rm;
    return r;
}

// ---------- Phase 4-2a: NominalRequest::root_move ----------
using namespace kagero::proof::nominal;

// 作意 5c1c+ (then a drop at 1b and its capture): D_strict 3, D_nominal 2 (test_phase3b.cpp (a)).
const char* DROP_MUDAAI = "8k/6S2/4R4/6NN1/9/9/9/9/9 b - 1";

NominalResult nominal_eval(std::optional<std::string> rm, std::optional<ProofCertificate> strict = std::nullopt) {
    NominalRequest req;
    req.root_sfen = DROP_MUDAAI;
    req.root_move = rm;
    req.strict_cert = std::move(strict);
    return NominalEvaluator::evaluate(req);
}

VerificationStatus bundle_status(const NominalBundle& b) { return verify_bundle(b).overall.status; }

ProofCertificate bundle_cert(const NominalBundle& b, const std::string& h) {
    ProofCertificate c;
    KAGERO_TEST_REQUIRE(b.proofs.count(h) == 1);
    KAGERO_TEST_REQUIRE(parse_certificate_json(b.proofs.at(h), c).status == VerificationStatus::VALID);
    return c;
}

const DagNode& root_node(const ProofCertificate& c) {
    for (const auto& n : c.dag.nodes) {
        if (n.id == c.dag.root) return n;
    }
    KAGERO_TEST_REQUIRE(false);
    return c.dag.nodes.front();
}

void nominal_root_move_tests() {
    // 1. No root_move: the established result, and the bundle JSON has no root_move field.
    const NominalResult plain = nominal_eval(std::nullopt);
    check(plain.bundle.strict_ub == 3u && plain.bundle.nominal == Interval{2, 2} &&
              plain.bundle.status == IntervalStatus::CERTIFIED && !plain.bundle.root_move &&
              bundle_to_json(plain.bundle).find("root_move") == std::string::npos &&
              bundle_status(plain.bundle) == VerificationStatus::VALID,
          "Nominal_no_root_move_unchanged");

    // 2. Restricting to the 作意 first move gives the same interval.
    const NominalResult sakui = nominal_eval("5c1c+");
    check(sakui.bundle.root_move == std::optional<std::string>("5c1c+") &&
              sakui.bundle.strict_ub == plain.bundle.strict_ub && sakui.bundle.nominal == plain.bundle.nominal &&
              sakui.bundle.status == plain.bundle.status && bundle_status(sakui.bundle) == VerificationStatus::VALID,
          "Nominal_root_move_sakui_equals_unrestricted");

    // 3. Another check: certified after 3d2b+, every root proof restricted and independently VALID.
    const std::string alt = "3d2b+";
    const NominalResult r = nominal_eval(alt);
    const NominalBundle& b = r.bundle;
    check(b.status == IntervalStatus::CERTIFIED && b.nominal.lb && b.strict_ub && *b.nominal.lb <= *b.strict_ub &&
              b.ub_proof && b.lb_proof && bundle_status(b) == VerificationStatus::VALID,
          "Nominal_root_move_alternative_certified_and_bundle_valid");
    if (b.ub_proof && b.lb_proof && !b.strict_proof.empty()) {
        bool roots_ok = true;
        for (const std::string* h : {&b.strict_proof, &*b.ub_proof}) {
            const ProofCertificate c = bundle_cert(b, *h);
            const DagNode& rn = root_node(c);
            roots_ok = roots_ok && rn.kind == DagNodeKind::ATTACK_OR && rn.edges.size() == 1 && rn.edges[0].move == alt &&
                       verify_certificate_json(b.proofs.at(*h)).status == VerificationStatus::VALID;
        }
        const ProofCertificate lc = bundle_cert(b, *b.lb_proof);
        const auto lv = verify_certificate_json(b.proofs.at(*b.lb_proof));
        check(roots_ok && lc.header.root_move == std::optional<std::string>(alt) &&
                  root_node(lc).edges.size() == 1 && lv.status == VerificationStatus::VALID &&
                  lv.proven_lower_bound.is_finite() && lv.proven_lower_bound.value() + 1u == *b.nominal.lb,
              "Nominal_root_move_alternative_proofs_independently_valid");
    }

    // 4. JSON round trip keeps root_move.
    const std::string json = bundle_to_json(b);
    {
        NominalBundle back;
        check(json.find("\"root_move\":\"" + alt + "\"") != std::string::npos &&
                  parse_bundle_json(json, back).status == VerificationStatus::VALID && back.root_move == b.root_move &&
                  bundle_to_json(back) == json && bundle_status(back) == VerificationStatus::VALID,
              "Bundle_root_move_json_round_trip");
    }

    // 5. Illegal, non-check and malformed root moves: UNKNOWN (out_of_scope), nothing claimed.
    for (const char* bad : {"G*9i", "5c5b", "zz"}) {
        const NominalResult u = nominal_eval(bad);
        check(u.bundle.status == IntervalStatus::UNKNOWN && u.bundle.reason == Reason::OUT_OF_SCOPE &&
                  u.bundle.strict_proof.empty() && !u.bundle.strict_ub && u.bundle.nominal == Interval{} &&
                  u.bundle.proofs.empty() && bundle_status(u.bundle) == VerificationStatus::VALID,
              std::string("Nominal_root_move_not_a_legal_check_unknown_") + bad);
    }

    // 6. Tampering with root_move.
    {
        NominalBundle m = b;
        m.root_move.reset();
        check(bundle_status(m) != VerificationStatus::VALID, "Mutant_bundle_root_move_removed_rejected");
        std::string mj = json;
        const std::string field = "\"root_move\":\"" + alt + "\",\n";
        mj.erase(mj.find(field), field.size());
        NominalBundle back;
        check(parse_bundle_json(mj, back).status == VerificationStatus::VALID &&
                  bundle_status(back) != VerificationStatus::VALID,
              "Mutant_bundle_json_root_move_removed_rejected");
    }
    for (const char* other : {"5c1c+", "2d1b+", "3b2a+"}) {
        NominalBundle m = b;
        m.root_move = other;
        check(bundle_status(m) != VerificationStatus::VALID, std::string("Mutant_bundle_root_move_swapped_rejected_") + other);
    }
    {
        NominalBundle m = plain.bundle;
        m.root_move = "5c1c+";
        check(bundle_status(m) != VerificationStatus::VALID, "Mutant_bundle_root_move_added_rejected");
        NominalBundle bad_type;
        std::string mj = bundle_to_json(sakui.bundle);
        const std::string field = "\"root_move\":\"5c1c+\"";
        mj.replace(mj.find(field), field.size(), "\"root_move\":null");
        check(parse_bundle_json(mj, bad_type).status == VerificationStatus::INVALID, "Mutant_bundle_root_move_null_rejected");
    }

    // 7. A supplied strict cert that does not play root_move is not reused.
    {
        const NominalResult re = nominal_eval(alt, bundle_cert(plain.bundle, plain.bundle.strict_proof));
        check(re.bundle.nominal == b.nominal && re.bundle.strict_proof != plain.bundle.strict_proof &&
                  bundle_status(re.bundle) == VerificationStatus::VALID,
              "Nominal_root_move_foreign_strict_cert_reextracted");
    }

    // 8. The view refuses a bundle whose root_move differs from the request.
    {
        NominalRequest req;
        req.root_sfen = DROP_MUDAAI;
        req.root_move = alt;
        const auto ok_view = nominal_view_from_bundle(req, b, verify_bundle(b));
        req.root_move = "5c1c+";
        const auto bad_view = nominal_view_from_bundle(req, b, verify_bundle(b));
        check(ok_view.nominal == b.nominal && ok_view.can_export_bundle && bad_view.nominal == Interval{} &&
                  !bad_view.can_export_bundle,
              "Nominal_view_rejects_root_move_mismatch");
    }
}
} // namespace

int main() {
    // Mate in 1 by G*1b; the other checks do not mate immediately.
    const char* sfen = "8k/9/7G1/9/9/9/9/9/9 b G 1";
    auto pr = parse_sfen_checked(sfen, Ruleset::core_v1(), Color::BLACK, ProfileScope::KAGERO_INTERNAL, Color::BLACK);
    KAGERO_TEST_REQUIRE(pr.status.status == VerificationStatus::VALID);
    auto checks = rules::generate_legal_checks(pr.key, Ruleset::core_v1());
    std::string nonmate;
    for (const auto& c : checks) {
        auto mv = rules::format_usi_move(c);
        if (rules::generate_legal_evasions(rules::apply_move(pr.key, c), Ruleset::core_v1()).empty()) continue;
        nonmate = mv;
        break;
    }
    KAGERO_TEST_REQUIRE(!nonmate.empty());

    auto mk = [&](uint32_t d, std::optional<std::string> rm) {
        auto r = req_for(sfen, d, rm);
        r.price.mode = PriceMode::ZERO_SET; // empty pair list: unit costs, v2 format
        return LowerBoundDagExtractor::extract(r);
    };
    // 1. Full-width d=1 is refuted by the mate; restricted to a non-mating check it holds.
    check(mk(1, std::nullopt).status != ExtractionStatus::EXTRACTED, "Full_LB_d1_fails_on_mate_in_1");
    check(mk(1, "G*1b").status != ExtractionStatus::EXTRACTED, "Restricted_to_mating_move_fails");
    auto ok = mk(1, nonmate);
    if (ok.status != ExtractionStatus::EXTRACTED) std::cout << "nonmate=" << nonmate << " msg=" << ok.message << "\n";
    KAGERO_TEST_REQUIRE(ok.status == ExtractionStatus::EXTRACTED && ok.cert.has_value());
    auto v = IndependentVerifier::verify(*ok.cert);
    check(v.status == VerificationStatus::VALID && ok.cert->dag.nodes[ok.cert->dag.root].edges.size() == 1,
          "Restricted_non_mating_move_certified");
    check(mk(0, nonmate).status == ExtractionStatus::EXTRACTED, "Restricted_d0_ok");
    check(mk(1, "G*9i").status != ExtractionStatus::EXTRACTED, "Illegal_root_move_rejected");

    // 2. JSON round trip.
    auto json = ProofStore::certificate_to_json(*ok.cert);
    check(json && json->find("\"root_move\": \"" + nonmate + "\"") != std::string::npos &&
          verify_certificate_json(*json).status == VerificationStatus::VALID, "JSON_round_trip_with_root_move");

    // 3. Forgery: dropping root_move exposes the missing legal checks.
    {
        std::string m = *json;
        auto pos = m.find("  \"root_move\"");
        auto end = m.find('\n', pos);
        m.erase(pos, end - pos + 1);
        auto vm = verify_certificate_json(m);
        check(vm.status != VerificationStatus::VALID, "Mutant_root_move_removed_rejected");
    }
    // 4. Forgery: root_move names another legal check than the single edge.
    {
        std::string other;
        for (const auto& c : checks) {
            auto mv = rules::format_usi_move(c);
            if (mv != nonmate) { other = mv; break; }
        }
        ProofCertificate m = *ok.cert;
        m.header.root_move = other;
        check(!other.empty() && IndependentVerifier::verify(m).status != VerificationStatus::VALID,
              "Mutant_root_move_mismatch_rejected");
        // Hide the mating move: claim a restriction to a different move than the real edge set requires.
        ProofCertificate full_cert;
        auto full = mk(0, std::nullopt);
        KAGERO_TEST_REQUIRE(full.status == ExtractionStatus::EXTRACTED && full.cert.has_value());
        full_cert = *full.cert;
        full_cert.header.root_move = nonmate;
        // A restriction only weakens the claim; the verifier accepts it (sound, still verifiable).
        check(IndependentVerifier::verify(full_cert).status == VerificationStatus::VALID,
              "Restriction_added_to_full_width_d0_is_weaker_but_valid");
        // Header root_move naming the mating move while the edge is the non-mating one.
        ProofCertificate hide = *ok.cert;
        hide.header.root_move = "G*1b";
        check(IndependentVerifier::verify(hide).status != VerificationStatus::VALID,
              "Mutant_root_move_swapped_to_mating_move_rejected");
    }
    // 5. root_move on a v1 certificate is not allowed.
    {
        ProofCertificate m = *ok.cert;
        m.header.format_version = CERT_FORMAT_V1;
        m.header.price = PriceSpec{};
        check(IndependentVerifier::verify(m).status != VerificationStatus::VALID, "Mutant_root_move_in_v1_rejected");
        auto r = req_for(sfen, 1, nonmate);
        r.price = PriceSpec{};
        check(LowerBoundDagExtractor::extract(r).status != ExtractionStatus::EXTRACTED, "Extractor_rejects_unpriced_root_move");
    }

    nominal_root_move_tests();

    std::cout << "Summary: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
    kagero_test::print_summary("test_phase3c", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
