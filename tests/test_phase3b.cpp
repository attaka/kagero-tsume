// Phase 3-2: candidate-B pair classification, the D_nominal interval, kagero.bundle.v1 and its
// verifier (PHASE3_SPEC.md §2.2, §3, §5, §6). Abstract games and synthetic positions only.
#include "proof/extractor_lb.hpp"
#include "proof/extractor_mate.hpp"
#include "proof/nominal.hpp"
#include "proof/sha256.hpp"
#include "proof/verifier.hpp"

#include "test_assert.hpp"
#include <atomic>
#include <iostream>
#include <string>
#include <vector>

using namespace kagero::proof;
using namespace kagero::proof::nominal;

// GCC defines __SANITIZE_*__; clang reports sanitizers through __has_feature.
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define KAGERO_TEST_SANITIZED 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
#define KAGERO_TEST_SANITIZED 1
#endif
#endif

namespace {

#ifdef KAGERO_TEST_SANITIZED
constexpr bool kSanitized = true;
#else
constexpr bool kSanitized = false;
#endif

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

std::string ivs(const Interval& iv) {
    return "[" + (iv.lb ? std::to_string(*iv.lb) : std::string("-")) + "," +
           (iv.ub ? std::to_string(*iv.ub) : std::string("-")) + "]";
}

// ---------- abstract games ----------

WeightedGameNode node(NodeId id, DagNodeKind kind, std::vector<NodeId> children, bool path_dep = false) {
    WeightedGameNode n;
    n.id = id;
    n.kind = kind;
    n.path_dependent = path_dep;
    for (NodeId c : children) n.edges.push_back({"m" + std::to_string(c), c, 1});
    return n;
}

constexpr auto MATED = DagNodeKind::MATED;
constexpr auto OR = DagNodeKind::ATTACK_OR;
constexpr auto AND = DagNodeKind::DEFEND_AND;

void abstract_tests() {
    // simGame (RT §4.3): two interpositions, each capture mates. Each pair alone preserves 2;
    // contracting both gives 1.
    {
        WeightedGameGraph g;
        g.root = 0;
        g.nodes = {node(0, AND, {1, 2}), node(1, OR, {3}), node(2, OR, {3}), node(3, MATED, {})};
        auto r = evaluate_abstract(g, {{0, 0, 0}, {0, 1, 0}});
        check(r.ok && r.strict == 2 && r.pairs.size() == 2 && r.pairs[0].verdict == PairVerdict::YES &&
                  r.pairs[1].verdict == PairVerdict::YES && r.nominal == Interval{1, 1} &&
                  r.status == IntervalStatus::CERTIFIED,
              "Abstract_simGame_both_yes_nominal_1_certified", ivs(r.nominal));
    }
    // Lone interposition with two captures: c1 mates at once (unique best, NO); c2 is slower (YES).
    {
        WeightedGameGraph g;
        g.root = 0;
        g.nodes = {node(0, AND, {1}), node(1, OR, {2, 3}), node(2, MATED, {}), node(3, AND, {4}),
                   node(4, OR, {2})};
        auto r = evaluate_abstract(g, {{0, 0, 0}, {0, 0, 1}});
        const bool ok = r.ok && r.pairs[0].verdict == PairVerdict::NO && r.pairs[1].verdict == PairVerdict::YES;
        check(ok && interposition_verdict({r.pairs[0].verdict, r.pairs[1].verdict}) == PairVerdict::YES,
              "Abstract_one_capture_yes_makes_mudaai");
        check(ok && r.nominal == Interval{2, 2} && r.strict == 2, "Abstract_slow_capture_zero_keeps_value",
              ivs(r.nominal));
    }
    // Lone interposition, every capture mates at once: all NO -> valid interposition.
    {
        WeightedGameGraph g;
        g.root = 0;
        g.nodes = {node(0, AND, {1}), node(1, OR, {2, 2}), node(2, MATED, {})};
        auto r = evaluate_abstract(g, {{0, 0, 0}, {0, 0, 1}});
        check(r.ok && interposition_verdict({r.pairs[0].verdict, r.pairs[1].verdict}) == PairVerdict::NO &&
                  r.nominal == Interval{2, 2},
              "Abstract_all_captures_no_valid_interposition");
    }
    check(interposition_verdict({PairVerdict::UNKNOWN, PairVerdict::NO}) == PairVerdict::UNKNOWN &&
              interposition_verdict({}) == PairVerdict::NO,
          "Abstract_unknown_and_no_gives_unknown");
    // V_∅(P) = ∞: the capture leads to a position without checks.
    {
        WeightedGameGraph g;
        g.root = 0;
        g.nodes = {node(0, AND, {1}), node(1, OR, {2}), node(2, OR, {})};
        auto r = evaluate_abstract(g, {{0, 0, 0}});
        check(r.ok && r.strict == INF && r.pairs[0].verdict == PairVerdict::NO, "Abstract_infinite_value_is_no");
    }
    // Unknown pair (path dependent) whose zeroing cannot matter: interval still certified.
    {
        WeightedGameGraph g;
        g.root = 0;
        // root AND: king move -> value 3 chain; interposition -> Q (path dependent) -> capture mates.
        g.nodes = {node(0, AND, {1, 4}), node(1, OR, {2}), node(2, AND, {3}), node(3, OR, {5}),
                   node(4, OR, {5}, true), node(5, MATED, {})};
        auto r = evaluate_abstract(g, {{0, 1, 0}});
        check(r.ok && r.pairs[0].verdict == PairVerdict::UNKNOWN && r.pairs[0].reason == Reason::PATH_DEPENDENT &&
                  r.nominal == Interval{4, 4} && r.status == IntervalStatus::CERTIFIED,
              "Abstract_unknown_pair_certified_when_bounds_meet", ivs(r.nominal));
    }
    // Unknown pair on the critical branch: GAP.
    {
        WeightedGameGraph g;
        g.root = 0;
        g.nodes = {node(0, AND, {1}), node(1, OR, {2}, true), node(2, MATED, {})};
        auto r = evaluate_abstract(g, {{0, 0, 0}});
        check(r.ok && r.nominal == Interval{1, 2} && r.status == IntervalStatus::GAP, "Abstract_unknown_pair_gap",
              ivs(r.nominal));
    }
    // Malformed: cycle.
    {
        WeightedGameGraph g;
        g.root = 0;
        g.nodes = {node(0, AND, {1}), node(1, OR, {0})};
        check(!evaluate_abstract(g, {}).ok, "Abstract_cycle_rejected");
    }
}

// ---------- synthetic positions ----------

// (a) 5c1c+ forces a drop at 1b (2a: silver 3b, 2b: knight 3d); 1c1b or 2d1b+ capture with mate.
// Every drop type is available, so each pair is preserving: D_strict 3, D_nominal 2.
const char* DROP_MUDAAI = "8k/6S2/4R4/6NN1/9/9/9/9/9 b - 1";
// (b) Same, but the defender's hand is a single pawn (other pieces parked at 6f-9i, a white pawn on
// 5b stops 5c5a): the lone interposition's capture is the unique best reply -> NO, D_nominal 3.
const char* VALID_INTERPOSITION = "8k/4p1S2/4R4/6NN1/l8/llnn5/gggg5/sssl5/rbb6 b 16P 1";
// (c) A white rook on 2b can interpose 2b1b (moving interposition); 1c2b is a better reply to every
// interposition, so all pairs preserve the value: D_nominal = D_strict = 3.
const char* MOVING_INTERPOSITION = "8k/6Sr1/4R4/6NN1/9/9/9/9/9 b - 1";
// (d) The defender's hand is one gold: after 5c1c+ G*1b, the capture 1c1b is answered by 1a1b and
// the captured gold mates (G*2c, 2c2b): finite after c only in the actual position.
const char* CAPTURED_PIECE_REUSED = "8k/4p1S2/4R4/6N2/l8/llnnn4/ggg6/sssl5/rbb6 b 17P 1";

NominalResult evaluate(const char* sfen, NominalBudget budget = NominalBudget{}) {
    NominalRequest req;
    req.root_sfen = sfen;
    req.budget = budget;
    return NominalEvaluator::evaluate(req);
}

const PairRecord* find_record(const NominalBundle& b, const std::string& a, const std::string& c) {
    for (const auto& r : b.records) {
        if (r.interposition == a && r.capture == c) return &r;
    }
    return nullptr;
}

bool verifies(const NominalBundle& b) { return verify_bundle(b).overall.status == VerificationStatus::VALID; }

std::string summary(const NominalResult& r) {
    const auto& b = r.bundle;
    return "strict=" + (b.strict_ub ? std::to_string(*b.strict_ub) : std::string("-")) + " nominal=" + ivs(b.nominal) +
           " " + to_string(b.status) + " y/n/u=" + std::to_string(r.pairs_yes) + "/" + std::to_string(r.pairs_no) +
           "/" + std::to_string(r.pairs_unknown);
}

void replace_proof(NominalBundle& b, const ProofCertificate& c, std::string& ref) {
    auto json = ProofStore::certificate_to_json(c);
    KAGERO_TEST_REQUIRE(json.has_value());
    ref = sha256_hex(*json);
    b.proofs[ref] = *json;
}

ProofCertificate cert_of(const NominalBundle& b, const std::string& h) {
    ProofCertificate c;
    auto pr = parse_certificate_json(b.proofs.at(h), c);
    KAGERO_TEST_REQUIRE(pr.status == VerificationStatus::VALID);
    return c;
}

void restricted_pair_lower_bound_test() {
    NominalRequest req;
    req.root_sfen = VALID_INTERPOSITION;
    req.root_move = "5c1c+";
    const auto valid = NominalEvaluator::evaluate(req).bundle;
    const auto checked = verify_bundle(valid);
    check(checked.overall.status == VerificationStatus::VALID &&
              checked.status == IntervalStatus::CERTIFIED && checked.nominal == Interval{3, 3},
          "Restricted_pair_lb_valid_nominal_3", checked.overall.message);

    const PairRecord* original = find_record(valid, "P*1b", "1c1b");
    KAGERO_TEST_REQUIRE(original && original->verdict == PairVerdict::NO);
    NominalBundle forged = valid;
    forged.proofs.clear();
    forged.proofs.emplace(valid.strict_proof, valid.proofs.at(valid.strict_proof));
    forged.records = {*original};
    auto& record = forged.records.front();
    const PriceSpec zero{PriceMode::ZERO_SET, {{record.parent_sfen, record.interposition, record.capture}}};
    for (const auto& ref : record.proofs.base_ub) {
        forged.proofs.emplace(ref.proof, valid.proofs.at(ref.proof));
    }
    record.verdict = PairVerdict::YES;
    record.v_base = record.v_pair = Interval{2, 2};
    record.proofs.pair_ub.clear();
    record.proofs.base_lb.reset();

    MateExtractionRequest mate;
    mate.initial_sfen = record.parent_sfen;
    mate.initial_history_moves = {record.interposition};
    mate.root_move = record.capture;
    const auto capture = MateDagExtractor::extract(mate);
    KAGERO_TEST_REQUIRE(capture.cert.has_value());
    replace_proof(forged, *capture.cert, record.proofs.after_capture.emplace());

    LowerBoundExtractionRequest lower;
    lower.initial_sfen = record.parent_sfen;
    lower.initial_history_moves = {record.interposition};
    lower.price = zero;
    // The free capture beats this bound unless the proof excludes it.
    lower.bound_plies = 0;
    KAGERO_TEST_REQUIRE(!LowerBoundDagExtractor::extract(lower).cert.has_value());
    lower.root_move = "2d1b+";
    const auto restricted = LowerBoundDagExtractor::extract(lower);
    KAGERO_TEST_REQUIRE(restricted.cert.has_value());
    check(IndependentVerifier::verify(*restricted.cert).status == VerificationStatus::VALID,
          "Restricted_pair_lb_valid_under_its_own_header");
    replace_proof(forged, *restricted.cert, record.proofs.pair_lb.emplace());

    mate.initial_sfen = req.root_sfen;
    mate.initial_history_moves.clear();
    mate.root_move = req.root_move;
    mate.price = zero;
    mate.budget.max_depth = 2;
    const auto upper = MateDagExtractor::extract(mate);
    KAGERO_TEST_REQUIRE(upper.cert.has_value());
    replace_proof(forged, *upper.cert, forged.ub_proof.emplace());

    lower.initial_sfen = req.root_sfen;
    lower.initial_history_moves.clear();
    lower.root_move = req.root_move;
    lower.price = {PriceMode::ONE_SET, {}};
    lower.bound_plies = 1;
    const auto root_lower = LowerBoundDagExtractor::extract(lower);
    KAGERO_TEST_REQUIRE(root_lower.cert.has_value());
    replace_proof(forged, *root_lower.cert, forged.lb_proof.emplace());

    forged.nominal = Interval{2, 2};
    const auto rejected = verify_bundle(forged);
    check(rejected.overall.status == VerificationStatus::INVALID &&
              rejected.overall.message.find("pair lower-bound proof restricts root_move") != std::string::npos,
          "Restricted_pair_lb_rejects_forged_nominal_2",
          rejected.overall.status == VerificationStatus::VALID
              ? "accepted " + ivs(rejected.nominal)
              : rejected.overall.message);
}

void position_tests() {
    check(sha256_hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" &&
              sha256_hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
          "Sha256_known_vectors");

    // (a) drop mudaai.
    const NominalResult a = evaluate(DROP_MUDAAI);
    check(a.bundle.strict_ub == 3u && a.bundle.nominal == Interval{2, 2} &&
              a.bundle.status == IntervalStatus::CERTIFIED && a.bundle.reason == Reason::NONE &&
              a.pairs_yes == 14 && a.pairs_no == 0 && a.pairs_unknown == 0,
          "Pos_drop_mudaai_nominal_2_certified", summary(a));
    {
        const PairRecord* r = find_record(a.bundle, "P*1b", "1c1b");
        check(r && r->verdict == PairVerdict::YES && r->v_base == Interval{2, 2} && r->v_pair == Interval{2, 2} &&
                  r->proofs.base_ub.size() == 7 && r->proofs.after_capture && r->proofs.pair_lb,
              "Pos_drop_mudaai_record_evidence");
    }
    check(verifies(a.bundle), "Bundle_drop_mudaai_verifies");
    {
        const std::string json = bundle_to_json(a.bundle);
        NominalBundle back;
        auto pr = parse_bundle_json(json, back);
        check(pr.status == VerificationStatus::VALID && bundle_to_json(back) == json && verifies(back),
              "Bundle_json_round_trip");
    }

    // (b) valid interposition.
    const NominalResult b = evaluate(VALID_INTERPOSITION);
    check(b.bundle.strict_ub == 3u && b.bundle.nominal == Interval{3, 3} &&
              b.bundle.status == IntervalStatus::CERTIFIED && b.pairs_yes == 0 && b.pairs_no >= 2 &&
              b.pairs_unknown == 0,
          "Pos_valid_interposition_nominal_equals_strict", summary(b));
    {
        const PairRecord* r1 = find_record(b.bundle, "P*1b", "1c1b");
        const PairRecord* r2 = find_record(b.bundle, "P*1b", "2d1b+");
        check(r1 && r2 && interposition_verdict({r1->verdict, r2->verdict}) == PairVerdict::NO &&
                  r1->v_base == Interval{2, 2} && r1->v_pair == Interval{std::nullopt, 1} && r1->proofs.base_lb,
              "Pos_valid_interposition_records_no");
    }
    check(verifies(b.bundle), "Bundle_valid_interposition_verifies");

    {
        NominalRequest req;
        req.root_sfen = DROP_MUDAAI;
        req.strict_cert = cert_of(b.bundle, b.bundle.strict_proof);
        const auto wrong = NominalEvaluator::evaluate(req);
        check(wrong.bundle.nominal == a.bundle.nominal && verifies(wrong.bundle),
              "Strict_cert_wrong_root_reextracts", summary(wrong));
        req.strict_cert = cert_of(a.bundle, a.bundle.strict_proof);
        const auto right = NominalEvaluator::evaluate(req);
        check(right.bundle.nominal == a.bundle.nominal && verifies(right.bundle),
              "Strict_cert_matching_root_preserved", summary(right));
        req.budget.max_extractions = 0;
        const auto reused = NominalEvaluator::evaluate(req);
        check(reused.bundle.strict_ub == a.bundle.strict_ub &&
              reused.bundle.strict_proof == a.bundle.strict_proof && reused.extractions == 0,
              "Strict_cert_reused_without_extraction", summary(reused));
    }

    // (c) moving interposition.
    const NominalResult c = evaluate(MOVING_INTERPOSITION);
    {
        const PairRecord* r = find_record(c.bundle, "2b1b", "1c1b");
        check(r && r->verdict == PairVerdict::YES && c.bundle.nominal == Interval{3, 3} &&
                  c.bundle.status == IntervalStatus::CERTIFIED && verifies(c.bundle),
              "Pos_moving_interposition_mudaai", summary(c));
    }

    // (d) captured piece reused: evaluated in the actual position (the gold is in the attacker's hand).
    const NominalResult d = evaluate(CAPTURED_PIECE_REUSED);
    {
        const PairRecord* r = find_record(d.bundle, "G*1b", "1c1b");
        bool drops_gold = false;
        if (r && r->proofs.after_capture) {
            const ProofCertificate ac = cert_of(d.bundle, *r->proofs.after_capture);
            for (const auto& n : ac.dag.nodes) {
                for (const auto& e : n.edges) drops_gold = drops_gold || e.move.rfind("G*", 0) == 0;
            }
        }
        check(r && r->verdict == PairVerdict::YES && drops_gold && d.bundle.status == IntervalStatus::CERTIFIED &&
                  verifies(d.bundle),
              "Pos_captured_piece_reused_actual_position", summary(d));
    }

    // Priced mate extraction: V_Y(root) = 2 with every pair of (a) at cost 0, nothing within 1.
    {
        std::vector<PricePair> ys;
        for (const auto& r : a.bundle.records) ys.push_back({r.parent_sfen, r.interposition, r.capture});
        MateExtractionRequest mr;
        mr.initial_sfen = DROP_MUDAAI;
        mr.price = PriceSpec{PriceMode::ZERO_SET, ys};
        mr.budget.max_depth = 2;
        auto ok2 = MateDagExtractor::extract(mr);
        auto v = ok2.cert ? IndependentVerifier::verify(*ok2.cert) : VerificationResult{};
        mr.budget.max_depth = 1;
        auto no1 = MateDagExtractor::extract(mr);
        check(ok2.status == ExtractionStatus::EXTRACTED && ok2.cert->header.format_version == CERT_FORMAT_V2 &&
                  v.status == VerificationStatus::VALID && v.proven_upper_bound == 2 &&
                  no1.status == ExtractionStatus::FAILED,
              "Priced_mate_extraction_minimal_cost");
        MateExtractionRequest rr;
        rr.initial_sfen = DROP_MUDAAI;
        rr.root_move = "5c5a";
        auto f = MateDagExtractor::extract(rr);
        check(f.cert && f.cert->dag.nodes[f.cert->dag.root].edges.size() == 1 &&
                  f.cert->dag.nodes[f.cert->dag.root].edges[0].move == "5c5a" &&
                  IndependentVerifier::verify(*f.cert).status == VerificationStatus::VALID,
              "Mate_extraction_root_move_forced");
    }

    // Budgets: partial results stay sound and say why.
    {
        NominalBudget nb;
        nb.max_extractions = 3;
        const NominalResult p = evaluate(DROP_MUDAAI, nb);
        check(p.bundle.status != IntervalStatus::CERTIFIED && p.bundle.reason == Reason::NOMINAL_BUDGET_EXHAUSTED &&
                  verifies(p.bundle),
              "Budget_extractions_degrade_soundly", summary(p));
        // §6.2 requires an explicit GAP or UNKNOWN, not merely any non-certified state.
        NominalBudget empty_budget;
        empty_budget.max_extractions = 0;
        const NominalResult exhausted = evaluate(DROP_MUDAAI, empty_budget);
        check((exhausted.bundle.status == IntervalStatus::GAP ||
               exhausted.bundle.status == IntervalStatus::UNKNOWN) &&
                  exhausted.bundle.reason == Reason::NOMINAL_BUDGET_EXHAUSTED && verifies(exhausted.bundle),
              "Acceptance_budget_nominal_gap_or_unknown", summary(exhausted));
        std::atomic<bool> stop{true};
        NominalBudget sb;
        sb.external_stop = &stop;
        const NominalResult s = evaluate(DROP_MUDAAI, sb);
        check(s.bundle.status == IntervalStatus::UNKNOWN && s.bundle.reason == Reason::EXTERNAL_STOP &&
                  verifies(s.bundle),
              "Budget_external_stop_unknown", summary(s));
        NominalBudget pb;
        pb.max_pairs = 0;
        const NominalResult q = evaluate(DROP_MUDAAI, pb);
        check(q.pairs_unknown == q.bundle.records.size() && q.pairs_yes == 0 &&
                  q.bundle.nominal.ub == 3u && q.bundle.status != IntervalStatus::CERTIFIED && verifies(q.bundle),
              "Budget_unclassified_pairs_keep_strict_ub", summary(q));
    }

    // ---------- bundle mutants (§6.3) ----------
    auto mutant = [&](const NominalBundle& base, const std::function<void(NominalBundle&)>& f) {
        NominalBundle m = base;
        f(m);
        return verify_bundle(m).overall.status;
    };
    const NominalResult unknown = [] {
        NominalBudget budget;
        budget.max_pairs = 0;
        return evaluate(DROP_MUDAAI, budget);
    }();
    check(unknown.pairs_unknown > 0 && verifies(unknown.bundle), "Bundle_unknown_pair_valid");
    check(mutant(unknown.bundle, [](NominalBundle& m) {
              KAGERO_TEST_REQUIRE(!m.records.empty());
              m.records[0].reason = Reason::NONE;
          }) == VerificationStatus::INVALID, "Mutant_unknown_pair_missing_reason");
    check(mutant(unknown.bundle, [](NominalBundle& m) {
              KAGERO_TEST_REQUIRE(!m.records.empty());
              m.records[0].proofs.after_capture = "0000000000000000000000000000000000000000000000000000000000000000";
          }) == VerificationStatus::INVALID, "Mutant_unknown_pair_dangling_proof");
    check(mutant(a.bundle, [](NominalBundle& m) { m.proofs.begin()->second += " "; }) == VerificationStatus::INVALID,
          "Mutant_proof_hash_mismatch");
    check(mutant(a.bundle, [](NominalBundle& m) {
              const std::string broken = "{}";
              m.proofs[sha256_hex(broken)] = broken;
          }) == VerificationStatus::INVALID, "Mutant_unused_hashed_broken_proof");
    check(mutant(a.bundle, [](NominalBundle& m) {
              for (auto& r : m.records) if (r.verdict == PairVerdict::YES) r.proofs.base_lb = m.strict_proof;
          }) == VerificationStatus::INVALID, "Mutant_yes_unused_base_lb");
    check(mutant(a.bundle, [](NominalBundle& m) {
              for (auto& r : m.records) if (r.verdict == PairVerdict::YES) r.proofs.pair_ub = r.proofs.base_ub;
          }) == VerificationStatus::INVALID, "Mutant_yes_unused_pair_ub");
    check(mutant(b.bundle, [](NominalBundle& m) {
              for (auto& r : m.records) if (r.verdict == PairVerdict::NO) r.proofs.after_capture = m.strict_proof;
          }) == VerificationStatus::INVALID, "Mutant_no_unused_after_capture");
    check(mutant(b.bundle, [](NominalBundle& m) {
              for (auto& r : m.records) if (r.verdict == PairVerdict::NO) r.proofs.pair_lb = m.strict_proof;
          }) == VerificationStatus::INVALID, "Mutant_no_unused_pair_lb");
    check(mutant(b.bundle, [](NominalBundle& m) {
              for (auto& r : m.records) {
                  if (r.verdict == PairVerdict::NO) {
                      r.verdict = PairVerdict::YES;
                      break;
                  }
              }
          }) == VerificationStatus::INVALID,
          "Mutant_forged_verdict");
    check(mutant(a.bundle, [](NominalBundle& m) {
              for (auto& r : m.records) {
                  if (r.verdict == PairVerdict::YES) {
                      r.verdict = PairVerdict::NO;
                      break;
                  }
              }
          }) == VerificationStatus::INVALID,
          "Mutant_forged_no_record");
    // UB whose 0-cost edges reference NO pairs (local exhaustiveness).
    check(mutant(b.bundle, [&](NominalBundle& m) {
              ProofCertificate s = cert_of(m, m.strict_proof);
              s.header.price.mode = PriceMode::ZERO_SET;
              for (const auto& r : m.records) s.header.price.pairs.push_back({r.parent_sfen, r.interposition, r.capture});
              KAGERO_TEST_REQUIRE(pricing::assign_edge_costs(s).status == VerificationStatus::VALID);
              std::string h;
              replace_proof(m, s, h);
              m.ub_proof = h;
              m.nominal.ub = 2;
          }) == VerificationStatus::INVALID,
          "Mutant_ub_zero_edge_not_yes");
    // YES lower bound replaced by the lower bound of another pair.
    check(mutant(a.bundle, [](NominalBundle& m) {
              std::swap(m.records[0].proofs.pair_lb, m.records[2].proofs.pair_lb);
          }) == VerificationStatus::INVALID,
          "Mutant_yes_lower_bound_of_other_pair");
    // YES lower bound replaced by an unpriced (weaker-claim) certificate.
    check(mutant(a.bundle, [&](NominalBundle& m) {
              PairRecord& r = m.records[0];
              LowerBoundExtractionRequest lr;
              lr.initial_sfen = r.parent_sfen;
              lr.initial_history_moves = {r.interposition};
              lr.bound_plies = 0;
              auto ext = LowerBoundDagExtractor::extract(lr);
              KAGERO_TEST_REQUIRE(ext.cert.has_value());
              std::string h;
              replace_proof(m, *ext.cert, h);
              r.proofs.pair_lb = h;
          }) == VerificationStatus::INVALID,
          "Mutant_yes_lower_bound_unpriced");
    // NO whose lower bound points at a certificate of the wrong kind, or whose claimed value is inflated.
    check(mutant(b.bundle, [](NominalBundle& m) {
              for (auto& r : m.records) {
                  if (r.verdict == PairVerdict::NO) {
                      r.proofs.base_lb = m.strict_proof;
                      break;
                  }
              }
          }) == VerificationStatus::INVALID,
          "Mutant_no_lower_bound_wrong_proof");
    check(mutant(b.bundle, [](NominalBundle& m) {
              for (auto& r : m.records) {
                  if (r.verdict == PairVerdict::NO) {
                      r.v_base.lb = *r.v_base.lb + 1u;
                      break;
                  }
              }
          }) == VerificationStatus::INVALID,
          "Mutant_no_value_inflated");
    // A v2 certificate relabeled as v1 (a v1 reader must not accept prices).
    check(mutant(a.bundle, [&](NominalBundle& m) {
              std::string json = m.proofs.at(*m.ub_proof);
              const std::string from = "kagero.cert.v2", to = "kagero.cert.v1";
              json.replace(json.find(from), from.size(), to);
              const std::string h = sha256_hex(json);
              m.proofs[h] = json;
              m.ub_proof = h;
          }) != VerificationStatus::VALID,
          "Mutant_v2_relabeled_v1");
    check(mutant(a.bundle, [](NominalBundle& m) { m.nominal.lb = 1; m.status = IntervalStatus::GAP; }) ==
              VerificationStatus::INVALID,
          "Mutant_claimed_interval");
    check(mutant(a.bundle, [](NominalBundle& m) { m.records[0].proofs.base_ub.pop_back(); }) ==
              VerificationStatus::INVALID,
          "Mutant_incomplete_evasion_cover");
    check(mutant(a.bundle, [](NominalBundle& m) { m.records[0].pair_id = "0000000000000000"; }) ==
              VerificationStatus::INVALID,
          "Mutant_pair_id");
    check(mutant(a.bundle, [](NominalBundle& m) { m.records[1] = m.records[0]; }) == VerificationStatus::INVALID,
          "Mutant_duplicate_record");
    check(mutant(a.bundle, [](NominalBundle& m) { m.reason = Reason::NODE_LIMIT; }) == VerificationStatus::INVALID,
          "Mutant_reason_on_certified");
    {
        std::string json = bundle_to_json(a.bundle);
        json.insert(json.find("\"root_sfen\""), "\"extra\":1,");
        NominalBundle m;
        check(parse_bundle_json(json, m).status == VerificationStatus::INVALID, "Mutant_unknown_bundle_field");
        std::string v2 = bundle_to_json(a.bundle);
        v2.replace(v2.find(BUNDLE_FORMAT_V1), std::string(BUNDLE_FORMAT_V1).size(), "kagero.bundle.v9");
        check(parse_bundle_json(v2, m).status == VerificationStatus::UNKNOWN, "Bundle_unknown_version_unknown");
    }
    {
        VerifyBudget tiny;
        tiny.max_verify_nodes = 1;
        auto bv = verify_bundle(a.bundle, tiny);
        check(bv.overall.status == VerificationStatus::UNKNOWN && bv.status == IntervalStatus::UNKNOWN,
              "Verify_budget_demotes_to_unknown");
    }
}

void integration_009_tests() {
    NominalRequest req;
    req.root_sfen = DROP_MUDAAI;
    const auto raw = NominalEvaluator::evaluate(req);
    const auto verified = verify_bundle(raw.bundle);
    const auto good = nominal_view_from_bundle(req, raw.bundle, verified);
    check(good.status == IntervalStatus::CERTIFIED && good.nominal == Interval{2, 2} &&
          good.strict_ub == 3 && good.pairs_yes == 14 && good.pairs_no == 0 &&
          good.pairs_unknown == 0 && good.evidence.size() == raw.bundle.records.size() &&
          good.can_export_bundle, "009_verified_certified_and_evidence");

    NominalBudget limited;
    limited.max_extractions = 3;
    const auto partial = evaluate_nominal_for_cli(DROP_MUDAAI, Color::BLACK, Ruleset::core_v1(), limited);
    check(partial.status != IntervalStatus::CERTIFIED &&
          partial.reason == Reason::NOMINAL_BUDGET_EXHAUSTED,
          "009_extraction_budget_no_false_certification");

    const auto out_of_scope = evaluate_nominal_for_cli(DROP_MUDAAI, Color::BLACK,
                                                       Ruleset::core_v1(), {}, false);
    check(out_of_scope.status == IntervalStatus::UNKNOWN &&
          out_of_scope.reason == Reason::OUT_OF_SCOPE && out_of_scope.evidence.empty(),
          "009_out_of_scope_without_evaluation");

    {
        NominalBundle bad = raw.bundle;
        bad.nominal = Interval{1, 1};
        auto failed = nominal_view_from_bundle(req, bad, verify_bundle(bad));
        check(failed.status == IntervalStatus::UNKNOWN &&
              failed.reason == Reason::VERIFICATION_FAILED && !failed.strict_ub &&
              failed.evidence.empty() && !failed.can_export_bundle,
              "009_invalid_bundle_hides_all_claims");
    }
    {
        auto wrong_root = req;
        wrong_root.root_sfen = VALID_INTERPOSITION;
        const auto hidden = nominal_view_from_bundle(wrong_root, raw.bundle, verified);
        auto wrong_attacker = req;
        wrong_attacker.attacker = Color::WHITE;
        const auto hidden2 = nominal_view_from_bundle(wrong_attacker, raw.bundle, verified);
        check(hidden.reason == Reason::VERIFICATION_FAILED &&
              hidden2.reason == Reason::VERIFICATION_FAILED &&
              !hidden.nominal.lb && !hidden.nominal.ub && hidden.evidence.empty() &&
              !hidden2.strict_ub && hidden2.evidence.empty(),
              "009_root_and_attacker_mismatch_hidden");
    }
    {
        auto changed = raw.bundle;
        changed.records.at(0).pair_id = "unverified";
        const auto view = nominal_view_from_bundle(req, changed, verified);
        check(view.status == IntervalStatus::UNKNOWN && view.evidence.empty() && !view.can_export_bundle,
              "009_changed_bundle_cannot_use_old_verification");
    }
    {
        VerifyBudget deadline;
        deadline.force_deadline_expired = true;
        const auto checked = verify_bundle(raw.bundle, deadline);
        const auto view = nominal_view_from_bundle(req, raw.bundle, checked);
        check(checked.overall.failure_kind == VerificationFailureKind::VERIFY_TIME_LIMIT &&
              view.reason == Reason::TIME_LIMIT, "009_verification_deadline_reason");
        std::atomic<bool> stop{true};
        VerifyBudget stopped;
        stopped.external_stop = &stop;
        const auto stopped_checked = verify_bundle(raw.bundle, stopped);
        const auto stopped_view = nominal_view_from_bundle(req, raw.bundle, stopped_checked);
        check(stopped_checked.overall.failure_kind == VerificationFailureKind::VERIFY_EXTERNAL_STOP &&
              stopped_view.reason == Reason::EXTERNAL_STOP, "009_verification_external_stop_reason");
    }
    {
        auto wrong_rules = req;
        wrong_rules.ruleset.king_mode = KingMode::DUAL_KING;
        const auto hidden = nominal_view_from_bundle(wrong_rules, raw.bundle, verified);
        check(hidden.status == IntervalStatus::UNKNOWN && hidden.evidence.empty() && !hidden.strict_ub,
              "009_ruleset_mismatch_hidden");
    }
    {
        VerifyBudget tiny;
        tiny.max_verify_nodes = 1;
        const auto withheld = nominal_view_from_bundle(req, raw.bundle, verify_bundle(raw.bundle, tiny));
        check(withheld.status == IntervalStatus::UNKNOWN &&
              withheld.reason == Reason::NOMINAL_BUDGET_EXHAUSTED &&
              !withheld.strict_ub && withheld.evidence.empty(),
              "009_verification_budget_hides_claims");
    }
    {
        std::atomic<bool> stop{true};
        NominalRequest stopped;
        stopped.root_sfen = DROP_MUDAAI;
        stopped.budget.external_stop = &stop;
        const auto empty = NominalEvaluator::evaluate(stopped);
        const auto checked = verify_bundle(empty.bundle);
        const auto view = nominal_view_from_bundle(stopped, empty.bundle, checked);
        check(checked.overall.status == VerificationStatus::VALID &&
              view.status == IntervalStatus::UNKNOWN &&
              view.reason == Reason::EXTERNAL_STOP &&
              !view.strict_ub && view.evidence.empty() && !view.can_export_bundle,
              "009_valid_empty_unknown_bundle");
    }
    {
        const auto from_cli = evaluate_nominal_for_cli(DROP_MUDAAI, Color::BLACK,
                                                      Ruleset::core_v1(), {});
        check(from_cli.status == IntervalStatus::CERTIFIED &&
              from_cli.nominal == good.nominal && from_cli.evidence == good.evidence,
              "009_cli_adapter_verified_same_as_direct");
    }
    {
        NominalBudget budget;
        budget.max_pairs = 13;
        NominalRequest request;
        request.root_sfen = DROP_MUDAAI;
        request.budget = budget;
        const auto result = NominalEvaluator::evaluate(request);
        const auto view = nominal_view_from_bundle(request, result.bundle, verify_bundle(result.bundle));
        check(view.pairs_unknown > 0 && view.status == IntervalStatus::CERTIFIED &&
              view.nominal.lb == view.nominal.ub,
              "009_certified_with_unknown_pairs");
    }
    {
        NominalBudget b;
        b.max_pairs = 0;
        NominalRequest r;
        r.root_sfen = DROP_MUDAAI;
        r.budget = b;
        const auto unknown = NominalEvaluator::evaluate(r);
        const auto view = nominal_view_from_bundle(r, unknown.bundle, verify_bundle(unknown.bundle));
        check(view.pairs_unknown > 0 && view.status != IntervalStatus::CERTIFIED &&
              view.evidence.size() == unknown.bundle.records.size(),
              "009_verified_unknown_pairs_preserved");
    }
    // Performance & soundness regression: z047 root (183 interposition pairs, consecutive mudaai)
    // must certify D_nominal = [9, 9] with independently verified bundle proofs.
    {
        NominalRequest r;
        r.root_sfen = "9/9/3p2+P2/5l3/4+p1s2/2B1k4/2S3+R2/2p6/9 b RNb4g2s3n3l14p 1";
        r.budget.max_value = 15;
        // 15 s is the performance bound (natively ~3 s). ASan needs ~17 s for the same work,
        // so sanitizer builds get a wider budget and check the result only.
        r.budget.max_time_ms = kSanitized ? 120000.0 : 15000.0;
        const auto res = NominalEvaluator::evaluate(r);
        const auto bv = verify_bundle(res.bundle);
        const auto view = nominal_view_from_bundle(r, res.bundle, bv);
        check(bv.overall.status == VerificationStatus::VALID &&
                  view.status == IntervalStatus::CERTIFIED &&
                  view.nominal.lb == std::optional<uint32_t>(9) &&
                  view.nominal.ub == std::optional<uint32_t>(9) &&
                  view.pairs_yes >= 100,
              "009_z047_root_certified_9_9", summary(res));
    }
}

} // namespace

int main() {
    abstract_tests();
    position_tests();
    restricted_pair_lower_bound_test();
    integration_009_tests();
    std::cout << "Phase 3-2: " << g_pass << " passed, " << g_fail << " failed\n";
    kagero_test::print_summary("phase3b", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
