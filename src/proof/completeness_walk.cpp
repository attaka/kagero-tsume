#include "proof/completeness_walk.hpp"

#include "proof/extractor_mate.hpp"
#include "proof/verifier.hpp"

#include <algorithm>
#include <chrono>
#include <limits>
#include <optional>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace kagero::proof::completeness {

using nominal::IntervalStatus;
using nominal::NominalBundle;

Oracle make_nominal_oracle(const Ruleset& ruleset, Color attacker, const nominal::NominalBudget& budget) {
    return [ruleset, attacker, budget](const std::string& sfen, const std::optional<std::string>& root_move) {
        nominal::NominalRequest req;
        req.ruleset = ruleset;
        req.root_sfen = sfen;
        req.attacker = attacker;
        req.root_move = root_move;
        req.budget = budget;
        return OracleAnswer{nominal::NominalEvaluator::evaluate(req).bundle};
    };
}

nominal::VerifiedNominalView verified_view(const nominal::NominalRequest& req, const NominalBundle& bundle) {
    return nominal::nominal_view_from_bundle(req, bundle, nominal::verify_bundle(bundle, req.budget.verify));
}

namespace {

bool is_sha256_hex(const std::string& h) {
    return h.size() == 64 && h.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos;
}

// (e): a well-formed SHA-256 reference present in the bundle's proofs.
bool has_proof(const NominalBundle& b, const std::optional<std::string>& h) {
    return h.has_value() && is_sha256_hex(*h) && b.proofs.count(*h) == 1;
}

bool has_both_proofs(const NominalBundle& b) { return has_proof(b, b.ub_proof) && has_proof(b, b.lb_proof); }

// (a)-(d) on the independently verified view. nullopt when the view may be used for the bundle.
std::optional<UnknownReason> rejection(const nominal::VerifiedNominalView& v, const NominalBundle& b) {
    if (!v.can_export_bundle) {                                                                    // (a)-(c)
        switch (v.reason) {
            case nominal::Reason::NODE_LIMIT:
            case nominal::Reason::TIME_LIMIT:
            case nominal::Reason::EXTERNAL_STOP:
            case nominal::Reason::NOMINAL_BUDGET_EXHAUSTED: return UnknownReason::budget_exhausted;
            default: return UnknownReason::verification_failed;
        }
    }
    const nominal::Interval& iv = v.nominal;                                                       // (d)
    if (iv.lb && iv.ub && *iv.lb > *iv.ub) return UnknownReason::verification_failed;
    if (nominal::classify_interval(iv) != v.status) return UnknownReason::verification_failed;
    if (b.nominal != iv || b.status != v.status) return UnknownReason::verification_failed;
    return std::nullopt;
}

UnknownReason unsettled_reason(IntervalStatus s) {
    return s == IntervalStatus::GAP ? UnknownReason::nominal_gap : UnknownReason::budget_exhausted;
}

// R0 (PHASE3_SPEC.md §1): same from, to and attacker hand; only the promotion flag differs.
bool r0_equivalent(const ExactBoardKey& p, const std::string& m, const std::string& sakui, Color attacker) {
    auto a = rules::parse_usi_move(m);
    auto b = rules::parse_usi_move(sakui);
    if (!a || !b || a->is_drop || b->is_drop) return false;
    if (a->from_sq != b->from_sq || a->to_sq != b->to_sq || a->promote == b->promote) return false;
    const ExactBoardKey ka = rules::apply_move(p, *a);
    const ExactBoardKey kb = rules::apply_move(p, *b);
    return attacker == Color::BLACK ? ka.black_hand == kb.black_hand : ka.white_hand == kb.white_hand;
}

// D5: a well-formed position with one black and one white king (it parses under dual_king).
bool is_two_king_position(const std::string& sfen, Ruleset ruleset, Color attacker) {
    ruleset.king_mode = KingMode::DUAL_KING;
    return parse_sfen_checked(sfen, ruleset, attacker, ProfileScope::KAGERO_INTERNAL, attacker).status.status ==
           VerificationStatus::VALID;
}

// Total pieces held in hand by `attacker` (PAWN=1 .. ROOK=7).
uint32_t attacker_hand_count(const ExactBoardKey& k, Color attacker) {
    const auto& hand = (attacker == Color::BLACK) ? k.black_hand : k.white_hand;
    uint32_t total = 0;
    for (size_t pt = 1; pt < hand.size(); ++pt) total += hand[pt];
    return total;
}

// Canonical final move π_d at a side-branch attacker node with D_nominal == 1:
// among all legal checks that immediately mate (0 legal evasions), pick the one with minimum
// attacker hand count (surplus), breaking ties by lexicographically smallest USI string.
// Returns nullopt if no legal check immediately mates (e.g., D_nominal == 1 via mudaai).
std::optional<std::string> canonical_final_move(const ExactBoardKey& p, const Ruleset& ruleset, Color attacker) {
    std::optional<std::string> best_usi;
    uint32_t best_surplus = std::numeric_limits<uint32_t>::max();
    for (const auto& c : rules::generate_legal_checks(p, ruleset)) {
        const ExactBoardKey q = rules::apply_move(p, c);
        if (!rules::generate_legal_evasions(q, ruleset).empty()) continue;
        const uint32_t s = attacker_hand_count(q, attacker);
        const std::string usi = rules::format_usi_move(c);
        if (!best_usi.has_value() || s < best_surplus || (s == best_surplus && usi < *best_usi)) {
            best_surplus = s;
            best_usi = usi;
        }
    }
    return best_usi;
}

enum class HistoryCheckStatus : uint8_t { CLEAN, REVISIT, UNPARSEABLE };

// Checks whether a MATE / VALUE_UPPER_BOUND certificate DAG visits any board state in `on_stack`
// (excluding the certificate root itself when `initial_history_moves` is empty and the root state
// equals `current_node`). Also appends all visited states to `out_keys` when non-null.
HistoryCheckStatus check_cert_ancestor_revisit(
    const std::string& cert_json, const ExactBoardKey& current_node,
    const std::unordered_set<ExactBoardKey, ExactBoardKeyHash>& on_stack, const VerifyBudget& verify_budget,
    std::unordered_set<ExactBoardKey, ExactBoardKeyHash>* out_keys) {
    ProofCertificate cert;
    if (parse_certificate_json(cert_json, cert, ProfileScope::KAGERO_INTERNAL, verify_budget).status !=
        VerificationStatus::VALID) {
        return HistoryCheckStatus::UNPARSEABLE;
    }
    if (cert.header.certificate_kind != CertificateKind::MATE &&
        cert.header.certificate_kind != CertificateKind::VALUE_UPPER_BOUND) {
        return HistoryCheckStatus::CLEAN;
    }
    const size_t n = cert.dag.nodes.size();
    if (n == 0) return HistoryCheckStatus::UNPARSEABLE;
    std::unordered_map<NodeId, size_t> id_to_idx;
    id_to_idx.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        if (!id_to_idx.emplace(cert.dag.nodes[i].id, i).second) return HistoryCheckStatus::UNPARSEABLE;
    }
    auto root_it = id_to_idx.find(cert.dag.root);
    if (root_it == id_to_idx.end()) return HistoryCheckStatus::UNPARSEABLE;

    const auto& hist = cert.header.initial_history_moves;
    const Color start_turn = (hist.size() % 2u == 0u) ? cert.header.attacker : opp(cert.header.attacker);
    auto pr = parse_sfen_checked(cert.header.initial_sfen, cert.header.ruleset, cert.header.attacker,
                                 ProfileScope::KAGERO_INTERNAL, start_turn);
    if (pr.status.status != VerificationStatus::VALID) return HistoryCheckStatus::UNPARSEABLE;
    ExactBoardKey cur = pr.key;
    if (!hist.empty() && on_stack.count(cur)) {
        // The initial_sfen P of a PairProofs cert may be q (not in on_stack yet) or an ancestor.
        // If P is already in on_stack and not the current_node, any revisit is suspicious; however
        // PairProofs at q = p·m* starts at P = q which is not in on_stack during ask(p, m*).
    }
    for (const auto& h : hist) {
        auto mv = rules::parse_usi_move(h);
        if (!mv) return HistoryCheckStatus::UNPARSEABLE;
        cur = rules::apply_move(cur, *mv);
    }

    const size_t root_idx = root_it->second;
    const bool root_is_self = hist.empty() && (cur == current_node);
    if (!root_is_self && on_stack.count(cur)) return HistoryCheckStatus::REVISIT;
    if (out_keys && !root_is_self) out_keys->insert(cur);

    std::vector<ExactBoardKey> state(n);
    std::vector<uint8_t> color(n, 0);  // 0=unvisited, 1=on-stack, 2=done
    struct Frame {
        size_t idx;
        size_t edge_pos;
    };
    state[root_idx] = cur;
    color[root_idx] = 1;
    std::vector<Frame> stack{{root_idx, 0}};
    while (!stack.empty()) {
        Frame& fr = stack.back();
        const DagNode& node = cert.dag.nodes[fr.idx];
        if (fr.edge_pos < node.edges.size()) {
            const DagEdge& e = node.edges[fr.edge_pos++];
            auto cit = id_to_idx.find(e.child);
            if (cit == id_to_idx.end()) return HistoryCheckStatus::UNPARSEABLE;
            auto mv = rules::parse_usi_move(e.move);
            if (!mv) return HistoryCheckStatus::UNPARSEABLE;
            const size_t cidx = cit->second;
            if (color[cidx] == 1) return HistoryCheckStatus::REVISIT;  // cycle
            const ExactBoardKey next_state = rules::apply_move(state[fr.idx], *mv);
            if (on_stack.count(next_state)) return HistoryCheckStatus::REVISIT;
            if (out_keys) out_keys->insert(next_state);
            if (color[cidx] == 0) {
                state[cidx] = next_state;
                color[cidx] = 1;
                stack.push_back({cidx, 0});
            } else if (!(state[cidx] == next_state)) {
                return HistoryCheckStatus::UNPARSEABLE;
            }
        } else {
            color[fr.idx] = 2;
            stack.pop_back();
        }
    }
    return HistoryCheckStatus::CLEAN;
}

// Checks every MATE / VALUE_UPPER_BOUND certificate referenced by `b` (ub_proof, strict_proof,
// and PairProofs upper-bound certificates) for ancestor revisits against `on_stack`.
// When `strict_parse` is true (default real verifier), an unparseable referenced certificate fails closed.
bool bundle_has_ancestor_revisit(const NominalBundle& b, const ExactBoardKey& current_node,
                                 const std::unordered_set<ExactBoardKey, ExactBoardKeyHash>& on_stack,
                                 const VerifyBudget& verify_budget, bool strict_parse,
                                 std::unordered_set<ExactBoardKey, ExactBoardKeyHash>* out_keys) {
    std::unordered_set<std::string> hashes;
    auto add_opt = [&](const std::optional<std::string>& h) {
        if (h && !h->empty()) hashes.insert(*h);
    };
    add_opt(b.ub_proof);
    if (!b.strict_proof.empty()) hashes.insert(b.strict_proof);
    for (const auto& rec : b.records) {
        for (const auto& pr : rec.proofs.base_ub) {
            if (!pr.proof.empty()) hashes.insert(pr.proof);
        }
        for (const auto& pr : rec.proofs.pair_ub) {
            if (!pr.proof.empty()) hashes.insert(pr.proof);
        }
        add_opt(rec.proofs.after_capture);
    }
    for (const auto& h : hashes) {
        auto it = b.proofs.find(h);
        if (it == b.proofs.end()) continue;
        const HistoryCheckStatus st =
            check_cert_ancestor_revisit(it->second, current_node, on_stack, verify_budget, out_keys);
        if (st == HistoryCheckStatus::REVISIT) return true;
        if (st == HistoryCheckStatus::UNPARSEABLE && strict_parse) return true;
    }
    return false;
}

// Maximum attacker hand count across all reachable MATED leaves of a verified ub_proof DAG.
// Returns nullopt if the certificate cannot be parsed, has a cycle, or reaches no MATED leaf.
std::optional<uint32_t> ub_max_leaf_surplus(const std::string& cert_json, Color attacker,
                                            const VerifyBudget& verify_budget) {
    ProofCertificate cert;
    if (parse_certificate_json(cert_json, cert, ProfileScope::KAGERO_INTERNAL, verify_budget).status !=
        VerificationStatus::VALID) {
        return std::nullopt;
    }
    if (cert.header.attacker != attacker) return std::nullopt;
    const size_t n = cert.dag.nodes.size();
    if (n == 0) return std::nullopt;
    std::unordered_map<NodeId, size_t> id_to_idx;
    id_to_idx.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        if (!id_to_idx.emplace(cert.dag.nodes[i].id, i).second) return std::nullopt;
    }
    auto root_it = id_to_idx.find(cert.dag.root);
    if (root_it == id_to_idx.end()) return std::nullopt;

    const auto& hist = cert.header.initial_history_moves;
    const Color start_turn = (hist.size() % 2u == 0u) ? cert.header.attacker : opp(cert.header.attacker);
    auto pr = parse_sfen_checked(cert.header.initial_sfen, cert.header.ruleset, cert.header.attacker,
                                 ProfileScope::KAGERO_INTERNAL, start_turn);
    if (pr.status.status != VerificationStatus::VALID) return std::nullopt;
    ExactBoardKey cur = pr.key;
    for (const auto& h : hist) {
        auto mv = rules::parse_usi_move(h);
        if (!mv) return std::nullopt;
        cur = rules::apply_move(cur, *mv);
    }

    std::vector<ExactBoardKey> state(n);
    std::vector<uint8_t> color(n, 0);  // 0=unvisited, 1=on-stack, 2=done
    bool saw_mated = false;
    uint32_t max_surplus = 0;
    struct Frame {
        size_t idx;
        size_t edge_pos;
    };
    state[root_it->second] = cur;
    color[root_it->second] = 1;
    std::vector<Frame> stack{{root_it->second, 0}};
    while (!stack.empty()) {
        Frame& fr = stack.back();
        const DagNode& node = cert.dag.nodes[fr.idx];
        if (node.kind == DagNodeKind::MATED) {
            if (!node.edges.empty()) return std::nullopt;
            saw_mated = true;
            max_surplus = std::max(max_surplus, attacker_hand_count(state[fr.idx], attacker));
            color[fr.idx] = 2;
            stack.pop_back();
            continue;
        }
        if (fr.edge_pos < node.edges.size()) {
            const DagEdge& e = node.edges[fr.edge_pos++];
            auto cit = id_to_idx.find(e.child);
            if (cit == id_to_idx.end()) return std::nullopt;
            auto mv = rules::parse_usi_move(e.move);
            if (!mv) return std::nullopt;
            const size_t cidx = cit->second;
            if (color[cidx] == 1) return std::nullopt;  // cycle
            const ExactBoardKey next_state = rules::apply_move(state[fr.idx], *mv);
            if (color[cidx] == 0) {
                state[cidx] = next_state;
                color[cidx] = 1;
                stack.push_back({cidx, 0});
            } else if (!(state[cidx] == next_state)) {
                return std::nullopt;  // inconsistent transposition state
            }
        } else {
            color[fr.idx] = 2;
            stack.pop_back();
        }
    }
    if (!saw_mated) return std::nullopt;
    return max_surplus;
}

// Extracts the root attacker move from a verified ub_proof certificate and confirms it is a legal check at `p`.
std::optional<std::string> extract_ub_root_move(const ExactBoardKey& p, const NominalBundle& b,
                                                const Ruleset& ruleset, const VerifyBudget& verify_budget) {
    if (!has_proof(b, b.ub_proof)) return std::nullopt;
    auto pit = b.proofs.find(*b.ub_proof);
    if (pit == b.proofs.end()) return std::nullopt;
    ProofCertificate cert;
    if (parse_certificate_json(pit->second, cert, ProfileScope::KAGERO_INTERNAL, verify_budget).status !=
        VerificationStatus::VALID) {
        return std::nullopt;
    }
    const DagNode* root = nullptr;
    for (const auto& n : cert.dag.nodes) {
        if (n.id == cert.dag.root) {
            root = &n;
            break;
        }
    }
    if (!root || root->kind != DagNodeKind::ATTACK_OR || root->edges.size() != 1) return std::nullopt;
    auto mv = rules::parse_usi_move(root->edges[0].move);
    if (!mv) return std::nullopt;
    const auto checks = rules::generate_legal_checks(p, ruleset);
    if (std::find(checks.begin(), checks.end(), *mv) == checks.end()) return std::nullopt;
    return rules::format_usi_move(*mv);
}

// Indexes verified PairRecords at defender node `q` from a verified bundle view.
std::map<std::pair<rules::UsiMove, rules::UsiMove>, nominal::PairVerdict> index_pair_verdicts(
    const ExactBoardKey& q, const nominal::VerifiedNominalView& view, const Ruleset& ruleset, Color attacker) {
    const std::string q_sfen = MateDagExtractor::exact_key_to_sfen(q, 1);
    std::map<std::pair<rules::UsiMove, rules::UsiMove>, nominal::PairVerdict> pair_verdicts;
    for (const auto& rec : view.evidence) {
        bool same_q = (rec.parent_sfen == q_sfen);
        if (!same_q) {
            auto ps = parse_sfen_checked(rec.parent_sfen, ruleset, attacker, ProfileScope::KAGERO_INTERNAL,
                                         opp(attacker));
            same_q = (ps.status.status == VerificationStatus::VALID && ps.key == q);
        }
        if (!same_q) continue;
        auto ra = rules::parse_usi_move(rec.interposition);
        auto rc = rules::parse_usi_move(rec.capture);
        if (ra && rc) {
            auto [it, inserted] = pair_verdicts.emplace(std::make_pair(*ra, *rc), rec.verdict);
            if (!inserted && it->second != rec.verdict) it->second = nominal::PairVerdict::UNKNOWN;
        }
    }
    return pair_verdicts;
}

// True iff `q = p · m_star` has non-empty legal evasions AND every branch from `q` in the
// verified `ub_proof` DAG consists solely of (interposition [cost 1] -> verified-YES capture [cost 0])*
// terminating in MATED (0 legal evasions). Handles both single and consecutive mudaai interpositions.
bool is_verified_mudaai_terminal(const ExactBoardKey& p, const rules::UsiMove& m_star,
                                 const NominalBundle& bundle, const nominal::VerifiedNominalView& view,
                                 const Ruleset& ruleset, Color attacker, const VerifyBudget& verify_budget) {
    const ExactBoardKey q = rules::apply_move(p, m_star);
    if (rules::generate_legal_evasions(q, ruleset).empty()) return false;
    if (!has_proof(bundle, bundle.ub_proof)) return false;
    auto pit = bundle.proofs.find(*bundle.ub_proof);
    if (pit == bundle.proofs.end()) return false;

    ProofCertificate cert;
    if (parse_certificate_json(pit->second, cert, ProfileScope::KAGERO_INTERNAL, verify_budget).status !=
        VerificationStatus::VALID) {
        return false;
    }
    if (cert.header.certificate_kind != CertificateKind::MATE &&
        cert.header.certificate_kind != CertificateKind::VALUE_UPPER_BOUND) {
        return false;
    }
    if (cert.header.attacker != attacker) return false;

    const size_t n = cert.dag.nodes.size();
    if (n == 0) return false;
    std::unordered_map<NodeId, size_t> id_to_idx;
    id_to_idx.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        if (!id_to_idx.emplace(cert.dag.nodes[i].id, i).second) return false;
    }
    auto root_it = id_to_idx.find(cert.dag.root);
    if (root_it == id_to_idx.end()) return false;

    const auto& hist = cert.header.initial_history_moves;
    const Color start_turn = (hist.size() % 2u == 0u) ? cert.header.attacker : opp(cert.header.attacker);
    auto pr = parse_sfen_checked(cert.header.initial_sfen, cert.header.ruleset, cert.header.attacker,
                                 ProfileScope::KAGERO_INTERNAL, start_turn);
    if (pr.status.status != VerificationStatus::VALID) return false;
    ExactBoardKey cur = pr.key;
    for (const auto& h : hist) {
        auto mv = rules::parse_usi_move(h);
        if (!mv) return false;
        cur = rules::apply_move(cur, *mv);
    }
    if (!(cur == p)) return false;

    const DagNode& root = cert.dag.nodes[root_it->second];
    if (root.kind != DagNodeKind::ATTACK_OR || root.edges.size() != 1) return false;
    auto rmv = rules::parse_usi_move(root.edges[0].move);
    if (!rmv || !(*rmv == m_star)) return false;
    auto q_it = id_to_idx.find(root.edges[0].child);
    if (q_it == id_to_idx.end()) return false;

    std::vector<ExactBoardKey> state(n);
    std::vector<uint8_t> color(n, 0);  // 0=unvisited, 1=on-stack, 2=done
    bool saw_mated = false;

    std::function<bool(size_t, const ExactBoardKey&)> dfs = [&](size_t u, const ExactBoardKey& cur_q) -> bool {
        if (color[u] == 1) return false;
        if (color[u] == 2) return state[u] == cur_q;
        state[u] = cur_q;
        color[u] = 1;

        const DagNode& node = cert.dag.nodes[u];
        if (node.kind == DagNodeKind::MATED) {
            if (!node.edges.empty()) return false;
            if (!rules::generate_legal_evasions(cur_q, ruleset).empty()) return false;
            saw_mated = true;
            color[u] = 2;
            return true;
        }
        if (node.kind != DagNodeKind::DEFEND_AND) return false;

        const auto legal_evasions = rules::generate_legal_evasions(cur_q, ruleset);
        if (legal_evasions.empty() || node.edges.size() != legal_evasions.size()) return false;
        const auto pair_verdicts = index_pair_verdicts(cur_q, view, ruleset, attacker);
        std::set<rules::UsiMove> seen_evasions;
        for (const auto& e : node.edges) {
            auto ev = rules::parse_usi_move(e.move);
            if (!ev) return false;
            if (std::find(legal_evasions.begin(), legal_evasions.end(), *ev) == legal_evasions.end()) return false;
            if (!seen_evasions.insert(*ev).second) return false;
            if (!pricing::is_interposition(cur_q, *ev, ruleset)) return false;

            auto v_it = id_to_idx.find(e.child);
            if (v_it == id_to_idx.end()) return false;
            const size_t v = v_it->second;
            if (color[v] == 1) return false;
            const DagNode& v_node = cert.dag.nodes[v];
            if (v_node.kind != DagNodeKind::ATTACK_OR || v_node.edges.size() != 1) return false;
            const DagEdge& e_cap = v_node.edges[0];
            if (e_cap.cost != 0) return false;
            auto cap = rules::parse_usi_move(e_cap.move);
            if (!cap || !pricing::captures_interposition(*ev, *cap)) return false;
            const ExactBoardKey qd = rules::apply_move(cur_q, *ev);
            const auto checks = rules::generate_legal_checks(qd, ruleset);
            if (std::find(checks.begin(), checks.end(), *cap) == checks.end()) return false;
            auto pv_it = pair_verdicts.find({*ev, *cap});
            if (pv_it == pair_verdicts.end() || pv_it->second != nominal::PairVerdict::YES) return false;

            auto w_it = id_to_idx.find(e_cap.child);
            if (w_it == id_to_idx.end()) return false;
            const ExactBoardKey qdc = rules::apply_move(qd, *cap);
            if (!dfs(w_it->second, qdc)) return false;
        }
        if (seen_evasions.size() != legal_evasions.size()) return false;
        color[u] = 2;
        return true;
    };

    return dfs(q_it->second, q) && saw_mated;
}

struct NodeBudgetKey {
    ExactBoardKey board;
    uint32_t rem = 0;
    bool operator==(const NodeBudgetKey&) const = default;
};

struct NodeBudgetKeyHash {
    size_t operator()(const NodeBudgetKey& k) const noexcept {
        size_t h = ExactBoardKeyHash{}(k.board);
        h ^= static_cast<size_t>(k.rem) * 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
        return h;
    }
};

using KeySet = std::unordered_set<ExactBoardKey, ExactBoardKeyHash>;

class Walker {
public:
    Walker(const WalkRequest& req, WalkResult& out) : req_(req), out_(out), t0_(Clock::now()) {
        if (req.oracle) {
            oracle_ = req.oracle;
        } else {
            oracle_ = [this](const std::string& sfen, const std::optional<std::string>& root_move) {
                nominal::NominalRequest nreq;
                nreq.ruleset = req_.ruleset;
                nreq.root_sfen = sfen;
                nreq.attacker = req_.attacker;
                nreq.root_move = root_move;
                nreq.budget = req_.budget;
                if (has_deadline()) {
                    const double rem = remaining_ms();
                    nreq.budget.max_time_ms = (rem > 0.0) ? rem : 0.001;
                }
                return OracleAnswer{nominal::NominalEvaluator::evaluate(nreq).bundle};
            };
        }
        view_fn_ = req.view_fn ? req.view_fn : ViewFn(verified_view);
        strict_history_parse_ = req.strict_history_parse;
    }

    void run();

private:
    using Clock = std::chrono::steady_clock;
    using Path = std::vector<std::string>;

    bool has_deadline() const { return req_.budget.max_time_ms > 0.0; }
    double remaining_ms() const {
        if (!has_deadline()) return 0.0;
        return req_.budget.max_time_ms -
               std::chrono::duration<double, std::milli>(Clock::now() - t0_).count();
    }
    bool budget_stopped() const {
        if (req_.budget.external_stop && req_.budget.external_stop->load(std::memory_order_relaxed)) return true;
        if (has_deadline() && remaining_ms() <= 0.0) return true;
        return false;
    }

    // An oracle answer for (p, m_opt) that passed (a)-(d) and history-revisit checks.
    struct Accepted {
        NominalBundle bundle;
        nominal::VerifiedNominalView view;
    };

    void reject_input(const std::string& error, Path path, UnknownReason reason = UnknownReason::proof_missing) {
        out_.error = error;
        out_.unknown_branches.push_back({std::move(path), reason});
    }
    void unknown(Path path, UnknownReason reason) { out_.unknown_branches.push_back({std::move(path), reason}); }

    void record_finding(const Path& node_path, const std::string& move, FindingKind kind, const NominalBundle& b) {
        if (!has_proof(b, b.ub_proof)) {
            Path at = node_path;
            at.push_back(move);
            unknown(std::move(at), UnknownReason::proof_missing);
            return;
        }
        auto pit = b.proofs.find(*b.ub_proof);
        if (pit == b.proofs.end()) {
            Path at = node_path;
            at.push_back(move);
            unknown(std::move(at), UnknownReason::proof_missing);
            return;
        }
        Finding f;
        f.path = node_path;
        f.move = move;
        f.kind = kind;
        f.cert_sha256 = *b.ub_proof;
        f.verified = true;  // (a)-(c) passed
        out_.evidence[*b.ub_proof] = pit->second;
        out_.findings.push_back(std::move(f));
        out_.finding_bundles.push_back(nominal::bundle_to_json(b));
    }

    // The accepted answer, or nullopt with the unverified branch `at` recorded.
    // Sets `history_revisit` to true when rejected due to an ancestor revisit.
    std::optional<Accepted> ask(const ExactBoardKey& current_node, const std::string& sfen,
                                const std::optional<std::string>& m, const Path& at, KeySet* out_keys,
                                bool& history_revisit);

    // Replays main_pv; false (with the input rejected) on any inconsistency.
    bool replay(std::vector<ExactBoardKey>& before);

    // Walks an attacker node p with planned move `sakui` and remaining budget `rem` (D_nominal units).
    // Returns true if no ancestor revisit / cycle occurred inside this subtree (safe to cache).
    bool walk_attacker(const ExactBoardKey& p, const Path& prefix, const std::string& sakui, uint32_t rem,
                       std::optional<size_t> spine_idx, KeySet* out_keys);

    // Walks a defender node q = p·m* with remaining budget `r` (so child q·d has target `r - 1`).
    // Returns true if no ancestor revisit / cycle occurred inside this subtree (safe to cache).
    bool walk_defender(const ExactBoardKey& q, const Path& prefix, std::optional<rules::UsiMove> sakui_d, uint32_t r,
                       const std::optional<Accepted>& star, std::optional<size_t> spine_idx, KeySet* out_keys);

    bool cache_disjoint_from_stack(const std::vector<ExactBoardKey>& cached) const {
        for (const auto& k : cached) {
            if (on_stack_.count(k)) return false;
        }
        return true;
    }

    const WalkRequest& req_;
    WalkResult& out_;
    Clock::time_point t0_{};
    Oracle oracle_;
    ViewFn view_fn_;
    bool strict_history_parse_ = true;
    std::vector<ExactBoardKey> before_;
    uint32_t main_surplus_ = 0;
    std::optional<Accepted> terminal_star_;
    KeySet on_stack_;
    std::unordered_map<NodeBudgetKey, std::vector<ExactBoardKey>, NodeBudgetKeyHash> visited_attacker_;
    std::unordered_map<NodeBudgetKey, std::vector<ExactBoardKey>, NodeBudgetKeyHash> visited_defender_;
};

std::optional<Walker::Accepted> Walker::ask(const ExactBoardKey& current_node, const std::string& sfen,
                                            const std::optional<std::string>& m, const Path& at, KeySet* out_keys,
                                            bool& history_revisit) {
    if (budget_stopped()) {
        unknown(at, UnknownReason::budget_exhausted);
        return std::nullopt;
    }
    Accepted a;
    try {
        a.bundle = oracle_(sfen, m).bundle;
    } catch (...) {
        unknown(at, UnknownReason::proof_missing);
        return std::nullopt;
    }
    nominal::NominalRequest nreq;
    nreq.ruleset = req_.ruleset;
    nreq.root_sfen = sfen;
    nreq.attacker = req_.attacker;
    nreq.root_move = m;
    nreq.budget = req_.budget;
    try {
        a.view = view_fn_(nreq, a.bundle);
    } catch (...) {
        unknown(at, UnknownReason::verification_failed);
        return std::nullopt;
    }
    if (auto why = rejection(a.view, a.bundle)) {
        unknown(at, *why);
        return std::nullopt;
    }
    if (bundle_has_ancestor_revisit(a.bundle, current_node, on_stack_, req_.budget.verify, strict_history_parse_,
                                    out_keys)) {
        history_revisit = true;
        unknown(at, UnknownReason::nominal_gap);
        return std::nullopt;
    }
    out_.verified_bundles[{sfen, m}] = a.bundle;
    return a;
}

bool Walker::replay(std::vector<ExactBoardKey>& before) {
    auto pr = parse_sfen_checked(req_.root_sfen, req_.ruleset, req_.attacker, ProfileScope::KAGERO_INTERNAL,
                                 req_.attacker);
    if (pr.status.status != VerificationStatus::VALID) {
        reject_input("root_sfen rejected: " + pr.status.message, {});
        return false;
    }
    const auto& pv = req_.main_pv;
    if (pv.empty() || pv.size() % 2 == 0) {
        reject_input("main_pv must have odd length", {});
        return false;
    }
    ExactBoardKey k = pr.key;
    for (size_t i = 0; i < pv.size(); ++i) {
        const Path prefix(pv.begin(), pv.begin() + static_cast<std::ptrdiff_t>(i));
        auto mv = rules::parse_usi_move(pv[i]);
        const auto legal = (i % 2 == 0) ? rules::generate_legal_checks(k, req_.ruleset)
                                        : rules::generate_legal_evasions(k, req_.ruleset);
        if (!mv || std::find(legal.begin(), legal.end(), *mv) == legal.end()) {
            reject_input("main_pv move " + std::to_string(i + 1) + " (" + pv[i] + ") is not a legal " +
                             (i % 2 == 0 ? "check" : "evasion"),
                         prefix);
            return false;
        }
        before.push_back(k);
        k = rules::apply_move(k, *mv);
    }
    const auto final_evasions = rules::generate_legal_evasions(k, req_.ruleset);
    for (const auto& ev : final_evasions) {
        if (!pricing::is_interposition(k, ev, req_.ruleset)) {
            reject_input("main_pv does not end in mate", pv);
            return false;
        }
    }
    main_surplus_ = attacker_hand_count(k, req_.attacker);
    return true;
}

bool Walker::walk_attacker(const ExactBoardKey& p, const Path& prefix, const std::string& sakui, uint32_t rem,
                           std::optional<size_t> spine_idx, KeySet* out_keys) {
    if (on_stack_.count(p)) {
        unknown(prefix, UnknownReason::nominal_gap);
        return false;
    }
    const NodeBudgetKey nbk{p, rem};
    if (!spine_idx.has_value()) {
        if (auto it = visited_attacker_.find(nbk); it != visited_attacker_.end()) {
            if (cache_disjoint_from_stack(it->second)) {
                if (out_keys) out_keys->insert(it->second.begin(), it->second.end());
                return true;
            }
            unknown(prefix, UnknownReason::nominal_gap);
            return false;
        }
    }

    on_stack_.insert(p);
    KeySet local_keys;
    local_keys.insert(p);
    bool history_clean = true;

    auto sakui_mv = rules::parse_usi_move(sakui);
    if (!sakui_mv) {
        unknown(prefix, UnknownReason::verification_failed);
        on_stack_.erase(p);
        return false;
    }

    const ExactBoardKey q = rules::apply_move(p, *sakui_mv);
    const auto q_evasions = rules::generate_legal_evasions(q, req_.ruleset);
    const bool immediate_mate = q_evasions.empty();

    const std::string sfen = MateDagExtractor::exact_key_to_sfen(p, 1);

    const bool spine_last = spine_idx.has_value() && (*spine_idx + 1 == req_.main_pv.size());

    // V*: certified value of the planned move `sakui`, with both bound proofs, equal to `rem`.
    // Reuse `terminal_star_` at the spine leaf (re-checking ancestor revisits against active `on_stack_`).
    bool revisit = false;
    std::optional<Accepted> star;
    if (spine_last && terminal_star_.has_value()) {
        if (bundle_has_ancestor_revisit(terminal_star_->bundle, p, on_stack_, req_.budget.verify,
                                        strict_history_parse_, &local_keys)) {
            revisit = true;
            unknown(prefix, UnknownReason::nominal_gap);
        } else {
            star = terminal_star_;
        }
    } else {
        star = ask(p, sfen, sakui, prefix, &local_keys, revisit);
    }
    if (revisit) history_clean = false;
    bool vstar_ok = false;
    uint32_t vstar = 0;
    if (star) {
        if (star->view.status != IntervalStatus::CERTIFIED) {
            unknown(prefix, unsettled_reason(star->view.status));
        } else if (!has_both_proofs(star->bundle)) {
            unknown(prefix, UnknownReason::proof_missing);
        } else {
            vstar = *star->view.nominal.ub;
            if (vstar != rem) {
                // 作意 may contain mudaai (vstar < rem) or a longer defence (vstar > rem):
                // alternatives at p are not judged against an inconsistent V*.
                unknown(prefix, UnknownReason::nominal_gap);
            } else {
                vstar_ok = true;
            }
        }
    }

    const bool mudaai_terminal =
        !immediate_mate && vstar_ok &&
        is_verified_mudaai_terminal(p, *sakui_mv, star->bundle, star->view, req_.ruleset, req_.attacker,
                                    req_.budget.verify);
    const bool nominal_mate_at_q = immediate_mate ? (vstar_ok && vstar == 1) : mudaai_terminal;
    const bool last_move = spine_idx.has_value() ? spine_last : nominal_mate_at_q;

    if (vstar_ok) {
        const bool final_node = last_move && nominal_mate_at_q;
        ++out_.coverage.attacker_nodes;

        // §3 surplus: remaining attacker hand pieces at the terminal mate of main_pv (π).
        if (final_node && spine_idx.has_value() && main_surplus_ > 0) {
            record_finding(prefix, sakui, FindingKind::surplus, star->bundle);
        }

        for (const auto& c : rules::generate_legal_checks(p, req_.ruleset)) {
            if (c == *sakui_mv) continue;
            const std::string m = rules::format_usi_move(c);
            Path at = prefix;
            at.push_back(m);
            bool alt_revisit = false;
            auto ans = ask(p, sfen, m, at, &local_keys, alt_revisit);
            if (alt_revisit) history_clean = false;
            if (!ans) continue;
            const NominalBundle& b = ans->bundle;
            const nominal::Interval& iv = ans->view.nominal;
            auto defect = [&](FindingKind kind, bool needs_lb) {
                if (!has_proof(b, b.ub_proof) || (needs_lb && !has_proof(b, b.lb_proof))) {
                    unknown(at, UnknownReason::proof_missing);
                    return;
                }
                record_finding(prefix, m, kind, b);
            };
            if (iv.ub && *iv.ub < vstar) {
                defect(FindingKind::shorter_yozume, false);
            } else if (iv.lb && iv.ub && *iv.lb == vstar && *iv.ub == vstar) {
                if (!last_move) {
                    bool is_better = false;
                    if (spine_idx.has_value() && main_surplus_ > 0 && has_proof(b, b.ub_proof)) {
                        if (auto pit = b.proofs.find(*b.ub_proof); pit != b.proofs.end()) {
                            auto max_s = ub_max_leaf_surplus(pit->second, req_.attacker, req_.budget.verify);
                            is_better = max_s.has_value() && *max_s < main_surplus_;
                        }
                    }
                    defect(is_better ? FindingKind::better_surplus : FindingKind::same_length_yozume, true);
                } else if (!final_node) {
                    unknown(at, UnknownReason::nominal_gap);
                } else {
                    const ExactBoardKey q_m = rules::apply_move(p, c);
                    const bool m_immediate_mate = rules::generate_legal_evasions(q_m, req_.ruleset).empty();
                    if (r0_equivalent(p, m, sakui, req_.attacker)) {
                        defect(FindingKind::promotion_equivalent, true);
                    } else if (m_immediate_mate) {
                        const uint32_t ref_surplus = attacker_hand_count(q, req_.attacker);
                        const uint32_t alt_surplus = attacker_hand_count(q_m, req_.attacker);
                        if (alt_surplus < ref_surplus) defect(FindingKind::better_surplus, true);
                        else if (alt_surplus > ref_surplus) defect(FindingKind::same_length_surplus, true);
                        else defect(FindingKind::final_move_non_unique, true);
                    } else {
                        // Non-immediate mate (e.g. mudaai terminal at D_nominal >= 2): q_m is not
                        // an immediate-mate leaf, so never downgrade to same_length_surplus.
                        defect(FindingKind::final_move_non_unique, true);
                    }
                }
            } else if (iv.lb && *iv.lb > vstar) {
                if (!has_proof(b, b.lb_proof)) unknown(at, UnknownReason::proof_missing);
            } else {
                unknown(at, unsettled_reason(ans->view.status));
            }
        }
    }

    // Step to defender node q = p·sakui unless m* mates immediately or via verified mudaai terminal.
    // If !immediate_mate && !nominal_mate_at_q at spine_last or with rem < 2, fail-closed instead of skipping.
    if (!immediate_mate && !nominal_mate_at_q) {
        if (spine_last || rem < 2) {
            if (vstar_ok) unknown(prefix, UnknownReason::nominal_gap);
        } else {
            Path q_prefix = prefix;
            q_prefix.push_back(sakui);
            std::optional<rules::UsiMove> sakui_d;
            std::optional<size_t> next_spine;
            if (spine_idx.has_value() && *spine_idx + 1 < req_.main_pv.size()) {
                sakui_d = rules::parse_usi_move(req_.main_pv[*spine_idx + 1]);
                next_spine = *spine_idx + 1;
            }
            if (!walk_defender(q, q_prefix, sakui_d, rem - 1u, star, next_spine, &local_keys)) {
                history_clean = false;
            }
        }
    }

    if (vstar_ok && history_clean) {
        visited_attacker_[nbk] = std::vector<ExactBoardKey>(local_keys.begin(), local_keys.end());
    }
    if (out_keys) out_keys->insert(local_keys.begin(), local_keys.end());

    on_stack_.erase(p);
    return history_clean;
}

bool Walker::walk_defender(const ExactBoardKey& q, const Path& prefix, std::optional<rules::UsiMove> sakui_d,
                           uint32_t r, const std::optional<Accepted>& star, std::optional<size_t> spine_idx,
                           KeySet* out_keys) {
    if (on_stack_.count(q)) {
        unknown(prefix, UnknownReason::nominal_gap);
        return false;
    }
    const NodeBudgetKey nbk{q, r};
    if (!spine_idx.has_value()) {
        if (auto it = visited_defender_.find(nbk); it != visited_defender_.end()) {
            if (cache_disjoint_from_stack(it->second)) {
                if (out_keys) out_keys->insert(it->second.begin(), it->second.end());
                return true;
            }
            unknown(prefix, UnknownReason::nominal_gap);
            return false;
        }
    }

    auto evasions = rules::generate_legal_evasions(q, req_.ruleset);
    if (evasions.empty()) return true;  // Terminal checkmate leaf.

    on_stack_.insert(q);
    KeySet local_keys;
    local_keys.insert(q);
    bool history_clean = true;
    ++out_.coverage.defender_nodes;

    // Index verified PairRecords at q from star->view.evidence (only populated after view_fn accepted).
    const auto pair_verdicts =
        star ? index_pair_verdicts(q, star->view, req_.ruleset, req_.attacker)
             : std::map<std::pair<rules::UsiMove, rules::UsiMove>, nominal::PairVerdict>{};

    // Deterministic order: examine the 作意 evasion `sakui_d` first so spine nodes are always
    // visited and cached before any side branch can converge onto them, preventing duplicate findings.
    std::sort(evasions.begin(), evasions.end(), [&](const rules::UsiMove& a, const rules::UsiMove& b) {
        const bool a_sakui = sakui_d.has_value() && a == *sakui_d;
        const bool b_sakui = sakui_d.has_value() && b == *sakui_d;
        if (a_sakui != b_sakui) return a_sakui;
        return rules::format_usi_move(a) < rules::format_usi_move(b);
    });

    const uint32_t target = r - 1u;  // remaining plies after defender reply d

    for (const auto& ev : evasions) {
        const std::string d = rules::format_usi_move(ev);
        Path at = prefix;
        at.push_back(d);
        const ExactBoardKey qd = rules::apply_move(q, ev);
        const bool is_sakui_d = sakui_d.has_value() && ev == *sakui_d;

        // D4 (PHASE3_SPEC.md §2.2, §3.3): classify interpositions under D_nominal.
        if (pricing::is_interposition(q, ev, req_.ruleset)) {
            std::vector<rules::UsiMove> caps;
            for (const auto& c : rules::generate_legal_checks(qd, req_.ruleset)) {
                if (pricing::captures_interposition(ev, c)) caps.push_back(c);
            }
            if (!caps.empty()) {
                if (!star) {
                    unknown(at, UnknownReason::nominal_gap);
                    if (is_sakui_d && spine_idx.has_value() && *spine_idx + 1 < req_.main_pv.size()) {
                        if (!walk_attacker(before_[*spine_idx + 1], at, req_.main_pv[*spine_idx + 1], target,
                                           *spine_idx + 1, &local_keys)) {
                            history_clean = false;
                        }
                    }
                    continue;
                }
                std::vector<nominal::PairVerdict> cap_verdicts;
                cap_verdicts.reserve(caps.size());
                for (const auto& c : caps) {
                    auto it = pair_verdicts.find({ev, c});
                    cap_verdicts.push_back(it != pair_verdicts.end() ? it->second : nominal::PairVerdict::UNKNOWN);
                }
                const nominal::PairVerdict iv = nominal::interposition_verdict(cap_verdicts);
                if (iv == nominal::PairVerdict::YES) {
                    if (is_sakui_d) {
                        // 作意 reply is classified as mudaai: fail-closed, do not skip silently.
                        unknown(at, UnknownReason::nominal_gap);
                    }
                    continue;  // Validly excluded as mudaai under D_nominal.
                }
                if (iv == nominal::PairVerdict::UNKNOWN) {
                    unknown(at, UnknownReason::nominal_gap);
                    if (is_sakui_d && spine_idx.has_value() && *spine_idx + 1 < req_.main_pv.size()) {
                        if (!walk_attacker(before_[*spine_idx + 1], at, req_.main_pv[*spine_idx + 1], target,
                                           *spine_idx + 1, &local_keys)) {
                            history_clean = false;
                        }
                    }
                    continue;
                }
                // iv == PairVerdict::NO: valid interposition (有効合), examine normally.
            }
        }

        if (is_sakui_d) {
            if (spine_idx.has_value() && *spine_idx + 1 < req_.main_pv.size()) {
                if (!walk_attacker(before_[*spine_idx + 1], at, req_.main_pv[*spine_idx + 1], target, *spine_idx + 1,
                                   &local_keys)) {
                    history_clean = false;
                }
            } else {
                unknown(at, UnknownReason::nominal_gap);
            }
            continue;
        }

        // History guard: if q·d immediately revisits an ancestor on the active path, do not trust an
        // empty-history oracle evaluation at q·d.
        if (on_stack_.count(qd)) {
            history_clean = false;
            unknown(at, UnknownReason::nominal_gap);
            continue;
        }

        // Non-作意, non-mudaai defender reply d: query unrestricted D_nominal(q·d).
        const std::string qd_sfen = MateDagExtractor::exact_key_to_sfen(qd, 1);
        bool revisit = false;
        auto ans = ask(qd, qd_sfen, std::nullopt, at, &local_keys, revisit);
        if (revisit) history_clean = false;
        if (!ans) continue;
        const NominalBundle& b = ans->bundle;
        const nominal::Interval& iv = ans->view.nominal;

        if (iv.lb && *iv.lb > target) {
            // §3 variable_length_defence: proven longer mate (> r - 1) under D_nominal.
            if (!iv.ub) {
                unknown(at, unsettled_reason(ans->view.status));
            } else if (!has_both_proofs(b)) {
                unknown(at, UnknownReason::proof_missing);
            } else {
                record_finding(prefix, d, FindingKind::variable_length_defence, b);
            }
        } else if (iv.ub && *iv.ub <= target) {
            // §2 & §5: upper bound <= r - 1 proven; expand q·d recursively along its shortest move π_d.
            if (!has_proof(b, b.ub_proof)) {
                unknown(at, UnknownReason::proof_missing);
            } else if (ans->view.status != IntervalStatus::CERTIFIED) {
                unknown(at, unsettled_reason(ans->view.status));
            } else if (!has_both_proofs(b)) {
                unknown(at, UnknownReason::proof_missing);
            } else {
                const uint32_t k = *iv.ub;
                auto best_m = extract_ub_root_move(qd, b, req_.ruleset, req_.budget.verify);
                if (k == 0 || !best_m) {
                    unknown(at, UnknownReason::verification_failed);
                } else {
                    std::string chosen_m = *best_m;
                    if (k == 1) {
                        if (auto canon = canonical_final_move(qd, req_.ruleset, req_.attacker)) {
                            chosen_m = *canon;
                        }
                    }
                    if (!walk_attacker(qd, at, chosen_m, k, std::nullopt, &local_keys)) {
                        history_clean = false;
                    }
                }
            }
        } else {
            unknown(at, unsettled_reason(ans->view.status));
        }
    }

    if (star && history_clean) {
        visited_defender_[nbk] = std::vector<ExactBoardKey>(local_keys.begin(), local_keys.end());
    }
    if (out_keys) out_keys->insert(local_keys.begin(), local_keys.end());

    on_stack_.erase(q);
    return history_clean;
}

void Walker::run() {
    t0_ = Clock::now();
    out_.coverage_complete = false;
    if (is_two_king_position(req_.root_sfen, req_.ruleset, req_.attacker)) {
        out_.two_kings = true;
        reject_input("two kings (D5)", {}, UnknownReason::unsupported_ruleset);
        return;
    }
    if (req_.ruleset.king_mode != KingMode::SINGLE_KING) {
        reject_input("only single_king is supported", {}, UnknownReason::unsupported_ruleset);
        return;
    }
    before_.clear();
    main_surplus_ = 0;
    terminal_star_.reset();
    if (!replay(before_)) return;

    // Compute the spine's root D_nominal budget from its terminal leaf (PHASE4_SPEC.md §2):
    // immediate mate has terminal cost 1; verified mudaai terminal has cost D_nominal(p_end, m_end*) >= 2.
    uint32_t terminal_rem = 1;
    const size_t last_idx = req_.main_pv.size() - 1u;
    const ExactBoardKey& p_last = before_[last_idx];
    const std::string& m_last = req_.main_pv[last_idx];
    auto m_last_mv = rules::parse_usi_move(m_last);
    if (!m_last_mv) {
        unknown({}, UnknownReason::verification_failed);
        return;
    }
    const ExactBoardKey q_last = rules::apply_move(p_last, *m_last_mv);
    if (!rules::generate_legal_evasions(q_last, req_.ruleset).empty()) {
        const Path last_prefix(req_.main_pv.begin(), req_.main_pv.end() - 1);
        const std::string last_sfen = MateDagExtractor::exact_key_to_sfen(p_last, 1);
        bool revisit = false;
        terminal_star_ = ask(p_last, last_sfen, m_last, last_prefix, nullptr, revisit);
        if (!terminal_star_) return;
        if (terminal_star_->view.status != IntervalStatus::CERTIFIED) {
            unknown(last_prefix, unsettled_reason(terminal_star_->view.status));
            return;
        }
        if (!has_both_proofs(terminal_star_->bundle)) {
            unknown(last_prefix, UnknownReason::proof_missing);
            return;
        }
        terminal_rem = *terminal_star_->view.nominal.ub;
        if (terminal_rem < 2 ||
            !is_verified_mudaai_terminal(p_last, *m_last_mv, terminal_star_->bundle, terminal_star_->view,
                                         req_.ruleset, req_.attacker, req_.budget.verify)) {
            unknown(last_prefix, UnknownReason::nominal_gap);
            return;
        }
    }

    const uint32_t root_rem = static_cast<uint32_t>(req_.main_pv.size() - 1u) + terminal_rem;
    walk_attacker(before_[0], {}, req_.main_pv[0], root_rem, 0, nullptr);
    out_.coverage_complete = (out_.coverage.attacker_nodes > 0 && out_.unknown_branches.empty());
}

}  // namespace

WalkResult walk(const WalkRequest& req) {
    WalkResult out;
    try {
        Walker(req, out).run();
    } catch (...) {
        out.coverage_complete = false;
        out.unknown_branches.push_back({{}, UnknownReason::verification_failed});
    }
    return out;
}

Verdict walk_and_judge(const WalkRequest& req, SurplusPolicy policy) {
    const WalkResult r = walk(req);
    return judge(r.findings, r.unknown_branches, r.coverage_complete, policy, r.two_kings, r.coverage);
}

}  // namespace kagero::proof::completeness
