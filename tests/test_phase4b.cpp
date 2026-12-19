// Phase 4-2b-2a: solution-tree walk, attacker side only (docs/PHASE4_SPEC.md §2, §3, §4, §9.3).
// Stub oracles for the walk logic and the acceptance checks (a)-(e), then the real evaluator on
// synthetic positions. Synthetic positions only.
#include "proof/completeness_walk.hpp"
#include "proof/extractor_mate.hpp"
#include "proof/sha256.hpp"
#include "proof/verifier.hpp"

#include "test_assert.hpp"
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

using namespace kagero::proof;
using namespace kagero::proof::completeness;
using nominal::Interval;
using nominal::IntervalStatus;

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

using Pv = std::vector<std::string>;

// 3 plies, 作意 2c3b 2a1a N*2c; 3c3b+ also mates in 3 (solver: NOT_UNIQUE).
const char* YOZUME3 = "7k1/8n/6PG1/9/9/9/9/9/9 b N 1";
const Pv YOZUME3_PV = {"2c3b", "2a1a", "N*2c"};
// 5 plies, 作意 N*3d 2b2a S*2b 2a1b 2d1c; N*1d also mates in 5 (solver: NOT_UNIQUE).
const char* YOZUME5 = "5n2n/7k1/5+P3/7+P1/9/9/9/9/9 b SN 1";
const Pv YOZUME5_PV = {"N*3d", "2b2a", "S*2b", "2a1b", "2d1c"};
// 3 plies, the only mating first move is G*2c (solver: UNIQUE). After 2b2a the last move G*2b is
// unique; after 2b1a both G*1b and G*2b mate.
const char* UNIQUE3 = "9/7k1/9/9/6N2/9/9/9/9 b 2G 1";
const Pv UNIQUE3_PV = {"G*2c", "2b2a", "G*2b"};
const Pv UNIQUE3_FINAL_PV = {"G*2c", "2b1a", "G*1b"};
// Mate in 1 by 1c1b+; 1c1b is the same move without promotion (R0).
const char* PROMO1 = "8k/9/7GP/9/9/9/9/9/9 b - 1";

ExactBoardKey key_after(const char* sfen, const Pv& moves) {
    auto pr = parse_sfen_checked(sfen, Ruleset::core_v1(), Color::BLACK, ProfileScope::KAGERO_INTERNAL, Color::BLACK);
    KAGERO_TEST_REQUIRE(pr.status.status == VerificationStatus::VALID);
    ExactBoardKey k = pr.key;
    for (const auto& m : moves) {
        auto mv = rules::parse_usi_move(m);
        KAGERO_TEST_REQUIRE(mv.has_value());
        k = rules::apply_move(k, *mv);
    }
    return k;
}

std::string sfen_after(const char* sfen, const Pv& moves) {
    return MateDagExtractor::exact_key_to_sfen(key_after(sfen, moves), 1);
}

// A legal check at the node after `moves` other than every move in `except`.
std::string other_check(const char* sfen, const Pv& moves, const std::vector<std::string>& except) {
    for (const auto& c : rules::generate_legal_checks(key_after(sfen, moves), Ruleset::core_v1())) {
        const std::string m = rules::format_usi_move(c);
        bool skip = false;
        for (const auto& e : except) skip = skip || e == m;
        if (!skip) return m;
    }
    KAGERO_TEST_REQUIRE(false);
    return {};
}

// ---------- Stub oracle ----------

OracleAnswer stub_answer(const std::string& sfen, const std::string& m, Interval iv) {
    OracleAnswer a;
    nominal::NominalBundle& b = a.bundle;
    b.root_sfen = sfen;
    b.attacker = Color::BLACK;
    b.root_move = m;
    b.nominal = iv;
    b.status = nominal::classify_interval(iv);
    auto add = [&](const char* tag) {
        const std::string body = std::string("{\"stub\":\"") + tag + "|" + sfen + "|" + m + "\"}";
        const std::string h = sha256_hex(body);
        b.proofs[h] = body;
        return h;
    };
    if (iv.ub) b.ub_proof = add("ub");
    if (iv.lb) b.lb_proof = add("lb");
    a.verification.overall = VerificationResult::make_valid();
    a.verification.nominal = iv;
    a.verification.status = b.status;
    return a;
}

struct Stub {
    std::map<std::string, uint32_t> vstar;                     // sfen of an attacker node -> V*
    std::map<std::string, std::string> sakui;                  // sfen -> 作意 move
    std::map<std::pair<std::string, std::string>, Interval> iv;  // (sfen, m) -> interval
    std::map<std::pair<std::string, std::string>, std::function<void(OracleAnswer&)>> tamper;
    int calls = 0;

    void node(const std::string& sfen, const std::string& m, uint32_t v) {
        vstar[sfen] = v;
        sakui[sfen] = m;
    }
    Oracle oracle() {
        return [this](const std::string& sfen, const std::string& m) {
            ++calls;
            Interval i;
            if (auto it = iv.find({sfen, m}); it != iv.end()) {
                i = it->second;
            } else if (auto v = vstar.find(sfen); v != vstar.end()) {
                // 作意: certified V*. Other checks by default: proven longer (no finding).
                i = (sakui[sfen] == m) ? Interval{v->second, v->second} : Interval{v->second + 2, v->second + 2};
            }
            OracleAnswer a = stub_answer(sfen, m, i);
            if (auto t = tamper.find({sfen, m}); t != tamper.end()) t->second(a);
            return a;
        };
    }
};

WalkRequest request(const char* sfen, const Pv& pv, Oracle o) {
    WalkRequest r;
    r.root_sfen = sfen;
    r.main_pv = pv;
    r.oracle = std::move(o);
    return r;
}

Verdict judge_of(const WalkResult& w) {
    return judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::defect, w.two_kings, w.coverage);
}

size_t defect_count(const WalkResult& w) {
    size_t n = 0;
    for (const auto& f : w.findings) n += classify(f.kind, SurplusPolicy::defect) == Severity::defect ? 1 : 0;
    return n;
}

bool has_unknown(const WalkResult& w, const Pv& path, std::optional<UnknownReason> reason = std::nullopt) {
    for (const auto& b : w.unknown_branches) {
        if (b.path == path && (!reason || b.reason == *reason)) return true;
    }
    return false;
}

bool never_complete(const Verdict& v) {
    return v.status != Status::Complete && v.status != Status::CompleteWithNotes;
}

// Stub on YOZUME3: root V* = 3, final node V* = 1.
struct Yozume3Stub {
    std::string root = sfen_after(YOZUME3, {});
    std::string last = sfen_after(YOZUME3, {"2c3b", "2a1a"});
    Stub s;
    Yozume3Stub() {
        s.node(root, "2c3b", 3);
        s.node(last, "N*2c", 1);
    }
};

// ---------- Walk logic with the stub ----------

void stub_logic_tests() {
    const std::string root_alt = other_check(YOZUME3, {}, {"2c3b"});
    const std::string last_alt = other_check(YOZUME3, {"2c3b", "2a1a"}, {"N*2c"});

    // No finding anywhere: every alternative proven longer. Defender node still unexamined.
    {
        Yozume3Stub t;
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s.oracle()));
        const Verdict v = judge_of(w);
        check(w.error.empty() && w.findings.empty() && w.unknown_branches.size() == 1 &&
                  has_unknown(w, {"2c3b"}, UnknownReason::proof_missing) && !w.coverage_complete &&
                  w.coverage.attacker_nodes == 2 && w.coverage.defender_nodes == 1 && !w.two_kings,
              "Stub_no_finding_defender_node_recorded_unexamined");
        check(v.status == Status::Unknown && v.reason == UnknownReason::proof_missing && v.defects == 0,
              "Stub_no_finding_is_Unknown_not_Complete");
        const Verdict vn = walk_and_judge(request(YOZUME3, YOZUME3_PV, t.s.oracle()), SurplusPolicy::note);
        check(vn.status == Status::Unknown && vn.coverage.attacker_nodes == 2 && vn.coverage.defender_nodes == 1,
              "Stub_walk_and_judge_matches_judge");
    }
    // shorter_yozume.
    {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = Interval{1, 1};
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s.oracle()));
        const bool ok = w.findings.size() == 1 && w.findings[0].kind == FindingKind::shorter_yozume &&
                        w.findings[0].move == root_alt && w.findings[0].path.empty() && w.findings[0].verified &&
                        w.findings[0].cert_sha256 && w.evidence.count(*w.findings[0].cert_sha256) == 1;
        check(ok && judge_of(w).status == Status::Incomplete, "Stub_shorter_yozume");
    }
    // shorter_yozume from an upper bound only (UB_ONLY).
    {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = Interval{std::nullopt, 1};
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s.oracle()));
        check(w.findings.size() == 1 && w.findings[0].kind == FindingKind::shorter_yozume,
              "Stub_shorter_yozume_from_ub_only");
    }
    // same_length_yozume (not the final move).
    {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = Interval{3, 3};
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s.oracle()));
        check(w.findings.size() == 1 && w.findings[0].kind == FindingKind::same_length_yozume &&
                  judge_of(w).status == Status::Incomplete,
              "Stub_same_length_yozume");
    }
    // final_move_non_unique.
    {
        Yozume3Stub t;
        t.s.iv[{t.last, last_alt}] = Interval{1, 1};
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s.oracle()));
        check(w.findings.size() == 1 && w.findings[0].kind == FindingKind::final_move_non_unique &&
                  w.findings[0].path == Pv({"2c3b", "2a1a"}) && w.findings[0].move == last_alt &&
                  judge_of(w).status == Status::Incomplete,
              "Stub_final_move_non_unique");
    }
    // promotion_equivalent (R0) and a non-R0 second mate in 1 on the same final node.
    {
        Stub s;
        const std::string root = sfen_after(PROMO1, {});
        s.node(root, "1c1b+", 1);
        s.iv[{root, "1c1b"}] = Interval{1, 1};
        const WalkResult w = walk(request(PROMO1, {"1c1b+"}, s.oracle()));
        const Verdict v = judge_of(w);
        check(w.error.empty() && w.findings.size() == 1 && w.findings[0].kind == FindingKind::promotion_equivalent &&
                  w.findings[0].move == "1c1b" && defect_count(w) == 0 && w.unknown_branches.empty() &&
                  !w.coverage_complete && v.status == Status::Unknown && v.notes == 0,
              "Stub_promotion_equivalent_note_but_not_Complete");
        const std::string other = other_check(PROMO1, {}, {"1c1b+", "1c1b"});
        s.iv[{root, other}] = Interval{1, 1};
        const WalkResult w2 = walk(request(PROMO1, {"1c1b+"}, s.oracle()));
        size_t fm = 0;
        for (const auto& f : w2.findings) fm += f.kind == FindingKind::final_move_non_unique && f.move == other;
        check(w2.findings.size() == 2 && fm == 1 && judge_of(w2).status == Status::Incomplete,
              "Stub_non_r0_final_mate_is_defect");
    }
    // Unsettled intervals of an alternative: unverified branch, no finding.
    for (const auto& [iv, reason, name] :
         std::vector<std::tuple<Interval, UnknownReason, std::string>>{
             {Interval{1, 5}, UnknownReason::nominal_gap, "gap"},
             {Interval{3, 5}, UnknownReason::nominal_gap, "gap_lb_eq_vstar"},
             {Interval{std::nullopt, 3}, UnknownReason::budget_exhausted, "ub_only_eq_vstar"},
             {Interval{3, std::nullopt}, UnknownReason::budget_exhausted, "lb_only_eq_vstar"},
             {Interval{}, UnknownReason::budget_exhausted, "none"}}) {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = iv;
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s.oracle()));
        check(w.findings.empty() && has_unknown(w, {root_alt}, reason) && judge_of(w).status == Status::Unknown,
              "Stub_unsettled_alternative_" + name);
    }
    // Unsettled V*: the node is unverified and its alternatives are not asked.
    for (const auto& [iv, reason, name] :
         std::vector<std::tuple<Interval, UnknownReason, std::string>>{
             {Interval{1, 3}, UnknownReason::nominal_gap, "gap"},
             {Interval{std::nullopt, 3}, UnknownReason::budget_exhausted, "ub_only"},
             {Interval{}, UnknownReason::budget_exhausted, "unknown"}}) {
        Yozume3Stub t;
        t.s.iv[{t.root, "2c3b"}] = iv;
        t.s.iv[{t.root, root_alt}] = Interval{1, 1};  // would be a defect if asked
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s.oracle()));
        const size_t last_checks = rules::generate_legal_checks(key_after(YOZUME3, {"2c3b", "2a1a"}),
                                                                Ruleset::core_v1()).size();
        check(w.findings.empty() && has_unknown(w, {}, reason) && !has_unknown(w, {root_alt}) &&
                  t.s.calls == static_cast<int>(1 + last_checks) && judge_of(w).status == Status::Unknown,
              "Stub_unsettled_vstar_skips_node_" + name);
    }
    // "No finding" needs the lower-bound proof.
    {
        Yozume3Stub t;
        t.s.tamper[{t.root, root_alt}] = [](OracleAnswer& a) { a.bundle.lb_proof.reset(); };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s.oracle()));
        check(w.findings.empty() && has_unknown(w, {root_alt}, UnknownReason::proof_missing),
              "Stub_no_finding_without_lb_proof_is_unverified");
    }
    // V* needs both bound proofs.
    for (int side = 0; side < 2; ++side) {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = Interval{1, 1};
        t.s.tamper[{t.root, "2c3b"}] = [side](OracleAnswer& a) {
            (side == 0 ? a.bundle.ub_proof : a.bundle.lb_proof).reset();
        };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s.oracle()));
        check(w.findings.empty() && has_unknown(w, {}, UnknownReason::proof_missing),
              std::string("Stub_vstar_without_") + (side == 0 ? "ub" : "lb") + "_proof_is_unverified");
    }
    // An oracle that throws: unverified, no crash.
    {
        Yozume3Stub t;
        Oracle inner = t.s.oracle();
        const std::string root = t.root;
        Oracle o = [&](const std::string& sfen, const std::string& m) {
            if (sfen == root && m == root_alt) throw std::runtime_error("stub");
            return inner(sfen, m);
        };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, o));
        check(w.findings.empty() && has_unknown(w, {root_alt}), "Stub_throwing_oracle_is_unverified");
    }
    // 5 plies: two defender nodes recorded, three attacker nodes examined.
    {
        Stub s;
        s.node(sfen_after(YOZUME5, {}), "N*3d", 5);
        s.node(sfen_after(YOZUME5, {"N*3d", "2b2a"}), "S*2b", 3);
        s.node(sfen_after(YOZUME5, {"N*3d", "2b2a", "S*2b", "2a1b"}), "2d1c", 1);
        const WalkResult w = walk(request(YOZUME5, YOZUME5_PV, s.oracle()));
        check(w.findings.empty() && w.unknown_branches.size() == 2 && has_unknown(w, {"N*3d"}, UnknownReason::proof_missing) &&
                  has_unknown(w, {"N*3d", "2b2a", "S*2b"}, UnknownReason::proof_missing) &&
                  w.coverage.attacker_nodes == 3 && w.coverage.defender_nodes == 2 && !w.coverage_complete &&
                  never_complete(judge_of(w)),
              "Stub_5ply_defender_nodes_unexamined");
    }
}

// ---------- Tampering: every acceptance check (a)-(e) ----------

struct Mutation {
    std::string name;
    std::function<void(OracleAnswer&)> apply;
};

std::vector<Mutation> mutations(const std::string& other_move) {
    auto sha_drop = [](OracleAnswer& a) { a.bundle.ub_proof.reset(); };
    return {
        // (a)
        {"a_root_sfen_swapped", [](OracleAnswer& a) { a.bundle.root_sfen = UNIQUE3; }},
        {"a_root_sfen_empty", [](OracleAnswer& a) { a.bundle.root_sfen.clear(); }},
        {"a_attacker_swapped", [](OracleAnswer& a) { a.bundle.attacker = Color::WHITE; }},
        // (b)
        {"b_root_move_removed", [](OracleAnswer& a) { a.bundle.root_move.reset(); }},
        {"b_root_move_swapped", [other_move](OracleAnswer& a) { a.bundle.root_move = other_move; }},
        {"b_root_move_null_string", [](OracleAnswer& a) { a.bundle.root_move = "null"; }},
        {"b_root_move_empty", [](OracleAnswer& a) { a.bundle.root_move = ""; }},
        // (c)
        {"c_verification_invalid", [](OracleAnswer& a) {
             a.verification.overall = VerificationResult::make_failure(VerificationFailureKind::BOUND_VIOLATION);
         }},
        {"c_verification_unknown", [](OracleAnswer& a) {
             a.verification.overall = VerificationResult::make_failure(VerificationFailureKind::VERIFY_NODE_LIMIT);
         }},
        // (d)
        {"d_lb_gt_ub", [](OracleAnswer& a) {
             a.bundle.nominal = Interval{9, 1};
             a.bundle.status = IntervalStatus::UNKNOWN;
             a.verification.nominal = a.bundle.nominal;
             a.verification.status = a.bundle.status;
         }},
        {"d_lb_gt_ub_claimed_certified", [](OracleAnswer& a) {
             a.bundle.nominal = Interval{9, 1};
             a.bundle.status = IntervalStatus::CERTIFIED;
             a.verification.nominal = a.bundle.nominal;
             a.verification.status = a.bundle.status;
         }},
        {"d_status_inconsistent", [](OracleAnswer& a) {
             a.bundle.status = IntervalStatus::GAP;
             a.verification.status = IntervalStatus::GAP;
         }},
        {"d_rederived_interval_differs", [](OracleAnswer& a) { a.verification.nominal = Interval{}; }},
        // (e)
        {"e_ub_sha_missing", sha_drop},
        {"e_ub_sha_malformed_short", [](OracleAnswer& a) {
             const std::string h = *a.bundle.ub_proof;
             const std::string cut = h.substr(0, 63);
             a.bundle.proofs[cut] = a.bundle.proofs.at(h);
             a.bundle.ub_proof = cut;
         }},
        {"e_ub_sha_malformed_nonhex", [](OracleAnswer& a) {
             const std::string h = *a.bundle.ub_proof;
             const std::string bad = std::string(63, 'a') + "z";
             a.bundle.proofs[bad] = a.bundle.proofs.at(h);
             a.bundle.ub_proof = bad;
         }},
        {"e_ub_sha_not_in_proofs", [](OracleAnswer& a) { a.bundle.proofs.erase(*a.bundle.ub_proof); }},
        {"e_ub_sha_points_elsewhere", [](OracleAnswer& a) { a.bundle.ub_proof = std::string(64, 'f'); }},
    };
}

void tamper_tests() {
    struct Base {
        std::string name;
        Pv node;          // 作意 prefix to the attacker node
        std::string sakui;
        Interval defect;  // interval that would give a defect
        FindingKind kind;
    };
    const std::vector<Base> bases = {
        {"shorter", {}, "2c3b", Interval{1, 1}, FindingKind::shorter_yozume},
        {"same_length", {}, "2c3b", Interval{3, 3}, FindingKind::same_length_yozume},
        {"final_move", {"2c3b", "2a1a"}, "N*2c", Interval{1, 1}, FindingKind::final_move_non_unique},
    };
    for (const auto& base : bases) {
        const std::string alt = other_check(YOZUME3, base.node, {base.sakui});
        const std::string other = other_check(YOZUME3, base.node, {base.sakui, alt});
        const std::string sfen = sfen_after(YOZUME3, base.node);
        Pv at = base.node;
        at.push_back(alt);

        // Control: untampered, the defect is reported.
        {
            Yozume3Stub t;
            t.s.iv[{sfen, alt}] = base.defect;
            const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s.oracle()));
            check(w.findings.size() == 1 && w.findings[0].kind == base.kind && !has_unknown(w, at),
                  "Tamper_control_" + base.name);
        }
        for (const auto& mut : mutations(other)) {
            Yozume3Stub t;
            t.s.iv[{sfen, alt}] = base.defect;
            t.s.tamper[{sfen, alt}] = mut.apply;
            const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s.oracle()));
            const Verdict v = judge_of(w);
            check(defect_count(w) == 0 && w.findings.empty() && v.defects == 0 && v.status == Status::Unknown,
                  "Tamper_" + base.name + "_" + mut.name + "_no_defect");
            check(has_unknown(w, at), "Tamper_" + base.name + "_" + mut.name + "_unverified_branch");
        }
    }
    // The 作意's own answer tampered: the node is unverified, nothing is classified against it.
    for (const auto& mut : mutations("3c3b+")) {
        Yozume3Stub t;
        const std::string alt = other_check(YOZUME3, {}, {"2c3b"});
        t.s.iv[{t.root, alt}] = Interval{1, 1};
        t.s.tamper[{t.root, "2c3b"}] = mut.apply;
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s.oracle()));
        check(w.findings.empty() && has_unknown(w, {}) && judge_of(w).status == Status::Unknown,
              "Tamper_vstar_" + mut.name);
    }
    // An answer for another move reused for m (the oracle ignores m): rejected by (b).
    {
        Yozume3Stub t;
        const std::string alt = other_check(YOZUME3, {}, {"2c3b"});
        const std::string root = t.root;
        Oracle o = [&](const std::string& sfen, const std::string& m) {
            if (sfen == root && m != "2c3b") return stub_answer(sfen, "2c3b", Interval{1, 1});
            return t.s.oracle()(sfen, m);
        };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, o));
        check(w.findings.empty() && has_unknown(w, {alt}, UnknownReason::verification_failed),
              "Tamper_answer_reused_for_another_move_rejected");
    }
}

// ---------- Input validation ----------

void input_tests() {
    struct Bad {
        std::string name;
        std::string sfen;
        Pv pv;
    };
    const std::vector<Bad> bad = {
        {"empty_pv", YOZUME3, {}},
        {"even_pv", YOZUME3, {"2c3b", "2a1a"}},
        {"sakui_not_a_check", YOZUME3, {"2c2b", "2a1a", "N*2c"}},
        {"sakui_illegal", YOZUME3, {"G*9i", "2a1a", "N*2c"}},
        {"sakui_garbage", YOZUME3, {"zz", "2a1a", "N*2c"}},
        {"defender_move_illegal", YOZUME3, {"2c3b", "2a2b", "N*2c"}},
        {"pv_not_ending_in_mate", YOZUME3, {"2c3b"}},
        {"pv_continues_after_mate", PROMO1, {"1c1b+", "1a2a", "2c2b"}},
        {"malformed_sfen", "not a sfen", {"2c3b"}},
        {"defender_to_move_sfen", "7k1/8n/6PG1/9/9/9/9/9/9 w N 1", YOZUME3_PV},
    };
    for (const auto& b : bad) {
        int calls = 0;
        Oracle o = [&](const std::string& sfen, const std::string& m) {
            ++calls;
            return stub_answer(sfen, m, Interval{1, 1});
        };
        WalkRequest r = request(b.sfen.c_str(), b.pv, o);
        const WalkResult w = walk(r);
        const Verdict v = judge_of(w);
        check(!w.error.empty() && w.findings.empty() && !w.unknown_branches.empty() && calls == 0 &&
                  v.status == Status::Unknown && v.reason == UnknownReason::proof_missing,
              "Input_rejected_" + b.name, w.error);
    }
    // Two kings (D5): Unknown / unsupported_ruleset, nothing asked.
    {
        int calls = 0;
        Oracle o = [&](const std::string& sfen, const std::string& m) {
            ++calls;
            return stub_answer(sfen, m, Interval{1, 1});
        };
        const WalkResult w = walk(request("8k/9/7GP/9/9/9/9/9/K8 b - 1", {"1c1b+"}, o));
        const Verdict v = judge_of(w);
        check(w.two_kings && calls == 0 && w.findings.empty() && v.status == Status::Unknown &&
                  v.reason == UnknownReason::unsupported_ruleset,
              "Two_kings_unknown_unsupported_ruleset");
        WalkRequest r = request("8k/9/7GP/9/9/9/9/9/K8 b - 1", {"1c1b+"}, o);
        check(walk_and_judge(r, SurplusPolicy::defect).reason == UnknownReason::unsupported_ruleset,
              "Two_kings_walk_and_judge");
    }
}

// ---------- Real evaluator ----------

WalkRequest real_request(const char* sfen, const Pv& pv, uint32_t max_value) {
    WalkRequest r;
    r.root_sfen = sfen;
    r.main_pv = pv;
    r.budget.max_value = max_value;
    return r;  // empty oracle: NominalEvaluator + verify_bundle
}

// The root attacker node plays exactly `m` (and a header restriction, if any, names `m`).
bool plays_only(const ProofCertificate& c, const std::string& m) {
    if (c.header.root_move.has_value() && *c.header.root_move != m) return false;
    for (const auto& n : c.dag.nodes) {
        if (n.id == c.dag.root) return n.kind == DagNodeKind::ATTACK_OR && n.edges.size() == 1 && n.edges[0].move == m;
    }
    return false;
}

// The evidence of every finding is a 64-hex SHA of a certificate that the independent verifier accepts.
bool evidence_valid(const WalkResult& w) {
    if (w.findings.empty()) return false;
    for (const auto& f : w.findings) {
        if (!f.verified || !f.cert_sha256 || f.cert_sha256->size() != 64 || w.evidence.count(*f.cert_sha256) != 1)
            return false;
        const std::string& json = w.evidence.at(*f.cert_sha256);
        ProofCertificate c;
        if (sha256_hex(json) != *f.cert_sha256 ||
            parse_certificate_json(json, c).status != VerificationStatus::VALID ||
            IndependentVerifier::verify(c).status != VerificationStatus::VALID ||
            verify_certificate_json(json).status != VerificationStatus::VALID)
            return false;
        if (!plays_only(c, f.move)) return false;
    }
    return true;
}

void real_tests() {
    // 3 plies, same-length yozume 3c3b+ at the root.
    {
        const WalkResult w = walk(real_request(YOZUME3, YOZUME3_PV, 7));
        const Verdict v = judge_of(w);
        check(w.error.empty() && !w.findings.empty() && w.findings[0].kind == FindingKind::same_length_yozume &&
                  w.findings[0].move == "3c3b+" && w.findings[0].path.empty() && v.status == Status::Incomplete,
              "Real_3ply_same_length_yozume_Incomplete");
        check(evidence_valid(w), "Real_3ply_evidence_independently_valid");
        if (!w.findings.empty()) {
            ProofCertificate c;
            check(parse_certificate_json(w.evidence.at(*w.findings[0].cert_sha256), c).status ==
                          VerificationStatus::VALID &&
                      c.header.initial_sfen == sfen_after(YOZUME3, {}) && plays_only(c, "3c3b+"),
                  "Real_3ply_evidence_rooted_at_node_with_alternative");
        }
    }
    // 5 plies, same-length yozume N*1d at the root.
    {
        const WalkResult w = walk(real_request(YOZUME5, YOZUME5_PV, 9));
        const Verdict v = judge_of(w);
        bool n1d = false;
        for (const auto& f : w.findings) n1d = n1d || (f.kind == FindingKind::same_length_yozume && f.move == "N*1d" && f.path.empty());
        check(w.error.empty() && n1d && v.status == Status::Incomplete && evidence_valid(w) &&
                  w.coverage.attacker_nodes == 3 && w.coverage.defender_nodes == 2,
              "Real_5ply_same_length_yozume_Incomplete");
    }
    // 3 plies, last move not unique after the 作意 reply 2b1a: G*2b also mates.
    {
        const WalkResult w = walk(real_request(UNIQUE3, UNIQUE3_FINAL_PV, 7));
        bool g2b = false;
        for (const auto& f : w.findings) g2b = g2b || (f.kind == FindingKind::final_move_non_unique && f.move == "G*2b");
        check(g2b && judge_of(w).status == Status::Incomplete && evidence_valid(w),
              "Real_3ply_final_move_non_unique_Incomplete");
    }
    // No yozume on the 作意: no defect, Unknown because the defender nodes are unexamined.
    {
        const WalkResult w = walk(real_request(UNIQUE3, UNIQUE3_PV, 7));
        const Verdict v = judge_of(w);
        check(w.error.empty() && defect_count(w) == 0 && v.defects == 0 && v.status == Status::Unknown &&
                  has_unknown(w, {"G*2c"}, UnknownReason::proof_missing) && never_complete(v),
              "Real_unique_3ply_no_defect_Unknown");
    }
    // Alternatives that mate later than V* (9 plies against 3): no finding from lower-bound proofs.
    {
        const char* sfen = "8k/6S2/5+P3/4G4/9/9/9/9/9 b 2G 1";
        const WalkResult w = walk(real_request(sfen, {"G*2a", "1a1b", "G*2c"}, 11));
        const Verdict v = judge_of(w);
        check(w.error.empty() && defect_count(w) == 0 && !has_unknown(w, {"G*1b"}) && !has_unknown(w, {"G*2b"}) &&
                  v.status == Status::Unknown,
              "Real_longer_alternatives_no_finding");
    }
}

}  // namespace

int main() {
    stub_logic_tests();
    tamper_tests();
    input_tests();
    real_tests();
    std::cout << "Summary: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
    kagero_test::print_summary("test_phase4b", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
