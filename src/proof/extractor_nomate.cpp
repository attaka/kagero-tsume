#include "extractor_nomate.hpp"

#include <algorithm>
#include <chrono>
#include <queue>
#include <unordered_map>
#include <unordered_set>

namespace kagero::proof {

namespace {

struct VisitingInfo {
    NodeId node_id = 0;
    uint32_t depth = 0;
};

struct BuildOutcome {
    bool ok = false;
    bool aborted = false;
    VerificationFailureKind failure_kind = VerificationFailureKind::INVALID_TERMINAL;
    std::string message;
    NodeId node_id = 0;
    uint32_t min_back_depth = UINT32_MAX;
};

class NoMateBuilder {
public:
    explicit NoMateBuilder(const NoMateExtractionRequest& req)
        : req_(req), start_tp_(std::chrono::steady_clock::now()) {}

    NoMateExtractionResult run() {
        NoMateExtractionResult res;

        CertificateHeader hdr;
        hdr.format_version = "kagero.cert.v1";
        hdr.certificate_kind = CertificateKind::NO_MATE;
        hdr.ruleset = req_.ruleset;
        hdr.initial_sfen = req_.initial_sfen;
        hdr.initial_history_moves.clear();
        hdr.attacker = req_.attacker;
        hdr.bound_plies = std::nullopt;
        hdr.claim = ClaimKind::UNBOUNDED_NO_MATE;
        hdr.claim_scope = ClaimScope::POSITIONAL_AND_HISTORY;

        if (auto hres = validate_header_metadata(hdr, ProfileScope::KAGERO_INTERNAL);
            hres.status != VerificationStatus::VALID) {
            res.status = ExtractionStatus::FAILED;
            res.failure_kind = hres.failure_kind;
            res.message = hres.message;
            return res;
        }

        auto sfen_res = parse_sfen_checked(
            req_.initial_sfen, req_.ruleset, req_.attacker, ProfileScope::KAGERO_INTERNAL, req_.attacker);
        if (sfen_res.status.status != VerificationStatus::VALID) {
            res.status = ExtractionStatus::FAILED;
            res.failure_kind = sfen_res.status.failure_kind;
            res.message = sfen_res.status.message;
            return res;
        }

        BuildOutcome root_out = build(sfen_res.key, 0);
        if (!root_out.ok) {
            res.status = root_out.aborted ? ExtractionStatus::BUDGET_EXHAUSTED : ExtractionStatus::FAILED;
            res.failure_kind = root_out.failure_kind;
            res.message = root_out.message;
            return res;
        }

        // Compact graph to reachable nodes only (root -> 0..K-1)
        std::vector<NodeId> remap(nodes_.size(), UINT32_MAX);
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

        std::vector<DagNode> compact(order.size());
        uint64_t edge_cnt = 0;
        for (size_t i = 0; i < order.size(); ++i) {
            DagNode n = nodes_[order[i]];
            n.id = static_cast<NodeId>(i);
            n.path_dependent = false;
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

        res.status = ExtractionStatus::EXTRACTED;
        res.failure_kind = VerificationFailureKind::NONE;
        res.nodes_built = cert.dag.nodes.size();
        res.edges_built = edge_cnt;
        res.cert = std::move(cert);
        return res;
    }

private:
    const NoMateExtractionRequest& req_;
    std::chrono::steady_clock::time_point start_tp_;
    std::vector<DagNode> nodes_;
    uint64_t total_edges_ = 0;
    std::unordered_map<ExactBoardKey, VisitingInfo, ExactBoardKeyHash> visiting_;
    std::unordered_map<ExactBoardKey, NodeId, ExactBoardKeyHash> proven_nodes_;
    std::unordered_set<ExactBoardKey, ExactBoardKeyHash> failed_nodes_;
    std::vector<std::pair<ExactBoardKey, NodeId>> pending_commits_;

    std::optional<BuildOutcome> check_budget(uint32_t depth) const {
        if (req_.budget.external_stop &&
            req_.budget.external_stop->load(std::memory_order_relaxed)) {
            return BuildOutcome{false, true, VerificationFailureKind::VERIFY_EXTERNAL_STOP,
                                "external_stop triggered", 0, UINT32_MAX};
        }
        if (req_.budget.force_deadline_expired) {
            return BuildOutcome{false, true, VerificationFailureKind::VERIFY_TIME_LIMIT,
                                "extraction deadline expired", 0, UINT32_MAX};
        }
        if (req_.budget.max_time_ms > 0.0) {
            auto now = std::chrono::steady_clock::now();
            double ms = std::chrono::duration<double, std::milli>(now - start_tp_).count();
            if (ms > req_.budget.max_time_ms) {
                return BuildOutcome{false, true, VerificationFailureKind::VERIFY_TIME_LIMIT,
                                    "max_time_ms exceeded", 0, UINT32_MAX};
            }
        }
        if (nodes_.size() >= req_.budget.max_nodes) {
            return BuildOutcome{false, true, VerificationFailureKind::VERIFY_NODE_LIMIT,
                                "max_nodes exceeded", 0, UINT32_MAX};
        }
        if (total_edges_ >= req_.budget.max_edges) {
            return BuildOutcome{false, true, VerificationFailureKind::VERIFY_NODE_LIMIT,
                                "max_edges exceeded", 0, UINT32_MAX};
        }
        if (depth > req_.budget.max_depth) {
            return BuildOutcome{false, true, VerificationFailureKind::VERIFY_NODE_LIMIT,
                                "max_depth exceeded", 0, UINT32_MAX};
        }
        return std::nullopt;
    }

    NodeId prealloc_node() {
        NodeId id = static_cast<NodeId>(nodes_.size());
        DagNode node;
        node.id = id;
        node.kind = DagNodeKind::NO_CHECKS;
        node.is_known_kind = true;
        node.path_dependent = false;
        nodes_.push_back(std::move(node));
        return id;
    }

    void commit_from(size_t checkpoint, const ExactBoardKey& self_key, NodeId self_id) {
        proven_nodes_.emplace(self_key, self_id);
        for (size_t i = checkpoint; i < pending_commits_.size(); ++i) {
            proven_nodes_.emplace(pending_commits_[i].first, pending_commits_[i].second);
        }
        pending_commits_.resize(checkpoint);
    }

    BuildOutcome build(const ExactBoardKey& st, uint32_t depth) {
        if (auto berr = check_budget(depth)) {
            return *berr;
        }

        if (auto pit = proven_nodes_.find(st); pit != proven_nodes_.end()) {
            return {true, false, VerificationFailureKind::NONE, {}, pit->second, UINT32_MAX};
        }

        if (failed_nodes_.count(st) > 0) {
            return {false, false, VerificationFailureKind::INVALID_TERMINAL,
                    "cached mate/failure position", 0, UINT32_MAX};
        }

        if (auto vit = visiting_.find(st); vit != visiting_.end()) {
            return {true, false, VerificationFailureKind::NONE, {}, vit->second.node_id, vit->second.depth};
        }

        const NodeId my_id = prealloc_node();
        visiting_.emplace(st, VisitingInfo{my_id, depth});

        if (st.turn == req_.attacker) {
            auto checks = rules::generate_legal_checks(st, req_.ruleset);
            if (checks.empty()) {
                visiting_.erase(st);
                nodes_[my_id].kind = DagNodeKind::NO_CHECKS;
                proven_nodes_.emplace(st, my_id);
                return {true, false, VerificationFailureKind::NONE, {}, my_id, UINT32_MAX};
            }

            const size_t pending_cp = pending_commits_.size();
            std::vector<DagEdge> edges;
            edges.reserve(checks.size());
            uint32_t min_back = UINT32_MAX;

            for (const auto& mv : checks) {
                ExactBoardKey child_st = rules::apply_move(st, mv);
                BuildOutcome ch = build(child_st, depth + 1);
                if (!ch.ok) {
                    visiting_.erase(st);
                    pending_commits_.resize(pending_cp);
                    if (!ch.aborted) {
                        failed_nodes_.insert(st);
                    }
                    return ch;
                }
                min_back = std::min(min_back, ch.min_back_depth);
                edges.push_back(DagEdge{rules::format_usi_move(mv), ch.node_id});
            }

            visiting_.erase(st);
            nodes_[my_id].kind = DagNodeKind::ATTACK_ALL;
            nodes_[my_id].edges = std::move(edges);
            total_edges_ += nodes_[my_id].edges.size();

            if (min_back >= depth) {
                commit_from(pending_cp, st, my_id);
                return {true, false, VerificationFailureKind::NONE, {}, my_id, UINT32_MAX};
            }
            pending_commits_.emplace_back(st, my_id);
            return {true, false, VerificationFailureKind::NONE, {}, my_id, min_back};
        } else {
            const Color def = opp(req_.attacker);
            if (!rules::is_in_check(st, def)) {
                visiting_.erase(st);
                failed_nodes_.insert(st);
                return {false, false, VerificationFailureKind::INVALID_TERMINAL,
                        "defender not in check", 0, UINT32_MAX};
            }
            auto evasions = rules::generate_legal_evasions(st, req_.ruleset);
            if (evasions.empty()) {
                visiting_.erase(st);
                failed_nodes_.insert(st);
                return {false, false, VerificationFailureKind::INVALID_TERMINAL,
                        "position is mated; cannot prove NO_MATE", 0, UINT32_MAX};
            }

            std::vector<rules::UsiMove> ordered;
            ordered.reserve(evasions.size());
            std::vector<bool> used(evasions.size(), false);

            if (req_.hint_fn) {
                auto hints = req_.hint_fn(st);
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
                            const bool is_cap = (st.board[m.to_sq] != EMPTY_PIECE);
                            Piece mp = st.board[m.from_sq];
                            const bool is_king = (piece_type(mp) == PieceType::KING);
                            if (is_cap && !is_king) return 0;
                            if (is_cap && is_king) return 1;
                            if (is_king) return 2;
                            return 3;
                        }
                        return 4;
                    };
                    return score(a) < score(b);
                });
                ordered.insert(ordered.end(), rest.begin(), rest.end());
            }

            if (ordered.empty()) {
                visiting_.erase(st);
                return {false, false, VerificationFailureKind::INVALID_TERMINAL,
                        "no legal evasion available under strict_hint_only", 0, UINT32_MAX};
            }

            const size_t pending_cp = pending_commits_.size();
            for (const auto& mv : ordered) {
                ExactBoardKey child_st = rules::apply_move(st, mv);
                BuildOutcome ch = build(child_st, depth + 1);
                if (ch.aborted) {
                    visiting_.erase(st);
                    pending_commits_.resize(pending_cp);
                    return ch;
                }
                if (ch.ok) {
                    visiting_.erase(st);
                    nodes_[my_id].kind = DagNodeKind::DEFEND_CHOICE;
                    nodes_[my_id].edges.push_back(DagEdge{rules::format_usi_move(mv), ch.node_id});
                    total_edges_ += 1;

                    if (ch.min_back_depth >= depth) {
                        commit_from(pending_cp, st, my_id);
                        return {true, false, VerificationFailureKind::NONE, {}, my_id, UINT32_MAX};
                    }
                    pending_commits_.emplace_back(st, my_id);
                    return {true, false, VerificationFailureKind::NONE, {}, my_id, ch.min_back_depth};
                }
                pending_commits_.resize(pending_cp);
            }

            visiting_.erase(st);
            failed_nodes_.insert(st);
            return {false, false, VerificationFailureKind::INVALID_TERMINAL,
                    "no defender refutation proves NO_MATE", 0, UINT32_MAX};
        }
    }
};

} // namespace

NoMateExtractionResult NoMateDagExtractor::extract(const NoMateExtractionRequest& req) {
    NoMateBuilder builder(req);
    return builder.run();
}

} // namespace kagero::proof
