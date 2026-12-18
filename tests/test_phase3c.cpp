// Phase 4 prerequisite: header root_move restriction (kagero.cert.v2) in the lower-bound extractor,
// JSON round trip and the independent verifier. Synthetic positions only.
#include "proof/extractor_mate.hpp"
#include "proof/extractor_lb.hpp"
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

    std::cout << "Summary: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
    kagero_test::print_summary("test_phase3c", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
