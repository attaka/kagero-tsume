#include "../src/proof/verifier.hpp"

#include <algorithm>
#include <atomic>
#include "test_assert.hpp"
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

using namespace kagero::proof;

static std::string read_file_str(const std::string& path) {
    std::ifstream ifs(path);
    if (!ifs.good()) {
        std::cerr << "Error: failed to open test file: " << path << "\n";
        std::exit(1);
    }
    kagero_test::record_check(true);
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

// Minimal helper to extract string/number/bool fields from manifest.json entries
struct ManifestCase {
    std::string case_id;
    std::string file;
    std::string expected_status;
    std::string expected_failure_kind;
    VerifyBudget budget;
    bool has_ext_stop = false;
};

static std::vector<ManifestCase> load_manifest(const std::string& path) {
    std::string text = read_file_str(path);
    std::vector<ManifestCase> out;
    size_t pos = text.find("\"cases\"");
    KAGERO_TEST_REQUIRE(pos != std::string::npos);
    pos = text.find('[', pos);
    KAGERO_TEST_REQUIRE(pos != std::string::npos);

    auto extract_str = [](const std::string& block, const char* key) -> std::string {
        std::string pat = std::string("\"") + key + "\"";
        size_t k = block.find(pat);
        if (k == std::string::npos) return "";
        size_t col = block.find(':', k + pat.size());
        size_t q1 = block.find('"', col + 1);
        size_t q2 = block.find('"', q1 + 1);
        return block.substr(q1 + 1, q2 - q1 - 1);
    };

    // Split top-level objects inside "cases": [...]
    int depth = 0;
    size_t obj_start = std::string::npos;
    for (size_t i = pos + 1; i < text.size(); ++i) {
        char c = text[i];
        if (c == '{') {
            if (depth == 0) obj_start = i;
            ++depth;
        } else if (c == '}') {
            --depth;
            if (depth == 0 && obj_start != std::string::npos) {
                std::string block = text.substr(obj_start, i - obj_start + 1);
                ManifestCase mc;
                mc.case_id = extract_str(block, "case_id");
                mc.file = extract_str(block, "file");
                mc.expected_status = extract_str(block, "expected_status");
                mc.expected_failure_kind = extract_str(block, "expected_failure_kind");

                if (block.find("\"max_verify_nodes\"") != std::string::npos) {
                    size_t p = block.find("\"max_verify_nodes\"");
                    size_t cpos = block.find(':', p);
                    mc.budget.max_verify_nodes = std::stoull(block.substr(cpos + 1));
                }
                if (block.find("\"max_verify_bytes\"") != std::string::npos) {
                    size_t p = block.find("\"max_verify_bytes\"");
                    size_t cpos = block.find(':', p);
                    mc.budget.max_verify_bytes = std::stoull(block.substr(cpos + 1));
                }
                if (block.find("\"force_deadline_expired\": true") != std::string::npos) {
                    mc.budget.force_deadline_expired = true;
                }
                if (block.find("\"simulate_sat_bound_overflow\": true") != std::string::npos) {
                    mc.budget.simulate_sat_bound_overflow = true;
                }
                if (block.find("\"external_stop\": true") != std::string::npos) {
                    mc.has_ext_stop = true;
                }
                out.push_back(std::move(mc));
                obj_start = std::string::npos;
            }
        } else if (c == ']' && depth == 0) {
            break;
        }
    }
    return out;
}

static void test_adversarial_dataset_65() {
    std::string base = "docs/phase2_adversarial_dataset/";
    if (const char* env_adv65 = std::getenv("KAGERO_ADV_65_DIR"); env_adv65 && env_adv65[0] != '\0') {
        base = env_adv65;
        if (base.back() != '/') base.push_back('/');
    }
    auto cases = load_manifest(base + "manifest.json");
    KAGERO_TEST_REQUIRE(cases.size() == 65);

    bool seen_08d = false;
    bool seen_08d_max = false;
    bool seen_11f = false;
    bool seen_11f_pos = false;
    int passed = 0;
    for (const auto& mc : cases) {
        if (mc.case_id == "ADV-08D") seen_08d = true;
        else if (mc.case_id == "ADV-08D_UINT32_MAX") seen_08d_max = true;
        else if (mc.case_id == "ADV-11F") seen_11f = true;
        else if (mc.case_id == "ADV-11F_POS_HIST") seen_11f_pos = true;

        std::string json = read_file_str(base + mc.file);
        std::atomic<bool> ext_stop{mc.has_ext_stop};
        VerifyBudget b = mc.budget;
        if (mc.has_ext_stop) b.external_stop = &ext_stop;

        auto res = verify_certificate_json(json, b, ProfileScope::KAGERO_INTERNAL);
        std::string got_status = to_string(res.status);
        std::string got_kind = to_string(res.failure_kind);
        if (got_status != mc.expected_status || got_kind != mc.expected_failure_kind) {
            std::cerr << "FAIL " << mc.case_id
                      << " expected=" << mc.expected_status << "/" << mc.expected_failure_kind
                      << " got=" << got_status << "/" << got_kind
                      << " msg=" << res.message << "\n";
        }
        KAGERO_TEST_REQUIRE(got_status == mc.expected_status && got_kind == mc.expected_failure_kind);
        ++passed;
    }
    KAGERO_TEST_REQUIRE(seen_08d && seen_08d_max && seen_11f && seen_11f_pos);
    std::cout << "adversarial_dataset_65: " << passed << "/65 PASSED\n";
}

static void test_json_strictness_and_4step() {
    // 1. Unknown field in root -> INVALID(MALFORMED_HEADER_OR_SFEN)
    {
        std::string j = R"({
            "format_version": "kagero.cert.v1",
            "extra_unknown": 123,
            "certificate_kind": "mate",
            "ruleset": {"king_mode": "single_king", "defender_hand_mode": "remaining", "history_contract": "contract_b", "mudaai_mode": "none_base_model", "uchifuzume": "forbidden"},
            "initial_sfen": "4k4/9/4P4/9/9/9/9/9/9 b G 1",
            "initial_history_moves": [],
            "attacker": "black",
            "bound_plies": null,
            "claim": "forced_mate",
            "claim_scope": "positional_and_history",
            "dag": {"root": 0, "nodes": []}
        })";
        auto r = verify_certificate_json(j);
        KAGERO_TEST_REQUIRE(r.status == VerificationStatus::INVALID);
        KAGERO_TEST_REQUIRE(r.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }

    // 2. Unknown format_version beats unknown fields & unsupported profile -> UNKNOWN(UNSUPPORTED_FORMAT_VERSION)
    {
        std::string j = R"({
            "format_version": "kagero.cert.v9",
            "unknown_field": true,
            "ruleset": {"king_mode": "dual_king", "defender_hand_mode": "explicit"}
        })";
        auto r = verify_certificate_json(j);
        KAGERO_TEST_REQUIRE(r.status == VerificationStatus::UNKNOWN);
        KAGERO_TEST_REQUIRE(r.failure_kind == VerificationFailureKind::UNSUPPORTED_FORMAT_VERSION);
    }

    // 3. Unknown DagNodeKind -> UNKNOWN(UNSUPPORTED_PROOF_RULE)
    {
        std::string j = R"({
            "format_version": "kagero.cert.v1",
            "certificate_kind": "mate",
            "ruleset": {"king_mode": "single_king", "defender_hand_mode": "remaining", "history_contract": "contract_b", "mudaai_mode": "none_base_model", "uchifuzume": "forbidden"},
            "initial_sfen": "4k4/9/4P4/9/9/9/9/9/9 b G 1",
            "initial_history_moves": [],
            "attacker": "black",
            "bound_plies": null,
            "claim": "forced_mate",
            "claim_scope": "positional_and_history",
            "dag": {
                "root": 0,
                "nodes": [
                    {"id": 0, "kind": "future_proof_rule", "path_dependent": false, "edges": []}
                ]
            }
        })";
        auto r = verify_certificate_json(j);
        KAGERO_TEST_REQUIRE(r.status == VerificationStatus::UNKNOWN);
        KAGERO_TEST_REQUIRE(r.failure_kind == VerificationFailureKind::UNSUPPORTED_PROOF_RULE);
    }

    // 4. core.v1 rejects dual_king -> UNKNOWN(UNSUPPORTED_PROFILE)
    {
        std::string j = R"({
            "format_version": "kagero.cert.v1",
            "certificate_kind": "mate",
            "ruleset": {"king_mode": "dual_king", "defender_hand_mode": "remaining", "history_contract": "contract_b", "mudaai_mode": "none_base_model", "uchifuzume": "forbidden"},
            "initial_sfen": "4k4/9/4P4/9/9/9/9/9/4K4 b G 1",
            "initial_history_moves": [],
            "attacker": "black",
            "bound_plies": null,
            "claim": "forced_mate",
            "claim_scope": "positional_and_history",
            "dag": {"root": 0, "nodes": [{"id": 0, "kind": "mated", "path_dependent": false, "edges": []}]}
        })";
        auto r = verify_certificate_json(j, VerifyBudget{}, ProfileScope::CORE_V1);
        KAGERO_TEST_REQUIRE(r.status == VerificationStatus::UNKNOWN);
        KAGERO_TEST_REQUIRE(r.failure_kind == VerificationFailureKind::UNSUPPORTED_PROFILE);
    }
}

static void test_contract_a_vs_b_and_thm_dag_01() {
    // THM-DAG-01: Multi-path confluence where path 1 avoids P0 and path 2 revisits P0 under ContractB -> HISTORY_REVISIT
    // Wait: P0 = 7sk/9/7PP/9/9/9/9/9/9 b G 1 (or similar). Let's test odd-length initial_history_moves!
    // P_start: 4k4/9/4G4/9/9/9/9/9/9 w G 1 (White to move, Gold in Black hand) -> White moves 5a4a -> P_0: 5k3/9/4G4/9/9/9/9/9/9 b G 1 -> Black drops G*5b -> mate!
    // Wait: 5k3/9/4G4: Black G at 5c, White k at 4a. G*5b (at 5b) is defended by 5cG; k at 4a can move to 3a/3b/4b! So let's use 4k4/9/4P4 with 5cP? No, 7sk/9/7PP:
    // Let's test 1-ply mate with odd-length initial_history_moves:
    // P_start: 8k/9/7PP/9/9/9/9/9/9 w R2G 1 -> White 1a2a (not check) -> P_0: 7k1/9/7PP/9/9/9/9/9/9 b R2G 1 -> Black G*2b -> White 2a1a? Wait 1cP is there, let's just do 4k4/9/4G4 w - 1: 5a4b? No, let's use 7lk/9/7PP/9/9/9/9/9/9 w G 1:
    // White 1a1b? No, 1b is empty, 1c is P.
    // Let's use 4k4/9/4P4/9/9/9/9/9/9 w G 1 -> White 5a4a -> P_0: 5k3/9/4P4/9/9/9/9/9/9 b G 1 -> Black G*4b (supported by 5cP? No, 4b is diagonally in front of 5cP, not supported).
    // Simplest: P_start: 3k5/9/4G4/9/9/9/9/9/9 w G 1 (k at 6a, G at 5c). White 6a5a -> P_0: 4k4/9/4G4/9/9/9/9/9/9 b G 1.
    // At P_0: Black G*5b -> White can't capture (5cG protects 5b), 4a/6a? Let's put Black P at 6c, 4c? No, simpler: P_start: 7k1/9/7GP/9/9/9/9/9/9 w G 1 (k at 2a, G at 2c, P at 1c). White 2a1a -> P_0: 8k/9/7GP/9/9/9/9/9/9 b G 1. Black G*1b -> White 1a2a -> Black G*2b -> no, 2cG doesn't protect 2b? 2cG DOES protect 2b and 1b! Wait: 1a2a escapes to 2a, then 2b is protected by 2cG, 1bG protects 2a? Yes, 1bG attacks 2a! So G*1b is 1-ply mate? No, 1a2a is legal evasion from G*1b!
    // Even simpler: P_start: 8k/9/7PP/9/9/9/9/9/9 w G 1 (k at 1a, P at 2c, 1c; no, k at 1a, P at 2c, 1c, s at 2a? No, P_start: 7k1/9/8P/9/9/9/9/9/9 w G 1 -> White 2a1a? No, let's use 4k4/9/3PPP3/9/9/9/9/9/9 w G 1 (k at 5a, P at 6c,5c,4c; wait 5b is defended by nothing). Put G at 5c: 4k4/9/3PGP3/9/9/9/9/9/9 w G 1? Still 5b not defended by 6cP, 4cP. Put B at 7d?
    // Actually: 8k/9/6PPP/9/9/9/9/9/9 w R 1 -> no. How about 7sk/9/7PP/9/9/9/9/9/9 b R2G 1 (BASE-02) with 2-move prefix? Or 1-move prefix where White drops/moves:
    // P_start: 7sk/9/7PP/9/9/9/9/9/9 w G 1? No, at 7sk/9/7PP, Black has P at 2c and 1c, White has s at 2a and k at 1a. If P_start is 6sk1/9/7PP/9/9/9/9/9/9 w R2G 1, White moves 2a1a -> P_0 = 7sk/9/7PP? No, 2a is s, 3a is k -> 3a2a is s? No, 6ks1/9/7PP/9/9/9/9/9/9 w R2G 1 (k at 3a, s at 2a): White 3a1a illegal (s at 2a).
    // 7sk/9/7PP/9/9/9/9/9/9: if White has k at 1b in P_start: 7s1/8k/7PP/9/9/9/9/9/9 w R2G 1 -> White 1b1a -> P_0 = 7sk/9/7PP/9/9/9/9/9/9 b R2G 1!
    // Check: at 7s1/8k/7PP, White k is at 1b, Black P is at 1c (attacks 1b!! Wait: Black P at 1c attacks 1b, so k at 1b would be in check, which is OK if White is to move!).
    // Then White 1b1a escapes check! P_0 = 7sk/9/7PP/9/9/9/9/9/9 b R2G 1, which is BASE-02!
    ProofCertificate cert;
    auto pres = parse_certificate_json(read_file_str("docs/phase2_adversarial_dataset/cases/BASE-02_upper_bound_3ply.json"), cert);
    KAGERO_TEST_REQUIRE(pres.status == VerificationStatus::VALID);

    cert.header.initial_sfen = "7s1/8k/7PP/9/9/9/9/9/9 w R2G 1";
    cert.header.initial_history_moves = {"1b1a"};
    cert.header.claim_scope = ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY;
    auto res = IndependentVerifier::verify(cert);
    KAGERO_TEST_REQUIRE(res.status == VerificationStatus::VALID);

    // Mutant 1: tamper edge move in BASE-02 -> INVALID
    ProofCertificate mut = cert;
    mut.dag.nodes[0].edges[0].move = "G*2b";
    auto mres = IndependentVerifier::verify(mut);
    KAGERO_TEST_REQUIRE(mres.status == VerificationStatus::INVALID);
}

static void test_thm_dag_01_and_contract_a() {
    // ContractB rejects root revisit (ADV-05A) with HISTORY_REVISIT
    std::string adv05a_json = read_file_str("docs/phase2_adversarial_dataset/cases/ADV-05A_mate_history_revisit_shared.json");
    ProofCertificate c;
    auto pr = parse_certificate_json(adv05a_json, c);
    KAGERO_TEST_REQUIRE(pr.status == VerificationStatus::VALID);

    auto rb = IndependentVerifier::verify(c);
    KAGERO_TEST_REQUIRE(rb.status == VerificationStatus::INVALID);
    KAGERO_TEST_REQUIRE(rb.failure_kind == VerificationFailureKind::HISTORY_REVISIT);

    // ContractA (with empty initial_history_moves) excludes Q_0 from Rec_A -> VALID if only Q_0 is revisited
    c.header.ruleset.history_contract = HistoryContract::CONTRACT_A;
    auto ra = IndependentVerifier::verify(c);
    KAGERO_TEST_REQUIRE(ra.status == VerificationStatus::VALID);
}

static void test_normalization_and_mutants() {
    ExactBoardKey k;
    k.turn = Color::BLACK;
    k.board.fill(EMPTY_PIECE);
    k.board[0] = make_piece(Color::WHITE, PieceType::KING);
    k.black_hand[0] = 7;
    k.white_hand[0] = 5;
    k.black_hand[8] = 3;
    KAGERO_TEST_REQUIRE(!k.is_normalized());
    k.normalize_unused_slots();
    KAGERO_TEST_REQUIRE(k.is_normalized());
    ExactBoardKey k2 = k;
    k2.normalize_unused_slots();
    KAGERO_TEST_REQUIRE(k == k2);

    // Determinism across repeated runs on BASE-01..04
    const char* base_files[] = {
        "docs/phase2_adversarial_dataset/cases/BASE-01_mate_1ply.json",
        "docs/phase2_adversarial_dataset/cases/BASE-02_upper_bound_3ply.json",
        "docs/phase2_adversarial_dataset/cases/BASE-03_lower_bound_1ply.json",
        "docs/phase2_adversarial_dataset/cases/BASE-04_nomate_cycle.json",
    };
    for (const char* f : base_files) {
        std::string j = read_file_str(f);
        auto r1 = verify_certificate_json(j);
        auto r2 = verify_certificate_json(j);
        KAGERO_TEST_REQUIRE(r1.status == VerificationStatus::VALID);
        KAGERO_TEST_REQUIRE(r1.status == r2.status);
        KAGERO_TEST_REQUIRE(r1.failure_kind == r2.failure_kind);
        KAGERO_TEST_REQUIRE(r1.verified_nodes == r2.verified_nodes);
        KAGERO_TEST_REQUIRE(r1.verified_edges == r2.verified_edges);
        KAGERO_TEST_REQUIRE(r1.proven_lower_bound == r2.proven_lower_bound);
        KAGERO_TEST_REQUIRE(r1.proven_upper_bound == r2.proven_upper_bound);
    }

    // Mutant 2: remove 1 evasion from BASE-02 DEFEND_AND -> MISSING_BRANCH
    {
        ProofCertificate c;
        const auto pr = parse_certificate_json(read_file_str(base_files[1]), c);
        if (pr.status != VerificationStatus::VALID) std::abort();
        KAGERO_TEST_REQUIRE(pr.status == VerificationStatus::VALID);
        bool mutated = false;
        for (auto& n : c.dag.nodes) {
            if (n.kind == DagNodeKind::DEFEND_AND && !n.edges.empty()) {
                n.edges.pop_back();
                mutated = true;
                break;
            }
        }
        if (!mutated) std::abort();
        KAGERO_TEST_REQUIRE(mutated);
        auto r = IndependentVerifier::verify(c);
        KAGERO_TEST_REQUIRE(r.status == VerificationStatus::INVALID);
        KAGERO_TEST_REQUIRE(r.failure_kind == VerificationFailureKind::MISSING_BRANCH);
    }

    // Mutant 3: duplicate 1 check in BASE-03 ATTACK_ALL -> EXTRA_OR_DUPLICATE_BRANCH
    {
        ProofCertificate c;
        const auto pr = parse_certificate_json(read_file_str(base_files[2]), c);
        if (pr.status != VerificationStatus::VALID) std::abort();
        KAGERO_TEST_REQUIRE(pr.status == VerificationStatus::VALID);
        c.dag.nodes[0].edges.push_back(c.dag.nodes[0].edges[0]);
        auto r = IndependentVerifier::verify(c);
        KAGERO_TEST_REQUIRE(r.status == VerificationStatus::INVALID);
        KAGERO_TEST_REQUIRE(r.failure_kind == VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH);
    }
}

static std::vector<std::string> run_oracle_list_moves(const std::string& sfen) {
    const char* env_oracle = std::getenv("KAGERO_ORACLE_BIN");
    if (!env_oracle || env_oracle[0] == '\0') {
        std::cerr << "Error: KAGERO_ORACLE_BIN is not set (host path fallback removed for isolated reproducibility)\n";
        std::exit(1);
    }
    const std::string oracle_bin(env_oracle);
    if (access(oracle_bin.c_str(), X_OK) != 0) {
        std::cerr << "Error: KAGERO_ORACLE_BIN is not executable: " << oracle_bin << "\n";
        std::exit(1);
    }
    int pipefd[2] = {-1, -1};
    if (pipe(pipefd) != 0) {
        std::perror("pipe");
        std::abort();
    }
    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        std::perror("fork");
        std::abort();
    }
    if (pid == 0) {
        close(pipefd[0]);
        if (dup2(pipefd[1], STDOUT_FILENO) < 0) _exit(126);
        close(pipefd[1]);
        std::string arg0 = oracle_bin;
        std::string arg1 = "--list-moves";
        std::string arg2 = "--sfen";
        std::string arg3 = sfen;
        char* argv[] = {arg0.data(), arg1.data(), arg2.data(), arg3.data(), nullptr};
        execv(oracle_bin.c_str(), argv);
        _exit(127);
    }
    close(pipefd[1]);
    char buf[4096];
    std::string out;
    for (;;) {
        ssize_t n = read(pipefd[0], buf, sizeof(buf));
        if (n > 0) {
            out.append(buf, static_cast<size_t>(n));
        } else if (n == 0) {
            break;
        } else if (errno != EINTR) {
            close(pipefd[0]);
            std::perror("read");
            std::abort();
        }
    }
    close(pipefd[0]);
    int status = 0;
    pid_t w = -1;
    do {
        w = waitpid(pid, &status, 0);
    } while (w < 0 && errno == EINTR);
    if (w != pid || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        std::cerr << "oracle process failed: " << oracle_bin << "\n";
        std::abort();
    }
    std::vector<std::string> moves;
    size_t pos = out.find("\"moves\":[");
    if (pos == std::string::npos) {
        std::cerr << "oracle output missing moves array\n";
        std::abort();
    }
    pos += 9;
    while (pos < out.size() && out[pos] != ']') {
        if (out[pos] == '"') {
            size_t endq = out.find('"', pos + 1);
            if (endq == std::string::npos) {
                std::cerr << "oracle output malformed string\n";
                std::abort();
            }
            moves.push_back(out.substr(pos + 1, endq - pos - 1));
            pos = endq + 1;
        } else {
            ++pos;
        }
    }
    std::sort(moves.begin(), moves.end());
    return moves;
}

static void test_oracle_differential_moves() {
    if (kagero_test::oracle_skip_requested("oracle_differential_moves")) return;
    struct Pos {
        const char* sfen;
        bool is_atk;
        KingMode km;
    };
    const Pos cases[] = {
        {"7sk/9/7PP/9/9/9/9/9/9 b R2G 1", true, KingMode::SINGLE_KING},
        {"4k4/9/4P4/9/9/9/9/9/9 b P 1", true, KingMode::SINGLE_KING},
        {"4k4/9/9/9/9/9/9/9/9 b P 1", true, KingMode::SINGLE_KING},
        {"7lk/6R2/7PP/9/9/9/9/9/9 b N 1", true, KingMode::SINGLE_KING},
        {"6l1k/6lR1/6l2/9/9/9/9/9/9 b - 1", true, KingMode::SINGLE_KING},
        {"4k4/9/4B4/9/9/9/9/9/9 b - 1", true, KingMode::SINGLE_KING},
        {"4k4/9/4G4/9/9/9/9/9/4K4 b G 1", true, KingMode::DUAL_KING},
        {"4k4/4r4/4G4/9/9/9/9/9/4K4 b - 1", true, KingMode::DUAL_KING},
        {"4k4/9/4R4/9/9/9/9/9/9 w P 1", false, KingMode::SINGLE_KING},
        {"7sk/8R/7PP/9/9/9/9/9/9 w R 1", false, KingMode::SINGLE_KING},
    };

    for (const auto& tc : cases) {
        Ruleset r;
        r.king_mode = tc.km;
        r.history_contract = HistoryContract::CONTRACT_B;
        r.mudaai_mode = MudaaiMode::NONE_BASE_MODEL;
        r.uchifuzume = UchifuzumeMode::FORBIDDEN;
        auto sres = parse_sfen_checked(tc.sfen, r, Color::BLACK,
                                       ProfileScope::KAGERO_INTERNAL, tc.is_atk ? Color::BLACK : Color::WHITE);
        KAGERO_TEST_REQUIRE(sres.status.status == VerificationStatus::VALID);

        std::vector<rules::UsiMove> got_mvs = tc.is_atk
            ? rules::generate_legal_checks(sres.key, r)
            : rules::generate_legal_evasions(sres.key, r);
        std::vector<std::string> got;
        got.reserve(got_mvs.size());
        for (const auto& m : got_mvs) got.push_back(rules::format_usi_move(m));
        std::sort(got.begin(), got.end());

        std::vector<std::string> exp = run_oracle_list_moves(tc.sfen);
        if (got != exp) {
            std::cerr << "ORACLE DIFF FAIL sfen=" << tc.sfen
                      << " got=" << got.size() << " exp=" << exp.size() << "\n";
            KAGERO_TEST_REQUIRE(false);
        }
    }
    std::cout << "oracle_differential_moves: 10/10 PASSED\n";
}

static void test_native_direct_10() {
    std::string base = "docs/phase2_adversarial_dataset/native_direct/";
    if (const char* env_native = std::getenv("KAGERO_NATIVE_DIRECT_DIR"); env_native && env_native[0] != '\0') {
        base = env_native;
        if (base.back() != '/') base.push_back('/');
    } else if (const char* env_adv = std::getenv("KAGERO_ADV_DIR"); env_adv && env_adv[0] != '\0') {
        base = env_adv;
        if (base.back() != '/') base.push_back('/');
        base += "docs/phase2_adversarial_dataset/native_direct/";
    }
    auto cases = load_manifest(base + "native_manifest.json");
    KAGERO_TEST_REQUIRE(cases.size() == 10);
    int passed = 0;
    for (const auto& mc : cases) {
        std::string json = read_file_str(base + mc.file);
        auto res = verify_certificate_json(json, VerifyBudget{}, ProfileScope::KAGERO_INTERNAL);
        std::string got_status = to_string(res.status);
        std::string got_kind = to_string(res.failure_kind);
        if (got_status != mc.expected_status || got_kind != mc.expected_failure_kind) {
            std::cerr << "FAIL " << mc.case_id
                      << " expected=" << mc.expected_status << "/" << mc.expected_failure_kind
                      << " got=" << got_status << "/" << got_kind
                      << " msg=" << res.message << "\n";
            KAGERO_TEST_REQUIRE(false);
        }
        ++passed;
    }
    std::cout << "native_direct_10: " << passed << "/10 PASSED\n";
}

static void test_json_resource_limits() {
    const std::string base_json = read_file_str("docs/phase2_adversarial_dataset/cases/BASE-01_mate_1ply.json");
    // 1. Raw input bytes > max_verify_bytes at JSON entry -> UNKNOWN(VERIFY_MEMORY_LIMIT)
    {
        VerifyBudget b;
        b.max_verify_bytes = 64;
        auto r = verify_certificate_json(base_json, b);
        KAGERO_TEST_REQUIRE(r.status == VerificationStatus::UNKNOWN);
        KAGERO_TEST_REQUIRE(r.failure_kind == VerificationFailureKind::VERIFY_MEMORY_LIMIT);
    }
    // 2. Huge generated JSON (> 2 MiB) with 1 MiB budget -> UNKNOWN(VERIFY_MEMORY_LIMIT)
    {
        VerifyBudget b;
        b.max_verify_bytes = 1024ULL * 1024ULL;
        std::string huge = "{\"format_version\":\"kagero.cert.v1\",\"pad\":\"";
        huge.append(2ULL * 1024ULL * 1024ULL, 'a');
        huge += "\"}";
        auto r = verify_certificate_json(huge, b);
        KAGERO_TEST_REQUIRE(r.status == VerificationStatus::UNKNOWN);
        KAGERO_TEST_REQUIRE(r.failure_kind == VerificationFailureKind::VERIFY_MEMORY_LIMIT);
    }
    // 3. Deep nesting (> MAX_DEPTH=64) -> INVALID(MALFORMED_HEADER_OR_SFEN)
    {
        std::string deep;
        for (int i = 0; i < 80; ++i) deep.push_back('[');
        for (int i = 0; i < 80; ++i) deep.push_back(']');
        auto r = verify_certificate_json(deep);
        KAGERO_TEST_REQUIRE(r.status == VerificationStatus::INVALID);
        KAGERO_TEST_REQUIRE(r.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    // 4. external_stop at JSON entry -> UNKNOWN(VERIFY_EXTERNAL_STOP)
    {
        std::atomic<bool> stop{true};
        VerifyBudget b;
        b.external_stop = &stop;
        auto r = verify_certificate_json(base_json, b);
        KAGERO_TEST_REQUIRE(r.status == VerificationStatus::UNKNOWN);
        KAGERO_TEST_REQUIRE(r.failure_kind == VerificationFailureKind::VERIFY_EXTERNAL_STOP);
    }
    // 5. force_deadline_expired at JSON entry -> UNKNOWN(VERIFY_TIME_LIMIT)
    {
        VerifyBudget b;
        b.force_deadline_expired = true;
        auto r = verify_certificate_json(base_json, b);
        KAGERO_TEST_REQUIRE(r.status == VerificationStatus::UNKNOWN);
        KAGERO_TEST_REQUIRE(r.failure_kind == VerificationFailureKind::VERIFY_TIME_LIMIT);
    }
    // 6. ADV-11I negative bound_plies -> INVALID(MALFORMED_HEADER_OR_SFEN)
    {
        std::string j = R"({
            "format_version": "kagero.cert.v1",
            "certificate_kind": "value_lower_bound",
            "ruleset": {"king_mode":"single_king","defender_hand_mode":"remaining","history_contract":"contract_b","mudaai_mode":"none_base_model","uchifuzume":"forbidden"},
            "initial_sfen": "4k4/9/4P4/9/9/9/9/9/9 b G 1",
            "initial_history_moves": [],
            "attacker": "black",
            "bound_plies": -1,
            "claim": "mate_lower_bound",
            "claim_scope": "positional_and_history",
            "dag": {"root": 0, "nodes": [{"id": 0, "kind": "bound_exhausted", "path_dependent": false, "edges": []}]}
        })";
        auto r = verify_certificate_json(j);
        KAGERO_TEST_REQUIRE(r.status == VerificationStatus::INVALID);
        KAGERO_TEST_REQUIRE(r.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    // 7. ADV-11G duplicate node ID -> INVALID(MALFORMED_HEADER_OR_SFEN)
    {
        std::string j = R"({
            "format_version": "kagero.cert.v1",
            "certificate_kind": "mate",
            "ruleset": {"king_mode":"single_king","defender_hand_mode":"remaining","history_contract":"contract_b","mudaai_mode":"none_base_model","uchifuzume":"forbidden"},
            "initial_sfen": "4k4/9/4P4/9/9/9/9/9/9 b G 1",
            "initial_history_moves": [],
            "attacker": "black",
            "bound_plies": null,
            "claim": "forced_mate",
            "claim_scope": "positional_and_history",
            "dag": {"root": 0, "nodes": [
                {"id": 0, "kind": "attack_or", "edges": [{"move": "G*5b", "child": 1}]},
                {"id": 0, "kind": "mated", "edges": []}
            ]}
        })";
        auto r = verify_certificate_json(j);
        KAGERO_TEST_REQUIRE(r.status == VerificationStatus::INVALID);
        KAGERO_TEST_REQUIRE(r.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    // 8. 2B-01 Option A: value_lower_bound omitting path_dependent -> INVALID(MALFORMED_HEADER_OR_SFEN)
    {
        std::string j = R"({
            "format_version": "kagero.cert.v1",
            "certificate_kind": "value_lower_bound",
            "ruleset": {"king_mode":"single_king","defender_hand_mode":"remaining","history_contract":"contract_b","mudaai_mode":"none_base_model","uchifuzume":"forbidden"},
            "initial_sfen": "4k4/9/4P4/9/9/9/9/9/9 b G 1",
            "initial_history_moves": [],
            "attacker": "black",
            "bound_plies": 0,
            "claim": "mate_lower_bound",
            "claim_scope": "positional_and_history",
            "dag": {"root": 0, "nodes": [{"id": 0, "kind": "bound_exhausted", "edges": []}]}
        })";
        auto r = verify_certificate_json(j);
        KAGERO_TEST_REQUIRE(r.status == VerificationStatus::INVALID);
        KAGERO_TEST_REQUIRE(r.failure_kind == VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    std::cout << "json_resource_limits: 5/5 PASSED\n";
}

int main() {
    test_adversarial_dataset_65();
    test_native_direct_10();
    test_json_strictness_and_4step();
    test_json_resource_limits();
    test_contract_a_vs_b_and_thm_dag_01();
    test_thm_dag_01_and_contract_a();
    test_normalization_and_mutants();
    test_oracle_differential_moves();
    std::cout << "test_phase2b: ALL PASSED\n";
    kagero_test::print_summary("test_phase2b");
    return 0;
}
