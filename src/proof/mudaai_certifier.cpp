#include "mudaai_certifier.hpp"

#include <algorithm>
#include <chrono>
#include <limits>
#include <queue>
#include <utility>

namespace kagero::proof {

namespace {

inline int sq_x_of(uint8_t sq) { return static_cast<int>(sq % 9); }
inline int sq_y_of(uint8_t sq) { return static_cast<int>(sq / 9); }

struct CheckerInfo {
    int count = 0;
    uint8_t checker_sq = 0;
    uint8_t king_sq = 0;
};

CheckerInfo find_single_checker(const ExactBoardKey& k, Color defender) {
    CheckerInfo info{};
    const Piece target_king = make_piece(defender, PieceType::KING);
    int kx = -1, ky = -1;
    for (int sq = 0; sq < 81; ++sq) {
        if (k.board[static_cast<size_t>(sq)] == target_king) {
            kx = sq % 9;
            ky = sq / 9;
            info.king_sq = static_cast<uint8_t>(sq);
            break;
        }
    }
    if (kx < 0) return info;

    const Color attacker = opp(defender);
    static constexpr int DX[8] = {0, 1, 1, 1, 0, -1, -1, -1};
    static constexpr int DY[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
    static constexpr uint8_t STEP_MASK[2][15] = {
        {0x00, 0x01, 0x00, 0x00, 0xAB, 0xD7, 0x00, 0x00, 0xFF, 0xD7, 0xD7, 0xD7, 0xD7, 0x55, 0xAA},
        {0x00, 0x10, 0x00, 0x00, 0xBA, 0x7D, 0x00, 0x00, 0xFF, 0x7D, 0x7D, 0x7D, 0x7D, 0x55, 0xAA}
    };
    static constexpr uint8_t SLIDE_MASK[2][15] = {
        {0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0xAA, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0xAA, 0x55},
        {0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0xAA, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0xAA, 0x55}
    };

    const int knight_from_dy = (attacker == Color::BLACK) ? 2 : -2;
    for (int dx : {-1, 1}) {
        int fx = kx + dx;
        int fy = ky + knight_from_dy;
        if (fx >= 0 && fx < 9 && fy >= 0 && fy < 9) {
            uint8_t sq = static_cast<uint8_t>(fy * 9 + fx);
            Piece p = k.board[sq];
            if (p != EMPTY_PIECE && piece_color(p) == attacker && piece_type(p) == PieceType::KNIGHT) {
                info.checker_sq = sq;
                ++info.count;
            }
        }
    }

    const int ac = static_cast<int>(attacker);
    for (int d = 0; d < 8; ++d) {
        const int opp_d = (d + 4) & 7;
        const uint8_t od_bit = static_cast<uint8_t>(1u << opp_d);
        int x = kx + DX[d];
        int y = ky + DY[d];
        int dist = 1;
        while (x >= 0 && x < 9 && y >= 0 && y < 9) {
            uint8_t sq = static_cast<uint8_t>(y * 9 + x);
            Piece p = k.board[sq];
            if (p != EMPTY_PIECE) {
                if (piece_color(p) == attacker) {
                    const auto pt = static_cast<size_t>(piece_type(p));
                    if ((dist == 1 && (STEP_MASK[ac][pt] & od_bit) != 0) ||
                        (SLIDE_MASK[ac][pt] & od_bit) != 0) {
                        info.checker_sq = sq;
                        ++info.count;
                    }
                }
                break;
            }
            x += DX[d];
            y += DY[d];
            ++dist;
        }
    }
    return info;
}

bool is_between_king_and_checker(uint8_t sq, uint8_t king_sq, uint8_t checker_sq) {
    int kx = sq_x_of(king_sq), ky = sq_y_of(king_sq);
    int cx = sq_x_of(checker_sq), cy = sq_y_of(checker_sq);
    int dx = cx - kx, dy = cy - ky;
    int sx = (dx > 0) ? 1 : (dx < 0 ? -1 : 0);
    int sy = (dy > 0) ? 1 : (dy < 0 ? -1 : 0);
    if (dx != 0 && dy != 0 && std::abs(dx) != std::abs(dy)) return false;
    int dist = std::max(std::abs(dx), std::abs(dy));
    if (dist < 2) return false;
    for (int step = 1; step < dist; ++step) {
        int bx = kx + sx * step;
        int by = ky + sy * step;
        if (static_cast<uint8_t>(by * 9 + bx) == sq) return true;
    }
    return false;
}

enum class InterposeKind : uint8_t { NONE = 0, DROP = 1, MOVING = 2 };

InterposeKind classify_interposition(const ExactBoardKey& k, const rules::UsiMove& mv) {
    const CheckerInfo chk = find_single_checker(k, k.turn);
    if (chk.count != 1) return InterposeKind::NONE;
    if (!is_between_king_and_checker(mv.to_sq, chk.king_sq, chk.checker_sq)) {
        return InterposeKind::NONE;
    }
    if (mv.is_drop) return InterposeKind::DROP;
    Piece moved = k.board[mv.from_sq];
    if (moved != EMPTY_PIECE && piece_type(moved) != PieceType::KING) {
        return InterposeKind::MOVING;
    }
    return InterposeKind::NONE;
}

bool check_budget_exceeded(
    const MudaaiBudget& budget,
    const std::chrono::steady_clock::time_point& start,
    uint64_t evaluated,
    VerificationFailureKind& out_fk,
    std::string& out_msg) {
    if (budget.external_stop && budget.external_stop->load(std::memory_order_relaxed)) {
        out_fk = VerificationFailureKind::VERIFY_EXTERNAL_STOP;
        out_msg = "mudaai certification aborted by external_stop";
        return true;
    }
    if (budget.force_deadline_expired) {
        out_fk = VerificationFailureKind::VERIFY_TIME_LIMIT;
        out_msg = "mudaai certification deadline expired";
        return true;
    }
    if (budget.max_time_ms > 0.0) {
        double ms = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
        if (ms >= budget.max_time_ms) {
            out_fk = VerificationFailureKind::VERIFY_TIME_LIMIT;
            out_msg = "mudaai certification exceeded max_time_ms";
            return true;
        }
    }
    if (evaluated >= budget.max_steps) {
        out_fk = VerificationFailureKind::VERIFY_NODE_LIMIT;
        out_msg = "mudaai certification exceeded max_steps";
        return true;
    }
    return false;
}

template <typename GraphT>
bool build_id_to_idx(
    const GraphT& g,
    std::vector<size_t>& id_to_idx,
    size_t& root_idx,
    VerificationFailureKind* out_fk = nullptr,
    std::string* out_msg = nullptr) {
    const size_t n = g.nodes.size();
    if (n == 0 || g.root >= n) {
        if (out_fk) *out_fk = VerificationFailureKind::NODE_ID_OUT_OF_RANGE;
        if (out_msg) *out_msg = "empty graph or root id out of range";
        return false;
    }
    id_to_idx.assign(n, n);
    for (size_t i = 0; i < n; ++i) {
        const NodeId id = g.nodes[i].id;
        if (id >= n) {
            if (out_fk) *out_fk = VerificationFailureKind::NODE_ID_OUT_OF_RANGE;
            if (out_msg) *out_msg = "node id out of range";
            return false;
        }
        if (id_to_idx[id] != n) {
            if (out_fk) *out_fk = VerificationFailureKind::MALFORMED_HEADER_OR_SFEN;
            if (out_msg) *out_msg = "duplicate node id";
            return false;
        }
        id_to_idx[id] = i;
    }
    for (size_t i = 0; i < n; ++i) {
        for (const auto& e : g.nodes[i].edges) {
            if (e.child >= n || id_to_idx[e.child] >= n) {
                if (out_fk) *out_fk = VerificationFailureKind::NODE_ID_OUT_OF_RANGE;
                if (out_msg) *out_msg = "edge child id out of range";
                return false;
            }
        }
    }
    root_idx = id_to_idx[g.root];
    if (root_idx >= n) {
        if (out_fk) *out_fk = VerificationFailureKind::NODE_ID_OUT_OF_RANGE;
        if (out_msg) *out_msg = "root node id missing";
        return false;
    }
    return true;
}

bool compute_topo_order(
    const WeightedGameGraph& g,
    const std::vector<size_t>& id_to_idx,
    size_t root_idx,
    std::vector<size_t>& out_post_order_idx) {
    const size_t n = g.nodes.size();
    if (n == 0 || root_idx >= n || id_to_idx.size() != n) return false;
    std::vector<uint8_t> color(n, 0); // 0=unvisited, 1=visiting, 2=done
    out_post_order_idx.clear();
    out_post_order_idx.reserve(n);

    struct Frame {
        size_t u_idx;
        size_t next_edge;
    };
    std::vector<Frame> stack;
    stack.reserve(std::min<size_t>(n, 4096));
    color[root_idx] = 1;
    stack.push_back({root_idx, 0});

    while (!stack.empty()) {
        const size_t u_idx = stack.back().u_idx;
        const size_t ei = stack.back().next_edge;
        const auto& edges = g.nodes[u_idx].edges;
        if (ei < edges.size()) {
            stack.back().next_edge = ei + 1;
            const NodeId cid = edges[ei].child;
            if (cid >= n) return false;
            const size_t c_idx = id_to_idx[cid];
            if (c_idx >= n) return false;
            if (color[c_idx] == 1) return false; // cycle detected
            if (color[c_idx] == 0) {
                color[c_idx] = 1;
                stack.push_back({c_idx, 0});
            }
        } else {
            color[u_idx] = 2;
            out_post_order_idx.push_back(u_idx);
            stack.pop_back();
        }
    }
    return true;
}

bool eval_graph_values(
    const WeightedGameGraph& g,
    const std::vector<size_t>& id_to_idx,
    const std::vector<size_t>& post_order_idx,
    const std::vector<std::vector<uint8_t>>& costs,
    std::vector<uint32_t>& out_vals) {
    const size_t n = g.nodes.size();
    constexpr uint32_t INF = std::numeric_limits<uint32_t>::max() / 2;
    out_vals.assign(n, INF);

    for (size_t u_idx : post_order_idx) {
        const auto& node = g.nodes[u_idx];
        if (node.kind == DagNodeKind::MATED) {
            out_vals[u_idx] = 0;
        } else if (node.kind == DagNodeKind::ATTACK_OR) {
            if (node.edges.empty()) return false;
            uint32_t best = INF;
            for (size_t ei = 0; ei < node.edges.size(); ++ei) {
                const size_t c_idx = id_to_idx[node.edges[ei].child];
                uint32_t cv = out_vals[c_idx];
                if (cv >= INF) continue;
                uint32_t cand = static_cast<uint32_t>(costs[u_idx][ei]) + cv;
                if (cand < best) best = cand;
            }
            if (best >= INF) return false;
            out_vals[u_idx] = best;
        } else if (node.kind == DagNodeKind::DEFEND_AND) {
            if (node.edges.empty()) return false;
            uint32_t worst = 0;
            for (size_t ei = 0; ei < node.edges.size(); ++ei) {
                const size_t c_idx = id_to_idx[node.edges[ei].child];
                uint32_t cv = out_vals[c_idx];
                if (cv >= INF) return false;
                uint32_t cand = static_cast<uint32_t>(costs[u_idx][ei]) + cv;
                if (cand > worst) worst = cand;
            }
            out_vals[u_idx] = worst;
        } else {
            return false;
        }
    }
    return true;
}

WeightedGameGraph graph_from_cert(const ProofCertificate& cert) {
    WeightedGameGraph g;
    g.root = cert.dag.root;
    g.nodes.reserve(cert.dag.nodes.size());
    for (const auto& n : cert.dag.nodes) {
        WeightedGameNode wn;
        wn.id = n.id;
        wn.kind = n.kind;
        wn.path_dependent = n.path_dependent;
        wn.edges = n.edges;
        g.nodes.push_back(std::move(wn));
    }
    return g;
}

} // namespace

MudaaiCandidateExtractionResult MudaaiCandidateExtractor::extract(
    const ProofCertificate& cert,
    const VerifyBudget& verify_budget,
    ProfileScope scope) {
    MudaaiCandidateExtractionResult res;

    if (cert.header.certificate_kind != CertificateKind::MATE &&
        cert.header.certificate_kind != CertificateKind::VALUE_UPPER_BOUND) {
        res.status = VerificationStatus::INVALID;
        res.failure_kind = VerificationFailureKind::FORBIDDEN_NODE_KIND;
        res.message = "mudaai extraction supports only MATE or VALUE_UPPER_BOUND certificates";
        return res;
    }

    auto vr = IndependentVerifier::verify(cert, verify_budget, scope);
    if (vr.status != VerificationStatus::VALID) {
        res.status = vr.status;
        res.failure_kind = vr.failure_kind;
        res.message = "input certificate failed IndependentVerifier: " + vr.message;
        return res;
    }

    auto sfen_res = parse_sfen_checked(
        cert.header.initial_sfen, cert.header.ruleset, cert.header.attacker, scope);
    if (sfen_res.status.status != VerificationStatus::VALID) {
        res.status = sfen_res.status.status;
        res.failure_kind = sfen_res.status.failure_kind;
        res.message = sfen_res.status.message;
        return res;
    }

    ExactBoardKey root_key = sfen_res.key;
    for (const auto& hm : cert.header.initial_history_moves) {
        auto mv = rules::parse_usi_move(hm);
        if (!mv.has_value()) {
            res.status = VerificationStatus::INVALID;
            res.failure_kind = VerificationFailureKind::ILLEGAL_MOVE;
            res.message = "illegal initial_history_move in mudaai candidate extraction";
            return res;
        }
        root_key = rules::apply_move(root_key, *mv);
    }

    std::vector<size_t> id_to_idx;
    size_t root_idx = 0;
    if (!build_id_to_idx(cert.dag, id_to_idx, root_idx, &res.failure_kind, &res.message)) {
        res.status = failure_status(res.failure_kind);
        return res;
    }

    const size_t n = cert.dag.nodes.size();
    std::vector<uint8_t> visited(n, 0);
    std::vector<ExactBoardKey> node_keys(n);
    std::vector<size_t> dfs_order_idx;
    dfs_order_idx.reserve(n);

    struct ExtractFrame {
        size_t u_idx;
        size_t next_edge;
    };
    std::vector<ExtractFrame> dfs_stack;
    dfs_stack.reserve(std::min<size_t>(n, 4096));
    visited[root_idx] = 1;
    node_keys[root_idx] = root_key;
    dfs_order_idx.push_back(root_idx);
    dfs_stack.push_back({root_idx, 0});

    while (!dfs_stack.empty()) {
        const size_t u_idx = dfs_stack.back().u_idx;
        const size_t ei = dfs_stack.back().next_edge;
        const auto& edges = cert.dag.nodes[u_idx].edges;
        if (ei < edges.size()) {
            dfs_stack.back().next_edge = ei + 1;
            const auto& e = edges[ei];
            if (e.child >= n || id_to_idx[e.child] >= n) {
                res.status = VerificationStatus::INVALID;
                res.failure_kind = VerificationFailureKind::NODE_ID_OUT_OF_RANGE;
                res.message = "edge child id out of range during candidate extraction";
                return res;
            }
            const size_t c_idx = id_to_idx[e.child];
            if (!visited[c_idx]) {
                auto mv = rules::parse_usi_move(e.move);
                if (!mv.has_value()) {
                    res.status = VerificationStatus::INVALID;
                    res.failure_kind = VerificationFailureKind::ILLEGAL_MOVE;
                    res.message = "failed to reconstruct board states during candidate extraction";
                    return res;
                }
                visited[c_idx] = 1;
                node_keys[c_idx] = rules::apply_move(node_keys[u_idx], *mv);
                dfs_order_idx.push_back(c_idx);
                dfs_stack.push_back({c_idx, 0});
            }
        } else {
            dfs_stack.pop_back();
        }
    }

    // Deterministic order: DFS discovery order of nodes, USI lexicographical order within a node
    for (size_t u_idx : dfs_order_idx) {
        const auto& node = cert.dag.nodes[u_idx];
        if (node.kind != DagNodeKind::DEFEND_AND) continue;
        std::vector<MudaaiCandidate> local_cands;
        for (size_t ei = 0; ei < node.edges.size(); ++ei) {
            const auto& e = node.edges[ei];
            auto mv = rules::parse_usi_move(e.move);
            if (!mv.has_value()) continue;
            InterposeKind ik = classify_interposition(node_keys[u_idx], *mv);
            if (ik == InterposeKind::NONE) continue;
            MudaaiCandidate cand;
            cand.node_id = node.id;
            cand.edge_index = ei;
            cand.child_id = e.child;
            cand.move_usi = e.move;
            cand.is_drop = (ik == InterposeKind::DROP);
            cand.is_moving_interposition = (ik == InterposeKind::MOVING);
            cand.node_path_dependent = node.path_dependent;
            local_cands.push_back(std::move(cand));
        }
        std::sort(local_cands.begin(), local_cands.end(),
                  [](const MudaaiCandidate& a, const MudaaiCandidate& b) {
                      if (a.move_usi != b.move_usi) return a.move_usi < b.move_usi;
                      return a.edge_index < b.edge_index;
                  });
        for (auto& c : local_cands) {
            res.candidates.push_back(std::move(c));
        }
    }

    res.status = VerificationStatus::VALID;
    res.failure_kind = VerificationFailureKind::NONE;
    return res;
}

MudaaiCertificationResult MudaaiCertifier::certify(
    const ProofCertificate& cert,
    const MudaaiBudget& budget,
    const VerifyBudget& verify_budget,
    ProfileScope scope) {
    MudaaiCertificationResult res;

    auto cand_res = MudaaiCandidateExtractor::extract(cert, verify_budget, scope);
    if (cand_res.status != VerificationStatus::VALID) {
        res.status = cand_res.status;
        res.failure_kind = cand_res.failure_kind;
        res.message = cand_res.message;
        res.degraded_safely = true;
        return res;
    }

    WeightedGameGraph graph = graph_from_cert(cert);
    return certify_graph(graph, cand_res.candidates, budget);
}

MudaaiCertificationResult MudaaiCertifier::certify_graph(
    const WeightedGameGraph& graph,
    const std::vector<MudaaiCandidate>& candidates,
    const MudaaiBudget& budget) {
    MudaaiCertificationResult res;
    const auto start = std::chrono::steady_clock::now();

    std::vector<size_t> id_to_idx;
    size_t root_idx = 0;
    VerificationFailureKind id_fk = VerificationFailureKind::NONE;
    std::string id_msg;
    if (!build_id_to_idx(graph, id_to_idx, root_idx, &id_fk, &id_msg)) {
        res.status = failure_status(id_fk);
        res.failure_kind = id_fk;
        res.message = id_msg;
        res.degraded_safely = true;
        return res;
    }

    const size_t n = graph.nodes.size();
    std::vector<size_t> post_order_idx;
    if (!compute_topo_order(graph, id_to_idx, root_idx, post_order_idx)) {
        res.status = VerificationStatus::INVALID;
        res.failure_kind = VerificationFailureKind::CYCLE_DETECTED;
        res.message = "weighted game graph contains a cycle or invalid node id";
        res.degraded_safely = true;
        return res;
    }
    if (post_order_idx.size() != n) {
        res.status = VerificationStatus::INVALID;
        res.failure_kind = VerificationFailureKind::UNREACHABLE_NODE;
        res.message = "weighted game graph contains unreachable nodes";
        res.degraded_safely = true;
        return res;
    }

    std::vector<std::vector<uint8_t>> costs(n);
    for (size_t u = 0; u < n; ++u) {
        costs[u].assign(graph.nodes[u].edges.size(), 1);
    }

    std::vector<uint32_t> cur_vals;
    if (!eval_graph_values(graph, id_to_idx, post_order_idx, costs, cur_vals)) {
        res.status = VerificationStatus::INVALID;
        res.failure_kind = VerificationFailureKind::INVALID_TERMINAL;
        res.message = "failed to evaluate initial graph values";
        res.degraded_safely = true;
        return res;
    }

    res.original_root_value = cur_vals[root_idx];
    res.certified_root_value = cur_vals[root_idx];
    res.candidates_total = candidates.size();

    for (const auto& cand : candidates) {
        VerificationFailureKind bfk = VerificationFailureKind::NONE;
        std::string bmsg;
        if (check_budget_exceeded(budget, start, res.candidates_evaluated, bfk, bmsg)) {
            res.status = VerificationStatus::UNKNOWN;
            res.failure_kind = bfk;
            res.message = bmsg;
            res.degraded_safely = true;
            res.final_edge_costs = std::move(costs);
            return res;
        }

        ++res.candidates_evaluated;

        if (cand.node_id >= n) {
            ++res.contractions_rejected;
            continue;
        }
        const size_t u_idx = id_to_idx[cand.node_id];
        if (u_idx >= n || cand.edge_index >= graph.nodes[u_idx].edges.size()) {
            ++res.contractions_rejected;
            continue;
        }
        const auto& u_node = graph.nodes[u_idx];
        if (u_node.kind != DagNodeKind::DEFEND_AND) {
            ++res.contractions_rejected;
            continue;
        }
        // Fail-closed non-deletion principle for path/cycle-dependent nodes:
        if (u_node.path_dependent || cand.node_path_dependent) {
            ++res.contractions_rejected;
            continue;
        }
        if (costs[u_idx][cand.edge_index] == 0) {
            continue;
        }

        // In-place trial single-edge contraction (1 -> 0) and sequential re-evaluation
        costs[u_idx][cand.edge_index] = 0;

        std::vector<uint32_t> trial_vals;
        if (!eval_graph_values(graph, id_to_idx, post_order_idx, costs, trial_vals)) {
            costs[u_idx][cand.edge_index] = 1;
            ++res.contractions_rejected;
            continue;
        }

        const bool local_ok = (trial_vals[u_idx] == cur_vals[u_idx]);
        const bool global_ok = (trial_vals[root_idx] == cur_vals[root_idx]);

        if (local_ok && global_ok) {
            MudaaiContractionStep step;
            step.node_id = cand.node_id;
            step.edge_index = cand.edge_index;
            step.child_id = u_node.edges[cand.edge_index].child;
            step.move_usi = u_node.edges[cand.edge_index].move;
            step.root_value_before = cur_vals[root_idx];
            step.root_value_after = trial_vals[root_idx];
            step.node_value_before = cur_vals[u_idx];
            step.node_value_after = trial_vals[u_idx];
            step.local_preserved = true;
            step.global_preserved = true;

            cur_vals = std::move(trial_vals);
            res.steps.push_back(std::move(step));
            ++res.contractions_applied;
        } else {
            // Non-deletion principle: restore cost 1 when value is not preserved
            costs[u_idx][cand.edge_index] = 1;
            ++res.contractions_rejected;
        }
    }

    // Independent chain verification before returning VALID
    auto chain_vr = verify_contraction_chain(graph, res.steps, res.original_root_value);
    if (chain_vr.status != VerificationStatus::VALID) {
        res.status = chain_vr.status;
        res.failure_kind = chain_vr.failure_kind;
        res.message = "contraction chain post-verification failed: " + chain_vr.message;
        res.degraded_safely = true;
        return res;
    }

    res.certified_root_value = cur_vals[root_idx];
    res.final_edge_costs = std::move(costs);
    res.status = VerificationStatus::VALID;
    res.failure_kind = VerificationFailureKind::NONE;
    return res;
}

VerificationResult MudaaiCertifier::verify_contraction_chain(
    const WeightedGameGraph& graph,
    const std::vector<MudaaiContractionStep>& steps,
    uint32_t expected_root_value) {
    std::vector<size_t> id_to_idx;
    size_t root_idx = 0;
    VerificationFailureKind id_fk = VerificationFailureKind::NONE;
    std::string id_msg;
    if (!build_id_to_idx(graph, id_to_idx, root_idx, &id_fk, &id_msg)) {
        return VerificationResult::make_failure(id_fk, id_msg);
    }

    const size_t n = graph.nodes.size();
    std::vector<size_t> post_order_idx;
    if (!compute_topo_order(graph, id_to_idx, root_idx, post_order_idx)) {
        return VerificationResult::make_failure(
            VerificationFailureKind::CYCLE_DETECTED,
            "graph contains a cycle during contraction chain verification");
    }
    if (post_order_idx.size() != n) {
        return VerificationResult::make_failure(
            VerificationFailureKind::UNREACHABLE_NODE,
            "graph contains unreachable nodes during contraction chain verification");
    }

    std::vector<std::vector<uint8_t>> costs(n);
    for (size_t u = 0; u < n; ++u) {
        costs[u].assign(graph.nodes[u].edges.size(), 1);
    }

    std::vector<uint32_t> vals;
    if (!eval_graph_values(graph, id_to_idx, post_order_idx, costs, vals)) {
        return VerificationResult::make_failure(
            VerificationFailureKind::INVALID_TERMINAL,
            "failed to evaluate initial graph values");
    }
    if (vals[root_idx] != expected_root_value) {
        return VerificationResult::make_failure(
            VerificationFailureKind::BOUND_VIOLATION,
            "initial root value mismatch");
    }

    for (const auto& step : steps) {
        if (step.node_id >= n) {
            return VerificationResult::make_failure(
                VerificationFailureKind::NODE_ID_OUT_OF_RANGE,
                "contraction step references out-of-range node or edge");
        }
        const size_t u_idx = id_to_idx[step.node_id];
        if (u_idx >= n || step.edge_index >= graph.nodes[u_idx].edges.size()) {
            return VerificationResult::make_failure(
                VerificationFailureKind::NODE_ID_OUT_OF_RANGE,
                "contraction step references out-of-range node or edge");
        }
        if (graph.nodes[u_idx].kind != DagNodeKind::DEFEND_AND ||
            graph.nodes[u_idx].path_dependent) {
            return VerificationResult::make_failure(
                VerificationFailureKind::FORBIDDEN_NODE_KIND,
                "contraction step targets non-DEFEND_AND or path_dependent node");
        }
        if (costs[u_idx][step.edge_index] != 1) {
            return VerificationResult::make_failure(
                VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH,
                "duplicate contraction step on already-zeroed edge");
        }
        const auto& edge = graph.nodes[u_idx].edges[step.edge_index];
        if (step.child_id != edge.child) {
            return VerificationResult::make_failure(
                VerificationFailureKind::STATE_MISMATCH,
                "contraction step child_id does not match target edge");
        }
        if (step.move_usi != edge.move) {
            return VerificationResult::make_failure(
                VerificationFailureKind::STATE_MISMATCH,
                "contraction step move_usi does not match target edge");
        }
        if (!step.local_preserved || !step.global_preserved) {
            return VerificationResult::make_failure(
                VerificationFailureKind::BOUND_VIOLATION,
                "contraction step preservation flags must be true");
        }

        uint32_t prev_root = vals[root_idx];
        uint32_t prev_node = vals[u_idx];
        if (step.root_value_before != prev_root || step.node_value_before != prev_node) {
            return VerificationResult::make_failure(
                VerificationFailureKind::BOUND_VIOLATION,
                "contraction step pre-values do not match evaluated graph");
        }
        costs[u_idx][step.edge_index] = 0;

        if (!eval_graph_values(graph, id_to_idx, post_order_idx, costs, vals)) {
            return VerificationResult::make_failure(
                VerificationFailureKind::INVALID_TERMINAL,
                "failed to evaluate graph after contraction step");
        }
        if (vals[u_idx] != prev_node || vals[root_idx] != prev_root ||
            vals[root_idx] != expected_root_value) {
            return VerificationResult::make_failure(
                VerificationFailureKind::BOUND_VIOLATION,
                "contraction step violated ExactPrice preservation");
        }
        if (step.root_value_after != vals[root_idx] || step.node_value_after != vals[u_idx]) {
            return VerificationResult::make_failure(
                VerificationFailureKind::BOUND_VIOLATION,
                "contraction step post-values do not match evaluated graph");
        }
    }

    return VerificationResult::make_valid(n, steps.size());
}

} // namespace kagero::proof
