// Phase 4-2b-2a: solution-tree walk, attacker side only (docs/PHASE4_SPEC.md §2, §3, §4, §9.3).
// Walk logic with stub oracles and a stub view_fn, then the real evaluator on synthetic positions:
// tampered real bundles go through the default view_fn (nominal_view_from_bundle + verify_bundle).
// Synthetic positions only.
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
using nominal::NominalBundle;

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
// YOZUME3 with a gold in hand: G*2b mates in 1 against the 3-ply 作意 (shorter yozume).
const char* SHORTER3 = "7k1/8n/6PG1/9/9/9/9/9/9 b GN 1";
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
// Mate in 1 by 2c2b+ (silver 2c, gold 1c, king 1a). Other checks: 2c2b (R0), 2c1b (same from,
// another to), 1c2b (another from, same to), 2c1b+, 1c1b.
const char* R0POS = "8k/9/7SG/9/9/9/9/9/9 b - 1";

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

size_t checks_at(const char* sfen, const Pv& moves) {
    return rules::generate_legal_checks(key_after(sfen, moves), Ruleset::core_v1()).size();
}

// ---------- Stub oracle and stub view ----------

OracleAnswer stub_answer(const std::string& sfen, const std::string& m, Interval iv,
                         Color attacker = Color::BLACK) {
    OracleAnswer a;
    NominalBundle& b = a.bundle;
    b.root_sfen = sfen;
    b.attacker = attacker;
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
    return a;
}

// Stands in for verify_bundle on stub bundles (which carry no real certificates): the identity
// checks of nominal_view_from_bundle, then the bundle's own claims.
nominal::VerifiedNominalView stub_view(const nominal::NominalRequest& req, const NominalBundle& b) {
    nominal::VerifiedNominalView v;
    v.reason = nominal::Reason::VERIFICATION_FAILED;
    if (b.root_sfen != req.root_sfen || b.attacker != req.attacker || b.root_move != req.root_move) return v;
    v.nominal = b.nominal;
    v.status = b.status;
    v.reason = b.reason;
    v.can_export_bundle = true;
    return v;
}

struct Stub {
    std::map<std::string, uint32_t> vstar;                     // sfen of an attacker node -> V*
    std::map<std::string, std::string> sakui;                  // sfen -> 作意 move
    std::map<std::pair<std::string, std::string>, Interval> iv;  // (sfen, m) -> interval
    std::map<std::pair<std::string, std::string>, std::function<void(OracleAnswer&)>> tamper;
    std::map<std::pair<std::string, std::string>, std::function<void(nominal::VerifiedNominalView&)>> view_tamper;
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
    ViewFn view() {
        return [this](const nominal::NominalRequest& req, const NominalBundle& b) {
            nominal::VerifiedNominalView v = stub_view(req, b);
            if (auto t = view_tamper.find({req.root_sfen, *req.root_move}); t != view_tamper.end()) t->second(v);
            return v;
        };
    }
};

WalkRequest request(const char* sfen, const Pv& pv, Oracle o, ViewFn view = stub_view) {
    WalkRequest r;
    r.root_sfen = sfen;
    r.main_pv = pv;
    r.oracle = std::move(o);
    r.view_fn = std::move(view);
    return r;
}

WalkRequest request(const char* sfen, const Pv& pv, Stub& s) { return request(sfen, pv, s.oracle(), s.view()); }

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

bool has_finding(const WalkResult& w, FindingKind kind, const Pv& path, const std::string& move) {
    for (const auto& f : w.findings) {
        if (f.kind == kind && f.path == path && f.move == move) return true;
    }
    return false;
}

bool no_finding_at(const WalkResult& w, const Pv& path) {
    for (const auto& f : w.findings) {
        if (f.path == path) return false;
    }
    return true;
}

bool never_complete(const Verdict& v) {
    return v.status != Status::Complete && v.status != Status::CompleteWithNotes;
}

std::string reasons(const WalkResult& w) {
    std::string s;
    for (const auto& b : w.unknown_branches) {
        s += "[";
        for (const auto& m : b.path) s += m + " ";
        s += to_string(b.reason);
        s += "]";
    }
    return s;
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
    const size_t last_checks = checks_at(YOZUME3, {"2c3b", "2a1a"});

    // No finding anywhere: every alternative proven longer. Defender node still unexamined.
    {
        Yozume3Stub t;
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        const Verdict v = judge_of(w);
        check(w.error.empty() && w.findings.empty() && w.finding_bundles.empty() && w.unknown_branches.size() == 1 &&
                  has_unknown(w, {"2c3b"}, UnknownReason::proof_missing) && !w.coverage_complete &&
                  w.coverage.attacker_nodes == 2 && w.coverage.defender_nodes == 1 && !w.two_kings,
              "Stub_no_finding_defender_node_recorded_unexamined");
        check(v.status == Status::Unknown && v.reason == UnknownReason::proof_missing && v.defects == 0,
              "Stub_no_finding_is_Unknown_not_Complete");
        const Verdict vn = walk_and_judge(request(YOZUME3, YOZUME3_PV, t.s), SurplusPolicy::note);
        check(vn.status == Status::Unknown && vn.coverage.attacker_nodes == 2 && vn.coverage.defender_nodes == 1,
              "Stub_walk_and_judge_matches_judge");
    }
    // shorter_yozume.
    {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = Interval{1, 1};
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        const bool ok = w.findings.size() == 1 && w.findings[0].kind == FindingKind::shorter_yozume &&
                        w.findings[0].move == root_alt && w.findings[0].path.empty() && w.findings[0].verified &&
                        w.findings[0].cert_sha256 && w.evidence.count(*w.findings[0].cert_sha256) == 1 &&
                        w.finding_bundles.size() == 1;
        check(ok && judge_of(w).status == Status::Incomplete, "Stub_shorter_yozume");
    }
    // shorter_yozume from an upper bound only (UB_ONLY): the lower-bound proof is not needed.
    {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = Interval{std::nullopt, 1};
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.size() == 1 && w.findings[0].kind == FindingKind::shorter_yozume,
              "Stub_shorter_yozume_from_ub_only");
    }
    // same_length_yozume (not the final move).
    {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = Interval{3, 3};
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.size() == 1 && w.findings[0].kind == FindingKind::same_length_yozume &&
                  judge_of(w).status == Status::Incomplete,
              "Stub_same_length_yozume");
    }
    // final_move_non_unique.
    {
        Yozume3Stub t;
        t.s.iv[{t.last, last_alt}] = Interval{1, 1};
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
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
        const WalkResult w = walk(request(PROMO1, {"1c1b+"}, s));
        const Verdict v = judge_of(w);
        check(w.error.empty() && w.findings.size() == 1 && w.findings[0].kind == FindingKind::promotion_equivalent &&
                  w.findings[0].move == "1c1b" && defect_count(w) == 0 && w.unknown_branches.empty() &&
                  !w.coverage_complete && v.status == Status::Unknown && v.notes == 0,
              "Stub_promotion_equivalent_note_but_not_Complete");
        const std::string other = other_check(PROMO1, {}, {"1c1b+", "1c1b"});
        s.iv[{root, other}] = Interval{1, 1};
        const WalkResult w2 = walk(request(PROMO1, {"1c1b+"}, s));
        size_t fm = 0;
        for (const auto& f : w2.findings) fm += f.kind == FindingKind::final_move_non_unique && f.move == other;
        check(w2.findings.size() == 2 && fm == 1 && judge_of(w2).status == Status::Incomplete,
              "Stub_non_r0_final_mate_is_defect");
    }
    // R0 needs the same from AND the same to: another from (1c2b), another to (2c1b), only the
    // promotion flag differs (2c2b). Only the last one is promotion_equivalent.
    {
        Stub s;
        const std::string root = sfen_after(R0POS, {});
        s.node(root, "2c2b+", 1);
        for (const char* m : {"1c2b", "2c1b", "2c2b"}) s.iv[{root, m}] = Interval{1, 1};
        const WalkResult w = walk(request(R0POS, {"2c2b+"}, s));
        check(w.error.empty() && w.findings.size() == 3 &&
                  has_finding(w, FindingKind::final_move_non_unique, {}, "1c2b") &&
                  has_finding(w, FindingKind::final_move_non_unique, {}, "2c1b") &&
                  has_finding(w, FindingKind::promotion_equivalent, {}, "2c2b"),
              "Stub_r0_requires_same_from_and_to", w.error);
    }
    // Unsettled intervals of an alternative: unverified branch, no finding.
    for (const auto& [iv, reason, name] :
         std::vector<std::tuple<Interval, UnknownReason, std::string>>{
             {Interval{1, 5}, UnknownReason::nominal_gap, "gap"},
             {Interval{3, 5}, UnknownReason::nominal_gap, "gap_lb_eq_vstar"},
             {Interval{1, 3}, UnknownReason::nominal_gap, "gap_ub_eq_vstar"},
             {Interval{2, 3}, UnknownReason::nominal_gap, "gap_lb_below_ub_eq_vstar"},
             {Interval{std::nullopt, 3}, UnknownReason::budget_exhausted, "ub_only_eq_vstar"},
             {Interval{3, std::nullopt}, UnknownReason::budget_exhausted, "lb_only_eq_vstar"},
             {Interval{}, UnknownReason::budget_exhausted, "none"}}) {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = iv;
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && has_unknown(w, {root_alt}, reason) && judge_of(w).status == Status::Unknown,
              "Stub_unsettled_alternative_" + name, reasons(w));
    }
    // Unsettled V*: the node is unverified, not counted, and its alternatives are not asked.
    for (const auto& [iv, reason, name] :
         std::vector<std::tuple<Interval, UnknownReason, std::string>>{
             {Interval{1, 3}, UnknownReason::nominal_gap, "gap"},
             {Interval{std::nullopt, 3}, UnknownReason::budget_exhausted, "ub_only"},
             {Interval{}, UnknownReason::budget_exhausted, "unknown"}}) {
        Yozume3Stub t;
        t.s.iv[{t.root, "2c3b"}] = iv;
        t.s.iv[{t.root, root_alt}] = Interval{1, 1};  // would be a defect if asked
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && has_unknown(w, {}, reason) && !has_unknown(w, {root_alt}) &&
                  t.s.calls == static_cast<int>(1 + last_checks) && w.coverage.attacker_nodes == 1 &&
                  w.coverage.defender_nodes == 1 && judge_of(w).status == Status::Unknown,
              "Stub_unsettled_vstar_skips_node_" + name);
    }
    // V* != plies left: the 作意 may contain mudaai. The node is unverified (nominal_gap), not
    // counted, its alternatives are not asked and nothing is classified against V*.
    {
        Yozume3Stub t;
        t.s.node(t.root, "2c3b", 1);                   // rem 3, V* 1
        t.s.iv[{t.root, root_alt}] = Interval{1, 1};  // same_length against V*, shorter against rem
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && has_unknown(w, {}, UnknownReason::nominal_gap) && !has_unknown(w, {root_alt}) &&
                  t.s.calls == static_cast<int>(1 + last_checks) && w.coverage.attacker_nodes == 1 &&
                  judge_of(w).status == Status::Unknown,
              "Stub_sakui_with_mudaai_vstar_below_rem_is_unverified", reasons(w));
    }
    {
        Yozume3Stub t;
        t.s.node(t.last, "N*2c", 3);                   // final position, rem 1, V* 3
        t.s.iv[{t.last, last_alt}] = Interval{3, 3};  // would be final_move_non_unique by position
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && has_unknown(w, {"2c3b", "2a1a"}, UnknownReason::nominal_gap) &&
                  w.coverage.attacker_nodes == 1,
              "Stub_final_position_with_vstar_ne_1_is_unverified", reasons(w));
    }
    {
        Stub s;
        const std::string root = sfen_after(PROMO1, {});
        s.node(root, "1c1b+", 3);  // rem 1
        s.iv[{root, "1c1b"}] = Interval{3, 3};
        const WalkResult w = walk(request(PROMO1, {"1c1b+"}, s));
        check(w.findings.empty() && has_unknown(w, {}, UnknownReason::nominal_gap) && s.calls == 1 &&
                  w.coverage.attacker_nodes == 0,
              "Stub_no_promotion_equivalent_when_vstar_ne_rem");
    }
    {
        // 5 plies: the middle node (rem 3) answers V* 1; an alternative mating "in 1" there is
        // neither same_length_yozume nor final_move_non_unique.
        Stub s;
        const std::string mid = sfen_after(YOZUME5, {"N*3d", "2b2a"});
        s.node(sfen_after(YOZUME5, {}), "N*3d", 5);
        s.node(mid, "S*2b", 1);
        s.node(sfen_after(YOZUME5, {"N*3d", "2b2a", "S*2b", "2a1b"}), "2d1c", 1);
        const std::string alt = other_check(YOZUME5, {"N*3d", "2b2a"}, {"S*2b"});
        s.iv[{mid, alt}] = Interval{1, 1};
        const WalkResult w = walk(request(YOZUME5, YOZUME5_PV, s));
        check(w.findings.empty() && has_unknown(w, {"N*3d", "2b2a"}, UnknownReason::nominal_gap) &&
                  w.coverage.attacker_nodes == 2 && w.coverage.defender_nodes == 2,
              "Stub_5ply_middle_vstar_below_rem_is_unverified", reasons(w));
    }
    // "No finding" needs the lower-bound proof (LB_ONLY without ub_proof is valid).
    {
        Yozume3Stub t;
        t.s.tamper[{t.root, root_alt}] = [](OracleAnswer& a) { a.bundle.lb_proof.reset(); };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && has_unknown(w, {root_alt}, UnknownReason::proof_missing),
              "Stub_no_finding_without_lb_proof_is_unverified");
    }
    {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = Interval{5, std::nullopt};
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && !has_unknown(w, {root_alt}) && w.unknown_branches.size() == 1 &&
                  has_unknown(w, {"2c3b"}, UnknownReason::proof_missing),
              "Stub_no_finding_from_lb_only", reasons(w));
    }
    {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = Interval{5, std::nullopt};
        t.s.tamper[{t.root, root_alt}] = [](OracleAnswer& a) { a.bundle.lb_proof.reset(); };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && has_unknown(w, {root_alt}, UnknownReason::proof_missing),
              "Stub_no_finding_lb_only_without_lb_proof_is_unverified", reasons(w));
    }
    // White attacker: R0 equivalence, non-R0 final move, and two-king rejection.
    {
        const char* WHITE_R0 = "9/9/9/9/9/9/7sg/9/8K w - 1";
        auto pr = parse_sfen_checked(WHITE_R0, Ruleset::core_v1(), Color::WHITE, ProfileScope::KAGERO_INTERNAL,
                                     Color::WHITE);
        KAGERO_TEST_REQUIRE(pr.status.status == VerificationStatus::VALID);
        Oracle o = [&](const std::string& sfen, const std::string& m) {
            if (m == "2g2h+" || m == "2g2h" || m == "1g2h" || m == "2g1h") {
                return stub_answer(sfen, m, Interval{1, 1}, Color::WHITE);
            }
            return stub_answer(sfen, m, Interval{3, std::nullopt}, Color::WHITE);
        };
        WalkRequest r;
        r.root_sfen = WHITE_R0;
        r.attacker = Color::WHITE;
        r.main_pv = {"2g2h+"};
        r.oracle = o;
        r.view_fn = stub_view;
        const WalkResult w = walk(r);
        check(w.error.empty() && w.findings.size() == 3 &&
                  has_finding(w, FindingKind::promotion_equivalent, {}, "2g2h") &&
                  has_finding(w, FindingKind::final_move_non_unique, {}, "1g2h") &&
                  has_finding(w, FindingKind::final_move_non_unique, {}, "2g1h") &&
                  w.unknown_branches.empty() && w.coverage.attacker_nodes == 1,
              "Stub_white_attacker_r0_and_final_move", w.error + reasons(w));

        WalkRequest r2 = r;
        r2.root_sfen = "8k/9/9/9/9/9/7sg/9/8K w - 1";
        const WalkResult w2 = walk(r2);
        check(w2.two_kings && !w2.error.empty() && has_unknown(w2, {}, UnknownReason::unsupported_ruleset) &&
                  judge_of(w2).reason == UnknownReason::unsupported_ruleset,
              "Stub_white_attacker_two_kings_rejected", w2.error);
    }
    // same_length_yozume / final_move_non_unique / promotion_equivalent need both bound proofs.
    for (int side = 0; side < 2; ++side) {
        const std::string tag = side == 0 ? "ub" : "lb";
        auto drop = [side](OracleAnswer& a) { (side == 0 ? a.bundle.ub_proof : a.bundle.lb_proof).reset(); };
        {
            Yozume3Stub t;
            t.s.iv[{t.root, root_alt}] = Interval{3, 3};
            t.s.tamper[{t.root, root_alt}] = drop;
            const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
            check(w.findings.empty() && has_unknown(w, {root_alt}, UnknownReason::proof_missing),
                  "Stub_same_length_without_" + tag + "_proof_is_unverified");
        }
        {
            Yozume3Stub t;
            t.s.iv[{t.last, last_alt}] = Interval{1, 1};
            t.s.tamper[{t.last, last_alt}] = drop;
            const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
            check(w.findings.empty() && has_unknown(w, {"2c3b", "2a1a", last_alt}, UnknownReason::proof_missing),
                  "Stub_final_move_without_" + tag + "_proof_is_unverified");
        }
        {
            Stub s;
            const std::string root = sfen_after(PROMO1, {});
            s.node(root, "1c1b+", 1);
            s.iv[{root, "1c1b"}] = Interval{1, 1};
            s.tamper[{root, "1c1b"}] = drop;
            const WalkResult w = walk(request(PROMO1, {"1c1b+"}, s));
            check(w.findings.empty() && has_unknown(w, {"1c1b"}, UnknownReason::proof_missing),
                  "Stub_promotion_equivalent_without_" + tag + "_proof_is_unverified");
        }
    }
    // V* needs both bound proofs.
    for (int side = 0; side < 2; ++side) {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = Interval{1, 1};
        t.s.tamper[{t.root, "2c3b"}] = [side](OracleAnswer& a) {
            (side == 0 ? a.bundle.ub_proof : a.bundle.lb_proof).reset();
        };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && has_unknown(w, {}, UnknownReason::proof_missing) && w.coverage.attacker_nodes == 1,
              std::string("Stub_vstar_without_") + (side == 0 ? "ub" : "lb") + "_proof_is_unverified");
    }
    // An oracle that throws: unverified (proof_missing), no crash.
    {
        Yozume3Stub t;
        Oracle inner = t.s.oracle();
        const std::string root = t.root;
        Oracle o = [&](const std::string& sfen, const std::string& m) {
            if (sfen == root && m == root_alt) throw std::runtime_error("stub");
            return inner(sfen, m);
        };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, o, t.s.view()));
        check(w.findings.empty() && has_unknown(w, {root_alt}, UnknownReason::proof_missing),
              "Stub_throwing_oracle_is_unverified");
    }
    // 5 plies: two defender nodes recorded, three attacker nodes examined.
    {
        Stub s;
        s.node(sfen_after(YOZUME5, {}), "N*3d", 5);
        s.node(sfen_after(YOZUME5, {"N*3d", "2b2a"}), "S*2b", 3);
        s.node(sfen_after(YOZUME5, {"N*3d", "2b2a", "S*2b", "2a1b"}), "2d1c", 1);
        const WalkResult w = walk(request(YOZUME5, YOZUME5_PV, s));
        check(w.findings.empty() && w.unknown_branches.size() == 2 && has_unknown(w, {"N*3d"}, UnknownReason::proof_missing) &&
                  has_unknown(w, {"N*3d", "2b2a", "S*2b"}, UnknownReason::proof_missing) &&
                  w.coverage.attacker_nodes == 3 && w.coverage.defender_nodes == 2 && !w.coverage_complete &&
                  never_complete(judge_of(w)),
              "Stub_5ply_defender_nodes_unexamined");
    }
}

// ---------- The view decides; the bundle alone is never used ----------

void view_tests() {
    const std::string root_alt = other_check(YOZUME3, {}, {"2c3b"});
    // The view is the only source of acceptance: a rejected view gives no finding, with the reason
    // derived from the view.
    for (const auto& [reason, expected, name] :
         std::vector<std::tuple<nominal::Reason, UnknownReason, std::string>>{
             {nominal::Reason::VERIFICATION_FAILED, UnknownReason::verification_failed, "verification_failed"},
             {nominal::Reason::NOMINAL_BUDGET_EXHAUSTED, UnknownReason::budget_exhausted, "budget"},
             {nominal::Reason::NODE_LIMIT, UnknownReason::budget_exhausted, "node_limit"},
             {nominal::Reason::TIME_LIMIT, UnknownReason::budget_exhausted, "time_limit"},
             {nominal::Reason::EXTERNAL_STOP, UnknownReason::budget_exhausted, "external_stop"},
             {nominal::Reason::NONE, UnknownReason::verification_failed, "none"},
             {nominal::Reason::OUT_OF_SCOPE, UnknownReason::verification_failed, "out_of_scope"}}) {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = Interval{1, 1};
        const nominal::Reason r = reason;
        t.s.view_tamper[{t.root, root_alt}] = [r](nominal::VerifiedNominalView& v) {
            v.can_export_bundle = false;
            v.reason = r;
        };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && has_unknown(w, {root_alt}, expected), "View_rejected_" + name, reasons(w));
    }
    // (d) the view's interval and status must agree with the bundle's claims, in both directions.
    {
        Yozume3Stub t;  // bundle: longer (no finding); view: shorter
        t.s.view_tamper[{t.root, root_alt}] = [](nominal::VerifiedNominalView& v) {
            v.nominal = Interval{1, 1};
            v.status = IntervalStatus::CERTIFIED;
        };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && has_unknown(w, {root_alt}, UnknownReason::verification_failed),
              "View_interval_differs_from_bundle_defect_in_view");
    }
    {
        Yozume3Stub t;  // bundle: shorter; view: longer
        t.s.iv[{t.root, root_alt}] = Interval{1, 1};
        t.s.view_tamper[{t.root, root_alt}] = [](nominal::VerifiedNominalView& v) {
            v.nominal = Interval{5, 5};
            v.status = IntervalStatus::CERTIFIED;
        };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && has_unknown(w, {root_alt}, UnknownReason::verification_failed),
              "View_interval_differs_from_bundle_defect_in_bundle");
    }
    for (const auto& [iv, st, name] :
         std::vector<std::tuple<Interval, IntervalStatus, std::string>>{
             {Interval{9, 1}, IntervalStatus::CERTIFIED, "lb_gt_ub"},
             {Interval{1, 1}, IntervalStatus::GAP, "status_inconsistent"}}) {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = Interval{1, 1};
        const Interval viv = iv;
        const IntervalStatus vst = st;
        auto both = [viv, vst](OracleAnswer& a) {
            a.bundle.nominal = viv;
            a.bundle.status = vst;
        };
        t.s.tamper[{t.root, root_alt}] = both;
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && has_unknown(w, {root_alt}, UnknownReason::verification_failed),
              "View_" + name + "_rejected");
    }
    // The V* view rejected: the node is unverified with the view's reason.
    {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = Interval{1, 1};
        t.s.view_tamper[{t.root, "2c3b"}] = [](nominal::VerifiedNominalView& v) {
            v.can_export_bundle = false;
            v.reason = nominal::Reason::NOMINAL_BUDGET_EXHAUSTED;
        };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && has_unknown(w, {}, UnknownReason::budget_exhausted) &&
                  w.coverage.attacker_nodes == 1,
              "View_vstar_rejected_budget");
    }
    // A throwing view_fn: unverified, no crash.
    {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = Interval{1, 1};
        ViewFn inner = t.s.view();
        const std::string root = t.root;
        ViewFn view = [&](const nominal::NominalRequest& req, const NominalBundle& b) {
            if (req.root_sfen == root && req.root_move == root_alt) throw std::runtime_error("stub");
            return inner(req, b);
        };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s.oracle(), view));
        check(w.findings.empty() && has_unknown(w, {root_alt}, UnknownReason::verification_failed),
              "View_throwing_is_unverified");
    }
    // The request handed to view_fn names the node, the attacker, the move and the ruleset.
    {
        Yozume3Stub t;
        bool ok = true;
        int seen = 0;
        ViewFn inner = t.s.view();
        ViewFn view = [&](const nominal::NominalRequest& req, const NominalBundle& b) {
            ++seen;
            ok = ok && req.attacker == Color::BLACK && req.root_move.has_value() &&
                 req.ruleset.king_mode == KingMode::SINGLE_KING && (req.root_sfen == t.root || req.root_sfen == t.last);
            return inner(req, b);
        };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s.oracle(), view));
        check(ok && seen == t.s.calls && seen > 0, "View_request_identifies_the_answer");
    }
}

// ---------- Walker's own (e) checks behind an accepting view ----------

void stub_acceptance_tests() {
    struct Base {
        std::string name;
        Pv node;  // 作意 prefix to the attacker node
        std::string sakui;
        Interval defect;
        FindingKind kind;
    };
    const std::vector<Base> bases = {
        {"shorter", {}, "2c3b", Interval{1, 1}, FindingKind::shorter_yozume},
        {"same_length", {}, "2c3b", Interval{3, 3}, FindingKind::same_length_yozume},
        {"final_move", {"2c3b", "2a1a"}, "N*2c", Interval{1, 1}, FindingKind::final_move_non_unique},
    };
    struct Mut {
        std::string name;
        std::function<void(OracleAnswer&)> apply;
        UnknownReason reason;
    };
    for (const auto& base : bases) {
        const std::string alt = other_check(YOZUME3, base.node, {base.sakui});
        const std::string other = other_check(YOZUME3, base.node, {base.sakui, alt});
        const std::string sfen = sfen_after(YOZUME3, base.node);
        Pv at = base.node;
        at.push_back(alt);
        const std::vector<Mut> muts = {
            // (a), (b) through the stub view's identity checks.
            {"a_root_sfen_swapped", [](OracleAnswer& a) { a.bundle.root_sfen = UNIQUE3; }, UnknownReason::verification_failed},
            {"a_attacker_swapped", [](OracleAnswer& a) { a.bundle.attacker = Color::WHITE; }, UnknownReason::verification_failed},
            {"b_root_move_removed", [](OracleAnswer& a) { a.bundle.root_move.reset(); }, UnknownReason::verification_failed},
            {"b_root_move_swapped", [other](OracleAnswer& a) { a.bundle.root_move = other; }, UnknownReason::verification_failed},
            // (e): the walker's own proof-reference checks.
            {"e_ub_sha_missing", [](OracleAnswer& a) { a.bundle.ub_proof.reset(); }, UnknownReason::proof_missing},
            {"e_ub_sha_malformed_short", [](OracleAnswer& a) {
                 const std::string h = *a.bundle.ub_proof;
                 const std::string cut = h.substr(0, 63);
                 a.bundle.proofs[cut] = a.bundle.proofs.at(h);
                 a.bundle.ub_proof = cut;
             }, UnknownReason::proof_missing},
            {"e_ub_sha_malformed_nonhex", [](OracleAnswer& a) {
                 const std::string h = *a.bundle.ub_proof;
                 const std::string bad = std::string(63, 'a') + "z";
                 a.bundle.proofs[bad] = a.bundle.proofs.at(h);
                 a.bundle.ub_proof = bad;
             }, UnknownReason::proof_missing},
            {"e_ub_sha_not_in_proofs", [](OracleAnswer& a) { a.bundle.proofs.erase(*a.bundle.ub_proof); },
             UnknownReason::proof_missing},
            {"e_ub_sha_points_elsewhere", [](OracleAnswer& a) { a.bundle.ub_proof = std::string(64, 'f'); },
             UnknownReason::proof_missing},
        };
        {
            Yozume3Stub t;
            t.s.iv[{sfen, alt}] = base.defect;
            const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
            check(w.findings.size() == 1 && w.findings[0].kind == base.kind && !has_unknown(w, at),
                  "Accept_control_" + base.name);
        }
        for (const auto& mut : muts) {
            Yozume3Stub t;
            t.s.iv[{sfen, alt}] = base.defect;
            t.s.tamper[{sfen, alt}] = mut.apply;
            const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
            const Verdict v = judge_of(w);
            check(defect_count(w) == 0 && w.findings.empty() && v.defects == 0 && v.status == Status::Unknown,
                  "Accept_" + base.name + "_" + mut.name + "_no_defect");
            check(has_unknown(w, at, mut.reason), "Accept_" + base.name + "_" + mut.name + "_unverified_branch",
                  reasons(w));
        }
    }
    // An answer for another move reused for m (the oracle ignores m): rejected by the identity check.
    {
        Yozume3Stub t;
        const std::string alt = other_check(YOZUME3, {}, {"2c3b"});
        const std::string root = t.root;
        Oracle inner = t.s.oracle();
        Oracle o = [&](const std::string& sfen, const std::string& m) {
            if (sfen == root && m != "2c3b") return stub_answer(sfen, "2c3b", Interval{1, 1});
            return inner(sfen, m);
        };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, o, t.s.view()));
        check(w.findings.empty() && has_unknown(w, {alt}, UnknownReason::verification_failed),
              "Accept_answer_reused_for_another_move_rejected");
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
        // Both K and k on the board but not a valid position: input rejection, not two_kings.
        {"malformed_sfen_with_both_kings", "K7k/9 b - 1", {"1c1b+"}},
        {"two_kings_garbage_board", "K7k/9/7GP/9/9/9/9/9/9/9 b - 1", {"1c1b+"}},
        {"two_kings_defender_to_move", "8k/9/7GP/9/9/9/9/9/K8 w - 1", {"1c1b+"}},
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
        check(!w.error.empty() && w.findings.empty() && !w.unknown_branches.empty() && calls == 0 && !w.two_kings &&
                  has_unknown(w, {}, UnknownReason::proof_missing) == (w.unknown_branches[0].path.empty()) &&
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
        check(w.two_kings && calls == 0 && w.findings.empty() && !w.error.empty() &&
                  has_unknown(w, {}, UnknownReason::unsupported_ruleset) && v.status == Status::Unknown &&
                  v.reason == UnknownReason::unsupported_ruleset,
              "Two_kings_unknown_unsupported_ruleset");
        WalkRequest r = request("8k/9/7GP/9/9/9/9/9/K8 b - 1", {"1c1b+"}, o);
        check(walk_and_judge(r, SurplusPolicy::defect).reason == UnknownReason::unsupported_ruleset,
              "Two_kings_walk_and_judge");
    }
    // A king mode other than single_king: unsupported_ruleset, nothing asked.
    for (const auto& [mode, name] : std::vector<std::pair<KingMode, std::string>>{
             {KingMode::DUAL_KING, "dual_king"}, {KingMode::UNKNOWN, "unknown"}}) {
        int calls = 0;
        Oracle o = [&](const std::string& sfen, const std::string& m) {
            ++calls;
            return stub_answer(sfen, m, Interval{1, 1});
        };
        WalkRequest r = request(YOZUME3, YOZUME3_PV, o);
        r.ruleset.king_mode = mode;
        const WalkResult w = walk(r);
        const Verdict v = judge_of(w);
        check(!w.two_kings && calls == 0 && w.findings.empty() && !w.error.empty() &&
                  has_unknown(w, {}, UnknownReason::unsupported_ruleset) && v.status == Status::Unknown &&
                  v.reason == UnknownReason::unsupported_ruleset,
              "King_mode_" + name + "_unsupported_ruleset", w.error);
    }
}

// ---------- Real evaluator ----------

// NominalEvaluator answers, computed once per (max_value, sfen, m) and shared by the tests. The walk
// still verifies every answer itself.
Oracle cached_real_oracle(uint32_t max_value) {
    static std::map<std::tuple<uint32_t, std::string, std::string>, NominalBundle> cache;
    nominal::NominalBudget budget;
    budget.max_value = max_value;
    Oracle inner = make_nominal_oracle(Ruleset::core_v1(), Color::BLACK, budget);
    return [inner, max_value](const std::string& sfen, const std::string& m) {
        const auto key = std::make_tuple(max_value, sfen, m);
        auto it = cache.find(key);
        if (it == cache.end()) it = cache.emplace(key, inner(sfen, m).bundle).first;
        return OracleAnswer{it->second};
    };
}

WalkRequest real_request(const char* sfen, const Pv& pv, uint32_t max_value, Oracle oracle = {}) {
    WalkRequest r;
    r.root_sfen = sfen;
    r.main_pv = pv;
    r.budget.max_value = max_value;
    r.oracle = std::move(oracle);
    return r;  // empty oracle: NominalEvaluator; view_fn always the default (verify_bundle)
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

// Every finding carries the whole bundle: it re-parses and re-verifies VALID on its own, is rooted
// at the node of the finding with root_move == the alternative, and its ub_proof is the finding's
// certificate (present in proofs). same_length-type findings also carry the lower-bound proof.
bool bundles_valid(const WalkResult& w, const char* root_sfen) {
    if (w.findings.empty() || w.finding_bundles.size() != w.findings.size()) return false;
    for (size_t i = 0; i < w.findings.size(); ++i) {
        const Finding& f = w.findings[i];
        NominalBundle b;
        if (nominal::parse_bundle_json(w.finding_bundles[i], b).status != VerificationStatus::VALID) return false;
        if (nominal::verify_bundle(b).overall.status != VerificationStatus::VALID) return false;
        if (b.root_sfen != sfen_after(root_sfen, f.path) || b.attacker != Color::BLACK) return false;
        if (!b.root_move || *b.root_move != f.move) return false;
        if (!f.cert_sha256 || !b.ub_proof || *b.ub_proof != *f.cert_sha256 || b.proofs.count(*f.cert_sha256) != 1)
            return false;
        if (f.kind != FindingKind::shorter_yozume && (!b.lb_proof || b.proofs.count(*b.lb_proof) != 1)) return false;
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
              "Real_3ply_same_length_yozume_Incomplete", reasons(w));
        check(evidence_valid(w), "Real_3ply_evidence_independently_valid");
        check(bundles_valid(w, YOZUME3), "Real_3ply_finding_bundles_reverify_VALID");
        if (!w.findings.empty()) {
            ProofCertificate c;
            check(parse_certificate_json(w.evidence.at(*w.findings[0].cert_sha256), c).status ==
                          VerificationStatus::VALID &&
                      c.header.initial_sfen == sfen_after(YOZUME3, {}) && plays_only(c, "3c3b+"),
                  "Real_3ply_evidence_rooted_at_node_with_alternative");
        }
    }
    // 3 plies, shorter yozume G*2b (mate in 1) against the 3-ply 作意.
    {
        const WalkResult w = walk(real_request(SHORTER3, YOZUME3_PV, 7, cached_real_oracle(7)));
        check(w.error.empty() && has_finding(w, FindingKind::shorter_yozume, {}, "G*2b") &&
                  judge_of(w).status == Status::Incomplete && evidence_valid(w) && bundles_valid(w, SHORTER3),
              "Real_3ply_shorter_yozume_Incomplete", reasons(w));
    }
    // 5 plies, same-length yozume N*1d at the root.
    {
        const WalkResult w = walk(real_request(YOZUME5, YOZUME5_PV, 9));
        const Verdict v = judge_of(w);
        check(w.error.empty() && has_finding(w, FindingKind::same_length_yozume, {}, "N*1d") &&
                  v.status == Status::Incomplete && evidence_valid(w) && bundles_valid(w, YOZUME5) &&
                  w.coverage.attacker_nodes == 3 && w.coverage.defender_nodes == 2,
              "Real_5ply_same_length_yozume_Incomplete", reasons(w));
    }
    // 3 plies, last move not unique after the 作意 reply 2b1a: G*2b also mates.
    {
        const WalkResult w = walk(real_request(UNIQUE3, UNIQUE3_FINAL_PV, 7, cached_real_oracle(7)));
        check(has_finding(w, FindingKind::final_move_non_unique, {"G*2c", "2b1a"}, "G*2b") &&
                  judge_of(w).status == Status::Incomplete && evidence_valid(w) && bundles_valid(w, UNIQUE3),
              "Real_3ply_final_move_non_unique_Incomplete", reasons(w));
    }
    // No yozume on the 作意: no defect, Unknown because the defender nodes are unexamined.
    {
        const WalkResult w = walk(real_request(UNIQUE3, UNIQUE3_PV, 7));
        const Verdict v = judge_of(w);
        check(w.error.empty() && defect_count(w) == 0 && v.defects == 0 && v.status == Status::Unknown &&
                  has_unknown(w, {"G*2c"}, UnknownReason::proof_missing) && never_complete(v) &&
                  w.coverage.attacker_nodes == 2 && w.coverage.defender_nodes == 1,
              "Real_unique_3ply_no_defect_Unknown", reasons(w));
    }
    // Alternatives that mate later than V* (9 plies against 3): no finding from lower-bound proofs.
    {
        const char* sfen = "8k/6S2/5+P3/4G4/9/9/9/9/9 b 2G 1";
        const WalkResult w = walk(real_request(sfen, {"G*2a", "1a1b", "G*2c"}, 11));
        const Verdict v = judge_of(w);
        check(w.error.empty() && defect_count(w) == 0 && !has_unknown(w, {"G*1b"}) && !has_unknown(w, {"G*2b"}) &&
                  v.status == Status::Unknown,
              "Real_longer_alternatives_no_finding", reasons(w));
    }
    // The oracle's bundles for another ruleset are not accepted for the requested one.
    {
        WalkRequest r = real_request(YOZUME3, YOZUME3_PV, 7, cached_real_oracle(7));
        r.ruleset.history_contract = HistoryContract::CONTRACT_A;
        const WalkResult w = walk(r);
        check(w.error.empty() && w.findings.empty() && has_unknown(w, {}, UnknownReason::verification_failed) &&
                  has_unknown(w, {"2c3b", "2a1a"}, UnknownReason::verification_failed) &&
                  w.coverage.attacker_nodes == 0 && judge_of(w).status == Status::Unknown,
              "Real_ruleset_mismatch_rejected", w.error + reasons(w));
    }
    // Verification that runs out of budget (UNKNOWN): budget_exhausted, no finding.
    {
        WalkRequest r = real_request(YOZUME3, YOZUME3_PV, 7, cached_real_oracle(7));
        r.budget.verify.max_verify_nodes = 1;
        const WalkResult w = walk(r);
        check(w.error.empty() && w.findings.empty() && has_unknown(w, {}, UnknownReason::budget_exhausted) &&
                  has_unknown(w, {"2c3b", "2a1a"}, UnknownReason::budget_exhausted) && w.coverage.attacker_nodes == 0,
              "Real_verification_unknown_is_budget_exhausted", reasons(w));
    }
}

// ---------- Tampered real bundles through the default view_fn ----------

struct BundleMutation {
    std::string name;
    std::function<void(NominalBundle&)> apply;
    UnknownReason reason;
};

std::vector<BundleMutation> bundle_mutations(const std::string& other_move, const std::string& other_sfen) {
    auto body_swap = [](NominalBundle& b, const std::optional<std::string>& h) {
        if (h && b.proofs.count(*h)) b.proofs[*h] += " ";  // the body no longer hashes to its key
    };
    const auto vf = UnknownReason::verification_failed;
    return {
        // (a)
        {"a_root_sfen_swapped", [other_sfen](NominalBundle& b) { b.root_sfen = other_sfen; }, vf},
        {"a_root_sfen_empty", [](NominalBundle& b) { b.root_sfen.clear(); }, vf},
        {"a_attacker_swapped", [](NominalBundle& b) { b.attacker = Color::WHITE; }, vf},
        // (b)
        {"b_root_move_removed", [](NominalBundle& b) { b.root_move.reset(); }, vf},
        {"b_root_move_swapped", [other_move](NominalBundle& b) { b.root_move = other_move; }, vf},
        {"b_root_move_null_string", [](NominalBundle& b) { b.root_move = "null"; }, vf},
        {"b_root_move_empty", [](NominalBundle& b) { b.root_move = ""; }, vf},
        // (c)
        {"c_ub_cert_body_replaced", [body_swap](NominalBundle& b) { body_swap(b, b.ub_proof); }, vf},
        {"c_lb_cert_body_replaced", [body_swap](NominalBundle& b) { body_swap(b, b.lb_proof); }, vf},
        {"c_strict_cert_body_replaced", [body_swap](NominalBundle& b) { body_swap(b, b.strict_proof); }, vf},
        // (d)
        {"d_interval_rewritten_shorter", [](NominalBundle& b) {
             b.nominal = b.nominal == Interval{1, 1} ? Interval{2, 2} : Interval{1, 1};
             b.status = nominal::classify_interval(b.nominal);
         }, vf},
        {"d_interval_rewritten_longer", [](NominalBundle& b) {
             b.nominal = Interval{9, 9};
             b.status = IntervalStatus::CERTIFIED;
         }, vf},
        {"d_lb_gt_ub", [](NominalBundle& b) {
             b.nominal = Interval{9, 1};
             b.status = IntervalStatus::CERTIFIED;
         }, vf},
        {"d_status_inconsistent", [](NominalBundle& b) { b.status = IntervalStatus::GAP; }, vf},
        // (e)
        {"e_ub_sha_missing", [](NominalBundle& b) { b.ub_proof.reset(); }, vf},
        {"e_ub_sha_points_elsewhere", [](NominalBundle& b) { b.ub_proof = std::string(64, 'f'); }, vf},
        {"e_ub_sha_swapped_to_lb", [](NominalBundle& b) { b.ub_proof = b.lb_proof; }, vf},
        {"e_ub_sha_swapped_to_strict", [](NominalBundle& b) {
             if (b.ub_proof != b.strict_proof) b.ub_proof = b.strict_proof;
             else b.ub_proof = b.lb_proof;
         }, vf},
        {"e_ub_cert_erased", [](NominalBundle& b) { if (b.ub_proof) b.proofs.erase(*b.ub_proof); }, vf},
        {"e_ub_sha_malformed_short", [](NominalBundle& b) {
             if (!b.ub_proof) return;
             const std::string cut = b.ub_proof->substr(0, 63);
             b.proofs[cut] = b.proofs[*b.ub_proof];
             b.ub_proof = cut;
         }, vf},
    };
}

Oracle tampering(Oracle inner, std::string sfen, std::string m, std::function<void(NominalBundle&)> f) {
    return [inner, sfen, m, f](const std::string& s, const std::string& mv) {
        OracleAnswer a = inner(s, mv);
        if (s == sfen && mv == m) f(a.bundle);
        return a;
    };
}

void real_tamper_tests() {
    struct Base {
        std::string name;
        const char* sfen;
        Pv pv;
        Pv node;  // 作意 prefix to the attacker node
        std::string alt;
        FindingKind kind;
    };
    const std::vector<Base> bases = {
        {"shorter", SHORTER3, YOZUME3_PV, {}, "G*2b", FindingKind::shorter_yozume},
        {"same_length", YOZUME3, YOZUME3_PV, {}, "3c3b+", FindingKind::same_length_yozume},
        {"final_move", UNIQUE3, UNIQUE3_FINAL_PV, {"G*2c", "2b1a"}, "G*2b", FindingKind::final_move_non_unique},
    };
    const Oracle real = cached_real_oracle(7);
    for (const auto& base : bases) {
        const std::string node_sfen = sfen_after(base.sfen, base.node);
        const std::string sakui = base.pv[base.node.size()];
        const std::string other = other_check(base.sfen, base.node, {sakui, base.alt});
        const std::string other_sfen = sfen_after(PROMO1, {});
        Pv at = base.node;
        at.push_back(base.alt);

        // Control: untampered, the defect is reported through the default view_fn.
        {
            const WalkResult w = walk(real_request(base.sfen, base.pv, 7, real));
            check(has_finding(w, base.kind, base.node, base.alt) && !has_unknown(w, at) && bundles_valid(w, base.sfen),
                  "RealTamper_control_" + base.name, reasons(w));
        }
        for (const auto& mut : bundle_mutations(other, other_sfen)) {
            const WalkResult w =
                walk(real_request(base.sfen, base.pv, 7, tampering(real, node_sfen, base.alt, mut.apply)));
            check(!has_finding(w, base.kind, base.node, base.alt) && no_finding_at(w, at) &&
                      [&] {
                          for (const auto& f : w.findings)
                              if (f.path == base.node && f.move == base.alt) return false;
                          return true;
                      }(),
                  "RealTamper_" + base.name + "_" + mut.name + "_no_defect");
            check(has_unknown(w, at, mut.reason), "RealTamper_" + base.name + "_" + mut.name + "_unverified_branch",
                  reasons(w));
        }
        // The 作意's own bundle tampered: the node is unverified, nothing is classified against it.
        for (const auto& mut : bundle_mutations(base.alt, other_sfen)) {
            const WalkResult w =
                walk(real_request(base.sfen, base.pv, 7, tampering(real, node_sfen, sakui, mut.apply)));
            check(no_finding_at(w, base.node) && has_unknown(w, base.node, mut.reason),
                  "RealTamper_vstar_" + base.name + "_" + mut.name, reasons(w));
        }
    }
}

}  // namespace

int main() {
    stub_logic_tests();
    view_tests();
    stub_acceptance_tests();
    input_tests();
    real_tests();
    real_tamper_tests();
    std::cout << "Summary: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
    kagero_test::print_summary("test_phase4b", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
