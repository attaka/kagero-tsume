#include "extractor_lb.hpp"

#include <algorithm>
#include <chrono>
#include <queue>
#include <unordered_map>
#include <unordered_set>

namespace kagero::proof {

namespace {

// Price context of an attacker node: the interposition a that was just played (the parent P is
// recoverable from the state and a). Only set when pricing is active.
struct PriceCtx {
    bool has = false;
    ExactBoardKey parent{};
    rules::UsiMove a{};
};

struct StateCtxKey {
    ExactBoardKey state;
    bool has_ctx = false;
    rules::UsiMove a{};

    bool operator==(const StateCtxKey& o) const noexcept {
        return has_ctx == o.has_ctx && state == o.state && (!has_ctx || a == o.a);
    }
};

struct StateCtxKeyHash {
    size_t operator()(const StateCtxKey& k) const noexcept {
        size_t h = ExactBoardKeyHash{}(k.state);
        if (k.has_ctx) {
            h ^= (static_cast<size_t>(k.a.to_sq) << 8 | k.a.from_sq | static_cast<size_t>(k.a.drop_pt) << 16 |
                  static_cast<size_t>(k.a.is_drop) << 24) * 0xC2B2AE3D27D4EB4FULL;
        }
        return h;
    }
};

struct MemoKey {
    StateCtxKey sc;
    uint32_t rem_plies = 0;

    bool operator==(const MemoKey& o) const noexcept {
        return rem_plies == o.rem_plies && sc == o.sc;
    }
};

struct MemoKeyHash {
    size_t operator()(const MemoKey& k) const noexcept {
        size_t h = StateCtxKeyHash{}(k.sc);
        h ^= static_cast<size_t>(k.rem_plies) * 0x9E3779B97F4A7C15ULL;
        return h;
    }
};

struct BuildOutcome {
    bool ok = false;
    bool aborted = false;
    VerificationFailureKind failure_kind = VerificationFailureKind::BOUND_VIOLATION;
    std::string message;
    NodeId node_id = 0;
    SatBound proven_lb = SatBound::zero();
    bool path_dependent = false;
};

class LbBuilder {
public:
    explicit LbBuilder(const LowerBoundExtractionRequest& req)
        : req_(req), start_tp_(std::chrono::steady_clock::now()) {}

    LowerBoundExtractionResult run() {
        LowerBoundExtractionResult res;

        if (req_.root_move.has_value() && req_.price.mode == PriceMode::NONE) {
            res.status = ExtractionStatus::FAILED;
            res.failure_kind = VerificationFailureKind::MALFORMED_HEADER_OR_SFEN;
            res.message = "root_move requires a priced (kagero.cert.v2) request";
            return res;
        }

        CertificateHeader hdr;
        hdr.format_version = (req_.price.mode == PriceMode::NONE) ? CERT_FORMAT_V1 : CERT_FORMAT_V2;
        hdr.price = req_.price;
        hdr.root_move = req_.root_move;
        hdr.certificate_kind = CertificateKind::VALUE_LOWER_BOUND;
        hdr.ruleset = req_.ruleset;
        hdr.initial_sfen = req_.initial_sfen;
        hdr.initial_history_moves = req_.initial_history_moves;
        hdr.attacker = req_.attacker;
        hdr.bound_plies = req_.bound_plies;
        hdr.claim = ClaimKind::MATE_LOWER_BOUND;
        hdr.claim_scope = req_.initial_history_moves.empty()
                              ? ClaimScope::POSITIONAL_AND_HISTORY
                              : ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY;

        if (auto hres = validate_header_metadata(hdr, ProfileScope::KAGERO_INTERNAL);
            hres.status != VerificationStatus::VALID) {
            res.status = ExtractionStatus::FAILED;
            res.failure_kind = hres.failure_kind;
            res.message = hres.message;
            return res;
        }

        const Color start_turn = ((req_.initial_history_moves.size() % 2u) == 0u)
                                     ? req_.attacker
                                     : opp(req_.attacker);
        auto sfen_res = parse_sfen_checked(
            req_.initial_sfen, req_.ruleset, req_.attacker, ProfileScope::KAGERO_INTERNAL, start_turn);
        if (sfen_res.status.status != VerificationStatus::VALID) {
            res.status = ExtractionStatus::FAILED;
            res.failure_kind = sfen_res.status.failure_kind;
            res.message = sfen_res.status.message;
            return res;
        }

        std::vector<ExactBoardKey> prefix_states;
        prefix_states.reserve(req_.initial_history_moves.size() + 1);
        ExactBoardKey cur = sfen_res.key;
        prefix_states.push_back(cur);

        for (const auto& mv_str : req_.initial_history_moves) {
            auto mv_opt = rules::parse_usi_move(mv_str);
            if (!mv_opt.has_value()) {
                res.status = ExtractionStatus::FAILED;
                res.failure_kind = VerificationFailureKind::MALFORMED_HEADER_OR_SFEN;
                res.message = "invalid USI move in initial_history_moves";
                return res;
            }
            auto legal = rules::generate_shogi_legal_moves(cur, req_.ruleset);
            if (std::find(legal.begin(), legal.end(), *mv_opt) == legal.end()) {
                res.status = ExtractionStatus::FAILED;
                res.failure_kind = VerificationFailureKind::ILLEGAL_MOVE;
                res.message = "illegal move in initial_history_moves";
                return res;
            }
            cur = rules::apply_move(cur, *mv_opt);
            prefix_states.push_back(cur);
        }

        if (cur.turn != req_.attacker || rules::is_in_check(cur, opp(cur.turn))) {
            res.status = ExtractionStatus::FAILED;
            res.failure_kind = VerificationFailureKind::MALFORMED_HEADER_OR_SFEN;
            res.message = "P_0 invalid turn or non-mover in check";
            return res;
        }

        for (size_t i = 0; i + 1 < prefix_states.size(); ++i) {
            if (rules::generate_shogi_legal_moves(prefix_states[i], req_.ruleset).empty()) {
                res.status = ExtractionStatus::FAILED;
                res.failure_kind = VerificationFailureKind::MALFORMED_HEADER_OR_SFEN;
                res.message = "terminal state inside initial_history_moves";
                return res;
            }
        }

        const HistoryContract hc = req_.ruleset.history_contract;
        const size_t rec_start = (hc == HistoryContract::CONTRACT_B) ? 0 : 1;
        if (prefix_states.size() > 1) {
            for (size_t i = rec_start; i + 1 < prefix_states.size(); ++i) {
                if (!initial_rec_.insert(prefix_states[i]).second) {
                    res.status = ExtractionStatus::FAILED;
                    res.failure_kind = VerificationFailureKind::HISTORY_REVISIT;
                    res.message = "repetition inside initial_history_moves";
                    return res;
                }
            }
        }

        for (const auto& k : initial_rec_) {
            ++path_rec_[k];
        }

        if (req_.price.mode != PriceMode::NONE) {
            if (auto pr = pricing::PriceSet::build(req_.price, req_.ruleset, req_.attacker,
                                                   ProfileScope::KAGERO_INTERNAL, price_set_);
                pr.status != VerificationStatus::VALID) {
                res.status = ExtractionStatus::FAILED;
                res.failure_kind = pr.failure_kind;
                res.message = pr.message;
                return res;
            }
        }

        const ExactBoardKey& p0 = prefix_states.back();
        PriceCtx root_ctx;
        if (price_set_.active() && prefix_states.size() >= 2) {
            const ExactBoardKey& pp = prefix_states[prefix_states.size() - 2];
            auto last = rules::parse_usi_move(req_.initial_history_moves.back());
            if (last && pricing::is_interposition(pp, *last, req_.ruleset)) {
                root_ctx = PriceCtx{true, pp, *last};
            }
        }
        BuildOutcome root_out = build(p0, req_.bound_plies, 0, root_ctx);
        if (!root_out.ok) {
            res.status = root_out.aborted ? ExtractionStatus::BUDGET_EXHAUSTED : ExtractionStatus::FAILED;
            res.failure_kind = root_out.failure_kind;
            res.message = root_out.message;
            return res;
        }

        // Compact DAG to reachable nodes only (root -> 0..K-1)
        std::vector<NodeId> remap(nodes_.size(), UINT32_MAX);
        std::vector<DagNode> compact;
        std::queue<NodeId> q;
        remap[root_out.node_id] = 0;
        q.push(root_out.node_id);
        std::vector<NodeId> order;
        while (!q.empty()) {
            NodeId u = q.front();
            q.pop();
            order.push_back(u);
            for (const auto& e : nodes_[u].edges) {
                if (remap[e.child] == UINT32_MAX) {
                    remap[e.child] = static_cast<NodeId>(order.size() + q.size());
                    q.push(e.child);
                }
            }
        }

        compact.resize(order.size());
        uint64_t edge_cnt = 0;
        for (size_t i = 0; i < order.size(); ++i) {
            DagNode n = nodes_[order[i]];
            n.id = static_cast<NodeId>(i);
            for (auto& e : n.edges) {
                e.child = remap[e.child];
                ++edge_cnt;
            }
            compact[i] = std::move(n);
        }

        ProofCertificate cert;
        cert.header = std::move(hdr);
        cert.dag.root = 0;
        cert.dag.nodes = std::move(compact);
        if (price_set_.active()) {
            if (auto ar = pricing::assign_edge_costs(cert); ar.status != VerificationStatus::VALID) {
                res.status = ExtractionStatus::FAILED;
                res.failure_kind = ar.failure_kind;
                res.message = ar.message;
                return res;
            }
        }

        res.status = ExtractionStatus::EXTRACTED;
        res.failure_kind = VerificationFailureKind::NONE;
        res.nodes_built = cert.dag.nodes.size();
        res.edges_built = edge_cnt;
        res.proven_lower_bound = root_out.proven_lb;
        res.cert = std::move(cert);
        return res;
    }

private:
    const LowerBoundExtractionRequest& req_;
    std::chrono::steady_clock::time_point start_tp_;
    std::vector<DagNode> nodes_;
    uint64_t total_edges_ = 0;
    std::unordered_set<ExactBoardKey, ExactBoardKeyHash> initial_rec_;
    std::unordered_map<ExactBoardKey, int, ExactBoardKeyHash> path_rec_;
    std::unordered_map<MemoKey, std::pair<NodeId, SatBound>, MemoKeyHash> memo_;
    std::unordered_map<StateCtxKey, uint32_t, StateCtxKeyHash> min_failed_rem_;
    pricing::PriceSet price_set_;

    // Price of attacker check c under context ctx (PHASE3_SPEC.md §2.1).
    uint8_t attacker_cost(const PriceCtx& ctx, const rules::UsiMove& c) const {
        if (!ctx.has) return 1;
        return (pricing::captures_interposition(ctx.a, c) &&
                price_set_.contains(pricing::PairKey{ctx.parent, ctx.a, c})) ? 0 : 1;
    }

    std::optional<BuildOutcome> check_budget(uint32_t depth) const {
        if (req_.budget.external_stop &&
            req_.budget.external_stop->load(std::memory_order_relaxed)) {
            return BuildOutcome{false, true, VerificationFailureKind::VERIFY_EXTERNAL_STOP,
                                "external_stop triggered", 0, SatBound::zero(), false};
        }
        if (req_.budget.force_deadline_expired) {
            return BuildOutcome{false, true, VerificationFailureKind::VERIFY_TIME_LIMIT,
                                "extraction deadline expired", 0, SatBound::zero(), false};
        }
        if (req_.budget.max_time_ms > 0.0) {
            auto now = std::chrono::steady_clock::now();
            double ms = std::chrono::duration<double, std::milli>(now - start_tp_).count();
            if (ms > req_.budget.max_time_ms) {
                return BuildOutcome{false, true, VerificationFailureKind::VERIFY_TIME_LIMIT,
                                    "max_time_ms exceeded", 0, SatBound::zero(), false};
            }
        }
        if (nodes_.size() >= req_.budget.max_nodes) {
            return BuildOutcome{false, true, VerificationFailureKind::VERIFY_NODE_LIMIT,
                                "max_nodes exceeded", 0, SatBound::zero(), false};
        }
        if (total_edges_ >= req_.budget.max_edges) {
            return BuildOutcome{false, true, VerificationFailureKind::VERIFY_NODE_LIMIT,
                                "max_edges exceeded", 0, SatBound::zero(), false};
        }
        if (depth > req_.budget.max_depth) {
            return BuildOutcome{false, true, VerificationFailureKind::VERIFY_NODE_LIMIT,
                                "max_depth exceeded", 0, SatBound::zero(), false};
        }
        return std::nullopt;
    }

    NodeId alloc_node(DagNodeKind kind, std::vector<DagEdge> edges, bool path_dependent) {
        NodeId id = static_cast<NodeId>(nodes_.size());
        total_edges_ += edges.size();
        DagNode node;
        node.id = id;
        node.kind = kind;
        node.is_known_kind = true;
        node.path_dependent = path_dependent;
        node.edges = std::move(edges);
        nodes_.push_back(std::move(node));
        return id;
    }

    void record_fail(const StateCtxKey& sk, uint32_t rem) {
        auto it = min_failed_rem_.find(sk);
        if (it == min_failed_rem_.end() || rem < it->second) {
            min_failed_rem_[sk] = rem;
        }
    }

    BuildOutcome build(const ExactBoardKey& st, uint32_t rem, uint32_t depth, const PriceCtx& ctx) {
        const StateCtxKey sk{st, ctx.has, ctx.has ? ctx.a : rules::UsiMove{}};
        if (auto berr = check_budget(depth)) {
            return *berr;
        }

        // Check repetition in Rec(pi)
        if (auto rit = path_rec_.find(st); rit != path_rec_.end() && rit->second > 0) {
            NodeId id = alloc_node(DagNodeKind::REPETITION, {}, true);
            return {true, false, VerificationFailureKind::NONE, {}, id, REPETITION_LB, true};
        }

        // Check non-path-dependent memoization
        MemoKey mkey{sk, rem};
        if (auto mit = memo_.find(mkey); mit != memo_.end()) {
            return {true, false, VerificationFailureKind::NONE, {}, mit->second.first, mit->second.second, false};
        }

        if (auto fit = min_failed_rem_.find(sk); fit != min_failed_rem_.end() && rem >= fit->second) {
            return {false, false, VerificationFailureKind::BOUND_VIOLATION,
                    "cached lower bound failure", 0, SatBound::zero(), false};
        }

        const bool inject_self = !(depth == 0 &&
                                   req_.ruleset.history_contract == HistoryContract::CONTRACT_A &&
                                   req_.initial_history_moves.empty());

        if (st.turn == req_.attacker) {
            auto checks = rules::generate_legal_checks(st, req_.ruleset);
            if (depth == 0 && req_.root_move.has_value()) {
                auto rm = rules::parse_usi_move(*req_.root_move);
                if (!rm.has_value() || std::find(checks.begin(), checks.end(), *rm) == checks.end()) {
                    return {false, false, VerificationFailureKind::ILLEGAL_MOVE,
                            "root_move is not a legal check", 0, SatBound::zero(), false};
                }
                checks = {*rm};
            }
            if (checks.empty()) {
                NodeId id = alloc_node(DagNodeKind::NO_CHECKS, {}, false);
                memo_.emplace(mkey, std::make_pair(id, NO_CHECKS_LB));
                return {true, false, VerificationFailureKind::NONE, {}, id, NO_CHECKS_LB, false};
            }
            if (rem == 0) {
                // Priced leaf claims L*_S >= 1: no 0-cost check may mate immediately.
                for (const auto& c : checks) {
                    if (attacker_cost(ctx, c) != 0) continue;
                    if (rules::generate_legal_evasions(rules::apply_move(st, c), req_.ruleset).empty()) {
                        record_fail(sk, 0);
                        return {false, false, VerificationFailureKind::BOUND_VIOLATION,
                                "0-cost capture mates immediately", 0, SatBound::zero(), false};
                    }
                }
                NodeId id = alloc_node(DagNodeKind::BOUND_EXHAUSTED, {}, false);
                if (!(depth == 0 && req_.root_move.has_value())) memo_.emplace(mkey, std::make_pair(id, BOUND_EXHAUSTED_LB));
                return {true, false, VerificationFailureKind::NONE, {}, id, BOUND_EXHAUSTED_LB, false};
            }

            if (inject_self) ++path_rec_[st];

            std::vector<DagEdge> edges;
            edges.reserve(checks.size());
            SatBound min_lb = SatBound::infinite();
            SatBound min_lb0 = SatBound::infinite();
            bool any_pdep = false;

            for (const auto& mv : checks) {
                ExactBoardKey child_st = rules::apply_move(st, mv);
                const uint8_t cost = attacker_cost(ctx, mv);
                BuildOutcome ch = build(child_st, rem - cost, depth + 1, PriceCtx{});
                if (!ch.ok) {
                    if (inject_self) {
                        if (--path_rec_[st] == 0) path_rec_.erase(st);
                    }
                    if (!ch.aborted) {
                        record_fail(sk, rem);
                    }
                    return ch;
                }
                if (cost == 0) {
                    // L*_S(u) <= L*_S(child): the 0-cost edge contributes child's bound directly.
                    min_lb0 = sat_min(min_lb0, ch.proven_lb);
                } else {
                    min_lb = sat_min(min_lb, ch.proven_lb);
                }
                any_pdep = any_pdep || ch.path_dependent;
                edges.push_back(DagEdge{rules::format_usi_move(mv), ch.node_id});
            }

            if (inject_self) {
                if (--path_rec_[st] == 0) path_rec_.erase(st);
            }

            auto add_res = sat_add1(min_lb);
            if (add_res.overflow) {
                return {false, true, VerificationFailureKind::VERIFY_BOUND_OVERFLOW,
                        "SatBound overflow in ATTACK_ALL", 0, SatBound::zero(), false};
            }
            add_res.bound = sat_min(add_res.bound, min_lb0);
            NodeId id = alloc_node(DagNodeKind::ATTACK_ALL, std::move(edges), any_pdep);
            if (!any_pdep && !(depth == 0 && req_.root_move.has_value())) {
                memo_.emplace(mkey, std::make_pair(id, add_res.bound));
            }
            return {true, false, VerificationFailureKind::NONE, {}, id, add_res.bound, any_pdep};
        } else {
            const Color def = opp(req_.attacker);
            if (!rules::is_in_check(st, def)) {
                return {false, false, VerificationFailureKind::INVALID_TERMINAL,
                        "defender not in check", 0, SatBound::zero(), false};
            }
            auto evasions = rules::generate_legal_evasions(st, req_.ruleset);
            if (evasions.empty()) {
                // Mated terminal: BOUND_EXHAUSTED is strictly forbidden here!
                record_fail(sk, 0);
                return {false, false, VerificationFailureKind::INVALID_TERMINAL,
                        "position is mated; cannot prove lower bound", 0, SatBound::zero(), false};
            }
            if (rem == 0) {
                NodeId id = alloc_node(DagNodeKind::BOUND_EXHAUSTED, {}, false);
                memo_.emplace(mkey, std::make_pair(id, BOUND_EXHAUSTED_LB));
                return {true, false, VerificationFailureKind::NONE, {}, id, BOUND_EXHAUSTED_LB, false};
            }

            // Order evasions: hinted moves first, then king moves / captures / non-drops / drops
            std::vector<rules::UsiMove> ordered;
            ordered.reserve(evasions.size());
            std::vector<bool> used(evasions.size(), false);

            if (req_.hint_fn) {
                auto hints = req_.hint_fn(st, rem);
                for (const auto& hstr : hints) {
                    auto hmv = rules::parse_usi_move(hstr);
                    if (!hmv.has_value()) continue;
                    for (size_t i = 0; i < evasions.size(); ++i) {
                        if (!used[i] && evasions[i] == *hmv) {
                            ordered.push_back(evasions[i]);
                            used[i] = true;
                            break;
                        }
                    }
                }
            }

            if (!req_.strict_hint_only) {
                std::vector<rules::UsiMove> rest;
                for (size_t i = 0; i < evasions.size(); ++i) {
                    if (!used[i]) rest.push_back(evasions[i]);
                }
                std::stable_sort(rest.begin(), rest.end(), [&](const rules::UsiMove& a, const rules::UsiMove& b) {
                    auto score = [&](const rules::UsiMove& m) -> int {
                        if (!m.is_drop) {
                            Piece mp = st.board[m.from_sq];
                            if (piece_type(mp) == PieceType::KING) return 0;
                            if (st.board[m.to_sq] != EMPTY_PIECE) return 1;
                            return 2;
                        }
                        return 3;
                    };
                    return score(a) < score(b);
                });
                ordered.insert(ordered.end(), rest.begin(), rest.end());
            }

            if (ordered.empty()) {
                return {false, false, VerificationFailureKind::BOUND_VIOLATION,
                        "no legal evasion available under strict_hint_only", 0, SatBound::zero(), false};
            }

            if (inject_self) ++path_rec_[st];

            for (const auto& mv : ordered) {
                ExactBoardKey child_st = rules::apply_move(st, mv);
                PriceCtx child_ctx;
                if (price_set_.active()) {
                    const bool interpos = mv.is_drop ||
                        (piece_type(st.board[mv.from_sq]) != PieceType::KING && st.board[mv.to_sq] == EMPTY_PIECE);
                    if (interpos) child_ctx = PriceCtx{true, st, mv};
                }
                BuildOutcome ch = build(child_st, rem - 1, depth + 1, child_ctx);
                if (ch.aborted) {
                    if (inject_self) {
                        if (--path_rec_[st] == 0) path_rec_.erase(st);
                    }
                    return ch;
                }
                if (ch.ok) {
                    if (inject_self) {
                        if (--path_rec_[st] == 0) path_rec_.erase(st);
                    }
                    auto add_res = sat_add1(ch.proven_lb);
                    if (add_res.overflow) {
                        return {false, true, VerificationFailureKind::VERIFY_BOUND_OVERFLOW,
                                "SatBound overflow in DEFEND_CHOICE", 0, SatBound::zero(), false};
                    }
                    std::vector<DagEdge> edges;
                    edges.push_back(DagEdge{rules::format_usi_move(mv), ch.node_id});
                    NodeId id = alloc_node(DagNodeKind::DEFEND_CHOICE, std::move(edges), ch.path_dependent);
                    if (!ch.path_dependent) {
                        memo_.emplace(mkey, std::make_pair(id, add_res.bound));
                    }
                    return {true, false, VerificationFailureKind::NONE, {}, id, add_res.bound, ch.path_dependent};
                }
            }

            if (inject_self) {
                if (--path_rec_[st] == 0) path_rec_.erase(st);
            }
            record_fail(sk, rem);
            return {false, false, VerificationFailureKind::BOUND_VIOLATION,
                    "no defender refutation achieves required lower bound", 0, SatBound::zero(), false};
        }
    }
};

bool headers_compatible(const CertificateHeader& a, const CertificateHeader& b, ProfileScope scope, std::string& err_msg) {
    if (a.format_version != b.format_version) {
        err_msg = "format_version mismatch";
        return false;
    }
    if (a.root_move != b.root_move) {
        err_msg = "root_move mismatch";
        return false;
    }
    if (!(a.price == b.price)) {
        err_msg = "price spec mismatch";
        return false;
    }
    if (a.ruleset.king_mode != b.ruleset.king_mode ||
        a.ruleset.defender_hand_mode != b.ruleset.defender_hand_mode ||
        a.ruleset.history_contract != b.ruleset.history_contract ||
        a.ruleset.mudaai_mode != b.ruleset.mudaai_mode ||
        a.ruleset.uchifuzume != b.ruleset.uchifuzume) {
        err_msg = "ruleset mismatch";
        return false;
    }
    if (a.attacker != b.attacker) {
        err_msg = "attacker mismatch";
        return false;
    }
    if (a.claim_scope != b.claim_scope || a.initial_history_moves != b.initial_history_moves) {
        err_msg = "initial_history_moves or claim_scope mismatch";
        return false;
    }
    const Color start_turn = ((a.initial_history_moves.size() % 2u) == 0u) ? a.attacker : opp(a.attacker);
    auto sa = parse_sfen_checked(a.initial_sfen, a.ruleset, a.attacker, scope, start_turn);
    auto sb = parse_sfen_checked(b.initial_sfen, b.ruleset, b.attacker, scope, start_turn);
    if (sa.status.status != VerificationStatus::VALID || sb.status.status != VerificationStatus::VALID) {
        err_msg = "invalid initial_sfen";
        return false;
    }
    if (sa.key != sb.key) {
        err_msg = "initial_sfen position mismatch";
        return false;
    }
    return true;
}

} // namespace

ShortestProofStatus classify_shortest_bounds(uint32_t ub, SatBound lb) {
    if (!lb.is_finite() || lb.value() >= ub) {
        return ShortestProofStatus::REJECTED_CONTRADICTION;
    }
    if ((ub % 2u) == 1u &&
        (lb.value() == ub - 1u || (ub >= 3u && lb.value() == ub - 2u))) {
        return ShortestProofStatus::SHORTEST_CERTIFIED;
    }
    return ShortestProofStatus::UNDETERMINED_GAP;
}

LowerBoundExtractionResult LowerBoundDagExtractor::extract(const LowerBoundExtractionRequest& req) {
    LbBuilder builder(req);
    return builder.run();
}

ShortestProofResult ShortestProofIntegrator::integrate(
    const std::optional<ProofCertificate>& ub_cert,
    const std::optional<ProofCertificate>& lb_cert,
    const VerifyBudget& budget,
    ProfileScope scope) {
    ShortestProofResult out;

    if (!ub_cert.has_value() && !lb_cert.has_value()) {
        out.status = ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED;
        out.message = "neither upper-bound nor lower-bound certificate provided";
        return out;
    }

    if (ub_cert.has_value()) {
        if (ub_cert->header.certificate_kind != CertificateKind::VALUE_UPPER_BOUND &&
            ub_cert->header.certificate_kind != CertificateKind::MATE) {
            out.ub_verification = VerificationResult::make_failure(
                VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                "ub_cert must be MATE or VALUE_UPPER_BOUND");
        } else {
            out.ub_verification = IndependentVerifier::verify(*ub_cert, budget, scope);
        }
        if (out.ub_verification.status == VerificationStatus::VALID) {
            out.proven_upper_bound = out.ub_verification.proven_upper_bound;
        }
    }

    if (lb_cert.has_value()) {
        if (lb_cert->header.certificate_kind != CertificateKind::VALUE_LOWER_BOUND &&
            lb_cert->header.certificate_kind != CertificateKind::NO_MATE) {
            out.lb_verification = VerificationResult::make_failure(
                VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                "lb_cert must be VALUE_LOWER_BOUND or NO_MATE");
        } else {
            out.lb_verification = IndependentVerifier::verify(*lb_cert, budget, scope);
        }
        if (out.lb_verification.status == VerificationStatus::VALID) {
            out.proven_lower_bound =
                (lb_cert->header.certificate_kind == CertificateKind::NO_MATE)
                    ? SatBound::infinite()
                    : out.lb_verification.proven_lower_bound;
        }
    }

    if (ub_cert.has_value() && !lb_cert.has_value()) {
        if (out.ub_verification.status == VerificationStatus::VALID) {
            out.status = ShortestProofStatus::UB_ONLY;
            out.message = "upper bound verified; lower bound not provided";
        } else {
            out.status = ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED;
            out.message = "upper-bound verification failed: " + out.ub_verification.message;
        }
        return out;
    }

    if (!ub_cert.has_value() && lb_cert.has_value()) {
        if (out.lb_verification.status == VerificationStatus::VALID) {
            out.status = ShortestProofStatus::LB_ONLY;
            out.message = (lb_cert->header.certificate_kind == CertificateKind::NO_MATE)
                              ? "unbounded NO_MATE verified; upper bound not provided"
                              : "lower bound verified; upper bound not provided";
        } else {
            out.status = ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED;
            out.message = "lower-bound verification failed: " + out.lb_verification.message;
        }
        return out;
    }

    // Both certificates provided
    std::string compat_err;
    if (!headers_compatible(ub_cert->header, lb_cert->header, scope, compat_err)) {
        out.status = ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED;
        out.message = "composition rejected: " + compat_err;
        return out;
    }

    if (out.ub_verification.status != VerificationStatus::VALID ||
        out.lb_verification.status != VerificationStatus::VALID) {
        out.status = ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED;
        if (out.ub_verification.status != VerificationStatus::VALID &&
            out.lb_verification.status != VerificationStatus::VALID) {
            out.message = "both upper-bound and lower-bound verification failed";
        } else if (out.ub_verification.status != VerificationStatus::VALID) {
            out.message = "upper-bound verification failed: " + out.ub_verification.message;
        } else {
            out.message = "lower-bound verification failed: " + out.lb_verification.message;
        }
        return out;
    }

    const uint32_t ub = out.ub_verification.proven_upper_bound;
    const SatBound lb = *out.proven_lower_bound;

    const ShortestProofStatus cls = classify_shortest_bounds(ub, lb);
    out.status = cls;
    if (cls == ShortestProofStatus::REJECTED_CONTRADICTION) {
        out.message = !lb.is_finite()
            ? "contradiction: NO_MATE or infinite lower bound contradicts proven upper bound"
            : "contradiction: proven lower bound contradicts proven upper bound";
        return out;
    }
    if (cls == ShortestProofStatus::SHORTEST_CERTIFIED) {
        out.shortest_certified = true;
        out.certified_shortest_plies = ub;
        out.message = "shortest mate certified";
        return out;
    }

    out.message = "lower bound does not close gap to upper bound";
    return out;
}

ShortestProofResult ShortestProofIntegrator::integrate_json(
    const std::optional<std::string>& ub_json,
    const std::optional<std::string>& lb_json,
    const VerifyBudget& budget,
    ProfileScope scope) {
    std::optional<ProofCertificate> ub_cert;
    std::optional<ProofCertificate> lb_cert;
    ShortestProofResult out;

    if (ub_json.has_value()) {
        ProofCertificate c;
        auto pr = parse_certificate_json(*ub_json, c, scope, budget);
        if (pr.status != VerificationStatus::VALID) {
            out.ub_verification = pr;
            out.status = ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED;
            out.message = "ub_json parse failed: " + pr.message;
            return out;
        }
        ub_cert = std::move(c);
    }
    if (lb_json.has_value()) {
        ProofCertificate c;
        auto pr = parse_certificate_json(*lb_json, c, scope, budget);
        if (pr.status != VerificationStatus::VALID) {
            out.lb_verification = pr;
            out.status = ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED;
            out.message = "lb_json parse failed: " + pr.message;
            return out;
        }
        lb_cert = std::move(c);
    }
    return integrate(ub_cert, lb_cert, budget, scope);
}

} // namespace kagero::proof
