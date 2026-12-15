// Independent Stage 2B IUT Audit Runner (GMN-04)
// Links read-only against Kagero 9a94a0a src/proof/{verifier.cpp,cert_json.cpp}.
// Usage: stage2b_iut_runner <cert_json_path> [max_nodes] [max_bytes] [force_deadline:0|1] [ext_stop:0|1] [sim_overflow:0|1] [scope:internal|core_v1]

#include "proof/verifier.hpp"

#include <atomic>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

using namespace kagero::proof;

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "usage: stage2b_iut_runner <json_path> [max_nodes] [max_bytes] [force_deadline] [ext_stop] [sim_overflow] [scope]\n";
        return 3;
    }

    std::ifstream ifs(argv[1], std::ios::binary);
    if (!ifs) {
        std::cerr << "cannot open file: " << argv[1] << "\n";
        return 3;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    const std::string json_text = oss.str();

    VerifyBudget budget;
    std::atomic<bool> stop_flag{false};
    if (argc >= 3 && std::string(argv[2]) != "-") budget.max_verify_nodes = std::stoull(argv[2]);
    if (argc >= 4 && std::string(argv[3]) != "-") budget.max_verify_bytes = std::stoull(argv[3]);
    if (argc >= 5 && std::string(argv[4]) == "1") budget.force_deadline_expired = true;
    if (argc >= 6 && std::string(argv[5]) == "1") {
        stop_flag.store(true);
        budget.external_stop = &stop_flag;
    }
    if (argc >= 7 && std::string(argv[6]) == "1") budget.simulate_sat_bound_overflow = true;

    ProfileScope scope = ProfileScope::KAGERO_INTERNAL;
    if (argc >= 8 && std::string(argv[7]) == "core_v1") {
        scope = ProfileScope::CORE_V1;
    }

    VerificationResult r = verify_certificate_json(json_text, budget, scope);
    std::string esc_msg;
    for (char ch : r.message) {
        if (ch == '"') esc_msg += "'";
        else if (ch == '\n' || ch == '\r') esc_msg += ' ';
        else esc_msg += ch;
    }

    std::cout << "{\"status\":\"" << to_string(r.status)
              << "\",\"failure_kind\":\"" << to_string(r.failure_kind)
              << "\",\"verified_nodes\":" << r.verified_nodes
              << ",\"proven_ub\":" << r.proven_upper_bound
              << ",\"message\":\"" << esc_msg << "\"}\n";

    if (r.status == VerificationStatus::VALID) return 0;
    if (r.status == VerificationStatus::INVALID) return 1;
    return 2;
}
