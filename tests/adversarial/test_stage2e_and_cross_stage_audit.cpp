#include "proof/extractor_lb.hpp"
#include "proof/extractor_mate.hpp"
#include "proof/extractor_nomate.hpp"
#include "proof/verifier.hpp"

#include <atomic>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

using namespace kagero::proof;

namespace {

int g_pass = 0;
int g_fail = 0;

void report(const std::string& id, bool ok, const std::string& detail) {
    if (ok) {
        ++g_pass;
        std::cout << "[PASS] " << id << " : " << detail << "\n";
    } else {
        ++g_fail;
        std::cout << "[FAIL] " << id << " : " << detail << "\n";
    }
}

void dump_json(const std::string& dump_dir, const std::string& name, const std::string& json_text) {
    if (dump_dir.empty()) return;
    std::ofstream ofs(dump_dir + "/" + name + ".json", std::ios::binary);
    ofs << json_text;
}

} // namespace

int main(int argc, char** argv) {
    std::string dump_dir = (argc >= 2) ? argv[1] : "";

    const std::string SFEN_NO_CHECKS = "8k/9/9/9/9/9/9/9/9 b - 1";
    // Cyclic true NO_MATE: single king at 1a, attacker has only a single Gold in hand (cannot mate alone on open board;
    // every check allows king to escape and eventually repeat or exhaust checks -> closed cyclic NO_MATE!)
    // Even smaller closed cyclic NO_MATE: 7k1/9/9/9/9/9/9/9/9 b P 1 -> wait P*2b is check, king takes 2a2b (then attacker has no checks -> NO_CHECKS!).
    // For genuine cycle: 8k/9/9/9/9/9/9/9/8L b - 1 (wait 1i L already checks 1a!).
    // Use 7k1/9/9/9/9/9/9/9/9 b S 1 -> S*2b (king takes 2a2b -> NO_CHECKS), S*1b (king takes or escapes -> NO_CHECKS): finite non-trivial ATTACK_ALL + DEFEND_CHOICE + NO_CHECKS!
    // And for true cycle: 8k/9/9/9/9/9/9/9/7R1 b - 1? Too big. Use 7k1/9/8P/9/9/9/9/9/9 b - 1 -> no checks.
    // Let's use 8k/9/9/9/9/9/9/9/9 b P 1 (checks: P*1b -> 1a1b -> NO_CHECKS; exact small ATTACK_ALL -> DEFEND_CHOICE -> NO_CHECKS!)
    // AND 7lk/9/8P/9/9/9/9/9/9 b - 1 (checks: 1c1b+ -> 1a1b -> NO_CHECKS!)
    // AND cyclic check: 8k/9/9/9/9/9/9/9/9 b B 1 (or 7k1/9/7g1/9/9/9/9/9/9 b S 1)
    const std::string SFEN_NOMATE_ATTACK_ALL = "8k/9/9/9/9/9/9/9/9 b P 1";
    const std::string SFEN_NOMATE_DUAL_KING = "8k/9/9/9/9/9/9/9/4K4 b - 1";
    const std::string SFEN_MATE_1PLY = "7lk/9/8P/9/9/9/9/9/9 b G 1";
    const std::string SFEN_MATE_3PLY = "6llk/6l2/6l1P/7G1/9/9/9/9/9 b 2S 1";

    std::cout << "=== 1. Stage 2E (G-2E) NoMateDagExtractor Live Audit ===\n";

    // G2E-01: True NO_MATE (NO_CHECKS leaf)
    {
        NoMateExtractionRequest req;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = SFEN_NO_CHECKS;
        req.attacker = Color::BLACK;
        auto res = NoMateDagExtractor::extract(req);
        bool ok = (res.status == VerificationStatus::VALID && res.cert.has_value());
        if (ok) {
            auto js = ProofStore::certificate_to_json(*res.cert);
            dump_json(dump_dir, "G2E-01_nomate_nochecks", js);
            auto vr = verify_certificate_json(js);
            ok = (vr.status == VerificationStatus::VALID);
        }
        report("G2E-01", ok, "True NO_MATE (NO_CHECKS) extract + JSON + IndependentVerifier");
    }

    // G2E-02: True NO_MATE with ATTACK_ALL + DEFEND_CHOICE + NO_CHECKS
    {
        NoMateExtractionRequest req;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = SFEN_NOMATE_ATTACK_ALL;
        req.attacker = Color::BLACK;
        auto res = NoMateDagExtractor::extract(req);
        bool ok = (res.status == VerificationStatus::VALID && res.cert.has_value() && res.nodes_built >= 3);
        if (ok) {
            auto js = ProofStore::certificate_to_json(*res.cert);
            dump_json(dump_dir, "G2E-02_nomate_attack_all", js);
            auto vr = verify_certificate_json(js);
            ok = (vr.status == VerificationStatus::VALID);
        }
        report("G2E-02", ok, "True NO_MATE (ATTACK_ALL + DEFEND_CHOICE) nodes=" + std::to_string(res.nodes_built));
    }

    // G2E-03: 1-ply mate MUST NOT emit NO_MATE
    {
        NoMateExtractionRequest req;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = SFEN_MATE_1PLY;
        req.attacker = Color::BLACK;
        auto res = NoMateDagExtractor::extract(req);
        bool ok = (res.status == VerificationStatus::UNKNOWN && !res.cert.has_value());
        report("G2E-03", ok, "1-ply mate rejected by NoMateDagExtractor (" + std::string(to_string(res.status)) + "/" + to_string(res.failure_kind) + ")");
    }

    // G2E-04: 3-ply mate MUST NOT emit NO_MATE
    {
        NoMateExtractionRequest req;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = SFEN_MATE_3PLY;
        req.attacker = Color::BLACK;
        auto res = NoMateDagExtractor::extract(req);
        bool ok = (res.status == VerificationStatus::UNKNOWN && !res.cert.has_value());
        report("G2E-04", ok, "3-ply mate rejected by NoMateDagExtractor (" + std::string(to_string(res.status)) + "/" + to_string(res.failure_kind) + ")");
    }

    // G2E-05: Budget / external_stop / max_depth fail-closed separation
    {
        NoMateExtractionRequest req;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = SFEN_NOMATE_ATTACK_ALL;
        req.attacker = Color::BLACK;
        req.budget.force_deadline_expired = true;
        auto r1 = NoMateDagExtractor::extract(req);

        req.budget.force_deadline_expired = false;
        std::atomic<bool> stop{true};
        req.budget.external_stop = &stop;
        auto r2 = NoMateDagExtractor::extract(req);

        req.budget.external_stop = nullptr;
        req.budget.max_depth = 0;
        auto r3 = NoMateDagExtractor::extract(req);

        bool ok = (r1.status == VerificationStatus::UNKNOWN && r1.failure_kind == VerificationFailureKind::VERIFY_TIME_LIMIT &&
                   r2.status == VerificationStatus::UNKNOWN && r2.failure_kind == VerificationFailureKind::VERIFY_EXTERNAL_STOP &&
                   r3.status == VerificationStatus::UNKNOWN && r3.failure_kind == VerificationFailureKind::VERIFY_NODE_LIMIT);
        report("G2E-05", ok, "Budget fail-closed (time=" + std::string(to_string(r1.failure_kind)) +
               ", stop=" + to_string(r2.failure_kind) + ", depth=" + to_string(r3.failure_kind) + ")");
    }

    // G2E-06: Dual-king true NO_MATE
    {
        NoMateExtractionRequest req;
        req.ruleset = Ruleset::core_v1();
        req.ruleset.king_mode = KingMode::DUAL_KING;
        req.initial_sfen = SFEN_NOMATE_DUAL_KING;
        req.attacker = Color::BLACK;
        auto res = NoMateDagExtractor::extract(req);
        bool ok = (res.status == VerificationStatus::VALID && res.cert.has_value());
        if (ok) {
            auto js = ProofStore::certificate_to_json(*res.cert);
            dump_json(dump_dir, "G2E-06_nomate_dual_king", js);
            auto vr = verify_certificate_json(js);
            ok = (vr.status == VerificationStatus::VALID);
        }
        report("G2E-06", ok, "Dual-king true NO_MATE extract + verify");
    }

    // G2E-07: strict_hint_only with illegal/empty hint -> fail-closed UNKNOWN
    {
        NoMateExtractionRequest req;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = SFEN_NOMATE_ATTACK_ALL;
        req.attacker = Color::BLACK;
        req.strict_hint_only = true;
        req.hint_fn = [](const ExactBoardKey&) { return std::vector<std::string>{"9i9h"}; };
        auto res = NoMateDagExtractor::extract(req);
        bool ok = (res.status == VerificationStatus::UNKNOWN && !res.cert.has_value());
        report("G2E-07", ok, "strict_hint_only illegal hint fail-closed");
    }

    // G2E-08: Genuine cyclic closed-graph NO_MATE (Rook perpetual-check loop)
    {
        NoMateExtractionRequest req;
        req.ruleset = Ruleset::core_v1();
        req.initial_sfen = "8k/9/7P1/9/9/9/9/9/9 b R 1";
        req.attacker = Color::BLACK;
        auto res = NoMateDagExtractor::extract(req);
        bool ok = (res.status == VerificationStatus::VALID && res.cert.has_value() && res.nodes_built >= 4);
        bool has_cycle = false;
        if (ok) {
            for (const auto& n : res.cert->dag.nodes) {
                for (const auto& e : n.edges) {
                    if (e.child <= n.id) has_cycle = true;
                }
            }
            auto js = ProofStore::certificate_to_json(*res.cert);
            dump_json(dump_dir, "G2E-08_nomate_cyclic", js);
            auto vr = verify_certificate_json(js);
            ok = (vr.status == VerificationStatus::VALID && has_cycle);
        }
        report("G2E-08", ok, "Genuine cyclic closed-graph NO_MATE nodes=" + std::to_string(res.nodes_built) +
               " has_cycle=" + (has_cycle ? "true" : "false"));
    }

    std::cout << "\n=== 2. TASK-52 Cross-Stage Input Validation & Generator-Success Contract Matrix (2C / 2D / 2E) ===\n";

    auto test_invalid_input_across_all = [&](const std::string& cid, const std::string& desc,
                                             const Ruleset& rs, const std::string& sfen) {
        MateExtractionRequest rm;
        rm.kind = CertificateKind::MATE;
        rm.ruleset = rs;
        rm.initial_sfen = sfen;
        rm.attacker = Color::BLACK;
        auto em = MateDagExtractor::extract(rm);
        bool m_contract_violation = (em.status == VerificationStatus::VALID && em.cert.has_value() &&
                                     IndependentVerifier::verify(*em.cert).status != VerificationStatus::VALID);

        LowerBoundExtractionRequest rl;
        rl.ruleset = rs;
        rl.initial_sfen = sfen;
        rl.attacker = Color::BLACK;
        rl.bound_plies = 0;
        auto el = LowerBoundDagExtractor::extract(rl);
        bool l_contract_violation = (el.status == VerificationStatus::VALID && el.cert.has_value() &&
                                     IndependentVerifier::verify(*el.cert).status != VerificationStatus::VALID);

        NoMateExtractionRequest rn;
        rn.ruleset = rs;
        rn.initial_sfen = sfen;
        rn.attacker = Color::BLACK;
        auto en = NoMateDagExtractor::extract(rn);
        bool n_contract_violation = (en.status == VerificationStatus::VALID && en.cert.has_value() &&
                                     IndependentVerifier::verify(*en.cert).status != VerificationStatus::VALID);

        bool all_rejected = (em.status != VerificationStatus::VALID &&
                             el.status != VerificationStatus::VALID &&
                             en.status != VerificationStatus::VALID);
        report(cid, all_rejected, desc + " | 2C=" + to_string(em.status) + (m_contract_violation ? "(CONTRACT_VIOL)" : "") +
               " 2D=" + to_string(el.status) + (l_contract_violation ? "(CONTRACT_VIOL)" : "") +
               " 2E=" + to_string(en.status) + (n_contract_violation ? "(CONTRACT_VIOL)" : ""));
    };

    Ruleset rs_single = Ruleset::core_v1();
    Ruleset rs_dual = Ruleset::core_v1();
    rs_dual.king_mode = KingMode::DUAL_KING;
    Ruleset rs_explicit = Ruleset::core_v1();
    rs_explicit.defender_hand_mode = DefenderHandMode::EXPLICIT;
    Ruleset rs_bad_mudaai = Ruleset::core_v1();
    rs_bad_mudaai.mudaai_mode = static_cast<MudaaiMode>(99);

    test_invalid_input_across_all("XIN-01", "single_king + dual-king SFEN", rs_single, "7lk/9/8P/9/9/9/9/9/4K4 b G 1");
    test_invalid_input_across_all("XIN-02", "dual_king + single-king SFEN", rs_dual, "7lk/9/8P/9/9/9/9/9/9 b G 1");
    test_invalid_input_across_all("XIN-03", "missing defender king", rs_single, "9/9/8P/9/9/9/9/9/9 b G 1");
    test_invalid_input_across_all("XIN-04", "duplicate defender king", rs_single, "6k1k/9/8P/9/9/9/9/9/9 b G 1");
    test_invalid_input_across_all("XIN-05", "excess hand (>18 pawns)", rs_single, "7lk/9/8P/9/9/9/9/9/9 b 19P 1");
    test_invalid_input_across_all("XIN-06", "uppercase turn 'B'", rs_single, "7lk/9/8P/9/9/9/9/9/9 B G 1");
    test_invalid_input_across_all("XIN-07", "unsupported defender_hand_mode=explicit", rs_explicit, "8k/9/9/9/9/9/9/9/9 b - 1");
    test_invalid_input_across_all("XIN-08", "unsupported mudaai_mode=99", rs_bad_mudaai, "8k/9/9/9/9/9/9/9/9 b - 1");

    std::cout << "\n=== 3. TASK-53 Inter-Certificate Consistency & Contradiction Audit ===\n";

    // XCON-01: Never both MATE and NO_MATE VALID on same (SFEN, ruleset) across 4 positions
    {
        bool any_both_valid = false;
        for (const auto& sfen : {SFEN_NO_CHECKS, SFEN_NOMATE_ATTACK_ALL, SFEN_MATE_1PLY, SFEN_MATE_3PLY}) {
            MateExtractionRequest rm;
            rm.kind = CertificateKind::MATE;
            rm.ruleset = rs_single;
            rm.initial_sfen = sfen;
            rm.attacker = Color::BLACK;
            rm.budget.max_depth = 5;
            auto em = MateDagExtractor::extract(rm);

            NoMateExtractionRequest rn;
            rn.ruleset = rs_single;
            rn.initial_sfen = sfen;
            rn.attacker = Color::BLACK;
            auto en = NoMateDagExtractor::extract(rn);

            if (em.status == VerificationStatus::VALID && en.status == VerificationStatus::VALID) {
                any_both_valid = true;
            }
        }
        report("XCON-01", !any_both_valid, "MATE and NO_MATE never simultaneously VALID across 4 positions");
    }

    // XCON-02: UB(3) vs LB(3) / LB(4) never simultaneously VALID on 3-ply mate
    {
        MateExtractionRequest rm;
        rm.kind = CertificateKind::VALUE_UPPER_BOUND;
        rm.ruleset = rs_single;
        rm.initial_sfen = SFEN_MATE_3PLY;
        rm.attacker = Color::BLACK;
        rm.bound_plies = 3;
        auto ub3 = MateDagExtractor::extract(rm);

        LowerBoundExtractionRequest rl;
        rl.ruleset = rs_single;
        rl.initial_sfen = SFEN_MATE_3PLY;
        rl.attacker = Color::BLACK;
        rl.bound_plies = 3;
        auto lb3 = LowerBoundDagExtractor::extract(rl);

        bool ok = (ub3.status == VerificationStatus::VALID && lb3.status != VerificationStatus::VALID);
        report("XCON-02", ok, "UB(3) VALID and LB(3) rejected on V*=3 (no UB/LB contradiction)");
    }

    // XCON-03: ShortestProofIntegrator rejects cross-history composition (empty vs non-empty history)
    {
        MateExtractionRequest rm;
        rm.kind = CertificateKind::MATE;
        rm.ruleset = rs_single;
        rm.initial_sfen = "6lk1/9/8P/9/9/9/9/9/9 w G 1";
        rm.initial_history_moves = {"2a1a"};
        rm.attacker = Color::BLACK;
        auto ub_hist = MateDagExtractor::extract(rm);

        LowerBoundExtractionRequest rl;
        rl.ruleset = rs_single;
        rl.initial_sfen = SFEN_MATE_1PLY;
        rl.attacker = Color::BLACK;
        rl.bound_plies = 0;
        auto lb_nohist = LowerBoundDagExtractor::extract(rl);

        auto ir = ShortestProofIntegrator::integrate(ub_hist.cert, lb_nohist.cert);
        bool ok = (ub_hist.status == VerificationStatus::VALID &&
                   lb_nohist.status == VerificationStatus::VALID &&
                   ir.status == ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED &&
                   !ir.shortest_certified);
        report("XCON-03", ok, "Cross-history (non-empty vs empty) composition rejected fail-closed");
    }

    std::cout << "\nSummary: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
    return (g_fail == 0) ? 0 : 1;
}
