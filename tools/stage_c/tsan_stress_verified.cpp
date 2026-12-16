#define main kagero_cli_main_unused
#include "../../src/kagero_tsume.cpp"
#undef main

#include "../../tests/test_assert.hpp"
#include "proof/verifier.hpp"
#include "proof/extractor_mate.hpp"
#include "proof/extractor_lb.hpp"
#include "proof/extractor_nomate.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using namespace kagero;
using namespace kagero::proof;

struct StressCase {
    const char* name;
    const char* sfen;
    Verdict expected_verdict;
    int expected_plies; // -1 for NO_MATE
};

int main(int argc, char** argv) {
    int rounds = 2;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--rounds") {
            rounds = std::max(1, std::atoi(argv[++i]));
        }
    }

    const StressCase cases[] = {
        {"S1_1ply_mate",    "7lk/9/8G/9/9/9/9/9/9 b G 1",         Verdict::MATE,    1},
        {"S5_5ply_mate",    "8k/6g1l/7PP/9/9/9/9/9/9 b N2G 1",     Verdict::MATE,    5},
        {"T11_9ply_mate",   "7nk/7g1/6PPP/9/9/9/9/9/9 b R2G 1",    Verdict::MATE,    9},
        {"T14_9ply_mate",   "6nsk/7g1/6P1P/7S1/9/9/9/9/8R b 2G 1", Verdict::MATE,    9},
        {"INTER_3ply_mate", "7lk/7n1/7R1/6B2/9/9/9/9/9 b - 1",     Verdict::MATE,    3},
        {"T13_nomate",      "8k/9/7P1/9/9/9/9/9/9 b R 1",          Verdict::NO_MATE, -1},
    };

    DfPnSolver solver(1u << 14);
    const int threads_list[] = {1, 4, 8};

    int checks_run = 0;
    for (int round = 1; round <= rounds; ++round) {
        for (int nt : threads_list) {
            for (const auto& tc : cases) {
                Position p;
                const bool sfen_ok = p.parse_sfen(tc.sfen);
                KAGERO_TEST_REQUIRE(sfen_ok);

                SolverConfig cfg;
                cfg.num_threads = nt;
                cfg.max_nodes = 400000;
                cfg.verify_proof = true;
                if (tc.expected_verdict == Verdict::MATE) {
                    cfg.find_shortest = true;
                    cfg.find_nominal = true;
                    cfg.generate_shortest_proof = true;
                    cfg.generate_proof_cert = true;
                } else {
                    cfg.generate_proof_cert = true;
                    cfg.proof_cert_kind = CertificateKind::NO_MATE;
                }

                auto r = solver.solve(p, cfg);
                // Strictly forbid UNKNOWN / TIMEOUT / skipped checks from passing
                KAGERO_TEST_REQUIRE(r.verdict == tc.expected_verdict);
                KAGERO_TEST_REQUIRE(r.proof_status == VerificationStatus::VALID);
                KAGERO_TEST_REQUIRE(r.proof_cert.has_value());

                auto indep = IndependentVerifier::verify(*r.proof_cert, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
                KAGERO_TEST_REQUIRE(indep.status == VerificationStatus::VALID);

                if (tc.expected_verdict == Verdict::MATE) {
                    KAGERO_TEST_REQUIRE(r.verified);
                    KAGERO_TEST_REQUIRE(r.shortest_proven);
                    KAGERO_TEST_REQUIRE(r.verified_max_plies == tc.expected_plies);
                    KAGERO_TEST_REQUIRE(r.lb_proof_status == VerificationStatus::VALID);
                    KAGERO_TEST_REQUIRE(r.lb_proof_cert.has_value());
                    KAGERO_TEST_REQUIRE(r.shortest_proof_status == ShortestProofStatus::SHORTEST_CERTIFIED);
                    KAGERO_TEST_REQUIRE(r.shortest_certified_plies.has_value());
                    KAGERO_TEST_REQUIRE(static_cast<int>(*r.shortest_certified_plies) == tc.expected_plies);
                } else {
                    KAGERO_TEST_REQUIRE(!indep.proven_lower_bound.is_finite());
                }

                ++checks_run;
                std::cout << "[STRESS_OK] round=" << round
                          << " nt=" << nt
                          << " case=" << tc.name
                          << " verdict=" << (r.verdict == Verdict::MATE ? "MATE" : "NO_MATE")
                          << " plies=" << r.verified_max_plies
                          << " cert=" << to_string(r.proof_status) << "\n";
            }
        }
    }

    std::cout << "tsan_stress_verified: checks=" << checks_run << " ALL PASSED\n";
    kagero_test::print_summary("tsan_stress_verified", checks_run, 0);
    return 0;
}
