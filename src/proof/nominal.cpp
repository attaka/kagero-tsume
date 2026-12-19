#include "nominal.hpp"

#include "json_value.hpp"
#include "sha256.hpp"

#include <algorithm>
#include <chrono>
#include <functional>
#include <map>
#include <set>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

namespace kagero::proof::nominal {

const char* to_string(PairVerdict v) {
    switch (v) {
        case PairVerdict::YES: return "YES";
        case PairVerdict::NO: return "NO";
        case PairVerdict::UNKNOWN: return "UNKNOWN";
    }
    return "UNKNOWN";
}

const char* to_string(Reason r) {
    switch (r) {
        case Reason::NONE: return "none";
        case Reason::NODE_LIMIT: return "node_limit";
        case Reason::TIME_LIMIT: return "time_limit";
        case Reason::EXTERNAL_STOP: return "external_stop";
        case Reason::NOMINAL_BUDGET_EXHAUSTED: return "nominal_budget_exhausted";
        case Reason::NOMINAL_DISABLED: return "nominal_disabled";
        case Reason::PATH_DEPENDENT: return "path_dependent";
        case Reason::OUT_OF_SCOPE: return "out_of_scope";
        case Reason::VERIFICATION_FAILED: return "verification_failed";
    }
    return "none";
}

const char* to_string(IntervalStatus s) {
    switch (s) {
        case IntervalStatus::CERTIFIED: return "CERTIFIED";
        case IntervalStatus::UB_ONLY: return "UB_ONLY";
        case IntervalStatus::LB_ONLY: return "LB_ONLY";
        case IntervalStatus::GAP: return "GAP";
        case IntervalStatus::UNKNOWN: return "UNKNOWN";
    }
    return "UNKNOWN";
}

namespace {

constexpr PairVerdict ALL_VERDICTS[] = {PairVerdict::YES, PairVerdict::NO, PairVerdict::UNKNOWN};
constexpr Reason ALL_REASONS[] = {
    Reason::NONE, Reason::NODE_LIMIT, Reason::TIME_LIMIT, Reason::EXTERNAL_STOP,
    Reason::NOMINAL_BUDGET_EXHAUSTED, Reason::NOMINAL_DISABLED, Reason::PATH_DEPENDENT,
    Reason::OUT_OF_SCOPE, Reason::VERIFICATION_FAILED};
constexpr IntervalStatus ALL_STATUSES[] = {
    IntervalStatus::CERTIFIED, IntervalStatus::UB_ONLY, IntervalStatus::LB_ONLY,
    IntervalStatus::GAP, IntervalStatus::UNKNOWN};

template <class E, size_t N>
std::optional<E> enum_from_string(const std::string& s, const E (&all)[N]) {
    for (E e : all) {
        if (s == to_string(e)) return e;
    }
    return std::nullopt;
}

using Clock = std::chrono::steady_clock;

} // namespace

IntervalStatus classify_interval(const Interval& iv) {
    if (iv.lb.has_value() && iv.ub.has_value()) {
        if (*iv.lb == *iv.ub) return IntervalStatus::CERTIFIED;
        if (*iv.lb < *iv.ub) return IntervalStatus::GAP;
        return IntervalStatus::UNKNOWN; // contradiction
    }
    if (iv.ub.has_value()) return IntervalStatus::UB_ONLY;
    if (iv.lb.has_value()) return IntervalStatus::LB_ONLY;
    return IntervalStatus::UNKNOWN;
}

PairVerdict interposition_verdict(const std::vector<PairVerdict>& capture_verdicts) {
    bool unknown = false;
    for (PairVerdict v : capture_verdicts) {
        if (v == PairVerdict::YES) return PairVerdict::YES;
        if (v == PairVerdict::UNKNOWN) unknown = true;
    }
    return unknown ? PairVerdict::UNKNOWN : PairVerdict::NO;
}

std::string pair_id(const ExactBoardKey& parent, const std::string& a, const std::string& c) {
    return sha256_hex("kagero.pair.v1|" + MateDagExtractor::exact_key_to_sfen(parent, 1) + "|" + a + "|" + c)
        .substr(0, 16);
}

// ===================== Abstract games =====================

namespace {

constexpr size_t NPOS = static_cast<size_t>(-1);

class AbstractEval {
public:
    AbstractEval(const WeightedGameGraph& g, const std::vector<AbstractPair>& pairs) : g_(g), pairs_(pairs) {}

    bool init(std::string& err) {
        const size_t n = g_.nodes.size();
        for (size_t i = 0; i < n; ++i) {
            if (!idx_.emplace(g_.nodes[i].id, i).second) {
                err = "duplicate node id";
                return false;
            }
        }
        for (const auto& node : g_.nodes) {
            for (const auto& e : node.edges) {
                if (idx_.find(e.child) == idx_.end()) {
                    err = "edge child out of range";
                    return false;
                }
            }
        }
        if (idx_.find(g_.root) == idx_.end()) {
            err = "root out of range";
            return false;
        }
        // Acyclicity (iterative DFS over the whole graph).
        std::vector<uint8_t> color(n, 0);
        for (size_t s = 0; s < n; ++s) {
            if (color[s] != 0) continue;
            std::vector<std::pair<size_t, size_t>> st{{s, 0}};
            color[s] = 1;
            while (!st.empty()) {
                auto& [u, pos] = st.back();
                if (pos < g_.nodes[u].edges.size()) {
                    size_t v = idx_.at(g_.nodes[u].edges[pos++].child);
                    if (color[v] == 1) {
                        err = "cycle in abstract game";
                        return false;
                    }
                    if (color[v] == 0) {
                        color[v] = 1;
                        st.push_back({v, 0});
                    }
                } else {
                    color[u] = 2;
                    st.pop_back();
                }
            }
        }
        for (const auto& p : pairs_) {
            auto it = idx_.find(p.parent);
            if (it == idx_.end()) {
                err = "pair parent out of range";
                return false;
            }
            const auto& pn = g_.nodes[it->second];
            if (pn.kind != DagNodeKind::DEFEND_AND || p.interposition_edge >= pn.edges.size()) {
                err = "pair interposition must be an edge of a DEFEND_AND node";
                return false;
            }
            const auto& qn = g_.nodes[idx_.at(pn.edges[p.interposition_edge].child)];
            if (qn.kind != DagNodeKind::ATTACK_OR || p.capture_edge >= qn.edges.size()) {
                err = "pair capture must be an edge of the ATTACK_OR child";
                return false;
            }
        }
        return true;
    }

    size_t index(NodeId id) const { return idx_.at(id); }

    uint32_t value(size_t u, const std::vector<uint8_t>& zero) {
        memo_.clear();
        zero_ = &zero;
        return eval(u, NPOS, NPOS);
    }

    bool path_dependent_below(size_t s) const {
        std::vector<uint8_t> seen(g_.nodes.size(), 0);
        std::vector<size_t> st{s};
        seen[s] = 1;
        while (!st.empty()) {
            size_t u = st.back();
            st.pop_back();
            if (g_.nodes[u].path_dependent) return true;
            for (const auto& e : g_.nodes[u].edges) {
                size_t v = idx_.at(e.child);
                if (!seen[v]) {
                    seen[v] = 1;
                    st.push_back(v);
                }
            }
        }
        return false;
    }

private:
    const WeightedGameGraph& g_;
    const std::vector<AbstractPair>& pairs_;
    std::unordered_map<NodeId, size_t> idx_;
    const std::vector<uint8_t>* zero_ = nullptr;
    std::map<std::tuple<size_t, size_t, size_t>, uint32_t> memo_;

    uint32_t eval(size_t u, size_t cp, size_t ce) {
        const auto& node = g_.nodes[u];
        if (node.kind != DagNodeKind::ATTACK_OR) cp = ce = NPOS;
        auto key = std::make_tuple(u, cp, ce);
        if (auto it = memo_.find(key); it != memo_.end()) return it->second;
        uint32_t res = 0;
        if (node.kind == DagNodeKind::ATTACK_OR) {
            res = INF;
            for (size_t j = 0; j < node.edges.size(); ++j) {
                uint32_t cost = 1;
                if (cp != NPOS) {
                    for (size_t i = 0; i < pairs_.size(); ++i) {
                        if ((*zero_)[i] && idx_.at(pairs_[i].parent) == cp &&
                            pairs_[i].interposition_edge == ce && pairs_[i].capture_edge == j) {
                            cost = 0;
                        }
                    }
                }
                uint32_t cv = eval(idx_.at(node.edges[j].child), NPOS, NPOS);
                if (cv != INF) res = std::min(res, cost + cv);
            }
        } else if (node.kind == DagNodeKind::DEFEND_AND) {
            for (size_t k = 0; k < node.edges.size(); ++k) {
                uint32_t cv = eval(idx_.at(node.edges[k].child), u, k);
                if (cv == INF) {
                    res = INF;
                    break;
                }
                res = std::max(res, 1u + cv);
            }
        }
        memo_[key] = res;
        return res;
    }
};

} // namespace

std::optional<uint32_t> abstract_value(const WeightedGameGraph& g, const std::vector<AbstractPair>& pairs,
                                       const std::vector<uint8_t>& zero, NodeId at) {
    AbstractEval ev(g, pairs);
    std::string err;
    if (!ev.init(err) || zero.size() != pairs.size()) return std::nullopt;
    return ev.value(ev.index(at), zero);
}

AbstractNominalResult evaluate_abstract(const WeightedGameGraph& g, const std::vector<AbstractPair>& pairs) {
    AbstractNominalResult out;
    AbstractEval ev(g, pairs);
    if (!ev.init(out.message)) return out;
    const size_t m = pairs.size();
    const std::vector<uint8_t> none(m, 0);
    const size_t root = ev.index(g.root);
    out.strict = ev.value(root, none);
    std::vector<uint8_t> yes(m, 0), yes_or_unknown(m, 0);
    out.pairs.resize(m);
    for (size_t i = 0; i < m; ++i) {
        const size_t p = ev.index(pairs[i].parent);
        const auto& pn = g.nodes[p];
        const auto& qn = g.nodes[ev.index(pn.edges[pairs[i].interposition_edge].child)];
        const size_t after = ev.index(qn.edges[pairs[i].capture_edge].child);
        auto& r = out.pairs[i];
        r.v_base = ev.value(p, none);
        std::vector<uint8_t> only(m, 0);
        only[i] = 1;
        r.v_pair = ev.value(p, only);
        const uint32_t v_after = ev.value(after, none);
        if (ev.path_dependent_below(p)) {
            r.verdict = PairVerdict::UNKNOWN;
            r.reason = Reason::PATH_DEPENDENT;
            yes_or_unknown[i] = 1;
            continue;
        }
        const bool preserving = r.v_base != INF && v_after != INF && r.v_base == r.v_pair;
        r.verdict = preserving ? PairVerdict::YES : PairVerdict::NO;
        if (preserving) yes[i] = yes_or_unknown[i] = 1;
    }
    out.nominal.ub = ev.value(root, yes);
    out.nominal.lb = ev.value(root, yes_or_unknown);
    out.status = classify_interval(out.nominal);
    out.ok = true;
    return out;
}

// ===================== Real positions =====================

namespace {

// Replays the states of every node (indexed like cert.dag.nodes). Returns false on malformed input.
bool replay_states(const ProofCertificate& cert, ProfileScope scope, std::vector<ExactBoardKey>& node_state,
                   std::vector<size_t>& id_to_idx) {
    const size_t n = cert.dag.nodes.size();
    id_to_idx.assign(n, n);
    for (size_t i = 0; i < n; ++i) {
        if (cert.dag.nodes[i].id >= n) return false;
        id_to_idx[cert.dag.nodes[i].id] = i;
    }
    if (cert.dag.root >= n || id_to_idx[cert.dag.root] == n) return false;
    const auto& hist = cert.header.initial_history_moves;
    const Color start_turn = (hist.size() % 2u == 0u) ? cert.header.attacker : opp(cert.header.attacker);
    auto sres = parse_sfen_checked(cert.header.initial_sfen, cert.header.ruleset, cert.header.attacker, scope,
                                   start_turn);
    if (sres.status.status != VerificationStatus::VALID) return false;
    ExactBoardKey cur = sres.key;
    for (const auto& h : hist) {
        auto m = rules::parse_usi_move(h);
        if (!m) return false;
        cur = rules::apply_move(cur, *m);
    }
    node_state.assign(n, ExactBoardKey{});
    std::vector<uint8_t> seen(n, 0);
    const size_t root = id_to_idx[cert.dag.root];
    node_state[root] = cur;
    seen[root] = 1;
    std::vector<size_t> st{root};
    while (!st.empty()) {
        size_t u = st.back();
        st.pop_back();
        for (const auto& e : cert.dag.nodes[u].edges) {
            if (e.child >= n || id_to_idx[e.child] == n) return false;
            auto m = rules::parse_usi_move(e.move);
            if (!m) return false;
            size_t v = id_to_idx[e.child];
            if (!seen[v]) {
                seen[v] = 1;
                node_state[v] = rules::apply_move(node_state[u], *m);
                st.push_back(v);
            }
        }
    }
    return true;
}

Reason reason_of(VerificationFailureKind k) {
    switch (k) {
        case VerificationFailureKind::VERIFY_NODE_LIMIT: return Reason::NODE_LIMIT;
        case VerificationFailureKind::VERIFY_TIME_LIMIT: return Reason::TIME_LIMIT;
        case VerificationFailureKind::VERIFY_EXTERNAL_STOP: return Reason::EXTERNAL_STOP;
        default: return Reason::NOMINAL_BUDGET_EXHAUSTED;
    }
}

PriceSpec zero_set(std::vector<PricePair> pairs) {
    return PriceSpec{PriceMode::ZERO_SET, std::move(pairs)};
}

std::string sfen_of(const ExactBoardKey& k) { return MateDagExtractor::exact_key_to_sfen(k, 1); }

PricePair price_pair(const pricing::PairKey& k) {
    return PricePair{sfen_of(k.parent), rules::format_usi_move(k.interposition), rules::format_usi_move(k.capture)};
}

// `m` is a legal check of the attacker at the root position.
bool legal_root_check(const std::string& sfen, Color attacker, const Ruleset& ruleset, const std::string& m,
                      ProfileScope scope) {
    auto mv = rules::parse_usi_move(m);
    auto pr = parse_sfen_checked(sfen, ruleset, attacker, scope, attacker);
    if (!mv || pr.status.status != VerificationStatus::VALID) return false;
    auto checks = rules::generate_legal_checks(pr.key, ruleset);
    return std::find(checks.begin(), checks.end(), *mv) != checks.end();
}

// A mate certificate whose root attacker node plays exactly `m` (and whose header restriction, if
// any, is `m`): its upper bound is a bound on the value after `m`.
bool mate_root_plays(const ProofCertificate& c, const std::string& m) {
    auto mv = rules::parse_usi_move(m);
    if (!mv || (c.header.root_move.has_value() && rules::parse_usi_move(*c.header.root_move) != mv)) return false;
    for (const auto& n : c.dag.nodes) {
        if (n.id != c.dag.root) continue;
        return n.kind == DagNodeKind::ATTACK_OR && n.edges.size() == 1 && rules::parse_usi_move(n.edges[0].move) == mv;
    }
    return false;
}

class Evaluator {
public:
    explicit Evaluator(const NominalRequest& req) : req_(req), t0_(Clock::now()) {}

    NominalResult run();

private:
    struct Found {
        ProofCertificate cert;
        uint32_t value = 0;
    };
    struct Base {
        bool complete = false;
        Reason reason = Reason::NONE;
        std::vector<rules::UsiMove> ev;
        std::vector<Found> found;
    };
    struct LbKey {
        ExactBoardKey parent;
        rules::UsiMove evasion;
        uint32_t bound = 0;
        bool operator==(const LbKey&) const = default;
    };
    struct LbKeyHash {
        size_t operator()(const LbKey& k) const noexcept {
            size_t h = ExactBoardKeyHash{}(k.parent);
            h ^= std::hash<uint32_t>{}(k.bound) * 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
            h ^= std::hash<std::string>{}(rules::format_usi_move(k.evasion)) + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
            return h;
        }
    };
    struct CachedLb {
        std::optional<Found> found;
        Reason reason = Reason::NONE;
    };

    const NominalRequest& req_;
    Clock::time_point t0_;
    uint64_t extractions_ = 0;
    Reason first_reason_ = Reason::NONE;
    NominalBundle bundle_;
    std::unordered_map<ExactBoardKey, Base, ExactBoardKeyHash> base_;
    std::unordered_map<LbKey, CachedLb, LbKeyHash> base_lb_cache_;
    std::unordered_map<pricing::PairKey, size_t, pricing::PairKeyHash> rec_idx_;
    std::vector<pricing::PairKey> rec_key_;
    uint64_t classified_ = 0;

    void note(Reason r) {
        if (first_reason_ == Reason::NONE && r != Reason::NONE) first_reason_ = r;
    }

    std::optional<Reason> out_of_budget() const {
        const auto& b = req_.budget;
        if (b.external_stop && b.external_stop->load(std::memory_order_relaxed)) return Reason::EXTERNAL_STOP;
        if (b.max_time_ms > 0.0 &&
            std::chrono::duration<double, std::milli>(Clock::now() - t0_).count() >= b.max_time_ms) {
            return Reason::TIME_LIMIT;
        }
        if (extractions_ >= b.max_extractions) return Reason::NOMINAL_BUDGET_EXHAUSTED;
        return std::nullopt;
    }

    ExtractionBudget call_budget(std::optional<uint32_t> depth) const {
        ExtractionBudget eb = req_.budget.extract;
        if (depth.has_value()) eb.max_depth = *depth;
        if (req_.budget.max_time_ms > 0.0) {
            double rem = req_.budget.max_time_ms -
                         std::chrono::duration<double, std::milli>(Clock::now() - t0_).count();
            if (rem <= 0.0) eb.force_deadline_expired = true;
            eb.max_time_ms = (eb.max_time_ms > 0.0) ? std::min(eb.max_time_ms, rem) : rem;
        }
        if (req_.budget.external_stop) eb.external_stop = req_.budget.external_stop;
        return eb;
    }

    std::string add_proof(const ProofCertificate& c) {
        auto json = ProofStore::certificate_to_json(c);
        if (!json.has_value()) return std::string(); // unsupported profile: the bundle check fails closed
        std::string h = sha256_hex(*json);
        bundle_.proofs.emplace(h, std::move(*json));
        return h;
    }

    // One mate extraction at `bound` (plies, or cost when priced). nullopt + why==NONE: not found.
    std::optional<Found> mate_at(const std::string& sfen, const std::vector<std::string>& hist,
                                 const std::optional<std::string>& root_move, const PriceSpec& price,
                                 uint32_t bound, Reason& why) {
        why = Reason::NONE;
        if (auto r = out_of_budget()) {
            why = *r;
            return std::nullopt;
        }
        ++extractions_;
        MateExtractionRequest mr;
        mr.kind = CertificateKind::MATE;
        mr.ruleset = req_.ruleset;
        mr.initial_sfen = sfen;
        mr.initial_history_moves = hist;
        mr.attacker = req_.attacker;
        mr.budget = call_budget(bound);
        mr.hint_fn = req_.hint_fn;
        mr.price = price;
        mr.root_move = root_move;
        auto res = MateDagExtractor::extract(mr);
        if (res.status == ExtractionStatus::BUDGET_EXHAUSTED) {
            why = reason_of(res.failure_kind);
            return std::nullopt;
        }
        if (res.status != ExtractionStatus::EXTRACTED || !res.cert.has_value()) return std::nullopt;
        auto vr = IndependentVerifier::verify(*res.cert, req_.budget.verify);
        if (vr.status != VerificationStatus::VALID) {
            why = (vr.status == VerificationStatus::UNKNOWN) ? reason_of(vr.failure_kind) : Reason::VERIFICATION_FAILED;
            return std::nullopt;
        }
        return Found{std::move(*res.cert), vr.proven_upper_bound};
    }

    // Iterative deepening: the smallest bound in [lo, hi] (step) with a mate.
    std::optional<Found> mate_id(const std::string& sfen, const std::vector<std::string>& hist,
                                 const std::optional<std::string>& root_move, const PriceSpec& price,
                                 uint32_t lo, uint32_t hi, uint32_t step, Reason& why) {
        for (uint32_t b = lo; b <= hi; b += step) {
            auto f = mate_at(sfen, hist, root_move, price, b, why);
            if (f.has_value() || why != Reason::NONE) return f;
        }
        why = Reason::NONE;
        return std::nullopt;
    }

    std::optional<Found> lower_bound(const std::string& sfen, const std::vector<std::string>& hist,
                                     const std::optional<std::string>& root_move, const PriceSpec& price,
                                     uint32_t bound, Reason& why) {
        why = Reason::NONE;
        if (root_move.has_value() && price.mode == PriceMode::NONE) {
            // A restricted root is only expressible in kagero.cert.v2: never drop the restriction.
            why = Reason::OUT_OF_SCOPE;
            return std::nullopt;
        }
        if (auto r = out_of_budget()) {
            why = *r;
            return std::nullopt;
        }
        ++extractions_;
        LowerBoundExtractionRequest lr;
        lr.ruleset = req_.ruleset;
        lr.initial_sfen = sfen;
        lr.initial_history_moves = hist;
        lr.attacker = req_.attacker;
        lr.bound_plies = bound;
        lr.budget = call_budget(std::nullopt);
        lr.price = price;
        lr.root_move = root_move;
        auto res = LowerBoundDagExtractor::extract(lr);
        if (res.status == ExtractionStatus::BUDGET_EXHAUSTED) {
            why = reason_of(res.failure_kind);
            return std::nullopt;
        }
        if (res.status != ExtractionStatus::EXTRACTED || !res.cert.has_value()) return std::nullopt;
        auto vr = IndependentVerifier::verify(*res.cert, req_.budget.verify);
        if (vr.status != VerificationStatus::VALID) {
            why = (vr.status == VerificationStatus::UNKNOWN) ? reason_of(vr.failure_kind) : Reason::VERIFICATION_FAILED;
            return std::nullopt;
        }
        const SatBound lb = vr.proven_lower_bound;
        return Found{std::move(*res.cert), lb.is_infinite() ? INF : lb.value()};
    }

    std::optional<Found> reprice(const ProofCertificate& c, const PriceSpec& price) const {
        ProofCertificate cp = c;
        cp.header.price = price;
        if (pricing::assign_edge_costs(cp).status != VerificationStatus::VALID) return std::nullopt;
        auto vr = IndependentVerifier::verify(cp, req_.budget.verify);
        if (vr.status != VerificationStatus::VALID) return std::nullopt;
        return Found{std::move(cp), vr.proven_upper_bound};
    }

    std::optional<Found> reprice_lb(const ProofCertificate& c, const PriceSpec& price, uint32_t required_bound) const {
        ProofCertificate cp = c;
        cp.header.price = price;
        if (pricing::assign_edge_costs(cp).status != VerificationStatus::VALID) return std::nullopt;
        auto vr = IndependentVerifier::verify(cp, req_.budget.verify);
        if (vr.status != VerificationStatus::VALID) return std::nullopt;
        const SatBound lb = vr.proven_lower_bound;
        if (!lb.is_infinite() && lb.value() < required_bound) return std::nullopt;
        return Found{std::move(cp), lb.is_infinite() ? INF : lb.value()};
    }

    const CachedLb& cached_unpriced_lb(const ExactBoardKey& parent, const std::string& sfen,
                                       const rules::UsiMove& ev, uint32_t bound) {
        const LbKey key{parent, ev, bound};
        auto [it, inserted] = base_lb_cache_.try_emplace(key);
        if (!inserted) return it->second;
        Reason why = Reason::NONE;
        it->second.found = lower_bound(sfen, {rules::format_usi_move(ev)}, std::nullopt, PriceSpec{}, bound, why);
        it->second.reason = why;
        return it->second;
    }

    Base& base(const ExactBoardKey& p) {
        auto [it, inserted] = base_.try_emplace(p);
        Base& b = it->second;
        if (!inserted) return b;
        b.ev = rules::generate_legal_evasions(p, req_.ruleset);
        std::sort(b.ev.begin(), b.ev.end(), [](const rules::UsiMove& x, const rules::UsiMove& y) {
            return rules::format_usi_move(x) < rules::format_usi_move(y);
        });
        const std::string sfen = sfen_of(p);
        for (const auto& x : b.ev) {
            Reason why = Reason::NONE;
            auto f = mate_id(sfen, {rules::format_usi_move(x)}, std::nullopt, PriceSpec{}, 1,
                             req_.budget.max_value, 2, why);
            if (!f.has_value()) {
                b.reason = (why == Reason::NONE) ? Reason::NOMINAL_BUDGET_EXHAUSTED : why;
                b.found.clear();
                return b;
            }
            b.found.push_back(std::move(*f));
        }
        b.complete = !b.ev.empty();
        if (!b.complete) b.reason = Reason::OUT_OF_SCOPE;
        return b;
    }

    PairRecord& record_for(const pricing::PairKey& k) {
        auto [it, inserted] = rec_idx_.try_emplace(k, bundle_.records.size());
        if (inserted) {
            PairRecord r;
            r.parent_sfen = sfen_of(k.parent);
            r.interposition = rules::format_usi_move(k.interposition);
            r.capture = rules::format_usi_move(k.capture);
            r.pair_id = pair_id(k.parent, r.interposition, r.capture);
            r.verdict = PairVerdict::UNKNOWN;
            r.reason = Reason::NOMINAL_BUDGET_EXHAUSTED;
            bundle_.records.push_back(std::move(r));
            rec_key_.push_back(k);
        }
        return bundle_.records[it->second];
    }

    void set_unknown(PairRecord& r, Reason why) {
        r.verdict = PairVerdict::UNKNOWN;
        r.reason = (why == Reason::NONE) ? Reason::NOMINAL_BUDGET_EXHAUSTED : why;
        r.v_base = {};
        r.v_pair = {};
        r.proofs = {};
        note(r.reason);
    }

    void classify(const pricing::PairKey& k);

    // Pairs (P, a, c) at every interposition edge of `cert`, with every legal capture c.
    std::vector<pricing::PairKey> pairs_in(const ProofCertificate& cert) const {
        std::vector<pricing::PairKey> out;
        std::vector<ExactBoardKey> st;
        std::vector<size_t> id_to_idx;
        if (!replay_states(cert, ProfileScope::KAGERO_INTERNAL, st, id_to_idx)) return out;
        std::unordered_set<pricing::PairKey, pricing::PairKeyHash> seen;
        // Deterministic order: BFS from the root, edges in stored order, captures by USI.
        std::vector<uint8_t> vis(st.size(), 0);
        std::vector<size_t> q{id_to_idx[cert.dag.root]};
        vis[q[0]] = 1;
        for (size_t qi = 0; qi < q.size(); ++qi) {
            const size_t u = q[qi];
            for (const auto& e : cert.dag.nodes[u].edges) {
                const size_t v = id_to_idx[e.child];
                if (!vis[v]) {
                    vis[v] = 1;
                    q.push_back(v);
                }
                if (st[u].turn == req_.attacker) continue;
                auto a = rules::parse_usi_move(e.move);
                if (!a || !pricing::is_interposition(st[u], *a, req_.ruleset)) continue;
                auto checks = rules::generate_legal_checks(st[v], req_.ruleset);
                std::vector<rules::UsiMove> caps;
                for (const auto& c : checks) {
                    if (pricing::captures_interposition(*a, c)) caps.push_back(c);
                }
                std::sort(caps.begin(), caps.end(), [](const rules::UsiMove& x, const rules::UsiMove& y) {
                    return rules::format_usi_move(x) < rules::format_usi_move(y);
                });
                for (const auto& c : caps) {
                    pricing::PairKey k{st[u], *a, c};
                    if (seen.insert(k).second) out.push_back(k);
                }
            }
        }
        return out;
    }

    // Classifies every pair of `keys` not classified yet; returns how many were newly classified.
    size_t classify_new(const std::vector<pricing::PairKey>& keys) {
        size_t added = 0;
        for (const auto& k : keys) {
            if (rec_idx_.count(k)) continue;
            PairRecord& r = record_for(k);
            if (classified_ >= req_.budget.max_pairs) {
                set_unknown(r, Reason::NOMINAL_BUDGET_EXHAUSTED);
                continue;
            }
            ++classified_;
            classify(k);
            ++added;
        }
        return added;
    }

    std::vector<PricePair> pairs_with(PairVerdict v) const {
        std::vector<PricePair> out;
        for (size_t i = 0; i < bundle_.records.size(); ++i) {
            if (bundle_.records[i].verdict == v) out.push_back(price_pair(rec_key_[i]));
        }
        return out;
    }
};

void Evaluator::classify(const pricing::PairKey& k) {
    const size_t ri = rec_idx_.at(k);
    auto rec = [&]() -> PairRecord& { return bundle_.records[ri]; };
    Base& b = base(k.parent);
    if (!b.complete) {
        set_unknown(rec(), b.reason);
        return;
    }
    const std::string sfen = sfen_of(k.parent);
    const std::string a_usi = rules::format_usi_move(k.interposition);
    const std::string c_usi = rules::format_usi_move(k.capture);
    size_t ai = b.ev.size();
    uint32_t vmax = 0;
    std::optional<uint32_t> B;
    size_t bx = b.ev.size();
    for (size_t i = 0; i < b.ev.size(); ++i) {
        vmax = std::max(vmax, b.found[i].value);
        if (b.ev[i] == k.interposition) {
            ai = i;
        } else if (!B.has_value() || b.found[i].value > *B) {
            B = b.found[i].value;
            bx = i;
        }
    }
    if (ai == b.ev.size()) {
        set_unknown(rec(), Reason::OUT_OF_SCOPE);
        return;
    }
    const uint32_t u = 1u + vmax;
    const uint32_t A = b.found[ai].value;

    Reason why = Reason::NONE;
    std::optional<Found> after;
    if (mate_root_plays(b.found[ai].cert, c_usi)) {
        after = b.found[ai];
    } else {
        const uint32_t after_hi = std::min(req_.budget.max_value, u + 3u);
        after = mate_id(sfen, {a_usi}, c_usi, PriceSpec{}, 1, after_hi, 2, why);
    }
    if (!after.has_value()) {
        // Not found within max_value: either no mate after c (NoMate is out of scope in v1) or too long.
        set_unknown(rec(), why == Reason::NONE ? Reason::OUT_OF_SCOPE : why);
        return;
    }
    const uint32_t v = after->value - 1u;
    const PriceSpec e_price = zero_set({price_pair(k)});

    std::vector<ProofRef> base_refs;
    for (size_t i = 0; i < b.ev.size(); ++i) {
        base_refs.push_back({rules::format_usi_move(b.ev[i]), add_proof(b.found[i].cert)});
    }

    const bool other_dominates = B.has_value() && A <= *B;
    if (other_dominates || v >= A) {
        // Predicted YES: V_e(P) >= u via the branch whose V_e value stays u - 1.
        const size_t xi = other_dominates ? bx : ai;
        std::optional<Found> lb;
        if (other_dominates) {
            const CachedLb& clb = cached_unpriced_lb(k.parent, sfen, b.ev[bx], u - 2u);
            if (clb.found.has_value()) {
                lb = reprice_lb(clb.found->cert, e_price, u - 2u);
            }
        }
        if (!lb.has_value()) {
            lb = lower_bound(sfen, {rules::format_usi_move(b.ev[xi])}, std::nullopt, e_price, u - 2u, why);
        }
        if (!lb.has_value()) {
            set_unknown(rec(), why);
            return;
        }
        PairRecord& r = rec();
        r.verdict = PairVerdict::YES;
        r.reason = Reason::NONE;
        r.v_base = {u, u};
        r.v_pair = {u, u};
        r.proofs = {};
        r.proofs.base_ub = std::move(base_refs);
        r.proofs.after_capture = add_proof(after->cert);
        r.proofs.pair_lb = add_proof(lb->cert);
        return;
    }

    // Predicted NO: V_e(P) <= u' < V_∅(P).
    std::vector<ProofRef> pair_refs;
    uint32_t umax = 0;
    for (size_t i = 0; i < b.ev.size(); ++i) {
        std::optional<Found> best = reprice(b.found[i].cert, e_price);
        if (i == ai) {
            auto alt = reprice(after->cert, e_price);
            if (alt.has_value() && (!best.has_value() || alt->value < best->value)) best = std::move(alt);
        }
        if (!best.has_value()) {
            set_unknown(rec(), Reason::VERIFICATION_FAILED);
            return;
        }
        umax = std::max(umax, best->value);
        pair_refs.push_back({rules::format_usi_move(b.ev[i]), add_proof(best->cert)});
    }
    const uint32_t up = 1u + umax;
    if (up >= u) {
        set_unknown(rec(), Reason::NOMINAL_BUDGET_EXHAUSTED);
        return;
    }
    auto lb = lower_bound(sfen, {a_usi}, std::nullopt, PriceSpec{}, up - 1u, why);
    if (!lb.has_value()) {
        set_unknown(rec(), why);
        return;
    }
    PairRecord& r = rec();
    r.verdict = PairVerdict::NO;
    r.reason = Reason::NONE;
    r.v_base = {up + 1u, u};
    r.v_pair = {std::nullopt, up};
    r.proofs = {};
    r.proofs.base_ub = std::move(base_refs);
    r.proofs.pair_ub = std::move(pair_refs);
    r.proofs.base_lb = add_proof(lb->cert);
}

bool same_ruleset(const Ruleset& x, const Ruleset& y);

NominalResult Evaluator::run() {
    NominalResult out;
    bundle_.root_sfen = req_.root_sfen;
    bundle_.attacker = req_.attacker;
    bundle_.root_move = req_.root_move;
    const std::optional<std::string>& rm = req_.root_move;

    // 0. A root move restriction must be a legal check at the root; otherwise nothing is claimed.
    if (rm.has_value() &&
        !legal_root_check(req_.root_sfen, req_.attacker, req_.ruleset, *rm, ProfileScope::KAGERO_INTERNAL)) {
        bundle_.status = IntervalStatus::UNKNOWN;
        bundle_.reason = Reason::OUT_OF_SCOPE;
        out.bundle = std::move(bundle_);
        return out;
    }

    // 1. Strict certificate at the root.
    std::optional<Found> strict;
    if (req_.strict_cert.has_value() &&
        req_.strict_cert->header.initial_sfen == req_.root_sfen &&
        req_.strict_cert->header.attacker == req_.attacker &&
        same_ruleset(req_.strict_cert->header.ruleset, req_.ruleset) &&
        (!rm.has_value() || mate_root_plays(*req_.strict_cert, *rm))) {
        auto vr = IndependentVerifier::verify(*req_.strict_cert, req_.budget.verify);
        if (vr.status == VerificationStatus::VALID &&
            req_.strict_cert->header.certificate_kind == CertificateKind::MATE &&
            req_.strict_cert->header.initial_history_moves.empty() &&
            req_.strict_cert->header.price.mode == PriceMode::NONE) {
            strict = Found{*req_.strict_cert, vr.proven_upper_bound};
        } else {
            note(vr.status == VerificationStatus::UNKNOWN ? reason_of(vr.failure_kind) : Reason::VERIFICATION_FAILED);
        }
    } else {
        Reason why = Reason::NONE;
        strict = mate_id(req_.root_sfen, {}, rm, PriceSpec{}, 1, req_.budget.max_value, 2, why);
        if (!strict.has_value()) note(why == Reason::NONE ? Reason::NOMINAL_BUDGET_EXHAUSTED : why);
    }
    if (!strict.has_value()) {
        bundle_.status = IntervalStatus::UNKNOWN;
        bundle_.reason = first_reason_ == Reason::NONE ? Reason::NOMINAL_BUDGET_EXHAUSTED : first_reason_;
        out.bundle = std::move(bundle_);
        out.extractions = extractions_;
        return out;
    }
    bundle_.strict_proof = add_proof(strict->cert);
    bundle_.strict_ub = strict->value;

    // 2. Classify the pairs of the strict DAG.
    classify_new(pairs_in(strict->cert));

    // 3. D_nominal bounds, refining with the pairs met by the bound DAGs.
    std::optional<Found> ub_best, lb_best;
    for (uint32_t round = 0;; ++round) {
        const PriceSpec yes_price = zero_set(pairs_with(PairVerdict::YES));
        ub_best = reprice(strict->cert, yes_price);
        if (ub_best.has_value()) {
            // Descend: each success bounds V_Y by its value; a plain failure proves minimality.
            while (ub_best->value > 0) {
                Reason why = Reason::NONE;
                auto f = mate_at(req_.root_sfen, {}, rm, yes_price, ub_best->value - 1u, why);
                if (!f.has_value()) {
                    note(why);
                    break;
                }
                ub_best = std::move(f);
            }
        }
        lb_best.reset();
        if (ub_best.has_value()) {
            const PriceSpec no_price{PriceMode::ONE_SET, pairs_with(PairVerdict::NO)};
            for (uint32_t t = ub_best->value; t >= 1; --t) {
                Reason why = Reason::NONE;
                auto f = lower_bound(req_.root_sfen, {}, rm, no_price, t - 1u, why);
                if (f.has_value()) {
                    lb_best = std::move(f);
                    break;
                }
                if (why != Reason::NONE) {
                    note(why);
                    break;
                }
            }
        }
        const bool certified = ub_best.has_value() && lb_best.has_value() &&
                               lb_best->value != INF && lb_best->value + 1u >= ub_best->value;
        if (certified || round + 1 >= req_.budget.lb_rounds || out_of_budget().has_value()) break;
        size_t added = 0;
        if (round == 0 && strict->value >= 1) {
            // The unit lower-bound DAG holds the defender's refutation of every attacker try; the
            // pairs met there are the ones a priced lower bound needs classified.
            // With a root move the unit price is written as an empty zero_set (kagero.cert.v2).
            Reason why = Reason::NONE;
            auto unit_lb = lower_bound(req_.root_sfen, {}, rm, rm.has_value() ? zero_set({}) : PriceSpec{},
                                       strict->value - 1u, why);
            note(why);
            if (unit_lb.has_value()) added += classify_new(pairs_in(unit_lb->cert));
        }
        if (ub_best.has_value()) added += classify_new(pairs_in(ub_best->cert));
        if (lb_best.has_value()) added += classify_new(pairs_in(lb_best->cert));
        if (added == 0) break;
    }

    if (ub_best.has_value()) {
        bundle_.ub_proof = add_proof(ub_best->cert);
        bundle_.nominal.ub = ub_best->value;
    }
    if (lb_best.has_value() && lb_best->value != INF) {
        bundle_.lb_proof = add_proof(lb_best->cert);
        bundle_.nominal.lb = lb_best->value + 1u; // Finite(k) at an attacker root <=> V >= k + 1
    }
    bundle_.status = classify_interval(bundle_.nominal);
    bundle_.reason = (bundle_.status == IntervalStatus::CERTIFIED)
                         ? Reason::NONE
                         : (first_reason_ == Reason::NONE ? Reason::NOMINAL_BUDGET_EXHAUSTED : first_reason_);

    // Keep only the proofs referenced by the final bundle.
    std::set<std::string> used{bundle_.strict_proof};
    if (bundle_.ub_proof) used.insert(*bundle_.ub_proof);
    if (bundle_.lb_proof) used.insert(*bundle_.lb_proof);
    for (const auto& r : bundle_.records) {
        for (const auto& p : r.proofs.base_ub) used.insert(p.proof);
        for (const auto& p : r.proofs.pair_ub) used.insert(p.proof);
        for (const auto* h : {&r.proofs.after_capture, &r.proofs.pair_lb, &r.proofs.base_lb}) {
            if (h->has_value()) used.insert(**h);
        }
    }
    for (auto it = bundle_.proofs.begin(); it != bundle_.proofs.end();) {
        it = used.count(it->first) ? std::next(it) : bundle_.proofs.erase(it);
    }

    for (const auto& r : bundle_.records) {
        if (r.verdict == PairVerdict::YES) ++out.pairs_yes;
        else if (r.verdict == PairVerdict::NO) ++out.pairs_no;
        else ++out.pairs_unknown;
    }
    out.bundle = std::move(bundle_);
    out.extractions = extractions_;
    return out;
}

} // namespace

NominalResult NominalEvaluator::evaluate(const NominalRequest& req) {
    Evaluator ev(req);
    return ev.run();
}

// ===================== Bundle JSON =====================

namespace {

std::string jstr(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    static constexpr char HEX[] = "0123456789abcdef";
                    out += "\\u00";
                    out.push_back(HEX[c >> 4]);
                    out.push_back(HEX[c & 0xF]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
    return out;
}

std::string jopt(const std::optional<uint32_t>& v) { return v ? std::to_string(*v) : "null"; }
std::string jopt(const std::optional<std::string>& v) { return v ? jstr(*v) : "null"; }
std::string jinterval(const Interval& iv) { return "[" + jopt(iv.lb) + "," + jopt(iv.ub) + "]"; }

std::string jrefs(const std::vector<ProofRef>& refs) {
    std::string s = "[";
    for (size_t i = 0; i < refs.size(); ++i) {
        if (i) s += ",";
        s += "{\"move\":" + jstr(refs[i].move) + ",\"proof\":" + jstr(refs[i].proof) + "}";
    }
    return s + "]";
}

} // namespace

std::string bundle_to_json(const NominalBundle& b) {
    std::string s = "{\n";
    s += "\"format_version\":" + jstr(BUNDLE_FORMAT_V1) + ",\n";
    s += "\"root_sfen\":" + jstr(b.root_sfen) + ",\n";
    s += "\"attacker\":" + jstr(b.attacker == Color::BLACK ? "black" : "white") + ",\n";
    if (b.root_move.has_value()) s += "\"root_move\":" + jstr(*b.root_move) + ",\n";
    s += "\"strict\":{\"proof\":" + jstr(b.strict_proof) + ",\"ub\":" + jopt(b.strict_ub) + "},\n";
    s += "\"nominal\":{\"status\":" + jstr(to_string(b.status)) + ",\"lb\":" + jopt(b.nominal.lb) +
         ",\"ub\":" + jopt(b.nominal.ub) + ",\"reason\":" + jstr(to_string(b.reason)) +
         ",\"ub_proof\":" + jopt(b.ub_proof) + ",\"lb_proof\":" + jopt(b.lb_proof) + "},\n";
    s += "\"records\":[";
    for (size_t i = 0; i < b.records.size(); ++i) {
        const auto& r = b.records[i];
        s += (i ? ",\n" : "\n");
        s += "{\"pair_id\":" + jstr(r.pair_id) + ",\"parent_sfen\":" + jstr(r.parent_sfen) +
             ",\"interposition\":" + jstr(r.interposition) + ",\"capture\":" + jstr(r.capture) +
             ",\"v_base\":" + jinterval(r.v_base) + ",\"v_pair\":" + jinterval(r.v_pair) +
             ",\"verdict\":" + jstr(to_string(r.verdict)) + ",\"reason\":" + jstr(to_string(r.reason)) +
             ",\"proofs\":{\"base_ub\":" + jrefs(r.proofs.base_ub) + ",\"pair_ub\":" + jrefs(r.proofs.pair_ub) +
             ",\"after_capture\":" + jopt(r.proofs.after_capture) + ",\"pair_lb\":" + jopt(r.proofs.pair_lb) +
             ",\"base_lb\":" + jopt(r.proofs.base_lb) + "}}";
    }
    s += b.records.empty() ? "],\n" : "\n],\n";
    s += "\"proofs\":{";
    size_t i = 0;
    for (const auto& [h, json] : b.proofs) {
        s += (i++ ? ",\n" : "\n");
        s += jstr(h) + ":" + jstr(json);
    }
    s += b.proofs.empty() ? "}\n" : "\n}\n";
    s += "}\n";
    return s;
}

namespace {

using namespace json_detail;

struct BundleReader {
    std::string err;

    bool fields_only(const JsonObject& o, std::initializer_list<const char*> allowed) {
        for (const auto& m : o) {
            bool ok = false;
            for (const char* a : allowed) ok = ok || m.first == a;
            if (!ok) {
                err = "unknown field: " + m.first;
                return false;
            }
        }
        std::set<std::string> seen;
        for (const auto& m : o) {
            if (!seen.insert(m.first).second) {
                err = "duplicate field: " + m.first;
                return false;
            }
        }
        return true;
    }
    const JsonObject* obj(const JsonValue* v, const char* what) {
        if (!v || !v->is_obj()) {
            err = std::string("expected object: ") + what;
            return nullptr;
        }
        return &std::get<JsonObject>(v->data);
    }
    const JsonArray* arr(const JsonValue* v, const char* what) {
        if (!v || !v->is_arr()) {
            err = std::string("expected array: ") + what;
            return nullptr;
        }
        return &std::get<JsonArray>(v->data);
    }
    bool str(const JsonValue* v, const char* what, std::string& out) {
        if (!v || !v->is_str()) {
            err = std::string("expected string: ") + what;
            return false;
        }
        out = std::get<std::string>(v->data);
        return true;
    }
    bool opt_str(const JsonValue* v, const char* what, std::optional<std::string>& out) {
        if (v && v->is_null()) {
            out.reset();
            return true;
        }
        std::string s;
        if (!str(v, what, s)) return false;
        out = std::move(s);
        return true;
    }
    bool opt_u32(const JsonValue* v, const char* what, std::optional<uint32_t>& out) {
        if (v && v->is_null()) {
            out.reset();
            return true;
        }
        auto u = v ? v->as_u32() : std::nullopt;
        if (!u.has_value() || *u == INF) {
            err = std::string("expected unsigned integer or null: ") + what;
            return false;
        }
        out = *u;
        return true;
    }
    bool interval(const JsonValue* v, const char* what, Interval& out) {
        const JsonArray* a = arr(v, what);
        if (!a) return false;
        if (a->size() != 2) {
            err = std::string("interval must have 2 entries: ") + what;
            return false;
        }
        return opt_u32(&(*a)[0], what, out.lb) && opt_u32(&(*a)[1], what, out.ub);
    }
    bool refs(const JsonValue* v, const char* what, std::vector<ProofRef>& out) {
        const JsonArray* a = arr(v, what);
        if (!a) return false;
        for (const auto& e : *a) {
            const JsonObject* o = obj(&e, what);
            if (!o || !fields_only(*o, {"move", "proof"})) return false;
            ProofRef r;
            if (!str(find_field(*o, "move"), "move", r.move) || !str(find_field(*o, "proof"), "proof", r.proof)) {
                return false;
            }
            out.push_back(std::move(r));
        }
        return true;
    }
    template <class E, size_t N>
    bool enum_field(const JsonValue* v, const char* what, const E (&all)[N], E& out) {
        std::string s;
        if (!str(v, what, s)) return false;
        auto e = enum_from_string(s, all);
        if (!e) {
            err = std::string("unknown value for ") + what + ": " + s;
            return false;
        }
        out = *e;
        return true;
    }
};

} // namespace

VerificationResult parse_bundle_json(const std::string& text, NominalBundle& out, const VerifyBudget& budget) {
    out = NominalBundle{};
    JsonParser parser(text, budget);
    JsonValue root;
    std::string perr;
    if (!parser.parse(root, perr)) {
        return VerificationResult::make_failure(parser.failure_kind(), "bundle JSON: " + perr);
    }
    BundleReader rd;
    auto bad = [&]() {
        return VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, "bundle: " + rd.err);
    };
    const JsonObject* o = rd.obj(&root, "root");
    if (!o) return bad();
    std::string fv;
    if (!rd.str(find_field(*o, "format_version"), "format_version", fv)) return bad();
    if (fv != BUNDLE_FORMAT_V1) {
        return VerificationResult::make_failure(VerificationFailureKind::UNSUPPORTED_FORMAT_VERSION,
                                                "unsupported bundle format_version");
    }
    if (!rd.fields_only(*o, {"format_version", "root_sfen", "attacker", "root_move", "strict", "nominal", "records",
                             "proofs"})) {
        return bad();
    }
    std::string atk;
    if (!rd.str(find_field(*o, "root_sfen"), "root_sfen", out.root_sfen) ||
        !rd.str(find_field(*o, "attacker"), "attacker", atk)) {
        return bad();
    }
    if (const JsonValue* rmv = find_field(*o, "root_move")) {
        std::string rm;
        if (!rd.str(rmv, "root_move", rm)) return bad();
        out.root_move = std::move(rm);
    }
    if (atk != "black" && atk != "white") {
        rd.err = "attacker must be black or white";
        return bad();
    }
    out.attacker = (atk == "black") ? Color::BLACK : Color::WHITE;

    const JsonObject* st = rd.obj(find_field(*o, "strict"), "strict");
    if (!st || !rd.fields_only(*st, {"proof", "ub"}) ||
        !rd.str(find_field(*st, "proof"), "strict.proof", out.strict_proof) ||
        !rd.opt_u32(find_field(*st, "ub"), "strict.ub", out.strict_ub)) {
        return bad();
    }

    const JsonObject* nm = rd.obj(find_field(*o, "nominal"), "nominal");
    if (!nm || !rd.fields_only(*nm, {"status", "lb", "ub", "reason", "ub_proof", "lb_proof"}) ||
        !rd.enum_field(find_field(*nm, "status"), "nominal.status", ALL_STATUSES, out.status) ||
        !rd.opt_u32(find_field(*nm, "lb"), "nominal.lb", out.nominal.lb) ||
        !rd.opt_u32(find_field(*nm, "ub"), "nominal.ub", out.nominal.ub) ||
        !rd.enum_field(find_field(*nm, "reason"), "nominal.reason", ALL_REASONS, out.reason) ||
        !rd.opt_str(find_field(*nm, "ub_proof"), "nominal.ub_proof", out.ub_proof) ||
        !rd.opt_str(find_field(*nm, "lb_proof"), "nominal.lb_proof", out.lb_proof)) {
        return bad();
    }

    const JsonArray* recs = rd.arr(find_field(*o, "records"), "records");
    if (!recs) return bad();
    for (const auto& rv : *recs) {
        const JsonObject* ro = rd.obj(&rv, "record");
        if (!ro || !rd.fields_only(*ro, {"pair_id", "parent_sfen", "interposition", "capture", "v_base", "v_pair",
                                          "verdict", "reason", "proofs"})) {
            return bad();
        }
        PairRecord r;
        if (!rd.str(find_field(*ro, "pair_id"), "pair_id", r.pair_id) ||
            !rd.str(find_field(*ro, "parent_sfen"), "parent_sfen", r.parent_sfen) ||
            !rd.str(find_field(*ro, "interposition"), "interposition", r.interposition) ||
            !rd.str(find_field(*ro, "capture"), "capture", r.capture) ||
            !rd.interval(find_field(*ro, "v_base"), "v_base", r.v_base) ||
            !rd.interval(find_field(*ro, "v_pair"), "v_pair", r.v_pair) ||
            !rd.enum_field(find_field(*ro, "verdict"), "verdict", ALL_VERDICTS, r.verdict) ||
            !rd.enum_field(find_field(*ro, "reason"), "reason", ALL_REASONS, r.reason)) {
            return bad();
        }
        const JsonObject* po = rd.obj(find_field(*ro, "proofs"), "proofs");
        if (!po || !rd.fields_only(*po, {"base_ub", "pair_ub", "after_capture", "pair_lb", "base_lb"}) ||
            !rd.refs(find_field(*po, "base_ub"), "base_ub", r.proofs.base_ub) ||
            !rd.refs(find_field(*po, "pair_ub"), "pair_ub", r.proofs.pair_ub) ||
            !rd.opt_str(find_field(*po, "after_capture"), "after_capture", r.proofs.after_capture) ||
            !rd.opt_str(find_field(*po, "pair_lb"), "pair_lb", r.proofs.pair_lb) ||
            !rd.opt_str(find_field(*po, "base_lb"), "base_lb", r.proofs.base_lb)) {
            return bad();
        }
        out.records.push_back(std::move(r));
    }

    const JsonObject* pr = rd.obj(find_field(*o, "proofs"), "proofs");
    if (!pr) return bad();
    for (const auto& m : *pr) {
        std::string json;
        if (!rd.str(&m.second, "proof", json)) return bad();
        if (!out.proofs.emplace(m.first, std::move(json)).second) {
            rd.err = "duplicate proof hash";
            return bad();
        }
    }
    return VerificationResult::make_valid();
}

// ===================== Bundle verification (PHASE3_SPEC.md §5.4) =====================

namespace {

enum class Check : uint8_t { OK, INVALID, UNKNOWN };

bool same_ruleset(const Ruleset& x, const Ruleset& y) {
    return x.king_mode == y.king_mode && x.defender_hand_mode == y.defender_hand_mode &&
           x.history_contract == y.history_contract && x.mudaai_mode == y.mudaai_mode &&
           x.uchifuzume == y.uchifuzume;
}

class BundleChecker {
public:
    BundleChecker(const NominalBundle& b, const VerifyBudget& budget, ProfileScope scope)
        : b_(b), budget_(budget), scope_(scope) {}

    BundleVerification run();

private:
    struct Loaded {
        Check state = Check::INVALID;
        std::string msg;
        VerificationFailureKind failure_kind = VerificationFailureKind::MALFORMED_HEADER_OR_SFEN;
        ProofCertificate cert;
        std::optional<VerificationResult> vr;
    };

    const NominalBundle& b_;
    const VerifyBudget& budget_;
    ProfileScope scope_;
    std::map<std::string, Loaded> loaded_;
    Ruleset ruleset_ = Ruleset::core_v1();
    bool have_ruleset_ = false;
    Check worst_ = Check::OK;
    std::string first_msg_;
    VerificationFailureKind first_kind_ = VerificationFailureKind::NONE;
    VerificationFailureKind last_load_kind_ = VerificationFailureKind::MALFORMED_HEADER_OR_SFEN;

    void fail(Check c, const std::string& msg, VerificationFailureKind k = VerificationFailureKind::MALFORMED_HEADER_OR_SFEN) {
        if (c == Check::OK) return;
        if (worst_ == Check::OK || (worst_ == Check::UNKNOWN && c == Check::INVALID)) {
            worst_ = c;
            first_msg_ = msg;
            first_kind_ = k;
        }
    }

    // Parses, checks canonical form and verifies one referenced certificate.
    const Loaded& load(const std::string& h) {
        auto [it, inserted] = loaded_.try_emplace(h);
        Loaded& l = it->second;
        if (!inserted) { last_load_kind_ = l.failure_kind; return l; }
        auto pit = b_.proofs.find(h);
        if (pit == b_.proofs.end()) {
            l.msg = "referenced proof missing: " + h;
            return l;
        }
        if (sha256_hex(pit->second) != h) {
            l.msg = "proof hash mismatch: " + h;
            return l;
        }
        auto pr = parse_certificate_json(pit->second, l.cert, scope_, budget_);
        if (pr.status != VerificationStatus::VALID) {
            l.state = (pr.status == VerificationStatus::UNKNOWN) ? Check::UNKNOWN : Check::INVALID;
            l.failure_kind = pr.failure_kind;
            last_load_kind_ = l.failure_kind;
            l.msg = "proof parse failed: " + pr.message;
            return l;
        }
        auto canon = ProofStore::certificate_to_json(l.cert);
        if (!canon.has_value() || *canon != pit->second) {
            l.msg = "proof is not canonical JSON: " + h;
            return l;
        }
        if (have_ruleset_ && (!same_ruleset(l.cert.header.ruleset, ruleset_) || l.cert.header.attacker != b_.attacker)) {
            l.msg = "proof ruleset/attacker differs from the strict proof";
            return l;
        }
        auto vr = IndependentVerifier::verify(l.cert, budget_, scope_);
        l.vr = vr;
        if (vr.status != VerificationStatus::VALID) {
            l.state = (vr.status == VerificationStatus::UNKNOWN) ? Check::UNKNOWN : Check::INVALID;
            l.failure_kind = vr.failure_kind;
            last_load_kind_ = l.failure_kind;
            l.msg = std::string("proof verification failed: ") + to_string(vr.failure_kind) + " " + vr.message;
            return l;
        }
        l.state = Check::OK;
        return l;
    }

    // Root setup of a pair certificate: initial position P, history [x], kind and price as required.
    Check pair_cert(const std::string& h, const ExactBoardKey& p, std::optional<rules::UsiMove>& x,
                    bool lower, const std::optional<pricing::PairKey>& zero_pair, std::string& msg,
                    const Loaded*& out) {
        const Loaded& l = load(h);
        out = &l;
        if (l.state != Check::OK) {
            msg = l.msg;
            return l.state;
        }
        const auto& hd = l.cert.header;
        const bool kind_ok = lower ? hd.certificate_kind == CertificateKind::VALUE_LOWER_BOUND
                                   : (hd.certificate_kind == CertificateKind::MATE ||
                                      hd.certificate_kind == CertificateKind::VALUE_UPPER_BOUND);
        if (!kind_ok || hd.initial_history_moves.size() != 1) {
            msg = "pair proof has the wrong kind or history";
            return Check::INVALID;
        }
        // A lower bound after the evasion must cover every attacker check.
        // An upper bound only needs one mating first move.
        if (lower && hd.root_move.has_value()) {
            msg = "pair lower-bound proof restricts root_move";
            return Check::INVALID;
        }
        auto sres = parse_sfen_checked(hd.initial_sfen, hd.ruleset, hd.attacker, scope_, opp(hd.attacker));
        if (sres.status.status != VerificationStatus::VALID || !(sres.key == p)) {
            msg = "pair proof is not rooted at the parent position";
            return Check::INVALID;
        }
        x = rules::parse_usi_move(hd.initial_history_moves[0]);
        if (!zero_pair.has_value()) {
            if (hd.price.mode != PriceMode::NONE) {
                msg = "pair proof must be unpriced";
                return Check::INVALID;
            }
        } else {
            if (hd.price.mode != PriceMode::ZERO_SET || hd.price.pairs.size() != 1 ||
                !price_pair_is(hd.price.pairs[0], *zero_pair)) {
                msg = "pair proof must price exactly this pair at 0";
                return Check::INVALID;
            }
        }
        return Check::OK;
    }

    bool price_pair_is(const PricePair& pp, const pricing::PairKey& k) const {
        auto s = parse_sfen_checked(pp.parent_sfen, ruleset_, b_.attacker, scope_, opp(b_.attacker));
        auto a = rules::parse_usi_move(pp.interposition);
        auto c = rules::parse_usi_move(pp.capture);
        return s.status.status == VerificationStatus::VALID && a && c && s.key == k.parent &&
               *a == k.interposition && *c == k.capture;
    }

    // Values of a full evasion cover: 1 + max over the certificates, one per legal evasion.
    Check cover(const std::vector<ProofRef>& refs, const ExactBoardKey& p, const std::vector<rules::UsiMove>& ev,
                const std::optional<pricing::PairKey>& zero_pair, uint32_t& value, std::string& msg) {
        if (refs.size() != ev.size()) {
            msg = "evasion cover does not list every legal evasion";
            return Check::INVALID;
        }
        std::set<std::string> want, got;
        for (const auto& x : ev) want.insert(rules::format_usi_move(x));
        uint32_t mx = 0;
        Check worst = Check::OK;
        for (const auto& r : refs) {
            if (!got.insert(r.move).second) {
                msg = "duplicate evasion in cover";
                return Check::INVALID;
            }
            std::optional<rules::UsiMove> x;
            const Loaded* l = nullptr;
            std::string m;
            Check c = pair_cert(r.proof, p, x, false, zero_pair, m, l);
            if (c == Check::OK && (!x || rules::format_usi_move(*x) != r.move)) {
                c = Check::INVALID;
                m = "cover entry move differs from the proof history";
            }
            if (c != Check::OK) {
                if (c == Check::INVALID) {
                    msg = m;
                    return c;
                }
                worst = Check::UNKNOWN;
                msg = m;
                continue;
            }
            mx = std::max(mx, l->vr->proven_upper_bound);
        }
        if (want != got) {
            msg = "evasion cover does not match the legal evasions";
            return Check::INVALID;
        }
        value = 1u + mx;
        return worst;
    }

    Check lower_cert(const std::optional<std::string>& h, const ExactBoardKey& p,
                     const std::vector<rules::UsiMove>& ev, const std::optional<pricing::PairKey>& zero_pair,
                     uint32_t need_bound, std::string& msg) {
        if (!h.has_value()) {
            msg = "missing lower-bound proof";
            return Check::INVALID;
        }
        std::optional<rules::UsiMove> x;
        const Loaded* l = nullptr;
        Check c = pair_cert(*h, p, x, true, zero_pair, msg, l);
        if (c != Check::OK) return c;
        if (!x || std::find(ev.begin(), ev.end(), *x) == ev.end()) {
            msg = "lower-bound proof is not rooted at an evasion";
            return Check::INVALID;
        }
        if (!meets_lower_bound(l->vr->proven_lower_bound, need_bound)) {
            msg = "lower-bound proof is too weak";
            return Check::INVALID;
        }
        return Check::OK;
    }

    // Re-derives one record. Returns the supported verdict (UNKNOWN when not supported).
    PairVerdict check_record(const PairRecord& r, std::optional<pricing::PairKey>& key_out) {
        auto bad = [&](const std::string& m) {
            fail(Check::INVALID, "record " + r.pair_id + ": " + m);
            return PairVerdict::UNKNOWN;
        };
        auto sres = parse_sfen_checked(r.parent_sfen, ruleset_, b_.attacker, scope_, opp(b_.attacker));
        auto a = rules::parse_usi_move(r.interposition);
        auto c = rules::parse_usi_move(r.capture);
        if (sres.status.status != VerificationStatus::VALID || !a || !c) return bad("malformed pair");
        const ExactBoardKey& p = sres.key;
        if (!pricing::is_interposition(p, *a, ruleset_)) return bad("not an interposition");
        auto checks = rules::generate_legal_checks(rules::apply_move(p, *a), ruleset_);
        if (!pricing::captures_interposition(*a, *c) || std::find(checks.begin(), checks.end(), *c) == checks.end()) {
            return bad("capture is not a legal capturing check");
        }
        if (r.pair_id != pair_id(p, r.interposition, r.capture)) return bad("pair_id mismatch");
        key_out = pricing::PairKey{p, *a, *c};
        if (r.verdict == PairVerdict::UNKNOWN) {
            if (r.v_base.lb || r.v_base.ub || r.v_pair.lb || r.v_pair.ub) return bad("UNKNOWN record claims values");
            if (r.reason == Reason::NONE) return bad("UNKNOWN record needs a reason");
            if (!r.proofs.base_ub.empty() || !r.proofs.pair_ub.empty() || r.proofs.after_capture ||
                r.proofs.pair_lb || r.proofs.base_lb) return bad("UNKNOWN record must not reference proofs");
            return PairVerdict::UNKNOWN;
        }
        if (r.reason != Reason::NONE) return bad("decided record must have reason none");
        const auto ev = rules::generate_legal_evasions(p, ruleset_);
        std::string msg;
        auto soft = [&](Check ck) {
            fail(ck, "record " + r.pair_id + ": " + msg,
                 ck == Check::UNKNOWN ? last_load_kind_
                                      : VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
            return PairVerdict::UNKNOWN;
        };
        uint32_t u = 0;
        if (r.verdict == PairVerdict::YES) {
            if (!r.proofs.pair_ub.empty() || r.proofs.base_lb) return bad("YES record has unused proof references");
            if (Check ck = cover(r.proofs.base_ub, p, ev, std::nullopt, u, msg); ck != Check::OK) return soft(ck);
            if (!r.proofs.after_capture.has_value()) return bad("YES needs after_capture");
            std::optional<rules::UsiMove> x;
            const Loaded* l = nullptr;
            if (Check ck = pair_cert(*r.proofs.after_capture, p, x, false, std::nullopt, msg, l); ck != Check::OK) {
                return soft(ck);
            }
            const DagNode* rn = nullptr;
            for (const auto& n : l->cert.dag.nodes) {
                if (n.id == l->cert.dag.root) rn = &n;
            }
            if (!x || !(*x == *a) || !rn || rn->kind != DagNodeKind::ATTACK_OR || rn->edges.size() != 1 ||
                rules::parse_usi_move(rn->edges[0].move) != c) {
                return bad("after_capture must be rooted at P·a and play c");
            }
            if (u < 2) return bad("impossible base value");
            if (Check ck = lower_cert(r.proofs.pair_lb, p, ev, key_out, u - 2u, msg); ck != Check::OK) {
                return soft(ck);
            }
            if (!(r.v_base == Interval{u, u}) || !(r.v_pair == Interval{u, u})) return bad("YES values differ");
            return PairVerdict::YES;
        }
        if (r.proofs.after_capture || r.proofs.pair_lb) return bad("NO record has unused proof references");
        // NO: V_e(P) <= u' and V_∅(P) >= u' + 1.
        uint32_t up = 0;
        if (Check ck = cover(r.proofs.pair_ub, p, ev, key_out, up, msg); ck != Check::OK) return soft(ck);
        if (Check ck = lower_cert(r.proofs.base_lb, p, ev, std::nullopt, up - 1u, msg); ck != Check::OK) {
            return soft(ck);
        }
        std::optional<uint32_t> base_ub;
        if (!r.proofs.base_ub.empty()) {
            if (Check ck = cover(r.proofs.base_ub, p, ev, std::nullopt, u, msg); ck != Check::OK) return soft(ck);
            if (u < up + 1u) return bad("contradictory NO bounds");
            base_ub = u;
        }
        if (!(r.v_pair == Interval{std::nullopt, up}) || !(r.v_base == Interval{up + 1u, base_ub})) {
            return bad("NO values differ");
        }
        return PairVerdict::NO;
    }

    // A root bound certificate: rooted at the root with empty history, listed pairs all re-derived as `need`.
    std::optional<const Loaded*> root_cert(const std::optional<std::string>& h, bool lower, PriceMode mode,
                                           PairVerdict need,
                                           const std::unordered_map<std::string, PairVerdict>& by_id) {
        if (!h.has_value()) return std::nullopt;
        const Loaded& l = load(*h);
        if (l.state != Check::OK) {
            fail(l.state, "nominal bound: " + l.msg,
                 l.state == Check::UNKNOWN ? l.failure_kind
                                           : VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
            return std::nullopt;
        }
        const auto& hd = l.cert.header;
        const bool kind_ok = lower ? hd.certificate_kind == CertificateKind::VALUE_LOWER_BOUND
                                   : (hd.certificate_kind == CertificateKind::MATE ||
                                      hd.certificate_kind == CertificateKind::VALUE_UPPER_BOUND);
        if (!kind_ok || !hd.initial_history_moves.empty() || hd.initial_sfen != b_.root_sfen ||
            hd.price.mode != mode) {
            fail(Check::INVALID, "nominal bound proof has the wrong kind, root or price mode");
            return std::nullopt;
        }
        // Root move restriction: a lower bound carries it in its header (the verifier then checks
        // the single root edge); an upper bound plays it as its single root edge.
        const bool root_ok = lower ? hd.root_move == b_.root_move
                                   : (b_.root_move.has_value() ? mate_root_plays(l.cert, *b_.root_move)
                                                               : !hd.root_move.has_value());
        if (!root_ok) {
            fail(Check::INVALID, "nominal bound proof does not match the bundle root_move");
            return std::nullopt;
        }
        for (const auto& pp : hd.price.pairs) {
            auto s = parse_sfen_checked(pp.parent_sfen, ruleset_, b_.attacker, scope_, opp(b_.attacker));
            if (s.status.status != VerificationStatus::VALID) {
                fail(Check::INVALID, "nominal bound lists a malformed pair");
                return std::nullopt;
            }
            auto it = by_id.find(pair_id(s.key, pp.interposition, pp.capture));
            if (it == by_id.end() || it->second != need) {
                fail(Check::INVALID, std::string("nominal bound lists a pair without a ") + to_string(need) +
                                         " record (local exhaustiveness)");
                return std::nullopt;
            }
        }
        return &l;
    }
};

BundleVerification BundleChecker::run() {
    BundleVerification out;
    // A bundle without a strict proof may only claim nothing.
    if (b_.strict_proof.empty()) {
        const bool claims_nothing = !b_.strict_ub && !b_.ub_proof && !b_.lb_proof && !b_.nominal.lb &&
                                    !b_.nominal.ub && b_.records.empty() && b_.proofs.empty() &&
                                    b_.status == IntervalStatus::UNKNOWN && b_.reason != Reason::NONE;
        out.overall = claims_nothing ? VerificationResult::make_valid()
                                     : VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                                                        "bundle claims values without a strict proof");
        return out;
    }
    // Every stored proof must hash correctly, even unreferenced ones.
    for (const auto& [h, json] : b_.proofs) {
        if (sha256_hex(json) != h) fail(Check::INVALID, "proof hash mismatch: " + h);
    }
    // Strict proof: unit mate cert at the root.
    {
        const Loaded& l = load(b_.strict_proof);
        if (l.state != Check::OK) {
            fail(l.state, "strict: " + l.msg, l.failure_kind);
        } else {
            const auto& hd = l.cert.header;
            if (hd.certificate_kind != CertificateKind::MATE || !hd.initial_history_moves.empty() ||
                hd.price.mode != PriceMode::NONE || hd.initial_sfen != b_.root_sfen || hd.attacker != b_.attacker) {
                fail(Check::INVALID, "strict proof must be an unpriced mate cert at the root");
            } else if (b_.root_move.has_value() && !mate_root_plays(l.cert, *b_.root_move)) {
                fail(Check::INVALID, "strict proof does not play the bundle root_move");
            } else {
                ruleset_ = hd.ruleset;
                have_ruleset_ = true;
                out.strict_ub = l.vr->proven_upper_bound;
            }
        }
    }
    if (!have_ruleset_) {
        out.overall = VerificationResult::make_failure(
            worst_ == Check::UNKNOWN ? first_kind_ : VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
            first_msg_.empty() ? "strict proof missing" : first_msg_);
        if (worst_ == Check::UNKNOWN) out.overall.status = VerificationStatus::UNKNOWN;
        out.verdicts.assign(b_.records.size(), PairVerdict::UNKNOWN);
        out.unknown = b_.records.size();
        return out;
    }
    if (out.strict_ub != b_.strict_ub) fail(Check::INVALID, "strict ub differs from the proof");

    // Records.
    std::unordered_map<std::string, PairVerdict> by_id;
    for (const auto& r : b_.records) {
        std::optional<pricing::PairKey> key;
        PairVerdict v = check_record(r, key);
        if (v != r.verdict && worst_ != Check::UNKNOWN) fail(Check::INVALID, "record " + r.pair_id + " not supported");
        if (!by_id.emplace(r.pair_id, v).second) fail(Check::INVALID, "duplicate pair_id " + r.pair_id);
        out.verdicts.push_back(v);
        if (v == PairVerdict::YES) ++out.yes;
        else if (v == PairVerdict::NO) ++out.no;
        else ++out.unknown;
    }

    // D_nominal bounds with local exhaustiveness.
    if (auto l = root_cert(b_.ub_proof, false, PriceMode::ZERO_SET, PairVerdict::YES, by_id); l.has_value()) {
        out.nominal.ub = (*l)->vr->proven_upper_bound;
    }
    if (auto l = root_cert(b_.lb_proof, true, PriceMode::ONE_SET, PairVerdict::NO, by_id); l.has_value()) {
        const SatBound lb = (*l)->vr->proven_lower_bound;
        if (lb.is_finite()) out.nominal.lb = lb.value() + 1u;
        else fail(Check::INVALID, "nominal lower bound is infinite while a mate exists");
    }
    out.status = classify_interval(out.nominal);
    if (out.nominal.lb && out.strict_ub && *out.nominal.lb > *out.strict_ub) {
        fail(Check::INVALID, "nominal lower bound exceeds the strict value");
    }
    // After a budget-only failure the re-derived values are demoted, so a mismatch is not evidence
    // of a false claim: the result stays UNKNOWN.
    if (worst_ != Check::UNKNOWN) {
        if (!(out.nominal == b_.nominal)) fail(Check::INVALID, "claimed nominal interval differs from the proofs");
        if (out.status != b_.status) fail(Check::INVALID, "claimed status differs from the proofs");
    }
    if ((b_.status == IntervalStatus::CERTIFIED) != (b_.reason == Reason::NONE)) {
        fail(Check::INVALID, "reason must be none exactly when CERTIFIED");
    }

    if (worst_ == Check::OK && loaded_.size() != b_.proofs.size()) {
        fail(Check::INVALID, "bundle contains unused proofs");
    }
    if (worst_ == Check::OK) {
        out.overall = VerificationResult::make_valid();
    } else {
        out.overall = VerificationResult::make_failure(
            first_kind_, first_msg_);
        out.overall.status = (worst_ == Check::UNKNOWN) ? VerificationStatus::UNKNOWN : VerificationStatus::INVALID;
        if (worst_ == Check::INVALID && out.overall.failure_kind == VerificationFailureKind::VERIFY_NODE_LIMIT) {
            out.overall.failure_kind = VerificationFailureKind::MALFORMED_HEADER_OR_SFEN;
        }
    }
    return out;
}

} // namespace

BundleVerification verify_bundle(const NominalBundle& b, const VerifyBudget& budget, ProfileScope scope) {
    BundleChecker ck(b, budget, scope);
    return ck.run();
}

namespace {

Reason verification_view_reason(const BundleVerification& checked) {
    if (checked.overall.status == VerificationStatus::INVALID) return Reason::VERIFICATION_FAILED;
    switch (checked.overall.failure_kind) {
        case VerificationFailureKind::VERIFY_TIME_LIMIT: return Reason::TIME_LIMIT;
        case VerificationFailureKind::VERIFY_EXTERNAL_STOP: return Reason::EXTERNAL_STOP;
        case VerificationFailureKind::VERIFY_NODE_LIMIT:
        case VerificationFailureKind::VERIFY_MEMORY_LIMIT:
        case VerificationFailureKind::VERIFY_BOUND_OVERFLOW:
            return Reason::NOMINAL_BUDGET_EXHAUSTED;
        default: return Reason::VERIFICATION_FAILED;
    }
}

bool same_requested_ruleset(const Ruleset& a, const Ruleset& b) {
    return a.king_mode == b.king_mode && a.defender_hand_mode == b.defender_hand_mode &&
           a.history_contract == b.history_contract && a.mudaai_mode == b.mudaai_mode &&
           a.uchifuzume == b.uchifuzume;
}
} // namespace

VerifiedNominalView nominal_view_from_bundle(const NominalRequest& req, const NominalBundle& bundle,
                                              const BundleVerification& checked) {
    VerifiedNominalView view;
    view.reason = Reason::VERIFICATION_FAILED;
    if (bundle.root_sfen != req.root_sfen || bundle.attacker != req.attacker || bundle.root_move != req.root_move ||
        checked.overall.status != VerificationStatus::VALID) {
        if (checked.overall.status != VerificationStatus::VALID)
            view.reason = verification_view_reason(checked);
        return view;
    }
    if (bundle.strict_proof.empty()) {
        // A genuinely empty UNKNOWN bundle is VALID but has no claims to expose.
        view.reason = bundle.reason == Reason::NONE ? Reason::VERIFICATION_FAILED : bundle.reason;
        return view;
    }
    const auto it = bundle.proofs.find(bundle.strict_proof);
    ProofCertificate cert;
    if (it == bundle.proofs.end() ||
        parse_certificate_json(it->second, cert).status != VerificationStatus::VALID ||
        !same_requested_ruleset(cert.header.ruleset, req.ruleset))
        return view;
    const BundleVerification fresh = verify_bundle(bundle, req.budget.verify);
    if (fresh.overall.status != VerificationStatus::VALID) {
        view.reason = verification_view_reason(fresh);
        return view;
    }
    view.nominal = fresh.nominal;
    view.status = fresh.status;
    view.reason = bundle.reason;
    view.strict_ub = fresh.strict_ub;
    view.pairs_yes = fresh.yes;
    view.pairs_no = fresh.no;
    view.pairs_unknown = fresh.unknown;
    view.evidence = bundle.records;
    view.can_export_bundle = !bundle.proofs.empty();
    return view;
}

VerifiedNominalView evaluate_nominal_for_cli(const std::string& root_sfen, Color attacker,
                                             const Ruleset& ruleset, const NominalBudget& budget,
                                             bool eligible, NominalBundle* output_bundle) {
    if (!eligible) {
        VerifiedNominalView view;
        view.reason = Reason::OUT_OF_SCOPE;
        return view;
    }
    NominalRequest req;
    req.root_sfen = root_sfen;
    req.attacker = attacker;
    req.ruleset = ruleset;
    req.budget = budget;
    // Strict proof is intentionally not supplied by the ordinary solver.
    const NominalResult raw = NominalEvaluator::evaluate(req);
    const BundleVerification checked = verify_bundle(raw.bundle, budget.verify);
    auto view = nominal_view_from_bundle(req, raw.bundle, checked);
    if (output_bundle && view.can_export_bundle) *output_bundle = raw.bundle;
    return view;
}

} // namespace kagero::proof::nominal
