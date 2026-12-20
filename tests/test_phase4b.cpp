// Phase 4-2b-2c: full solution-tree walk with surplus findings (docs/PHASE4_SPEC.md §2, §3, §4, §5, §7, §9.3).
// Walk logic with stub oracles and a stub view_fn, then the real evaluator on synthetic positions:
// tampered real bundles go through the default view_fn (nominal_view_from_bundle + verify_bundle).
// Synthetic positions only.
#include "proof/completeness_walk.hpp"
#include "proof/extractor_mate.hpp"
#include "proof/sha256.hpp"
#include "proof/verifier.hpp"

#include "test_assert.hpp"
#include <atomic>
#include <chrono>
#include <functional>
#include <thread>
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
using nominal::PairRecord;
using nominal::PairVerdict;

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
// After 2c3b, 2a1a is the only legal evasion.
const char* YOZUME3 = "7k1/8n/6PG1/9/9/9/9/9/9 b N 1";
const Pv YOZUME3_PV = {"2c3b", "2a1a", "N*2c"};
// YOZUME3 with a gold in hand: G*2b mates in 1 against the 3-ply 作意 (shorter yozume).
const char* SHORTER3 = "7k1/8n/6PG1/9/9/9/9/9/9 b GN 1";
// 5 plies, 作意 N*3d 2b2a S*2b 2a1b 2d1c; N*1d also mates in 5 (solver: NOT_UNIQUE).
const char* YOZUME5 = "5n2n/7k1/5+P3/7+P1/9/9/9/9/9 b SN 1";
const Pv YOZUME5_PV = {"N*3d", "2b2a", "S*2b", "2a1b", "2d1c"};
// 3 plies, the only mating first move is G*2c (solver: UNIQUE). After 2b2a the last move G*2b is
// unique; after 2b1a both G*1b and G*2b mate (side-branch non-uniqueness!).
const char* UNIQUE3 = "9/7k1/9/9/6N2/9/9/9/9 b 2G 1";
const Pv UNIQUE3_PV = {"G*2c", "2b2a", "G*2b"};
const Pv UNIQUE3_FINAL_PV = {"G*2c", "2b1a", "G*1b"};
// Mate in 1 by 1c1b+; 1c1b is the same move without promotion (R0).
const char* PROMO1 = "8k/9/7GP/9/9/9/9/9/9 b - 1";
// Mate in 1 by 2c2b+ (silver 2c, gold 1c, king 1a). Other checks: 2c2b (R0), 2c1b (same from,
// another to), 1c2b (another from, same to), 2c1b+, 1c1b.
const char* R0POS = "8k/9/7SG/9/9/9/9/9/9 b - 1";
// Phase 3 synthetic positions with interpositions:
// DROP_MUDAAI: 5c1c+ forces an interposition drop at 1b; all drops are mudaai (YES).
const char* DROP_MUDAAI = "8k/6S2/4R4/6NN1/9/9/9/9/9 b - 1";
// VALID_INTERPOSITION: 5c1c+ P*1b 1c1b; P*1b is the lone valid interposition (NO), D_nominal = 3.
const char* VALID_INTERPOSITION = "8k/4p1S2/4R4/6NN1/l8/llnn5/gggg5/sssl5/rbb6 b 16P 1";

ExactBoardKey key_after(const char* sfen, const Pv& moves, Color attacker = Color::BLACK) {
    auto pr = parse_sfen_checked(sfen, Ruleset::core_v1(), attacker, ProfileScope::KAGERO_INTERNAL, attacker);
    KAGERO_TEST_REQUIRE(pr.status.status == VerificationStatus::VALID);
    ExactBoardKey k = pr.key;
    for (const auto& m : moves) {
        auto mv = rules::parse_usi_move(m);
        KAGERO_TEST_REQUIRE(mv.has_value());
        k = rules::apply_move(k, *mv);
    }
    return k;
}

std::string sfen_after(const char* sfen, const Pv& moves, Color attacker = Color::BLACK) {
    return MateDagExtractor::exact_key_to_sfen(key_after(sfen, moves, attacker), 1);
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

// Minimal parseable kagero.cert.v2 JSON with a single ATTACK_OR root edge `root_edge_move`.
std::string stub_ub_cert_json(const std::string& sfen, const std::string& root_edge_move,
                              Color attacker = Color::BLACK) {
    ProofCertificate c;
    c.header.format_version = CERT_FORMAT_V2;
    c.header.certificate_kind = CertificateKind::MATE;
    c.header.claim = ClaimKind::FORCED_MATE;
    c.header.ruleset = Ruleset::core_v1();
    c.header.initial_sfen = sfen;
    c.header.attacker = attacker;
    c.header.price = PriceSpec{PriceMode::ZERO_SET, {}};
    c.dag.root = 0;
    c.dag.nodes = {
        DagNode{0, DagNodeKind::ATTACK_OR, false, {DagEdge{root_edge_move, 1, 1}}, true},
        DagNode{1, DagNodeKind::MATED, false, {}, true},
    };
    auto json = ProofStore::certificate_to_json(c);
    KAGERO_TEST_REQUIRE(json.has_value());
    return *json;
}

OracleAnswer stub_answer(const std::string& sfen, const std::optional<std::string>& m, Interval iv,
                         Color attacker = Color::BLACK,
                         const std::optional<std::string>& ub_root_move = std::nullopt,
                         std::vector<PairRecord> records = {}) {
    OracleAnswer a;
    NominalBundle& b = a.bundle;
    b.root_sfen = sfen;
    b.attacker = attacker;
    b.root_move = m;
    b.nominal = iv;
    b.status = nominal::classify_interval(iv);
    b.records = std::move(records);
    auto add_raw = [&](const std::string& body) {
        const std::string h = sha256_hex(body);
        b.proofs[h] = body;
        return h;
    };
    auto add_tag = [&](const char* tag) {
        const std::string body =
            std::string("{\"stub\":\"") + tag + "|" + sfen + "|" + (m ? *m : std::string("*")) + "\"}";
        return add_raw(body);
    };
    if (iv.ub) {
        if (ub_root_move.has_value()) {
            b.ub_proof = add_raw(stub_ub_cert_json(sfen, *ub_root_move, attacker));
        } else {
            b.ub_proof = add_tag("ub");
        }
    }
    if (iv.lb) b.lb_proof = add_tag("lb");
    return a;
}

// Stands in for verify_bundle on stub bundles (which carry no real certificates): the identity
// checks of nominal_view_from_bundle, then the bundle's own claims and records.
nominal::VerifiedNominalView stub_view(const nominal::NominalRequest& req, const NominalBundle& b) {
    nominal::VerifiedNominalView v;
    v.reason = nominal::Reason::VERIFICATION_FAILED;
    if (b.root_sfen != req.root_sfen || b.attacker != req.attacker || b.root_move != req.root_move) return v;
    v.nominal = b.nominal;
    v.status = b.status;
    v.reason = b.reason;
    v.evidence = b.records;
    v.can_export_bundle = true;
    return v;
}

struct Stub {
    Color attacker = Color::BLACK;
    std::map<std::string, uint32_t> vstar;                                     // sfen of an attacker node -> V*
    std::map<std::string, std::string> sakui;                                  // sfen -> planned move
    std::map<std::pair<std::string, std::optional<std::string>>, Interval> iv; // (sfen, m_opt) -> interval
    std::map<std::string, std::string> ub_root;                                // unrestricted sfen -> root move in ub_proof
    std::map<std::pair<std::string, std::optional<std::string>>, std::vector<PairRecord>> records;
    std::map<std::pair<std::string, std::optional<std::string>>, std::function<void(OracleAnswer&)>> tamper;
    std::map<std::pair<std::string, std::optional<std::string>>, std::function<void(nominal::VerifiedNominalView&)>>
        view_tamper;
    int calls = 0;

    void node(const std::string& sfen, const std::string& m, uint32_t v) {
        vstar[sfen] = v;
        sakui[sfen] = m;
        ub_root[sfen] = m;
    }
    Oracle oracle() {
        return [this](const std::string& sfen, const std::optional<std::string>& m) {
            ++calls;
            Interval i;
            if (auto it = iv.find({sfen, m}); it != iv.end()) {
                i = it->second;
            } else if (auto v = vstar.find(sfen); v != vstar.end()) {
                if (!m.has_value()) {
                    i = Interval{v->second, v->second};
                } else {
                    // 作意: certified V*. Other checks by default: proven longer (no finding).
                    i = (sakui[sfen] == *m) ? Interval{v->second, v->second}
                                            : Interval{v->second + 2, v->second + 2};
                }
            }
            std::optional<std::string> root_mv;
            if (!m.has_value()) {
                if (auto it = ub_root.find(sfen); it != ub_root.end()) root_mv = it->second;
            }
            std::vector<PairRecord> recs;
            if (auto it = records.find({sfen, m}); it != records.end()) recs = it->second;
            OracleAnswer a = stub_answer(sfen, m, i, attacker, root_mv, std::move(recs));
            if (auto t = tamper.find({sfen, m}); t != tamper.end()) t->second(a);
            return a;
        };
    }
    ViewFn view() {
        return [this](const nominal::NominalRequest& req, const NominalBundle& b) {
            nominal::VerifiedNominalView v = stub_view(req, b);
            if (auto t = view_tamper.find({req.root_sfen, req.root_move}); t != view_tamper.end()) t->second(v);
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
    r.strict_history_parse = false;
    return r;
}

WalkRequest request(const char* sfen, const Pv& pv, Stub& s) {
    WalkRequest r = request(sfen, pv, s.oracle(), s.view());
    r.attacker = s.attacker;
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

PairRecord make_pair_record(const ExactBoardKey& q, const std::string& a, const std::string& c, PairVerdict verdict) {
    PairRecord r;
    r.parent_sfen = MateDagExtractor::exact_key_to_sfen(q, 1);
    r.interposition = a;
    r.capture = c;
    r.pair_id = nominal::pair_id(q, a, c);
    r.verdict = verdict;
    if (verdict == PairVerdict::UNKNOWN) r.reason = nominal::Reason::NOMINAL_BUDGET_EXHAUSTED;
    return r;
}

// Stub on YOZUME3: root V* = 3, final node V* = 1. (After 2c3b, 2a1a is the only legal evasion.)
struct Yozume3Stub {
    std::string root = sfen_after(YOZUME3, {});
    std::string last = sfen_after(YOZUME3, {"2c3b", "2a1a"});
    Stub s;
    Yozume3Stub() {
        s.node(root, "2c3b", 3);
        s.node(last, "N*2c", 1);
    }
};

// ---------- Walk logic with the stub (attacker side, carried over from 4-2b-2a) ----------

void stub_logic_tests() {
    const std::string root_alt = other_check(YOZUME3, {}, {"2c3b"});
    const std::string last_alt = other_check(YOZUME3, {"2c3b", "2a1a"}, {"N*2c"});
    const size_t last_checks = checks_at(YOZUME3, {"2c3b", "2a1a"});

    // No finding anywhere: every alternative proven longer, defender node (only 2a1a) examined, 0 surplus.
    // Phase 4-2b-2c enables coverage_complete = true -> Complete.
    {
        Yozume3Stub t;
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        const Verdict v = judge_of(w);
        check(w.error.empty() && w.findings.empty() && w.finding_bundles.empty() && w.unknown_branches.empty() &&
                  w.coverage_complete && w.coverage.attacker_nodes == 2 && w.coverage.defender_nodes == 1 &&
                  !w.two_kings,
              "Stub_no_finding_defender_node_examined_coverage_complete", reasons(w));
        check(v.status == Status::Complete && v.reason == UnknownReason::none && v.defects == 0 && v.notes == 0 &&
                  v.unknown == 0,
              "Stub_no_finding_is_Complete");
        const Verdict vn = walk_and_judge(request(YOZUME3, YOZUME3_PV, t.s), SurplusPolicy::note);
        check(vn.status == Status::Complete && vn.coverage.attacker_nodes == 2 && vn.coverage.defender_nodes == 1,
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
        s.iv[{root, std::string("1c1b")}] = Interval{1, 1};
        const WalkResult w = walk(request(PROMO1, {"1c1b+"}, s));
        const Verdict v = judge_of(w);
        check(w.error.empty() && w.findings.size() == 1 && w.findings[0].kind == FindingKind::promotion_equivalent &&
                  w.findings[0].move == "1c1b" && defect_count(w) == 0 && w.unknown_branches.empty() &&
                  w.coverage_complete && v.status == Status::Complete && v.notes == 0,
              "Stub_promotion_equivalent_does_not_block_Complete");
        const std::string other = other_check(PROMO1, {}, {"1c1b+", "1c1b"});
        s.iv[{root, other}] = Interval{1, 1};
        const WalkResult w2 = walk(request(PROMO1, {"1c1b+"}, s));
        size_t fm = 0;
        for (const auto& f : w2.findings) fm += f.kind == FindingKind::final_move_non_unique && f.move == other;
        check(w2.findings.size() == 2 && fm == 1 && judge_of(w2).status == Status::Incomplete,
              "Stub_non_r0_final_mate_is_defect");
    }
    // R0 needs the same from AND the same to.
    {
        Stub s;
        const std::string root = sfen_after(R0POS, {});
        s.node(root, "2c2b+", 1);
        for (const char* m : {"1c2b", "2c1b", "2c2b"}) s.iv[{root, std::string(m)}] = Interval{1, 1};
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
        t.s.iv[{t.root, std::string("2c3b")}] = iv;
        t.s.iv[{t.root, root_alt}] = Interval{1, 1};  // would be a defect if asked
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && has_unknown(w, {}, reason) && !has_unknown(w, {root_alt}) &&
                  t.s.calls == static_cast<int>(1 + last_checks) && w.coverage.attacker_nodes == 1 &&
                  w.coverage.defender_nodes == 1 && judge_of(w).status == Status::Unknown,
              "Stub_unsettled_vstar_skips_node_" + name);
    }
    // V* != plies left: the node is unverified (nominal_gap), not counted, alternatives not asked.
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
        s.iv[{root, std::string("1c1b")}] = Interval{3, 3};
        const WalkResult w = walk(request(PROMO1, {"1c1b+"}, s));
        check(w.findings.empty() && has_unknown(w, {}, UnknownReason::nominal_gap) && s.calls == 1 &&
                  w.coverage.attacker_nodes == 0,
              "Stub_no_promotion_equivalent_when_vstar_ne_rem");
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
        check(w.findings.empty() && !has_unknown(w, {root_alt}) && w.unknown_branches.empty(),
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
        Oracle o = [&](const std::string& sfen, const std::optional<std::string>& m) {
            if (m && (*m == "2g2h+" || *m == "2g2h" || *m == "1g2h" || *m == "2g1h")) {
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
        r.strict_history_parse = false;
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
            s.iv[{root, std::string("1c1b")}] = Interval{1, 1};
            s.tamper[{root, std::string("1c1b")}] = drop;
            const WalkResult w = walk(request(PROMO1, {"1c1b+"}, s));
            check(w.findings.empty() && has_unknown(w, {"1c1b"}, UnknownReason::proof_missing),
                  "Stub_promotion_equivalent_without_" + tag + "_proof_is_unverified");
        }
    }
    // V* needs both bound proofs.
    for (int side = 0; side < 2; ++side) {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = Interval{1, 1};
        t.s.tamper[{t.root, std::string("2c3b")}] = [side](OracleAnswer& a) {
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
        Oracle o = [&](const std::string& sfen, const std::optional<std::string>& m) {
            if (sfen == root && m == root_alt) throw std::runtime_error("stub");
            return inner(sfen, m);
        };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, o, t.s.view()));
        check(w.findings.empty() && has_unknown(w, {root_alt}, UnknownReason::proof_missing),
              "Stub_throwing_oracle_is_unverified");
    }
}

// ---------- Defender-side walk logic with the stub (Phase 4-2b-2b) ----------

void stub_defender_tests() {
    // UNIQUE3 after G*2c: legal evasions of 2b king are 2b2a (作意), 2b1a, 2b3a.
    const std::string u3_root = sfen_after(UNIQUE3, {});
    const std::string u3_2a = sfen_after(UNIQUE3, {"G*2c", "2b2a"});
    const std::string u3_1a = sfen_after(UNIQUE3, {"G*2c", "2b1a"});
    const std::string u3_3a = sfen_after(UNIQUE3, {"G*2c", "2b3a"});

    // 1. Clean defender walk with side branches: all non-作意 evasions certified <= target,
    // expanded recursively, zero defects, zero unknown_branches, 0 surplus -> Complete.
    {
        Stub s;
        s.node(u3_root, "G*2c", 3);
        s.node(u3_2a, "G*2b", 1);
        s.node(u3_1a, "G*1b", 1);
        s.node(u3_3a, "G*3b", 1);
        const WalkResult w = walk(request(UNIQUE3, UNIQUE3_PV, s));
        const Verdict v = judge_of(w);
        check(w.error.empty() && w.findings.empty() && w.unknown_branches.empty() && w.coverage_complete &&
                  w.coverage.attacker_nodes == 4 && w.coverage.defender_nodes == 1 && v.status == Status::Complete,
              "DefStub_clean_side_branches_expanded_Complete", reasons(w));
    }

    // 2. Defect ONLY inside a non-作意 defender branch (PHASE4_SPEC §7 "代表 PV 以外").
    {
        Stub s;
        s.node(u3_root, "G*2c", 3);
        s.node(u3_2a, "G*2b", 1);
        s.node(u3_1a, "G*1b", 1);
        s.iv[{u3_1a, std::string("G*2b")}] = Interval{1, 1};  // second mate in 1 after 2b1a
        s.node(u3_3a, "G*2b", 1);
        const WalkResult w = walk(request(UNIQUE3, UNIQUE3_PV, s));
        check(w.error.empty() && has_finding(w, FindingKind::final_move_non_unique, {"G*2c", "2b1a"}, "G*2b") &&
                  judge_of(w).status == Status::Incomplete,
              "DefStub_defect_inside_side_branch_detected", reasons(w));
    }

    // 3. variable_length_defence when vstar > rem (Trap 1: defender evasion mates in 3 > target 1,
    // causing V*(root, G*2c) = 5 > rem = 3; walker must still inspect q and emit variable_length_defence).
    {
        Stub s;
        s.node(u3_root, "G*2c", 5);  // vstar (5) > rem (3) because 2b1a mates in 3!
        s.node(u3_2a, "G*2b", 1);
        s.iv[{u3_1a, std::nullopt}] = Interval{3, 3};  // longer mate (> 1)
        s.ub_root[u3_1a] = "G*1b";
        s.node(u3_3a, "G*2b", 1);
        const WalkResult w = walk(request(UNIQUE3, UNIQUE3_PV, s));
        const Verdict v = judge_of(w);
        check(w.error.empty() && has_finding(w, FindingKind::variable_length_defence, {"G*2c"}, "2b1a") &&
                  has_unknown(w, {}, UnknownReason::nominal_gap) && v.status == Status::Incomplete &&
                  v.defects == 1,
              "DefStub_variable_length_defence_reachable_when_vstar_gt_rem", reasons(w));
    }

    // 4. variable_length_defence requires BOTH ub_proof and lb_proof; LB_ONLY (escape) is NOT a defect.
    {
        Stub s;
        s.node(u3_root, "G*2c", 5);
        s.node(u3_2a, "G*2b", 1);
        s.iv[{u3_1a, std::nullopt}] = Interval{3, std::nullopt};  // LB_ONLY (no ub_proof -> escape/unproven)
        s.node(u3_3a, "G*2b", 1);
        const WalkResult w = walk(request(UNIQUE3, UNIQUE3_PV, s));
        check(w.findings.empty() && has_unknown(w, {"G*2c", "2b1a"}, UnknownReason::budget_exhausted) &&
                  judge_of(w).status == Status::Unknown,
              "DefStub_lb_only_escape_not_variable_length_defence", reasons(w));
    }
    for (int side = 0; side < 2; ++side) {
        const std::string tag = side == 0 ? "ub" : "lb";
        Stub s;
        s.node(u3_root, "G*2c", 5);
        s.node(u3_2a, "G*2b", 1);
        s.iv[{u3_1a, std::nullopt}] = Interval{3, 3};
        s.ub_root[u3_1a] = "G*1b";
        s.tamper[{u3_1a, std::nullopt}] = [side](OracleAnswer& a) {
            (side == 0 ? a.bundle.ub_proof : a.bundle.lb_proof).reset();
        };
        s.node(u3_3a, "G*2b", 1);
        const WalkResult w = walk(request(UNIQUE3, UNIQUE3_PV, s));
        check(w.findings.empty() && has_unknown(w, {"G*2c", "2b1a"}, UnknownReason::proof_missing),
              "DefStub_variable_length_without_" + tag + "_proof_is_unverified", reasons(w));
    }

    // 5. Unsettled intervals at q·d: GAP straddling target, UB_ONLY <= target (cannot expand π_d), UNKNOWN.
    for (const auto& [iv, reason, name] :
         std::vector<std::tuple<Interval, UnknownReason, std::string>>{
             {Interval{1, 3}, UnknownReason::nominal_gap, "gap_straddling_target"},
             {Interval{std::nullopt, 1}, UnknownReason::budget_exhausted, "ub_only_le_target_cannot_expand"},
             {Interval{std::nullopt, 3}, UnknownReason::budget_exhausted, "ub_only_gt_target"},
             {Interval{}, UnknownReason::budget_exhausted, "unknown"}}) {
        Stub s;
        s.node(u3_root, "G*2c", 3);
        s.node(u3_2a, "G*2b", 1);
        s.iv[{u3_1a, std::nullopt}] = iv;
        s.ub_root[u3_1a] = "G*1b";
        s.node(u3_3a, "G*2b", 1);
        const WalkResult w = walk(request(UNIQUE3, UNIQUE3_PV, s));
        check(w.findings.empty() && has_unknown(w, {"G*2c", "2b1a"}, reason) && judge_of(w).status == Status::Unknown,
              "DefStub_unsettled_reply_" + name, reasons(w));
    }

    // 6. Shorter defender blunder: parent target = 3 (5-ply mate), alternative reply d mates in 1 (< 3).
    // Must expand q·d with rem = 1 (not 3), so unique 1-ply mate does not fail vstar != rem.
    {
        Stub s;
        const std::string root = sfen_after(YOZUME5, {});
        const std::string mid = sfen_after(YOZUME5, {"N*3d", "2b2a"});
        const std::string end = sfen_after(YOZUME5, {"N*3d", "2b2a", "S*2b", "2a1b"});
        s.node(root, "N*3d", 5);
        s.node(mid, "S*2b", 3);
        s.node(end, "2d1c", 1);
        // Pick a real 1-ply mating check for each non-作意 evasion where one exists; otherwise
        // wire a 3-ply branch so the 1-ply blunder uses its own rem=1 cleanly.
        auto wire_blunder = [&](const ExactBoardKey& q, const std::string& skip_d) {
            for (const auto& ev : rules::generate_legal_evasions(q, Ruleset::core_v1())) {
                const std::string d = rules::format_usi_move(ev);
                if (d == skip_d) continue;
                const ExactBoardKey qd = rules::apply_move(q, ev);
                const auto checks = rules::generate_legal_checks(qd, Ruleset::core_v1());
                KAGERO_TEST_REQUIRE(!checks.empty());
                std::optional<std::string> mate1;
                for (const auto& c : checks) {
                    if (rules::generate_legal_evasions(rules::apply_move(qd, c), Ruleset::core_v1()).empty()) {
                        mate1 = rules::format_usi_move(c);
                        break;
                    }
                }
                if (mate1) {
                    s.node(MateDagExtractor::exact_key_to_sfen(qd, 1), *mate1, 1);
                } else {
                    const std::string m1 = rules::format_usi_move(checks[0]);
                    s.node(MateDagExtractor::exact_key_to_sfen(qd, 1), m1, 3);
                    const ExactBoardKey q1 = rules::apply_move(qd, checks[0]);
                    for (const auto& ev2 : rules::generate_legal_evasions(q1, Ruleset::core_v1())) {
                        const ExactBoardKey qd2 = rules::apply_move(q1, ev2);
                        for (const auto& c2 : rules::generate_legal_checks(qd2, Ruleset::core_v1())) {
                            if (rules::generate_legal_evasions(rules::apply_move(qd2, c2), Ruleset::core_v1()).empty()) {
                                s.node(MateDagExtractor::exact_key_to_sfen(qd2, 1), rules::format_usi_move(c2), 1);
                                break;
                            }
                        }
                    }
                }
            }
        };
        wire_blunder(key_after(YOZUME5, {"N*3d"}), "2b2a");
        wire_blunder(key_after(YOZUME5, {"N*3d", "2b2a", "S*2b"}), "2a1b");
        const WalkResult w = walk(request(YOZUME5, YOZUME5_PV, s));
        check(w.error.empty() && w.findings.empty() && w.coverage.defender_nodes >= 2 &&
                  !has_unknown(w, {"N*3d", "2b1a"}, UnknownReason::nominal_gap),
              "DefStub_shorter_defender_blunder_uses_own_rem", reasons(w));
    }

    // 7. Mudaai interposition rules on DROP_MUDAAI (5c1c+ forces drops at 1b: P*1b, L*1b, N*1b, S*1b, G*1b, B*1b, R*1b).
    // Each drop at 1b has two legal capturing checks: 1c1b and 2d1b+.
    {
        const ExactBoardKey q = key_after(DROP_MUDAAI, {"5c1c+"});
        const std::string root = sfen_after(DROP_MUDAAI, {});
        const std::string after_p = sfen_after(DROP_MUDAAI, {"5c1c+", "P*1b"});

        // (7a) All non-作意 drops marked YES (even if one capture is YES and the other UNKNOWN -> YES):
        // skipped without querying q·d. 作意 reply P*1b marked NO (valid interposition) -> followed.
        Stub s;
        s.node(root, "5c1c+", 3);
        s.node(after_p, "1c1b", 1);
        std::vector<PairRecord> recs;
        for (const auto& ev : rules::generate_legal_evasions(q, Ruleset::core_v1())) {
            const std::string d = rules::format_usi_move(ev);
            if (d == "P*1b") {
                recs.push_back(make_pair_record(q, d, "1c1b", PairVerdict::NO));
                recs.push_back(make_pair_record(q, d, "2d1b+", PairVerdict::NO));
            } else {
                // ∃c YES => interposition_verdict == YES (even when other capture is UNKNOWN).
                recs.push_back(make_pair_record(q, d, "1c1b", PairVerdict::YES));
                recs.push_back(make_pair_record(q, d, "2d1b+", PairVerdict::UNKNOWN));
            }
        }
        s.records[{root, std::string("5c1c+")}] = recs;
        const WalkResult w = walk(request(DROP_MUDAAI, {"5c1c+", "P*1b", "1c1b"}, s));
        check(w.error.empty() && w.unknown_branches.empty() && w.coverage.attacker_nodes == 2 &&
                  w.coverage.defender_nodes == 1,
              "DefStub_mudaai_yes_skipped_and_existential_capture_rule", reasons(w));

        // (7b) Missing PairRecord (e.g. max_pairs truncation) or NO + UNKNOWN -> UNKNOWN (fail-closed, never skipped!).
        Stub s2 = s;
        auto& recs2 = s2.records[{root, std::string("5c1c+")}];
        recs2.clear();
        for (const auto& ev : rules::generate_legal_evasions(q, Ruleset::core_v1())) {
            const std::string d = rules::format_usi_move(ev);
            if (d == "P*1b") {
                recs2.push_back(make_pair_record(q, d, "1c1b", PairVerdict::NO));
                recs2.push_back(make_pair_record(q, d, "2d1b+", PairVerdict::NO));
            } else if (d == "G*1b") {
                // NO + UNKNOWN => UNKNOWN (universal rule fails -> fail-closed).
                recs2.push_back(make_pair_record(q, d, "1c1b", PairVerdict::NO));
                recs2.push_back(make_pair_record(q, d, "2d1b+", PairVerdict::UNKNOWN));
            } else if (d == "S*1b") {
                // Omitted completely (simulating max_pairs truncation) => UNKNOWN.
            } else {
                recs2.push_back(make_pair_record(q, d, "1c1b", PairVerdict::YES));
                recs2.push_back(make_pair_record(q, d, "2d1b+", PairVerdict::YES));
            }
        }
        const WalkResult w2 = walk(request(DROP_MUDAAI, {"5c1c+", "P*1b", "1c1b"}, s2));
        check(w2.error.empty() && has_unknown(w2, {"5c1c+", "G*1b"}, UnknownReason::nominal_gap) &&
                  has_unknown(w2, {"5c1c+", "S*1b"}, UnknownReason::nominal_gap) &&
                  !has_unknown(w2, {"5c1c+", "L*1b"}),
              "DefStub_missing_or_unknown_pair_record_fails_closed", reasons(w2));

        // (7c) 作意 reply itself classified YES (mudaai) -> contradiction recorded as nominal_gap.
        Stub s3 = s;
        for (auto& r : s3.records[{root, std::string("5c1c+")}]) {
            if (r.interposition == "P*1b") r.verdict = PairVerdict::YES;
        }
        const WalkResult w3 = walk(request(DROP_MUDAAI, {"5c1c+", "P*1b", "1c1b"}, s3));
        check(w3.error.empty() && has_unknown(w3, {"5c1c+", "P*1b"}, UnknownReason::nominal_gap),
              "DefStub_sakui_reply_mudaai_fails_closed", reasons(w3));
    }

    // 8. Active-stack cycle guard: synthetic stub forcing a cycle must terminate cleanly with nominal_gap.
    {
        // 7-ply spine: 2b5b -> 5a4a -> 5b4b -> 4a3a -> 4b3b -> 3a2a -> G*2b.
        // At q1 (after 2b5b, r=6, target=5), defender also has 5a6a; the stub loops 5b6b (r=4) -> 6a5a (k=3) -> 6b5b (r=2) back to q1.
        const char* CYC7 = "2p1k3p/2l4Rl/2GG5/9/9/9/9/9/9 b 2G 1";
        const Pv cyc_pv = {"2b5b", "5a4a", "5b4b", "4a3a", "4b3b", "3a2a", "G*2b"};
        Stub cs;
        cs.node(sfen_after(CYC7, {}), "2b5b", 7);
        cs.node(sfen_after(CYC7, {"2b5b", "5a4a"}), "5b4b", 5);
        cs.node(sfen_after(CYC7, {"2b5b", "5a4a", "5b4b", "4a3a"}), "4b3b", 3);
        cs.node(sfen_after(CYC7, {"2b5b", "5a4a", "5b4b", "4a3a", "4b3b", "3a2a"}), "G*2b", 1);
        // Side branch 5a6a (k=5 <= target 5): 5b6b -> 6a5a (k=3 <= target 3) -> 6b5b (back to q1 on_stack_!).
        cs.node(sfen_after(CYC7, {"2b5b", "5a6a"}), "5b6b", 5);
        cs.node(sfen_after(CYC7, {"2b5b", "5a6a", "5b6b", "6a5a"}), "6b5b", 3);
        const WalkResult w = walk(request(CYC7, cyc_pv, cs));
        // Ancestor-revisit check catches the cyclic ub_proof (edge 6b5b -> q1 on_stack_) at 6a5a.
        check(w.error.empty() && !w.coverage_complete &&
                  has_unknown(w, {"2b5b", "5a6a", "5b6b", "6a5a"}, UnknownReason::nominal_gap) &&
                  never_complete(judge_of(w)),
              "DefStub_active_stack_cycle_terminates_fail_closed", w.error + reasons(w));
    }

    // 8b. Transposition convergence onto main_pv spine: a side branch converging onto an already-
    // visited spine attacker node must not duplicate findings.
    {
        Stub s;
        s.node(u3_root, "G*2c", 3);
        s.node(u3_2a, "G*2b", 1);
        s.node(u3_1a, "G*1b", 1);
        s.iv[{u3_1a, std::string("G*2b")}] = Interval{1, 1};
        s.node(u3_3a, "G*3b", 1);
        const WalkResult w = walk(request(UNIQUE3, UNIQUE3_PV, s));
        size_t cnt = 0;
        for (const auto& f : w.findings) {
            if (f.kind == FindingKind::final_move_non_unique && f.move == "G*2b") ++cnt;
        }
        check(cnt == 1, "TranspositionStub_no_duplicate_finding_count", reasons(w));
    }

    // 9. White attacker defender walk (variable_length_defence + side-branch defect).
    {
        // Mirror of UNIQUE3 for White attacker: 9/9/9/9/2n6/9/9/1K7/9 w 2g 1
        // White drops g*8g (check on 8h black king; 7e white knight defends 8g and 6g).
        // Black king evasions: 8h8i (作意 -> g*8h mate), 8h9i (side branch), 8h7i (side branch).
        const char* WHITE_U3 = "9/9/9/9/2n6/9/9/1K7/9 w 2g 1";
        const Pv white_pv = {"G*8g", "8h8i", "G*8h"};
        Stub ws;
        ws.attacker = Color::WHITE;
        const std::string w_root = sfen_after(WHITE_U3, {}, Color::WHITE);
        const std::string w_8i = sfen_after(WHITE_U3, {"G*8g", "8h8i"}, Color::WHITE);
        const std::string w_9i = sfen_after(WHITE_U3, {"G*8g", "8h9i"}, Color::WHITE);
        const std::string w_7i = sfen_after(WHITE_U3, {"G*8g", "8h7i"}, Color::WHITE);
        ws.node(w_root, "G*8g", 5);
        ws.node(w_8i, "G*8h", 1);
        ws.iv[{w_9i, std::nullopt}] = Interval{3, 3};  // variable_length_defence!
        ws.ub_root[w_9i] = "G*9h";
        ws.node(w_7i, "G*8h", 1);
        const WalkResult w = walk(request(WHITE_U3, white_pv, ws));
        check(w.error.empty() && has_finding(w, FindingKind::variable_length_defence, {"G*8g"}, "8h9i") &&
                  judge_of(w).status == Status::Incomplete,
              "DefStub_white_attacker_variable_length_defence", w.error + reasons(w));
    }
}

// ---------- Surplus findings & coverage_complete soundness with the stub (Phase 4-2b-2c) ----------

void stub_surplus_tests() {
    // Synthetic 1-ply family:
    //   COMP1:    9/9/9/9/7lp/7pk/7P1/8G/8L b - 1   (only check: 1h1g, mate in 1, surplus 0)
    //   SURPLUS1: 9/9/9/9/7lp/7pk/7P1/8G/8L b P 1   (only check: 1h1g, mate in 1, surplus 1 P; P*1g is uchifuzume)
    //   CMP1:     9/9/9/9/7lp/7pk/7P1/8G/8L b G 1   (two checks: G*1g surplus 0, 1h1g surplus 1 G)
    const char* SURPLUS1 = "9/9/9/9/7lp/7pk/7P1/8G/8L b P 1";
    const char* CMP1 = "9/9/9/9/7lp/7pk/7P1/8G/8L b G 1";

    // 1. surplus on main_pv: Incomplete under defect, CompleteWithNotes under note.
    {
        Stub s;
        s.node(sfen_after(SURPLUS1, {}), "1h1g", 1);
        const WalkResult w = walk(request(SURPLUS1, {"1h1g"}, s));
        const Verdict vd = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::defect,
                                 w.two_kings, w.coverage);
        const Verdict vn = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::note,
                                 w.two_kings, w.coverage);
        check(w.error.empty() && w.coverage_complete && w.findings.size() == 1 &&
                  has_finding(w, FindingKind::surplus, {}, "1h1g") && w.finding_bundles.size() == 1 &&
                  vd.status == Status::Incomplete && vd.defects == 1 && vn.status == Status::CompleteWithNotes &&
                  vn.notes == 1 && vn.defects == 0,
              "SurplusStub_main_pv_surplus_defect_and_note", reasons(w));
    }

    // 2. surplus without valid star bundle -> Unknown (fail-closed, never CompleteWithNotes).
    {
        Stub s;
        const std::string root = sfen_after(SURPLUS1, {});
        s.node(root, "1h1g", 1);
        s.tamper[{root, std::string("1h1g")}] = [](OracleAnswer& a) { a.bundle.ub_proof.reset(); };
        const WalkResult w = walk(request(SURPLUS1, {"1h1g"}, s));
        const Verdict vn = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::note,
                                 w.two_kings, w.coverage);
        check(w.findings.empty() && !w.coverage_complete && has_unknown(w, {}, UnknownReason::proof_missing) &&
                  vn.status == Status::Unknown,
              "SurplusStub_missing_star_proof_fails_closed", reasons(w));
    }

    // 3. better_surplus at final_node: main_pv = 1h1g (surplus 1), alt = G*1g (surplus 0) -> always Incomplete.
    {
        Stub s;
        const std::string root = sfen_after(CMP1, {});
        s.node(root, "1h1g", 1);
        s.iv[{root, std::string("G*1g")}] = Interval{1, 1};
        const WalkResult w = walk(request(CMP1, {"1h1g"}, s));
        const Verdict vd = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::defect,
                                 w.two_kings, w.coverage);
        const Verdict vn = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::note,
                                 w.two_kings, w.coverage);
        check(w.error.empty() && w.coverage_complete && has_finding(w, FindingKind::surplus, {}, "1h1g") &&
                  has_finding(w, FindingKind::better_surplus, {}, "G*1g") && vd.status == Status::Incomplete &&
                  vn.status == Status::Incomplete && vn.defects == 1 && vn.notes == 1,
              "SurplusStub_better_surplus_always_Incomplete", reasons(w));
    }

    // 4. same_length_surplus at final_node: main_pv = G*1g (surplus 0), alt = 1h1g (surplus 1).
    // Incomplete under defect, CompleteWithNotes under note.
    {
        Stub s;
        const std::string root = sfen_after(CMP1, {});
        s.node(root, "G*1g", 1);
        s.iv[{root, std::string("1h1g")}] = Interval{1, 1};
        const WalkResult w = walk(request(CMP1, {"G*1g"}, s));
        const Verdict vd = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::defect,
                                 w.two_kings, w.coverage);
        const Verdict vn = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::note,
                                 w.two_kings, w.coverage);
        check(w.error.empty() && w.coverage_complete && w.findings.size() == 1 &&
                  has_finding(w, FindingKind::same_length_surplus, {}, "1h1g") && vd.status == Status::Incomplete &&
                  vn.status == Status::CompleteWithNotes && vn.notes == 1 && vn.defects == 0,
              "SurplusStub_same_length_surplus_defect_and_note", reasons(w));
    }

    // 5. Non-final node (rem == 3): single ub_proof with MORE surplus must NOT downgrade same_length_yozume
    // to same_length_surplus (prevents false CompleteWithNotes under SurplusPolicy::note).
    {
        Yozume3Stub t;
        t.s.iv[{t.root, std::string("3c3b+")}] = Interval{3, 3};
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        const Verdict vn = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::note,
                                 w.two_kings, w.coverage);
        check(has_finding(w, FindingKind::same_length_yozume, {}, "3c3b+") &&
                  !has_finding(w, FindingKind::same_length_surplus, {}, "3c3b+") && vn.status == Status::Incomplete,
              "SurplusStub_non_final_never_downgrades_to_same_length_surplus", reasons(w));
    }

    // 6. Soundness regression: !immediate_mate with rem == 1 (mudaai at rem=1 on a side branch) must
    // fail-closed with nominal_gap and NEVER yield coverage_complete = true / Complete.
    {
        const ExactBoardKey q_1a = key_after(UNIQUE3, {"G*2c", "2b1a"});
        std::optional<std::string> non_mate_chk;
        for (const auto& c : rules::generate_legal_checks(q_1a, Ruleset::core_v1())) {
            if (!rules::generate_legal_evasions(rules::apply_move(q_1a, c), Ruleset::core_v1()).empty()) {
                non_mate_chk = rules::format_usi_move(c);
                break;
            }
        }
        KAGERO_TEST_REQUIRE(non_mate_chk.has_value());
        Stub su;
        su.node(sfen_after(UNIQUE3, {}), "G*2c", 3);
        su.node(sfen_after(UNIQUE3, {"G*2c", "2b2a"}), "G*2b", 1);
        su.node(sfen_after(UNIQUE3, {"G*2c", "2b1a"}), *non_mate_chk, 1);  // rem=1, !immediate_mate!
        su.node(sfen_after(UNIQUE3, {"G*2c", "2b3a"}), "G*2b", 1);
        const WalkResult w = walk(request(UNIQUE3, UNIQUE3_PV, su));
        const Verdict v = judge_of(w);
        check(!w.coverage_complete && has_unknown(w, {"G*2c", "2b1a"}, UnknownReason::nominal_gap) &&
                  v.status == Status::Unknown && never_complete(v),
              "SurplusStub_rem1_non_immediate_mate_fails_closed", reasons(w));
    }

    // 7. White attacker surplus (Incomplete under defect, CompleteWithNotes under note).
    {
        const char* W_SURP = "l8/g8/1p7/KP7/PL7/9/9/9/9 w p 1";
        Stub ws;
        ws.attacker = Color::WHITE;
        ws.node(sfen_after(W_SURP, {}, Color::WHITE), "9b9c", 1);
        const WalkResult w = walk(request(W_SURP, {"9b9c"}, ws));
        const Verdict vd = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::defect,
                                 w.two_kings, w.coverage);
        const Verdict vn = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::note,
                                 w.two_kings, w.coverage);
        check(w.error.empty() && w.coverage_complete && has_finding(w, FindingKind::surplus, {}, "9b9c") &&
                  vd.status == Status::Incomplete && vn.status == Status::CompleteWithNotes,
              "SurplusStub_white_attacker_surplus", w.error + reasons(w));
    }

    // 8. Critical-fix regression: on a side-branch final node with both a 0-surplus drop mate
    // (S*3g) and a 1-surplus board mate (3h3g), canonical π_d selection must produce identical
    // results (same_length_surplus on 3h3g, never better_surplus) regardless of which move the
    // unrestricted oracle puts in ub_proof.
    {
        const char* SB_SURP = "9/9/9/9/5lppp/5l1k1/5p1s1/6PP1/6NN1 b - 1";
        const Pv sb_pv = {"2h2g", "2f1f", "S*1g"};
        const std::string root = sfen_after(SB_SURP, {});
        const std::string b1f = sfen_after(SB_SURP, {"2h2g", "2f1f"});
        const std::string b3f = sfen_after(SB_SURP, {"2h2g", "2f3f"});

        auto run_with_ub_root = [&](const std::string& solver_ub_root) {
            Stub s;
            s.node(root, "2h2g", 3);
            s.node(b1f, "S*1g", 1);
            s.node(b3f, "S*3g", 1);
            s.ub_root[b3f] = solver_ub_root;
            s.iv[{b3f, std::string("3h3g")}] = Interval{1, 1};
            s.iv[{b3f, std::string("S*3g")}] = Interval{1, 1};
            return walk(request(SB_SURP, sb_pv, s));
        };

        const WalkResult w_drop = run_with_ub_root("S*3g");
        const WalkResult w_board = run_with_ub_root("3h3g");
        const Verdict vd_drop = judge(w_drop.findings, w_drop.unknown_branches, w_drop.coverage_complete,
                                      SurplusPolicy::defect, w_drop.two_kings, w_drop.coverage);
        const Verdict vn_drop = judge(w_drop.findings, w_drop.unknown_branches, w_drop.coverage_complete,
                                      SurplusPolicy::note, w_drop.two_kings, w_drop.coverage);
        const Verdict vd_board = judge(w_board.findings, w_board.unknown_branches, w_board.coverage_complete,
                                       SurplusPolicy::defect, w_board.two_kings, w_board.coverage);
        const Verdict vn_board = judge(w_board.findings, w_board.unknown_branches, w_board.coverage_complete,
                                       SurplusPolicy::note, w_board.two_kings, w_board.coverage);
        check(w_drop.error.empty() && w_board.error.empty() && w_drop.coverage_complete && w_board.coverage_complete &&
                  has_finding(w_drop, FindingKind::same_length_surplus, {"2h2g", "2f3f"}, "3h3g") &&
                  has_finding(w_board, FindingKind::same_length_surplus, {"2h2g", "2f3f"}, "3h3g") &&
                  !has_finding(w_drop, FindingKind::better_surplus, {"2h2g", "2f3f"}, "S*3g") &&
                  !has_finding(w_board, FindingKind::better_surplus, {"2h2g", "2f3f"}, "S*3g") &&
                  vd_drop.status == Status::Incomplete && vd_board.status == Status::Incomplete &&
                  vn_drop.status == Status::CompleteWithNotes && vn_board.status == Status::CompleteWithNotes,
              "SurplusStub_side_branch_final_move_canonical_independent_of_solver",
              reasons(w_drop) + " | " + reasons(w_board));
    }
}

// ---------- The view decides; the bundle alone is never used ----------

void view_tests() {
    const std::string root_alt = other_check(YOZUME3, {}, {"2c3b"});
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
    {
        Yozume3Stub t;
        t.s.view_tamper[{t.root, root_alt}] = [](nominal::VerifiedNominalView& v) {
            v.nominal = Interval{1, 1};
            v.status = IntervalStatus::CERTIFIED;
        };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && has_unknown(w, {root_alt}, UnknownReason::verification_failed),
              "View_interval_differs_from_bundle_defect_in_view");
    }
    {
        Yozume3Stub t;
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
        t.s.tamper[{t.root, root_alt}] = [viv, vst](OracleAnswer& a) {
            a.bundle.nominal = viv;
            a.bundle.status = vst;
        };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && has_unknown(w, {root_alt}, UnknownReason::verification_failed),
              "View_" + name + "_rejected");
    }
    {
        Yozume3Stub t;
        t.s.iv[{t.root, root_alt}] = Interval{1, 1};
        t.s.view_tamper[{t.root, std::string("2c3b")}] = [](nominal::VerifiedNominalView& v) {
            v.can_export_bundle = false;
            v.reason = nominal::Reason::NOMINAL_BUDGET_EXHAUSTED;
        };
        const WalkResult w = walk(request(YOZUME3, YOZUME3_PV, t.s));
        check(w.findings.empty() && has_unknown(w, {}, UnknownReason::budget_exhausted) &&
                  w.coverage.attacker_nodes == 1,
              "View_vstar_rejected_budget");
    }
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
        Pv node;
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
            {"a_root_sfen_swapped", [](OracleAnswer& a) { a.bundle.root_sfen = UNIQUE3; },
             UnknownReason::verification_failed},
            {"a_attacker_swapped", [](OracleAnswer& a) { a.bundle.attacker = Color::WHITE; },
             UnknownReason::verification_failed},
            {"b_root_move_removed", [](OracleAnswer& a) { a.bundle.root_move.reset(); },
             UnknownReason::verification_failed},
            {"b_root_move_swapped", [other](OracleAnswer& a) { a.bundle.root_move = other; },
             UnknownReason::verification_failed},
            {"e_ub_sha_missing", [](OracleAnswer& a) { a.bundle.ub_proof.reset(); }, UnknownReason::proof_missing},
            {"e_ub_sha_malformed_short",
             [](OracleAnswer& a) {
                 const std::string h = *a.bundle.ub_proof;
                 const std::string cut = h.substr(0, 63);
                 a.bundle.proofs[cut] = a.bundle.proofs.at(h);
                 a.bundle.ub_proof = cut;
             },
             UnknownReason::proof_missing},
            {"e_ub_sha_malformed_nonhex",
             [](OracleAnswer& a) {
                 const std::string h = *a.bundle.ub_proof;
                 const std::string bad = std::string(63, 'a') + "z";
                 a.bundle.proofs[bad] = a.bundle.proofs.at(h);
                 a.bundle.ub_proof = bad;
             },
             UnknownReason::proof_missing},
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
    {
        Yozume3Stub t;
        const std::string alt = other_check(YOZUME3, {}, {"2c3b"});
        const std::string root = t.root;
        Oracle inner = t.s.oracle();
        Oracle o = [&](const std::string& sfen, const std::optional<std::string>& m) {
            if (sfen == root && m.has_value() && *m != "2c3b") {
                return stub_answer(sfen, std::string("2c3b"), Interval{1, 1});
            }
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
        {"malformed_sfen_with_both_kings", "K7k/9 b - 1", {"1c1b+"}},
        {"two_kings_garbage_board", "K7k/9/7GP/9/9/9/9/9/9/9 b - 1", {"1c1b+"}},
        {"two_kings_defender_to_move", "8k/9/7GP/9/9/9/9/9/K8 w - 1", {"1c1b+"}},
    };
    for (const auto& b : bad) {
        int calls = 0;
        Oracle o = [&](const std::string& sfen, const std::optional<std::string>& m) {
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
    {
        int calls = 0;
        Oracle o = [&](const std::string& sfen, const std::optional<std::string>& m) {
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
    for (const auto& [mode, name] : std::vector<std::pair<KingMode, std::string>>{
             {KingMode::DUAL_KING, "dual_king"}, {KingMode::UNKNOWN, "unknown"}}) {
        int calls = 0;
        Oracle o = [&](const std::string& sfen, const std::optional<std::string>& m) {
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

// NominalEvaluator answers, computed once per (max_value, sfen, m_opt) and shared by the tests. The walk
// still verifies every answer itself.
Oracle cached_real_oracle(uint32_t max_value) {
    static std::map<std::tuple<uint32_t, std::string, std::optional<std::string>>, NominalBundle> cache;
    nominal::NominalBudget budget;
    budget.max_value = max_value;
    Oracle inner = make_nominal_oracle(Ruleset::core_v1(), Color::BLACK, budget);
    return [inner, max_value](const std::string& sfen, const std::optional<std::string>& m) {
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
    return r;
}

bool plays_only(const ProofCertificate& c, const std::string& m) {
    if (c.header.root_move.has_value() && *c.header.root_move != m) return false;
    for (const auto& n : c.dag.nodes) {
        if (n.id == c.dag.root) return n.kind == DagNodeKind::ATTACK_OR && n.edges.size() == 1 && n.edges[0].move == m;
    }
    return false;
}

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
        if (f.kind != FindingKind::variable_length_defence && !plays_only(c, f.move)) return false;
    }
    return true;
}

bool bundles_valid(const WalkResult& w, const char* root_sfen) {
    if (w.findings.empty() || w.finding_bundles.size() != w.findings.size()) return false;
    for (size_t i = 0; i < w.findings.size(); ++i) {
        const Finding& f = w.findings[i];
        NominalBundle b;
        if (nominal::parse_bundle_json(w.finding_bundles[i], b).status != VerificationStatus::VALID) return false;
        if (nominal::verify_bundle(b).overall.status != VerificationStatus::VALID) return false;
        if (f.kind == FindingKind::variable_length_defence) {
            Pv full = f.path;
            full.push_back(f.move);
            if (b.root_sfen != sfen_after(root_sfen, full) || b.attacker != Color::BLACK) return false;
            if (b.root_move.has_value()) return false;
        } else {
            if (b.root_sfen != sfen_after(root_sfen, f.path) || b.attacker != Color::BLACK) return false;
            if (!b.root_move || *b.root_move != f.move) return false;
        }
        if (!f.cert_sha256 || !b.ub_proof || *b.ub_proof != *f.cert_sha256 || b.proofs.count(*f.cert_sha256) != 1)
            return false;
        if (f.kind != FindingKind::shorter_yozume && (!b.lb_proof || b.proofs.count(*b.lb_proof) != 1)) return false;
    }
    return true;
}

void real_tests() {
    const Oracle real7 = cached_real_oracle(7);
    const Oracle real9 = cached_real_oracle(9);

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
        const WalkResult w = walk(real_request(SHORTER3, YOZUME3_PV, 7, real7));
        check(w.error.empty() && has_finding(w, FindingKind::shorter_yozume, {}, "G*2b") &&
                  judge_of(w).status == Status::Incomplete && evidence_valid(w) && bundles_valid(w, SHORTER3),
              "Real_3ply_shorter_yozume_Incomplete", reasons(w));
    }
    // 5 plies, same-length yozume N*1d at the root.
    {
        const WalkResult w = walk(real_request(YOZUME5, YOZUME5_PV, 9, real9));
        const Verdict v = judge_of(w);
        check(w.error.empty() && has_finding(w, FindingKind::same_length_yozume, {}, "N*1d") &&
                  v.status == Status::Incomplete && evidence_valid(w) && bundles_valid(w, YOZUME5) &&
                  w.coverage.attacker_nodes >= 3 && w.coverage.defender_nodes >= 2,
              "Real_5ply_same_length_yozume_Incomplete", reasons(w));
    }
    // 3 plies, last move not unique after the 作意 reply 2b1a: G*2b also mates.
    {
        const WalkResult w = walk(real_request(UNIQUE3, UNIQUE3_FINAL_PV, 7, real7));
        check(has_finding(w, FindingKind::final_move_non_unique, {"G*2c", "2b1a"}, "G*2b") &&
                  judge_of(w).status == Status::Incomplete && evidence_valid(w) && bundles_valid(w, UNIQUE3),
              "Real_3ply_final_move_non_unique_Incomplete", reasons(w));
    }
    // PHASE4_SPEC §7 "代表 PV 以外": UNIQUE3 with UNIQUE3_PV (G*2c 2b2a G*2b) has NO yozume on the
    // main PV, ONLY inside the non-作意 defender reply 2b1a (where both G*1b and G*2b mate in 1).
    {
        const WalkResult w = walk(real_request(UNIQUE3, UNIQUE3_PV, 7, real7));
        const Verdict v = judge_of(w);
        bool side_branch_defect = has_finding(w, FindingKind::final_move_non_unique, {"G*2c", "2b1a"}, "G*1b") ||
                                  has_finding(w, FindingKind::final_move_non_unique, {"G*2c", "2b1a"}, "G*2b");
        check(w.error.empty() && side_branch_defect && v.status == Status::Incomplete && evidence_valid(w) &&
                  bundles_valid(w, UNIQUE3) && w.coverage.attacker_nodes == 4 && w.coverage.defender_nodes == 1,
              "Real_unique3_side_branch_non_unique_Incomplete", reasons(w));
    }
    // PHASE4_SPEC §7 "変長": 3-ply main_pv (L*3b 3a2a S*2b) where non-作意 reply 3a4a
    // takes 3 plies (S*4b 4a5b 6d5c > target 1) under D_nominal -> variable_length_defence (Incomplete).
    {
        const char* VARLEN = "3p2k1p/3n4n/2G2PPP1/3G5/9/9/9/9/9 b LS 1";
        const Pv varlen_pv = {"L*3b", "3a2a", "S*2b"};
        const WalkResult w = walk(real_request(VARLEN, varlen_pv, 7, real7));
        const Verdict v = judge_of(w);
        check(w.error.empty() && has_finding(w, FindingKind::variable_length_defence, {"L*3b"}, "3a4a") &&
                  v.status == Status::Incomplete && evidence_valid(w) && bundles_valid(w, VARLEN),
              "Real_variable_length_defence_Incomplete", w.error + reasons(w));
    }
    // Real valid interposition (NO): VALID_INTERPOSITION (5c1c+ P*1b 1c1b).
    {
        const WalkResult w = walk(real_request(VALID_INTERPOSITION, {"5c1c+", "P*1b", "1c1b"}, 7, real7));
        const Verdict v = judge_of(w);
        // After P*1b, both 1c1b and 2d1b+ mate in 1 -> final_move_non_unique (Incomplete).
        check(w.error.empty() && has_finding(w, FindingKind::final_move_non_unique, {"5c1c+", "P*1b"}, "2d1b+") &&
                  v.status == Status::Incomplete && evidence_valid(w) && bundles_valid(w, VALID_INTERPOSITION),
              "Real_valid_interposition_walked", w.error + reasons(w));
    }
    // Alternatives that mate later than V* (9 plies against 3): no finding from lower-bound proofs.
    {
        const char* sfen = "8k/6S2/5+P3/4G4/9/9/9/9/9 b 2G 1";
        const WalkResult w = walk(real_request(sfen, {"G*2a", "1a1b", "G*2c"}, 11));
        const Verdict v = judge_of(w);
        check(w.error.empty() && defect_count(w) == 0 && !has_unknown(w, {"G*1b"}) && !has_unknown(w, {"G*2b"}) &&
                  v.status == Status::Unknown && never_complete(v),
              "Real_longer_alternatives_no_finding", reasons(w));
    }
    // PHASE4_SPEC §7 既知の完全作: unique 1-ply mate with 0 surplus -> Complete.
    {
        const char* COMP1 = "9/9/9/9/7lp/7pk/7P1/8G/8L b - 1";
        const WalkResult w = walk(real_request(COMP1, {"1h1g"}, 5, real7));
        const Verdict v = judge_of(w);
        check(w.error.empty() && w.findings.empty() && w.unknown_branches.empty() && w.coverage_complete &&
                  v.status == Status::Complete && v.defects == 0 && v.notes == 0 && v.unknown == 0,
              "Real_complete_unique_1ply", w.error + reasons(w));
    }
    // PHASE4_SPEC §7 R0: promotion_equivalent only (0 surplus) -> Complete (notes == 0).
    {
        const char* R0_COMP1 = "7ll/7pk/7l1/8P/8L/9/9/9/9 b - 1";
        const WalkResult w = walk(real_request(R0_COMP1, {"1d1c+"}, 5, real7));
        const Verdict v = judge_of(w);
        check(w.error.empty() && w.findings.size() == 1 &&
                  has_finding(w, FindingKind::promotion_equivalent, {}, "1d1c") && w.unknown_branches.empty() &&
                  w.coverage_complete && v.status == Status::Complete && v.notes == 0 && evidence_valid(w) &&
                  bundles_valid(w, R0_COMP1),
              "Real_complete_r0_only_1ply", w.error + reasons(w));
    }
    // PHASE4_SPEC §7 駒余り: surplus -> Incomplete under defect, CompleteWithNotes under note.
    {
        const char* SURPLUS1 = "9/9/9/9/7lp/7pk/7P1/8G/8L b P 1";
        const WalkResult w = walk(real_request(SURPLUS1, {"1h1g"}, 5, real7));
        const Verdict vd = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::defect,
                                 w.two_kings, w.coverage);
        const Verdict vn = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::note,
                                 w.two_kings, w.coverage);
        check(w.error.empty() && w.coverage_complete && w.findings.size() == 1 &&
                  has_finding(w, FindingKind::surplus, {}, "1h1g") && vd.status == Status::Incomplete &&
                  vn.status == Status::CompleteWithNotes && vn.notes == 1 && evidence_valid(w) &&
                  bundles_valid(w, SURPLUS1),
              "Real_surplus_defect_and_note", w.error + reasons(w));
    }
    // PHASE4_SPEC §3/§7 better_surplus (always Incomplete) and same_length_surplus (defect->Incomplete, note->CompleteWithNotes).
    {
        const char* CMP1 = "9/9/9/9/7lp/7pk/7P1/8G/8L b G 1";
        // main_pv = 1h1g (surplus 1 G), alt = G*1g (surplus 0) -> better_surplus + surplus -> Incomplete under both.
        const WalkResult wb = walk(real_request(CMP1, {"1h1g"}, 5, real7));
        const Verdict wbd = judge(wb.findings, wb.unknown_branches, wb.coverage_complete, SurplusPolicy::defect,
                                  wb.two_kings, wb.coverage);
        const Verdict wbn = judge(wb.findings, wb.unknown_branches, wb.coverage_complete, SurplusPolicy::note,
                                  wb.two_kings, wb.coverage);
        check(wb.error.empty() && wb.coverage_complete && has_finding(wb, FindingKind::better_surplus, {}, "G*1g") &&
                  has_finding(wb, FindingKind::surplus, {}, "1h1g") && wbd.status == Status::Incomplete &&
                  wbn.status == Status::Incomplete && evidence_valid(wb) && bundles_valid(wb, CMP1),
              "Real_better_surplus_always_Incomplete", wb.error + reasons(wb));

        // main_pv = G*1g (surplus 0), alt = 1h1g (surplus 1 G) -> same_length_surplus -> defect: Incomplete, note: CompleteWithNotes.
        const WalkResult ws = walk(real_request(CMP1, {"G*1g"}, 5, real7));
        const Verdict wsd = judge(ws.findings, ws.unknown_branches, ws.coverage_complete, SurplusPolicy::defect,
                                  ws.two_kings, ws.coverage);
        const Verdict wsn = judge(ws.findings, ws.unknown_branches, ws.coverage_complete, SurplusPolicy::note,
                                  ws.two_kings, ws.coverage);
        check(ws.error.empty() && ws.coverage_complete && ws.findings.size() == 1 &&
                  has_finding(ws, FindingKind::same_length_surplus, {}, "1h1g") && wsd.status == Status::Incomplete &&
                  wsn.status == Status::CompleteWithNotes && wsn.notes == 1 && evidence_valid(ws) &&
                  bundles_valid(ws, CMP1),
              "Real_same_length_surplus_defect_and_note", ws.error + reasons(ws));
    }
    // Non-final (rem == 3) better_surplus via verified ub_proof DAG leaf surplus: on YOZUME3, main_pv
    // 3c3b+ 2a1a 2c2b leaves N in hand (surplus 1), while root alt 2c3b mates in 3 using N (surplus 0).
    {
        const Pv surplus_pv = {"3c3b+", "2a1a", "2c2b"};
        const WalkResult w = walk(real_request(YOZUME3, surplus_pv, 7, real7));
        const Verdict vn = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::note,
                                 w.two_kings, w.coverage);
        check(w.error.empty() && has_finding(w, FindingKind::better_surplus, {}, "2c3b") &&
                  has_finding(w, FindingKind::surplus, {"3c3b+", "2a1a"}, "2c2b") &&
                  vn.status == Status::Incomplete && evidence_valid(w) && bundles_valid(w, YOZUME3),
              "Real_non_final_3ply_better_surplus_Incomplete", w.error + reasons(w));
    }
    // The oracle's bundles for another ruleset are not accepted for the requested one.
    {
        WalkRequest r = real_request(YOZUME3, YOZUME3_PV, 7, real7);
        r.ruleset.history_contract = HistoryContract::CONTRACT_A;
        const WalkResult w = walk(r);
        check(w.error.empty() && w.findings.empty() && has_unknown(w, {}, UnknownReason::verification_failed) &&
                  has_unknown(w, {"2c3b", "2a1a"}, UnknownReason::verification_failed) &&
                  w.coverage.attacker_nodes == 0 && judge_of(w).status == Status::Unknown,
              "Real_ruleset_mismatch_rejected", w.error + reasons(w));
    }
    // Verification that runs out of budget (UNKNOWN): budget_exhausted, no finding.
    {
        WalkRequest r = real_request(YOZUME3, YOZUME3_PV, 7, real7);
        r.budget.verify.max_verify_nodes = 1;
        const WalkResult w = walk(r);
        check(w.error.empty() && w.findings.empty() && has_unknown(w, {}, UnknownReason::budget_exhausted) &&
                  has_unknown(w, {"2c3b", "2a1a"}, UnknownReason::budget_exhausted) && w.coverage.attacker_nodes == 0,
              "Real_verification_unknown_is_budget_exhausted", reasons(w));
    }
    // Real 3-ply Complete with mudaai YES interposition exclusion: 1f2f checks 2d king along file 2;
    // all interposition drops at 2e are proven PairVerdict::YES (mudaai) and skipped, while 2d3e -> 2f2e
    // is unique with 0 surplus -> Complete.
    {
        const char* MUDAAI3_COMP = "9/9/5nppp/5plkl/5l2P/5gB1R/6P1L/9/9 b - 1";
        const Pv m3_pv = {"1f2f", "2d3e", "2f2e"};
        const WalkResult w = walk(real_request(MUDAAI3_COMP, m3_pv, 7, real7));
        const Verdict v = judge_of(w);
        check(w.error.empty() && w.findings.empty() && w.unknown_branches.empty() && w.coverage_complete &&
                  w.coverage.attacker_nodes == 2 && w.coverage.defender_nodes == 1 &&
                  v.status == Status::Complete && v.defects == 0 && v.notes == 0 && v.unknown == 0,
              "Real_3ply_mudaai_yes_excluded_Complete", w.error + reasons(w));
    }
    // Real 3-ply side-branch (π_d) expansion + canonical min-surplus final move: 2h2g 2f1f S*1g is clean,
    // while non-作意 reply 2f3f expands π_d where both S*3g (surplus 0) and 3h3g (surplus 1) mate in 1.
    // Canonical π_d picks S*3g -> same_length_surplus on 3h3g (Incomplete under defect, CompleteWithNotes under note).
    {
        const char* SB_SURP = "9/9/9/9/5lppp/5l1k1/5p1s1/6PP1/6NN1 b - 1";
        const Pv sb_pv = {"2h2g", "2f1f", "S*1g"};
        const WalkResult w = walk(real_request(SB_SURP, sb_pv, 7, real7));
        const Verdict vd = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::defect,
                                 w.two_kings, w.coverage);
        const Verdict vn = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::note,
                                 w.two_kings, w.coverage);
        check(w.error.empty() && w.unknown_branches.empty() && w.coverage_complete &&
                  w.coverage.attacker_nodes == 3 && w.coverage.defender_nodes == 1 &&
                  w.findings.size() == 1 &&
                  has_finding(w, FindingKind::same_length_surplus, {"2h2g", "2f3f"}, "3h3g") &&
                  vd.status == Status::Incomplete && vn.status == Status::CompleteWithNotes && vn.notes == 1 &&
                  evidence_valid(w) && bundles_valid(w, SB_SURP),
              "Real_3ply_side_branch_canonical_min_surplus", w.error + reasons(w));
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
        if (h && b.proofs.count(*h)) b.proofs[*h] += " ";
    };
    const auto vf = UnknownReason::verification_failed;
    return {
        {"a_root_sfen_swapped", [other_sfen](NominalBundle& b) { b.root_sfen = other_sfen; }, vf},
        {"a_root_sfen_empty", [](NominalBundle& b) { b.root_sfen.clear(); }, vf},
        {"a_attacker_swapped", [](NominalBundle& b) { b.attacker = Color::WHITE; }, vf},
        {"b_root_move_removed", [](NominalBundle& b) { b.root_move.reset(); }, vf},
        {"b_root_move_swapped", [other_move](NominalBundle& b) { b.root_move = other_move; }, vf},
        {"b_root_move_null_string", [](NominalBundle& b) { b.root_move = "null"; }, vf},
        {"b_root_move_empty", [](NominalBundle& b) { b.root_move = ""; }, vf},
        {"c_ub_cert_body_replaced", [body_swap](NominalBundle& b) { body_swap(b, b.ub_proof); }, vf},
        {"c_lb_cert_body_replaced", [body_swap](NominalBundle& b) { body_swap(b, b.lb_proof); }, vf},
        {"c_strict_cert_body_replaced", [body_swap](NominalBundle& b) { body_swap(b, b.strict_proof); }, vf},
        {"d_interval_rewritten_shorter",
         [](NominalBundle& b) {
             b.nominal = b.nominal == Interval{1, 1} ? Interval{2, 2} : Interval{1, 1};
             b.status = nominal::classify_interval(b.nominal);
         },
         vf},
        {"d_interval_rewritten_longer",
         [](NominalBundle& b) {
             b.nominal = Interval{9, 9};
             b.status = IntervalStatus::CERTIFIED;
         },
         vf},
        {"d_lb_gt_ub",
         [](NominalBundle& b) {
             b.nominal = Interval{9, 1};
             b.status = IntervalStatus::CERTIFIED;
         },
         vf},
        {"d_status_inconsistent", [](NominalBundle& b) { b.status = IntervalStatus::GAP; }, vf},
        {"e_ub_sha_missing", [](NominalBundle& b) { b.ub_proof.reset(); }, vf},
        {"e_ub_sha_points_elsewhere", [](NominalBundle& b) { b.ub_proof = std::string(64, 'f'); }, vf},
        {"e_ub_sha_swapped_to_lb", [](NominalBundle& b) { b.ub_proof = b.lb_proof; }, vf},
        {"e_ub_sha_swapped_to_strict",
         [](NominalBundle& b) {
             if (b.ub_proof != b.strict_proof) b.ub_proof = b.strict_proof;
             else b.ub_proof = b.lb_proof;
         },
         vf},
        {"e_ub_cert_erased", [](NominalBundle& b) { if (b.ub_proof) b.proofs.erase(*b.ub_proof); }, vf},
        {"e_ub_sha_malformed_short",
         [](NominalBundle& b) {
             if (!b.ub_proof) return;
             const std::string cut = b.ub_proof->substr(0, 63);
             b.proofs[cut] = b.proofs[*b.ub_proof];
             b.ub_proof = cut;
         },
         vf},
    };
}

Oracle tampering(Oracle inner, std::string sfen, std::optional<std::string> m, std::function<void(NominalBundle&)> f) {
    return [inner, sfen, m, f](const std::string& s, const std::optional<std::string>& mv) {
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
        Pv node;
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
        for (const auto& mut : bundle_mutations(base.alt, other_sfen)) {
            const WalkResult w =
                walk(real_request(base.sfen, base.pv, 7, tampering(real, node_sfen, sakui, mut.apply)));
            check(no_finding_at(w, base.node) && has_unknown(w, base.node, mut.reason),
                  "RealTamper_vstar_" + base.name + "_" + mut.name, reasons(w));
        }
    }

    // Tampering a real variable_length_defence unrestricted bundle must reject the defect.
    {
        const char* VARLEN = "3p2k1p/3n4n/2G2PPP1/3G5/9/9/9/9/9 b LS 1";
        const Pv varlen_pv = {"L*3b", "3a2a", "S*2b"};
        const std::string qd_sfen = sfen_after(VARLEN, {"L*3b", "3a4a"});
        const std::string other_sfen = sfen_after(PROMO1, {});
        const std::vector<BundleMutation> vmuts = {
            {"a_root_sfen_swapped", [other_sfen](NominalBundle& b) { b.root_sfen = other_sfen; },
             UnknownReason::verification_failed},
            {"b_root_move_injected", [](NominalBundle& b) { b.root_move = "S*4b"; },
             UnknownReason::verification_failed},
            {"c_lb_cert_body_replaced",
             [](NominalBundle& b) { if (b.lb_proof && b.proofs.count(*b.lb_proof)) b.proofs[*b.lb_proof] += " "; },
             UnknownReason::verification_failed},
            {"e_ub_sha_missing", [](NominalBundle& b) { b.ub_proof.reset(); }, UnknownReason::verification_failed},
        };
        for (const auto& mut : vmuts) {
            const WalkResult w =
                walk(real_request(VARLEN, varlen_pv, 7, tampering(real, qd_sfen, std::nullopt, mut.apply)));
            check(!has_finding(w, FindingKind::variable_length_defence, {"L*3b"}, "3a4a") &&
                      has_unknown(w, {"L*3b", "3a4a"}, mut.reason),
                  "RealTamper_varlen_" + mut.name, reasons(w));
        }
    }

    // PHASE4_SPEC §7 改ざん: dropping or swapping a proof on a Complete position turns Complete into Unknown / verification_failed.
    {
        const char* COMP1 = "9/9/9/9/7lp/7pk/7P1/8G/8L b - 1";
        const std::string comp_sfen = sfen_after(COMP1, {});
        const WalkResult ctrl = walk(real_request(COMP1, {"1h1g"}, 5, real));
        check(ctrl.coverage_complete && judge_of(ctrl).status == Status::Complete, "RealTamper_complete_control");
        const std::vector<BundleMutation> cmuts = {
            {"drop_ub_proof", [](NominalBundle& b) { b.ub_proof.reset(); }, UnknownReason::verification_failed},
            {"drop_lb_proof", [](NominalBundle& b) { b.lb_proof.reset(); }, UnknownReason::verification_failed},
            {"corrupt_ub_body",
             [](NominalBundle& b) { if (b.ub_proof && b.proofs.count(*b.ub_proof)) b.proofs[*b.ub_proof] += " "; },
             UnknownReason::verification_failed},
            {"swap_ub_to_lb", [](NominalBundle& b) { b.ub_proof = b.lb_proof; }, UnknownReason::verification_failed},
        };
        for (const auto& mut : cmuts) {
            const WalkResult w =
                walk(real_request(COMP1, {"1h1g"}, 5, tampering(real, comp_sfen, std::string("1h1g"), mut.apply)));
            const Verdict v = judge_of(w);
            check(!w.coverage_complete && v.status == Status::Unknown && v.reason == mut.reason,
                  "RealTamper_complete_" + mut.name + "_becomes_Unknown", reasons(w));
        }
    }

    // Tampering real side-branch (π_d) bundles (both unrestricted q·d and restricted (q·d, π_d))
    // must prevent CompleteWithNotes and turn the verdict into Unknown / verification_failed.
    {
        const char* SB_SURP = "9/9/9/9/5lppp/5l1k1/5p1s1/6PP1/6NN1 b - 1";
        const Pv sb_pv = {"2h2g", "2f1f", "S*1g"};
        const std::string qd_sfen = sfen_after(SB_SURP, {"2h2g", "2f3f"});
        const std::vector<BundleMutation> sb_unrest_muts = {
            {"drop_ub_proof", [](NominalBundle& b) { b.ub_proof.reset(); }, UnknownReason::verification_failed},
            {"drop_lb_proof", [](NominalBundle& b) { b.lb_proof.reset(); }, UnknownReason::verification_failed},
            {"corrupt_ub_body",
             [](NominalBundle& b) { if (b.ub_proof && b.proofs.count(*b.ub_proof)) b.proofs[*b.ub_proof] += " "; },
             UnknownReason::verification_failed},
            {"inject_root_move", [](NominalBundle& b) { b.root_move = "S*3g"; }, UnknownReason::verification_failed},
        };
        for (const auto& mut : sb_unrest_muts) {
            const WalkResult w =
                walk(real_request(SB_SURP, sb_pv, 7, tampering(real, qd_sfen, std::nullopt, mut.apply)));
            const Verdict vn = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::note,
                                     w.two_kings, w.coverage);
            check(!w.coverage_complete && vn.status == Status::Unknown && vn.reason == mut.reason &&
                      has_unknown(w, {"2h2g", "2f3f"}, mut.reason),
                  "RealTamper_side_branch_unrestricted_" + mut.name, reasons(w));
        }
        const std::vector<BundleMutation> sb_rest_muts = {
            {"drop_ub_proof", [](NominalBundle& b) { b.ub_proof.reset(); }, UnknownReason::verification_failed},
            {"drop_lb_proof", [](NominalBundle& b) { b.lb_proof.reset(); }, UnknownReason::verification_failed},
            {"corrupt_ub_body",
             [](NominalBundle& b) { if (b.ub_proof && b.proofs.count(*b.ub_proof)) b.proofs[*b.ub_proof] += " "; },
             UnknownReason::verification_failed},
        };
        for (const auto& mut : sb_rest_muts) {
            const WalkResult w =
                walk(real_request(SB_SURP, sb_pv, 7, tampering(real, qd_sfen, std::string("S*3g"), mut.apply)));
            const Verdict vn = judge(w.findings, w.unknown_branches, w.coverage_complete, SurplusPolicy::note,
                                     w.two_kings, w.coverage);
            check(!w.coverage_complete && vn.status == Status::Unknown && vn.reason == mut.reason &&
                      has_unknown(w, {"2h2g", "2f3f"}, mut.reason),
                  "RealTamper_side_branch_restricted_" + mut.name, reasons(w));
        }
    }

    // Tampering real mudaai 3-ply Complete bundle must turn Complete into Unknown / verification_failed.
    {
        const char* MUDAAI3_COMP = "9/9/5nppp/5plkl/5l2P/5gB1R/6P1L/9/9 b - 1";
        const Pv m3_pv = {"1f2f", "2d3e", "2f2e"};
        const std::string root_sfen = sfen_after(MUDAAI3_COMP, {});
        const WalkResult w = walk(real_request(
            MUDAAI3_COMP, m3_pv, 7,
            tampering(real, root_sfen, std::string("1f2f"), [](NominalBundle& b) {
                if (b.ub_proof && b.proofs.count(*b.ub_proof)) b.proofs[*b.ub_proof] += " ";
            })));
        const Verdict v = judge_of(w);
        check(!w.coverage_complete && v.status == Status::Unknown && v.reason == UnknownReason::verification_failed,
              "RealTamper_mudaai_3ply_complete_becomes_Unknown", reasons(w));
    }
}

void final_mudaai_tests() {
    nominal::NominalBudget budget;
    budget.max_value = 9;
    const Oracle real = make_nominal_oracle(Ruleset::core_v1(), Color::BLACK, budget);

    // 1. DROP_MUDAAI with 1-ply final-move mudaai PV ("5c1c+"): D_nominal=2, Complete (with promotion_equivalent 5c1c).
    const char* DROP_MUDAAI = "8k/6S2/4R4/6NN1/9/9/9/9/9 b - 1";
    {
        const WalkResult w = walk(real_request(DROP_MUDAAI, {"5c1c+"}, 7));
        const Verdict v = judge_of(w);
        check(w.error.empty() && w.coverage_complete && v.status == Status::Complete &&
                  w.coverage.attacker_nodes == 1 && w.coverage.defender_nodes == 0 &&
                  w.unknown_branches.empty() &&
                  has_finding(w, FindingKind::promotion_equivalent, {}, "5c1c") &&
                  w.findings.size() == 1,
              "FinalMudaai_DROP_MUDAAI_5c1c_Complete", reasons(w));
    }

    // 2. Counterexample: DROP_MUDAAI with non-terminal 1-ply PV ("5c5a+", D_nominal=5) must fail-closed (Unknown/nominal_gap).
    {
        const WalkResult w = walk(real_request(DROP_MUDAAI, {"5c5a+"}, 7));
        const Verdict v = judge_of(w);
        check(!w.coverage_complete && v.status == Status::Unknown && v.reason == UnknownReason::nominal_gap &&
                  has_unknown(w, {}, UnknownReason::nominal_gap),
              "FinalMudaai_counterexample_nonterminal_5c5a_Unknown", reasons(w));
    }

    // 3. Counterexample: VALID_INTERPOSITION with truncated 1-ply PV ("5c1c+", valid interposition P*1b is NO)
    // must fail-closed (Unknown/nominal_gap), never false Complete.
    {
        const char* VALID_INTER = "8k/4p1S2/4R4/6NN1/l8/llnn5/gggg5/sssl5/rbb6 b 16P 1";
        const WalkResult w = walk(real_request(VALID_INTER, {"5c1c+"}, 7));
        const Verdict v = judge_of(w);
        check(!w.coverage_complete && v.status == Status::Unknown && v.reason == UnknownReason::nominal_gap &&
                  has_unknown(w, {}, UnknownReason::nominal_gap),
              "FinalMudaai_counterexample_valid_interposition_Unknown", reasons(w));
    }

    // 4. Competing immediate mate (D_nominal=1) vs final-move mudaai (D_nominal=2) -> shorter_yozume + surplus.
    {
        const char* DROP_MUDAAI_G = "8k/6S2/4R4/6NN1/9/9/9/9/9 b G 1";
        const WalkResult w = walk(real_request(DROP_MUDAAI_G, {"5c1c+"}, 7));
        const Verdict v = judge_of(w);
        check(w.error.empty() && w.coverage_complete && v.status == Status::Incomplete &&
                  w.coverage.attacker_nodes == 1 && w.unknown_branches.empty() &&
                  has_finding(w, FindingKind::shorter_yozume, {}, "G*2b") &&
                  has_finding(w, FindingKind::surplus, {}, "5c1c+") &&
                  has_finding(w, FindingKind::promotion_equivalent, {}, "5c1c"),
              "FinalMudaai_competing_immediate_mate_shorter_yozume_and_surplus", reasons(w));
    }

    // 5. Consecutive mudaai terminal (z047 ply-7 and ply-5): 5g4e has 2 consecutive mudaai (D_nominal=3, strict=5).
    {
        const char* Z047 = "9/9/3p2+P2/5l3/4+p1s2/2B1k4/2S3+R2/2p6/9 b RNb4g2s3n3l14p 1";
        const std::string z047_ply7 = sfen_after(Z047, {"R*5i", "5f4e", "N*5g", "4e5f", "7f6g", "5f6g"});
        const WalkResult w7 = walk(real_request(z047_ply7.c_str(), {"5g4e"}, 9));
        check(w7.error.empty() && w7.coverage.attacker_nodes == 1 && w7.coverage.defender_nodes == 0 &&
                  !has_unknown(w7, {}, UnknownReason::nominal_gap),
              "FinalMudaai_z047_ply7_consecutive_mudaai_accepted", reasons(w7));

        const std::string z047_ply5 = sfen_after(Z047, {"R*5i", "5f4e", "N*5g", "4e5f"});
        WalkRequest req5 = real_request(z047_ply5.c_str(), {"7f6g", "5f6g", "5g4e"}, 9);
        req5.budget.max_time_ms = 2000.0;
        const WalkResult w5 = walk(req5);
        check(w5.error.empty() && w5.coverage.attacker_nodes >= 2 && w5.coverage.defender_nodes >= 1 &&
                  !has_unknown(w5, {}, UnknownReason::nominal_gap) &&
                  !has_unknown(w5, {"7f6g", "5f6g"}, UnknownReason::nominal_gap),
              "FinalMudaai_z047_ply5_spine_rem_unified", reasons(w5));
    }

    // 6. Counterexample: tampering PairRecord on DROP_MUDAAI ("5c1c+") to UNKNOWN or removing it must fail-closed.
    {
        const std::string root_sfen = sfen_after(DROP_MUDAAI, {});
        const WalkResult w_drop = walk(real_request(
            DROP_MUDAAI, {"5c1c+"}, 7,
            tampering(real, root_sfen, std::string("5c1c+"), [](NominalBundle& b) {
                if (!b.records.empty()) b.records.pop_back();
            })));
        const Verdict v_drop = judge_of(w_drop);
        check(!w_drop.coverage_complete && v_drop.status == Status::Unknown,
              "FinalMudaai_counterexample_missing_pair_record_Unknown", reasons(w_drop));

        const WalkResult w_unk = walk(real_request(
            DROP_MUDAAI, {"5c1c+"}, 7,
            tampering(real, root_sfen, std::string("5c1c+"), [](NominalBundle& b) {
                if (!b.records.empty()) b.records[0].verdict = nominal::PairVerdict::UNKNOWN;
            })));
        const Verdict v_unk = judge_of(w_unk);
        check(!w_unk.coverage_complete && v_unk.status == Status::Unknown,
              "FinalMudaai_counterexample_unknown_pair_record_Unknown", reasons(w_unk));
    }
}

void whole_walk_deadline_tests() {
    const char* DROP_MUDAAI = "8k/6S2/4R4/6NN1/9/9/9/9/9 b - 1";
    // 1. external_stop set before walk: 0 oracle calls, Unknown / budget_exhausted.
    {
        std::atomic<bool> stop{true};
        size_t calls = 0;
        WalkRequest req = real_request(DROP_MUDAAI, {"5c1c+"}, 7, [&](const std::string&, const std::optional<std::string>&) {
            ++calls;
            return OracleAnswer{};
        });
        req.budget.external_stop = &stop;
        const WalkResult w = walk(req);
        const Verdict v = judge_of(w);
        check(calls == 0 && !w.coverage_complete && v.status == Status::Unknown &&
                  v.reason == UnknownReason::budget_exhausted,
              "WholeWalkDeadline_external_stop_zero_calls", reasons(w));
    }

    // 2. Whole-walk max_time_ms cuts off subsequent oracle queries once elapsed.
    {
        nominal::NominalBudget b;
        b.max_value = 7;
        const Oracle real = make_nominal_oracle(Ruleset::core_v1(), Color::BLACK, b);
        size_t calls = 0;
        WalkRequest req = real_request(DROP_MUDAAI, {"5c1c+"}, 7, [&](const std::string& sfen, const std::optional<std::string>& m) {
            ++calls;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            return real(sfen, m);
        });
        req.budget.max_time_ms = 25.0;
        const WalkResult w = walk(req);
        const Verdict v = judge_of(w);
        // DROP_MUDAAI has 7 legal checks (1 main + 6 alternatives); whole-walk 25ms must stop well before all 7.
        check(calls >= 1 && calls < 4 && !w.coverage_complete && v.status == Status::Unknown &&
                  v.reason == UnknownReason::budget_exhausted,
              "WholeWalkDeadline_cuts_off_across_queries", "calls=" + std::to_string(calls) + " " + reasons(w));
    }
}

}  // namespace

int main() {
    stub_logic_tests();
    stub_defender_tests();
    stub_surplus_tests();
    view_tests();
    stub_acceptance_tests();
    input_tests();
    real_tests();
    real_tamper_tests();
    final_mudaai_tests();
    whole_walk_deadline_tests();
    std::cout << "Summary: PASS=" << g_pass << " FAIL=" << g_fail << "\n";
    kagero_test::print_summary("test_phase4b", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
