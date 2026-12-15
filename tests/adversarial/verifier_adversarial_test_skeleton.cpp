// Kagero-Tsume Phase 2 Independent Adversarial Acceptance Test Harness Skeleton (GMN-04)
//
// Conforms to docs/PHASE2_CONTRACTS.md §4-§6.
// Zero dependency on src/kagero_tsume.cpp (DfPnSolver / TT / BoundedTT).
//
// Build (pre-freeze skeleton check, no Phase 2 verifier linked yet):
//   c++ -std=c++20 -O2 -Wall -Wextra -DKAGERO_PROOF_LINKED=0 \
//       tests/adversarial/verifier_adversarial_test_skeleton.cpp -o /tmp/adv_skeleton
//   /tmp/adv_skeleton docs/phase2_adversarial_dataset/manifest.json
//
// Build (post-Stage 2B, linked against IndependentVerifier):
//   c++ -std=c++20 -O2 -Wall -Wextra -DKAGERO_PROOF_LINKED=1 -Isrc \
//       tests/adversarial/verifier_adversarial_test_skeleton.cpp \
//       src/proof/tcb_position.cpp src/proof/cert_json.cpp src/proof/independent_verifier.cpp \
//       -o tests/verifier_adversarial_test

#include <atomic>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#if defined(KAGERO_PROOF_LINKED) && KAGERO_PROOF_LINKED == 1
#include "proof/cert_types.hpp"
#include "proof/independent_verifier.hpp"
#endif

namespace kagero::adversarial {

enum class SpecMaturity { CONFIRMED, PROVISIONAL, OPEN };

struct TestCaseMeta {
    std::string case_id;
    std::string rel_file;
    std::string expected_status;       // "VALID" | "INVALID" | "UNKNOWN"
    std::string expected_failure_kind; // "NONE" | "MISSING_BRANCH" | ...
    SpecMaturity maturity = SpecMaturity::CONFIRMED;
    bool has_budget_override = false;
    uint64_t max_verify_nodes = 10'000'000;
    uint64_t max_verify_bytes = 512ULL * 1024 * 1024;
    bool force_deadline_expired = false;
    bool external_stop = false;
};

// Minimal dependency-free extractor for manifest.json case entries.
// Keeps the skeleton self-contained without third-party JSON headers.
static std::string extract_json_str(const std::string& obj, const std::string& key) {
    const std::string pat = "\"" + key + "\":";
    auto pos = obj.find(pat);
    if (pos == std::string::npos) return "";
    pos = obj.find('"', pos + pat.size());
    if (pos == std::string::npos) return "";
    auto end = obj.find('"', pos + 1);
    if (end == std::string::npos) return "";
    return obj.substr(pos + 1, end - pos - 1);
}

static bool extract_json_bool(const std::string& obj, const std::string& key, bool def_val) {
    const std::string pat = "\"" + key + "\":";
    auto pos = obj.find(pat);
    if (pos == std::string::npos) return def_val;
    auto tail = obj.substr(pos + pat.size(), 16);
    if (tail.find("true") != std::string::npos) return true;
    if (tail.find("false") != std::string::npos) return false;
    return def_val;
}

static uint64_t extract_json_u64(const std::string& obj, const std::string& key, uint64_t def_val) {
    const std::string pat = "\"" + key + "\":";
    auto pos = obj.find(pat);
    if (pos == std::string::npos) return def_val;
    pos += pat.size();
    while (pos < obj.size() && (obj[pos] == ' ' || obj[pos] == '\t')) ++pos;
    if (pos >= obj.size() || obj[pos] < '0' || obj[pos] > '9') return def_val;
    return std::stoull(obj.substr(pos));
}

static std::vector<TestCaseMeta> load_manifest_cases(const std::string& manifest_path) {
    std::ifstream ifs(manifest_path);
    if (!ifs) {
        std::cerr << "ERROR: cannot open manifest: " << manifest_path << "\n";
        return {};
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    const std::string text = ss.str();

    std::vector<TestCaseMeta> out;
    size_t pos = 0;
    while ((pos = text.find("\"case_id\":", pos)) != std::string::npos) {
        size_t next = text.find("\"case_id\":", pos + 10);
        std::string chunk = (next == std::string::npos) ? text.substr(pos) : text.substr(pos, next - pos);
        TestCaseMeta tc;
        tc.case_id = extract_json_str(chunk, "case_id");
        tc.rel_file = extract_json_str(chunk, "file");
        tc.expected_status = extract_json_str(chunk, "expected_status");
        tc.expected_failure_kind = extract_json_str(chunk, "expected_failure_kind");
        std::string mat = extract_json_str(chunk, "spec_maturity");
        if (mat == "provisional") tc.maturity = SpecMaturity::PROVISIONAL;
        else if (mat == "open") tc.maturity = SpecMaturity::OPEN;
        else tc.maturity = SpecMaturity::CONFIRMED;

        if (chunk.find("\"budget_override\": {") != std::string::npos) {
            tc.has_budget_override = true;
            tc.max_verify_nodes = extract_json_u64(chunk, "max_verify_nodes", tc.max_verify_nodes);
            tc.max_verify_bytes = extract_json_u64(chunk, "max_verify_bytes", tc.max_verify_bytes);
            tc.force_deadline_expired = extract_json_bool(chunk, "force_deadline_expired", false);
            tc.external_stop = extract_json_bool(chunk, "external_stop", false);
        }
        out.push_back(std::move(tc));
        pos += 10;
    }
    return out;
}

} // namespace kagero::adversarial

int main(int argc, char** argv) {
    using namespace kagero::adversarial;
    const std::string manifest_path = (argc >= 2) ? argv[1] : "docs/phase2_adversarial_dataset/manifest.json";
    const auto slash = manifest_path.find_last_of("/\\");
    const std::string base_dir = (slash == std::string::npos) ? "." : manifest_path.substr(0, slash);

    auto cases = load_manifest_cases(manifest_path);
    if (cases.empty()) {
        std::cerr << "No cases loaded from " << manifest_path << "\n";
        return 2;
    }

    int confirmed_cnt = 0, provisional_cnt = 0, open_cnt = 0;
    int missing_files = 0;
    for (const auto& tc : cases) {
        if (tc.maturity == SpecMaturity::CONFIRMED) ++confirmed_cnt;
        else if (tc.maturity == SpecMaturity::PROVISIONAL) ++provisional_cnt;
        else ++open_cnt;

        std::ifstream f(base_dir + "/" + tc.rel_file);
        if (!f.good()) {
            std::cerr << "MISSING FIXTURE: " << tc.case_id << " -> " << tc.rel_file << "\n";
            ++missing_files;
        }
    }

    std::cout << "[verifier_adversarial_test_skeleton] Loaded " << cases.size() << " cases "
              << "(confirmed=" << confirmed_cnt
              << ", provisional=" << provisional_cnt
              << ", open=" << open_cnt << ")\n";

    if (missing_files > 0) {
        std::cerr << "FAILED: " << missing_files << " fixture files missing.\n";
        return 1;
    }

#if defined(KAGERO_PROOF_LINKED) && KAGERO_PROOF_LINKED == 1
    // Post-Stage 2B integration hook:
    // For each tc in cases:
    //   1. Read JSON file into string
    //   2. deserialize_cert_json(json_str, cert, err) -> on parse failure expect INVALID / MALFORMED_HEADER_OR_SFEN
    //   3. Configure VerifyBudget (max_verify_nodes, max_verify_bytes, force_deadline_expired, external_stop)
    //   4. Call verify_certificate(cert, budget)
    //   5. Gate strictly on CONFIRMED; report PROVISIONAL/OPEN without freezing unfinalized spec decisions.
    std::cout << "KAGERO_PROOF_LINKED=1 hook ready for Stage 2B integration.\n";
#else
    std::cout << "SKELETON MODE (KAGERO_PROOF_LINKED=0): Manifest schema & all "
              << cases.size() << " fixture paths verified on disk.\n";
#endif
    return 0;
}
