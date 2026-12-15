#include "verifier.hpp"

#include "sat_bound.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <functional>
#include <queue>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace kagero::proof {

namespace {

using Clock = std::chrono::steady_clock;

bool contains_move(const std::vector<std::string>& moves, const std::string& m) {
    for (const std::string& candidate : moves) {
        if (candidate == m) return true;
    }
    return false;
}

bool allowed_kind(CertificateKind cert_kind, DagNodeKind kind) {
    switch (cert_kind) {
        case CertificateKind::MATE:
        case CertificateKind::VALUE_UPPER_BOUND:
            return kind == DagNodeKind::MATED || kind == DagNodeKind::ATTACK_OR ||
                   kind == DagNodeKind::DEFEND_AND;
        case CertificateKind::VALUE_LOWER_BOUND:
            return kind == DagNodeKind::ATTACK_ALL || kind == DagNodeKind::DEFEND_CHOICE ||
                   kind == DagNodeKind::NO_CHECKS || kind == DagNodeKind::REPETITION ||
                   kind == DagNodeKind::BOUND_EXHAUSTED;
        case CertificateKind::NO_MATE:
            return kind == DagNodeKind::ATTACK_ALL || kind == DagNodeKind::DEFEND_CHOICE ||
                   kind == DagNodeKind::NO_CHECKS;
    }
    return false;
}

// Coverage check for "all legal moves" nodes (DEFEND_AND / ATTACK_ALL).
// Precedence required by ADV-01D vs ADV-01A: duplicates and illegal extras are
// reported before missing branches.
VerificationResult check_full_cover(const std::vector<DagEdge>& edges,
                                    const std::vector<std::string>& legal,
                                    VerificationFailureKind move_failure) {
    std::unordered_set<std::string> seen;
    std::unordered_set<std::string> legal_set(legal.begin(), legal.end());
    for (const DagEdge& e : edges) {
        if (!seen.insert(e.move).second) {
            return make_invalid(VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH,
                                "duplicate branch: " + e.move);
        }
        if (legal_set.find(e.move) == legal_set.end()) {
            return make_invalid(move_failure, "illegal or extra branch: " + e.move);
        }
    }
    for (const std::string& m : legal) {
        if (seen.find(m) == seen.end()) {
            return make_invalid(VerificationFailureKind::MISSING_BRANCH,
                                "missing branch: " + m);
        }
    }
    return VerificationResult{VerificationStatus::VALID, VerificationFailureKind::NONE, 0, {}};
}

inline bool ok(const VerificationResult& r) { return r.status == VerificationStatus::VALID; }

std::size_t count_edges(const ProofDag& dag) {
    std::size_t n = 0;
    for (const DagNode& node : dag.nodes) n += node.edges.size();
    return n;
}

} // namespace

bool derive_root_position(const CertificateHeader& header, DerivedRoot& out, std::string& err) {
    const Color attacker = header.attacker == "white" ? WHITE : BLACK;
    const Color defender = opposite(attacker);
    Position start;
    if (!parse_sfen_strict(header.initial_sfen, start, err)) return false;
    if (!apply_remaining_hand(start, defender, err)) return false;
    out.prefix_keys.clear();
    Position cur = start;
    const std::size_t r = header.initial_history_moves.size();
    for (std::size_t i = 0; i < r; ++i) {
        const std::string& mv = header.initial_history_moves[i];
        if (!contains_move(legal_general_moves(cur), mv)) {
            err = "illegal initial_history move: " + mv;
            return false;
        }
        Position next;
        if (!apply_usi_move(cur, mv, next)) {
            err = "unreplayable initial_history move: " + mv;
            return false;
        }
        out.prefix_keys.push_back(exact_key(cur));
        cur = next;
    }
    if (r == 0) {
        // prefix_keys stays empty: the root itself is not part of Rec_B(empty)
        // for the root check (it is injected into descendants when applicable).
    }
    out.position = cur;
    out.root_key = exact_key(cur);
    return true;
}

VerificationResult verify_certificate(const Certificate& certificate, const VerifyBudget& budget) {
    if (budget.external_stop) {
        return make_unknown(VerificationFailureKind::VERIFY_EXTERNAL_STOP, "external stop");
    }
    if (budget.force_deadline_expired) {
        return make_unknown(VerificationFailureKind::VERIFY_TIME_LIMIT, "forced deadline expiry");
    }
    const Clock::time_point started = Clock::now();
    const auto time_exceeded = [&]() {
        if (budget.max_verify_time_ms == 0) return false;
        const auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - started).count();
        return static_cast<uint64_t>(elapsed) > budget.max_verify_time_ms;
    };

    const ProofDag& dag = certificate.dag;
    const std::size_t n = dag.nodes.size();
    if (n == 0) {
        return make_invalid(VerificationFailureKind::NODE_ID_OUT_OF_RANGE, "empty dag");
    }
    if (dag.root >= n) {
        return make_invalid(VerificationFailureKind::NODE_ID_OUT_OF_RANGE, "root out of range");
    }
    for (std::size_t i = 0; i < n; ++i) {
        if (dag.nodes[i].id != i) {
            return make_invalid(VerificationFailureKind::NODE_ID_OUT_OF_RANGE,
                                "node id does not match array index");
        }
        for (const DagEdge& e : dag.nodes[i].edges) {
            if (e.child >= n) {
                return make_invalid(VerificationFailureKind::NODE_ID_OUT_OF_RANGE,
                                    "edge child out of range");
            }
        }
    }

    // Budget checks (deterministic order).
    {
        const uint64_t estimate = 256ull + static_cast<uint64_t>(n) * 512ull +
                                  static_cast<uint64_t>(count_edges(dag)) * 64ull +
                                  static_cast<uint64_t>(certificate.header.initial_history_moves.size()) *
                                      64ull;
        if (estimate > budget.max_verify_bytes) {
            return make_unknown(VerificationFailureKind::VERIFY_MEMORY_LIMIT,
                                "estimated verification memory exceeds budget");
        }
        if (static_cast<uint64_t>(n) > budget.max_verify_nodes) {
            return make_unknown(VerificationFailureKind::VERIFY_NODE_LIMIT,
                                "dag node count exceeds verify node budget");
        }
    }

    for (const DagNode& node : dag.nodes) {
        if (!allowed_kind(certificate.header.certificate_kind, node.kind)) {
            return make_invalid(VerificationFailureKind::FORBIDDEN_NODE_KIND,
                                std::string("node kind not allowed for this certificate: ") +
                                    std::to_string(static_cast<unsigned>(node.kind)));
        }
    }

    // Reachability from the root.
    std::vector<char> reachable(n, 0);
    {
        std::vector<NodeId> stack;
        stack.push_back(dag.root);
        reachable[dag.root] = 1;
        while (!stack.empty()) {
            const NodeId v = stack.back();
            stack.pop_back();
            for (const DagEdge& e : dag.nodes[v].edges) {
                if (!reachable[e.child]) {
                    reachable[e.child] = 1;
                    stack.push_back(e.child);
                }
            }
        }
    }

    // Cycle check on the reachable subgraph precedes state-binding/semantic
    // checks (structural cycle -> CYCLE_DETECTED), while unreachable-node
    // rejection is deferred until reachable-node coverage has been checked.
    const bool acyclic_required =
        certificate.header.certificate_kind != CertificateKind::NO_MATE;
    if (acyclic_required) {
        std::vector<uint32_t> indegree(n, 0);
        std::size_t reachable_count = 0;
        for (std::size_t i = 0; i < n; ++i) {
            if (!reachable[i]) continue;
            ++reachable_count;
            for (const DagEdge& e : dag.nodes[i].edges) ++indegree[e.child];
        }
        std::queue<NodeId> ready;
        for (std::size_t i = 0; i < n; ++i) {
            if (reachable[i] && indegree[i] == 0) ready.push(static_cast<NodeId>(i));
        }
        std::size_t visited = 0;
        while (!ready.empty()) {
            const NodeId v = ready.front();
            ready.pop();
            ++visited;
            for (const DagEdge& e : dag.nodes[v].edges) {
                if (indegree[e.child] > 0 && --indegree[e.child] == 0) ready.push(e.child);
            }
        }
        if (visited != reachable_count) {
            return make_invalid(VerificationFailureKind::CYCLE_DETECTED, "directed cycle detected");
        }
    }

    // Root position and initial history.
    DerivedRoot derived;
    std::string derr;
    if (!derive_root_position(certificate.header, derived, derr)) {
        return make_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, derr);
    }
    const Color attacker = derived.position.side;
    const std::size_t r = certificate.header.initial_history_moves.size();

    // State binding: first reach binds ExactBoardKey, every inflow must agree.
    std::vector<Position> pos(n);
    std::vector<char> bound(n, 0);
    pos[dag.root] = derived.position;
    bound[dag.root] = 1;
    std::queue<NodeId> queue;
    queue.push(dag.root);
    while (!queue.empty()) {
        if (time_exceeded()) {
            return make_unknown(VerificationFailureKind::VERIFY_TIME_LIMIT, "time budget exceeded");
        }
        const NodeId v = queue.front();
        queue.pop();
        for (const DagEdge& e : dag.nodes[v].edges) {
            Position child;
            if (!apply_usi_move(pos[v], e.move, child)) {
                return make_invalid(VerificationFailureKind::ILLEGAL_MOVE,
                                    "unapplicable edge move: " + e.move);
            }
            const ExactBoardKey child_key = exact_key(child);
            if (!bound[e.child]) {
                pos[e.child] = child;
                bound[e.child] = 1;
                queue.push(e.child);
            } else if (!(exact_key(pos[e.child]) == child_key)) {
                return make_invalid(VerificationFailureKind::STATE_MISMATCH,
                                    "inconsistent state at node " + std::to_string(e.child));
            }
        }
    }

    // Per-node semantic checks on the reachable subgraph.  Coverage failures on
    // reachable nodes (e.g. ADV-01C missing branch) take precedence over an
    // orphan node left behind by the missing edge; unreachable-node rejection is
    // applied immediately afterwards, before cycle/history analysis.
    for (NodeId v = 0; v < n; ++v) {
        if (!reachable[v]) continue;
        const DagNode& node = dag.nodes[v];
        const Position& p = pos[v];
        switch (node.kind) {
            case DagNodeKind::MATED: {
                if (!node.edges.empty()) {
                    return make_invalid(VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH,
                                        "mated node with edges");
                }
                if (p.side == attacker || !in_check(p, p.side)) {
                    return make_invalid(VerificationFailureKind::INVALID_TERMINAL,
                                        "mated node is not a checked defender position");
                }
                if (!legal_tsume_evasions(p).empty()) {
                    return make_invalid(VerificationFailureKind::INVALID_TERMINAL,
                                        "mated node has legal evasions");
                }
                break;
            }
            case DagNodeKind::ATTACK_OR: {
                if (p.side != attacker) {
                    return make_invalid(VerificationFailureKind::ILLEGAL_MOVE,
                                        "attack_or node is not on the attacker's turn");
                }
                if (node.edges.size() != 1) {
                    return make_invalid(node.edges.empty()
                                            ? VerificationFailureKind::MISSING_BRANCH
                                            : VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH,
                                        "attack_or must have exactly one edge");
                }
                if (!contains_move(legal_tsume_checks(p), node.edges[0].move)) {
                    return make_invalid(VerificationFailureKind::ILLEGAL_MOVE,
                                        "attack_or move is not a legal checking move: " +
                                            node.edges[0].move);
                }
                break;
            }
            case DagNodeKind::DEFEND_AND: {
                if (p.side == attacker) {
                    return make_invalid(VerificationFailureKind::INVALID_TERMINAL,
                                        "defend_and node is not on the defender's turn");
                }
                const std::vector<std::string> evasions = legal_tsume_evasions(p);
                if (evasions.empty()) {
                    return make_invalid(VerificationFailureKind::INVALID_TERMINAL,
                                        "defend_and node has no legal evasions (is mated)");
                }
                const VerificationResult cover = check_full_cover(
                    node.edges, evasions, VerificationFailureKind::ILLEGAL_MOVE);
                if (!ok(cover)) return cover;
                break;
            }
            case DagNodeKind::NO_CHECKS: {
                if (p.side != attacker) {
                    return make_invalid(VerificationFailureKind::INVALID_TERMINAL,
                                        "no_checks node is not on the attacker's turn");
                }
                if (!node.edges.empty()) {
                    return make_invalid(VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH,
                                        "no_checks node with edges");
                }
                if (!legal_tsume_checks(p).empty()) {
                    return make_invalid(VerificationFailureKind::INVALID_TERMINAL,
                                        "no_checks node has legal checking moves");
                }
                break;
            }
            case DagNodeKind::ATTACK_ALL: {
                if (p.side != attacker) {
                    return make_invalid(VerificationFailureKind::ILLEGAL_MOVE,
                                        "attack_all node is not on the attacker's turn");
                }
                if (node.edges.empty()) {
                    return make_invalid(VerificationFailureKind::MISSING_BRANCH,
                                        "attack_all must have at least one branch");
                }
                const std::vector<std::string> checks = legal_tsume_checks(p);
                if (checks.empty()) {
                    return make_invalid(VerificationFailureKind::INVALID_TERMINAL,
                                        "attack_all node has no legal checks (use no_checks)");
                }
                const VerificationResult cover = check_full_cover(
                    node.edges, checks, VerificationFailureKind::ILLEGAL_MOVE);
                if (!ok(cover)) return cover;
                break;
            }
            case DagNodeKind::DEFEND_CHOICE: {
                if (p.side == attacker) {
                    return make_invalid(VerificationFailureKind::INVALID_TERMINAL,
                                        "defend_choice node is not on the defender's turn");
                }
                const std::vector<std::string> evasions = legal_tsume_evasions(p);
                if (evasions.empty()) {
                    return make_invalid(VerificationFailureKind::INVALID_TERMINAL,
                                        "defend_choice node has no legal evasions");
                }
                if (node.edges.size() != 1) {
                    return make_invalid(node.edges.empty()
                                            ? VerificationFailureKind::MISSING_BRANCH
                                            : VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH,
                                        "defend_choice must have exactly one edge");
                }
                if (!contains_move(evasions, node.edges[0].move)) {
                    return make_invalid(VerificationFailureKind::ILLEGAL_MOVE,
                                        "defend_choice move is not a legal evasion: " +
                                            node.edges[0].move);
                }
                break;
            }
            case DagNodeKind::REPETITION: {
                if (!node.edges.empty()) {
                    return make_invalid(VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH,
                                        "repetition node with edges");
                }
                break;
            }
            case DagNodeKind::BOUND_EXHAUSTED: {
                if (!node.edges.empty()) {
                    return make_invalid(VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH,
                                        "bound_exhausted node with edges");
                }
                if (p.side != attacker) {
                    if (p.side != opposite(attacker) || legal_tsume_evasions(p).empty()) {
                        return make_invalid(VerificationFailureKind::INVALID_TERMINAL,
                                            "bound_exhausted at a mated/invalid defender node");
                    }
                }
                break;
            }
            case DagNodeKind::UNKNOWN:
                return make_unknown(VerificationFailureKind::UNSUPPORTED_PROOF_RULE,
                                    "unknown proof rule");
        }
    }

    for (std::size_t i = 0; i < n; ++i) {
        if (!reachable[i]) {
            return make_invalid(VerificationFailureKind::UNREACHABLE_NODE,
                                "unreachable node " + std::to_string(i));
        }
    }

    // Topological order for history analysis (all nodes are reachable and
    // acyclic here for acyclic certificate kinds).
    std::vector<NodeId> topo;
    if (acyclic_required) {
        std::vector<uint32_t> indegree(n, 0);
        for (const DagNode& node : dag.nodes) {
            for (const DagEdge& e : node.edges) ++indegree[e.child];
        }
        std::queue<NodeId> ready;
        for (std::size_t i = 0; i < n; ++i) {
            if (indegree[i] == 0) ready.push(static_cast<NodeId>(i));
        }
        while (!ready.empty()) {
            const NodeId v = ready.front();
            ready.pop();
            topo.push_back(v);
            for (const DagEdge& e : dag.nodes[v].edges) {
                if (indegree[e.child] > 0 && --indegree[e.child] == 0) ready.push(e.child);
            }
        }
        if (topo.size() != n) {
            return make_invalid(VerificationFailureKind::CYCLE_DETECTED, "directed cycle detected");
        }
    } else {
        for (std::size_t i = 0; i < n; ++i) topo.push_back(static_cast<NodeId>(i));
    }

    // History-dependent validation.
    const HistoryContract contract = certificate.header.ruleset.history_contract;
    std::unordered_set<ExactBoardKey, ExactBoardKeyHash> prefix;
    {
        const std::size_t start = contract == HistoryContract::CONTRACT_B ? 0u : 1u;
        for (std::size_t i = start; i < r && i < derived.prefix_keys.size(); ++i) {
            prefix.insert(derived.prefix_keys[i]);
        }
    }
    const bool inject_root = !(contract == HistoryContract::CONTRACT_A && r == 0);

    switch (certificate.header.certificate_kind) {
        case CertificateKind::MATE:
        case CertificateKind::VALUE_UPPER_BOUND: {
            // AncUnion(v) propagation; λ(v) ∉ AncUnion(v) for every node.
            std::vector<std::vector<NodeId>> parents(n);
            for (NodeId v = 0; v < n; ++v) {
                for (const DagEdge& e : dag.nodes[v].edges) parents[e.child].push_back(v);
            }
            std::vector<std::unordered_set<ExactBoardKey, ExactBoardKeyHash>> anc(n);
            anc[dag.root] = prefix;
            for (NodeId v : topo) {
                if (v != dag.root) {
                    for (NodeId parent : parents[v]) {
                        anc[v].insert(anc[parent].begin(), anc[parent].end());
                        if (parent != dag.root || inject_root) {
                            anc[v].insert(exact_key(pos[parent]));
                        }
                    }
                }
                if (anc[v].find(exact_key(pos[v])) != anc[v].end()) {
                    return make_invalid(VerificationFailureKind::HISTORY_REVISIT,
                                        "position revisits an ancestor at node " +
                                            std::to_string(v));
                }
            }

            std::vector<uint32_t> height(n, 0);
            for (auto it = topo.rbegin(); it != topo.rend(); ++it) {
                const NodeId v = *it;
                uint32_t h = 0;
                for (const DagEdge& e : dag.nodes[v].edges) {
                    h = std::max(h, height[e.child]);
                }
                height[v] = dag.nodes[v].edges.empty() ? 0u : h + 1u;
            }
            const uint32_t derived_plies = height[dag.root];
            if (certificate.header.certificate_kind == CertificateKind::VALUE_UPPER_BOUND) {
                if (!certificate.header.bound_plies.has_value()) {
                    return make_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                        "missing bound_plies");
                }
                const uint32_t u = *certificate.header.bound_plies;
                if (derived_plies > u) {
                    return make_invalid(VerificationFailureKind::BOUND_VIOLATION,
                                        "proof height exceeds bound_plies");
                }
            }
            return make_valid(derived_plies);
        }
        case CertificateKind::VALUE_LOWER_BOUND: {
            if (!certificate.header.bound_plies.has_value()) {
                return make_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                                    "missing bound_plies");
            }
            if (budget.simulate_sat_bound_overflow) {
                SatBound probe;
                if (!SatBound::sat_add1(SatBound::Finite(SatBound::kMaxFinite), probe)) {
                    return make_unknown(VerificationFailureKind::VERIFY_BOUND_OVERFLOW,
                                        "SatBound representation limit reached");
                }
            }

            std::vector<uint32_t> indegree(n, 0);
            for (NodeId v = 0; v < n; ++v) {
                for (const DagEdge& e : dag.nodes[v].edges) ++indegree[e.child];
            }

            // Dep(v): path-dependent key set, bottom-up.
            std::vector<std::unordered_set<ExactBoardKey, ExactBoardKeyHash>> dep(n);
            std::vector<SatBound> lb(n, SatBound::Finite(0));
            for (auto it = topo.rbegin(); it != topo.rend(); ++it) {
                const NodeId v = *it;
                const DagNode& node = dag.nodes[v];
                switch (node.kind) {
                    case DagNodeKind::BOUND_EXHAUSTED:
                        lb[v] = SatBound::Finite(0);
                        break;
                    case DagNodeKind::NO_CHECKS:
                    case DagNodeKind::REPETITION:
                        lb[v] = SatBound::Infinite();
                        break;
                    case DagNodeKind::DEFEND_CHOICE: {
                        SatBound out;
                        if (!SatBound::sat_add1(lb[node.edges[0].child], out)) {
                            return make_unknown(VerificationFailureKind::VERIFY_BOUND_OVERFLOW,
                                                "SatBound representation limit reached");
                        }
                        lb[v] = out;
                        dep[v] = dep[node.edges[0].child];
                        break;
                    }
                    case DagNodeKind::ATTACK_ALL: {
                        SatBound m = SatBound::Infinite();
                        for (const DagEdge& e : node.edges) {
                            m = sat_min(m, lb[e.child]);
                            dep[v].insert(dep[e.child].begin(), dep[e.child].end());
                        }
                        SatBound out;
                        if (!SatBound::sat_add1(m, out)) {
                            return make_unknown(VerificationFailureKind::VERIFY_BOUND_OVERFLOW,
                                                "SatBound representation limit reached");
                        }
                        lb[v] = out;
                        break;
                    }
                    default:
                        return make_invalid(VerificationFailureKind::FORBIDDEN_NODE_KIND,
                                            "unexpected node kind in lower bound dag");
                }
                if (node.kind == DagNodeKind::REPETITION) dep[v].insert(exact_key(pos[v]));
            }

            // Requirement 1/2 of PROOF_MODEL §5.4.
            for (NodeId v = 0; v < n; ++v) {
                const bool dep_nonempty = !dep[v].empty();
                if (!dag.nodes[v].path_dependent && dep_nonempty) {
                    return make_invalid(VerificationFailureKind::PATH_DEPENDENT_SHARING,
                                        "path_dependent=false hides a path-dependent node " +
                                            std::to_string(v));
                }
                if (dep_nonempty && indegree[v] > 1) {
                    return make_invalid(VerificationFailureKind::PATH_DEPENDENT_SHARING,
                                        "path-dependent node is shared: " + std::to_string(v));
                }
            }

            // Requirement 3: at each REPETITION leaf, λ(v) ∈ Rec(π) on the path.
            {
                std::unordered_set<ExactBoardKey, ExactBoardKeyHash> path = prefix;
                std::vector<char> seen(n, 0);
                std::function<bool(NodeId)> dfs = [&](NodeId v) -> bool {
                    if (seen[v]) return true;
                    seen[v] = 1;
                    if (dag.nodes[v].kind == DagNodeKind::REPETITION) {
                        if (path.find(exact_key(pos[v])) == path.end()) {
                            return false;
                        }
                        return true;
                    }
                    const bool injected = !(v == dag.root && !inject_root);
                    if (injected) path.insert(exact_key(pos[v]));
                    for (const DagEdge& e : dag.nodes[v].edges) {
                        if (!dfs(e.child)) return false;
                    }
                    if (injected) path.erase(exact_key(pos[v]));
                    return true;
                };
                if (!dfs(dag.root)) {
                    return make_invalid(VerificationFailureKind::INVALID_TERMINAL,
                                        "repetition leaf is not a recurrence of the path history");
                }
            }

            const uint32_t d = *certificate.header.bound_plies;
            // d == 0 is the vacuous NoMate_{<=0} claim (always true for a
            // structurally legal lower-bound DAG); no numeric threshold applies.
            if (d > 0 && !sat_ge_offset(lb[dag.root], d)) {
                return make_invalid(VerificationFailureKind::BOUND_VIOLATION,
                                    "proven lower bound does not meet bound_plies");
            }
            return make_valid(d);
        }
        case CertificateKind::NO_MATE:
            return make_valid(0);
    }
    return make_invalid(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                        "unhandled certificate kind");
}

} // namespace kagero::proof
