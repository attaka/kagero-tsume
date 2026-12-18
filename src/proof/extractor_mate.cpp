#include "extractor_mate.hpp"

#include <algorithm>
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <unistd.h>

namespace kagero::proof {

namespace {

std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
    return out;
}

const char* cert_kind_str(CertificateKind k) {
    switch (k) {
        case CertificateKind::MATE:              return "mate";
        case CertificateKind::NO_MATE:           return "no_mate";
        case CertificateKind::VALUE_UPPER_BOUND: return "value_upper_bound";
        case CertificateKind::VALUE_LOWER_BOUND: return "value_lower_bound";
    }
    return "mate";
}

const char* claim_str(ClaimKind c) {
    switch (c) {
        case ClaimKind::FORCED_MATE:       return "forced_mate";
        case ClaimKind::UNBOUNDED_NO_MATE: return "unbounded_no_mate";
        case ClaimKind::MATE_UPPER_BOUND:  return "mate_upper_bound";
        case ClaimKind::MATE_LOWER_BOUND:  return "mate_lower_bound";
    }
    return "forced_mate";
}

const char* claim_scope_str(ClaimScope s) {
    switch (s) {
        case ClaimScope::POSITIONAL_AND_HISTORY:        return "positional_and_history";
        case ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY: return "conditional_on_initial_history";
    }
    return "positional_and_history";
}

const char* node_kind_str(DagNodeKind k) {
    switch (k) {
        case DagNodeKind::MATED:           return "mated";
        case DagNodeKind::ATTACK_OR:       return "attack_or";
        case DagNodeKind::DEFEND_AND:      return "defend_and";
        case DagNodeKind::NO_CHECKS:       return "no_checks";
        case DagNodeKind::REPETITION:      return "repetition";
        case DagNodeKind::BOUND_EXHAUSTED: return "bound_exhausted";
        case DagNodeKind::ATTACK_ALL:      return "attack_all";
        case DagNodeKind::DEFEND_CHOICE:   return "defend_choice";
    }
    return "mated";
}

} // namespace

std::string MateDagExtractor::exact_key_to_sfen(const ExactBoardKey& key, uint32_t move_number) {
    static constexpr char PIECE_CH[15] = {
        ' ', 'P', 'L', 'N', 'S', 'G', 'B', 'R', 'K', 'P', 'L', 'N', 'S', 'B', 'R'
    };
    std::string out;
    out.reserve(128);
    for (int y = 0; y < 9; ++y) {
        if (y > 0) out.push_back('/');
        int empty = 0;
        for (int x = 0; x < 9; ++x) {
            Piece p = key.board[static_cast<size_t>(y * 9 + x)];
            if (p == EMPTY_PIECE) {
                ++empty;
                continue;
            }
            if (empty > 0) {
                out.push_back(static_cast<char>('0' + empty));
                empty = 0;
            }
            PieceType pt = piece_type(p);
            uint8_t pt_idx = static_cast<uint8_t>(pt);
            if (pt_idx >= 9) out.push_back('+');
            char ch = PIECE_CH[pt_idx];
            if (piece_color(p) == Color::WHITE) {
                ch = static_cast<char>(ch - 'A' + 'a');
            }
            out.push_back(ch);
        }
        if (empty > 0) out.push_back(static_cast<char>('0' + empty));
    }
    out += (key.turn == Color::BLACK) ? " b " : " w ";

    static constexpr PieceType HAND_ORDER[7] = {
        PieceType::ROOK, PieceType::BISHOP, PieceType::GOLD,
        PieceType::SILVER, PieceType::KNIGHT, PieceType::LANCE, PieceType::PAWN
    };
    static constexpr char HAND_CH[8] = {' ', 'P', 'L', 'N', 'S', 'G', 'B', 'R'};
    std::string h;
    for (Color c : {Color::BLACK, Color::WHITE}) {
        for (PieceType pt : HAND_ORDER) {
            uint8_t cnt = key.hand_count(c, pt);
            if (cnt == 0) continue;
            if (cnt > 1) h += std::to_string(cnt);
            char ch = HAND_CH[static_cast<uint8_t>(pt)];
            if (c == Color::WHITE) ch = static_cast<char>(ch - 'A' + 'a');
            h.push_back(ch);
        }
    }
    out += h.empty() ? "-" : h;
    out.push_back(' ');
    out += std::to_string(move_number);
    return out;
}

MateExtractionResult MateDagExtractor::extract(const MateExtractionRequest& req) {
    MateExtractionResult out;

    if (req.kind != CertificateKind::MATE && req.kind != CertificateKind::VALUE_UPPER_BOUND) {
        out.status = ExtractionStatus::FAILED;
        out.failure_kind = VerificationFailureKind::UNSUPPORTED_PROOF_RULE;
        out.message = "Stage 2C extractor only supports MATE and VALUE_UPPER_BOUND";
        return out;
    }

    CertificateHeader hdr;
    const bool priced = (req.price.mode != PriceMode::NONE);
    hdr.format_version = priced ? CERT_FORMAT_V2 : CERT_FORMAT_V1;
    hdr.price = req.price;
    hdr.certificate_kind = req.kind;
    hdr.ruleset = req.ruleset;
    hdr.initial_sfen = req.initial_sfen;
    hdr.initial_history_moves = req.initial_history_moves;
    hdr.attacker = req.attacker;
    hdr.bound_plies = req.bound_plies;
    hdr.claim = (req.kind == CertificateKind::MATE)
                    ? ClaimKind::FORCED_MATE
                    : ClaimKind::MATE_UPPER_BOUND;
    hdr.claim_scope = req.initial_history_moves.empty()
                          ? ClaimScope::POSITIONAL_AND_HISTORY
                          : ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY;

    auto hdr_res = validate_header_metadata(hdr, ProfileScope::KAGERO_INTERNAL);
    if (hdr_res.status != VerificationStatus::VALID) {
        out.status = ExtractionStatus::FAILED;
        out.failure_kind = hdr_res.failure_kind;
        out.message = hdr_res.message;
        return out;
    }

    const Color start_turn = ((hdr.initial_history_moves.size() % 2u) == 0u)
                                 ? hdr.attacker
                                 : opp(hdr.attacker);
    auto sfen_res = parse_sfen_checked(
        hdr.initial_sfen, hdr.ruleset, hdr.attacker, ProfileScope::KAGERO_INTERNAL, start_turn);
    if (sfen_res.status.status != VerificationStatus::VALID) {
        out.status = ExtractionStatus::FAILED;
        out.failure_kind = sfen_res.status.failure_kind;
        out.message = sfen_res.status.message;
        return out;
    }

    std::vector<ExactBoardKey> prefix_states;
    prefix_states.reserve(hdr.initial_history_moves.size() + 1);
    ExactBoardKey cur = sfen_res.key;
    prefix_states.push_back(cur);

    for (const auto& mv_str : hdr.initial_history_moves) {
        auto mv_opt = rules::parse_usi_move(mv_str);
        if (!mv_opt.has_value()) {
            out.status = ExtractionStatus::FAILED;
            out.failure_kind = VerificationFailureKind::MALFORMED_HEADER_OR_SFEN;
            out.message = "invalid USI move in initial_history_moves";
            return out;
        }
        auto legal = rules::generate_shogi_legal_moves(cur, hdr.ruleset);
        if (std::find(legal.begin(), legal.end(), *mv_opt) == legal.end()) {
            out.status = ExtractionStatus::FAILED;
            out.failure_kind = VerificationFailureKind::ILLEGAL_MOVE;
            out.message = "illegal move in initial_history_moves";
            return out;
        }
        cur = rules::apply_move(cur, *mv_opt);
        prefix_states.push_back(cur);
    }

    if (cur.turn != hdr.attacker || rules::is_in_check(cur, opp(cur.turn))) {
        out.status = ExtractionStatus::FAILED;
        out.failure_kind = VerificationFailureKind::MALFORMED_HEADER_OR_SFEN;
        out.message = "P_0 turn/check invariant violated";
        return out;
    }

    const size_t rec_start = (hdr.ruleset.history_contract == HistoryContract::CONTRACT_B) ? 0 : 1;
    std::unordered_set<ExactBoardKey, ExactBoardKeyHash> initial_rec;
    std::unordered_set<uint64_t> initial_rec_hashes;
    if (prefix_states.size() > 1) {
        for (size_t i = rec_start; i + 1 < prefix_states.size(); ++i) {
            if (!initial_rec.insert(prefix_states[i]).second) {
                out.status = ExtractionStatus::FAILED;
                out.failure_kind = VerificationFailureKind::HISTORY_REVISIT;
                out.message = "repetition inside initial_history_moves";
                return out;
            }
            initial_rec_hashes.insert(ExactBoardKeyHash{}(prefix_states[i]));
        }
    }
    const ExactBoardKey p0 = prefix_states.back();
    if (initial_rec.count(p0) > 0) {
        out.status = ExtractionStatus::FAILED;
        out.failure_kind = VerificationFailureKind::HISTORY_REVISIT;
        out.message = "P_0 repeats initial_history_moves";
        return out;
    }

    // Phase 3 pricing: with a price spec, "depth" counts cost (captures of priced interpositions
    // cost 0) instead of plies, so bounds and ub values are V_S values.
    pricing::PriceSet price_set;
    if (priced) {
        if (auto pr = pricing::PriceSet::build(req.price, hdr.ruleset, hdr.attacker,
                                               ProfileScope::KAGERO_INTERNAL, price_set);
            pr.status != VerificationStatus::VALID) {
            out.status = ExtractionStatus::FAILED;
            out.failure_kind = pr.failure_kind;
            out.message = pr.message;
            return out;
        }
    }
    struct PriceCtx {
        bool has = false;
        ExactBoardKey parent{};
        rules::UsiMove a{};
    };
    // A context matters only when some capture of `a` at `child` is priced 0; otherwise it is
    // dropped so that the node can be shared with plain predecessors.
    auto make_ctx = [&](const ExactBoardKey& parent, const rules::UsiMove& a,
                        const ExactBoardKey& child) -> PriceCtx {
        if (!priced || !pricing::is_interposition(parent, a, hdr.ruleset)) return {};
        for (const auto& c : rules::generate_legal_checks(child, hdr.ruleset)) {
            if (pricing::captures_interposition(a, c) && price_set.contains(pricing::PairKey{parent, a, c})) {
                return {true, parent, a};
            }
        }
        return {};
    };
    auto move_cost = [&](const PriceCtx& ctx, const rules::UsiMove& m) -> uint32_t {
        if (!ctx.has || !pricing::captures_interposition(ctx.a, m)) return 1u;
        return price_set.contains(pricing::PairKey{ctx.parent, ctx.a, m}) ? 0u : 1u;
    };
    std::optional<rules::UsiMove> root_move;
    if (req.root_move.has_value()) {
        root_move = rules::parse_usi_move(*req.root_move);
        if (!root_move.has_value()) {
            out.status = ExtractionStatus::FAILED;
            out.failure_kind = VerificationFailureKind::ILLEGAL_MOVE;
            out.message = "malformed root_move";
            return out;
        }
    }
    PriceCtx root_ctx;
    if (priced && prefix_states.size() >= 2) {
        auto last = rules::parse_usi_move(hdr.initial_history_moves.back());
        root_ctx = make_ctx(prefix_states[prefix_states.size() - 2], *last, p0);
    }

    uint32_t max_allowed_depth = req.budget.max_depth;
    if (req.kind == CertificateKind::VALUE_UPPER_BOUND && hdr.bound_plies.has_value()) {
        max_allowed_depth = std::min(max_allowed_depth, *hdr.bound_plies);
    }

    const auto t0 = std::chrono::steady_clock::now();
    const bool has_deadline = (req.budget.force_deadline_expired || req.budget.max_time_ms > 0.0);
    const auto deadline = req.budget.force_deadline_expired
                              ? (t0 - std::chrono::seconds(1))
                              : (t0 + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                                          std::chrono::duration<double, std::milli>(req.budget.max_time_ms)));

    static constexpr size_t REACH_HASH_CAP = 512;
    struct MemoVal {
        NodeId id = 0;
        uint32_t ub_plies = 0;
    };

    std::vector<DagNode> raw_nodes;
    std::vector<std::vector<uint64_t>> reach_hashes;
    std::vector<uint8_t> reach_overflow;
    struct MemoKey {
        ExactBoardKey state;
        bool has = false;
        ExactBoardKey parent{};
        rules::UsiMove a{};
        bool operator==(const MemoKey&) const = default;
    };
    struct MemoKeyHash {
        size_t operator()(const MemoKey& k) const noexcept {
            size_t h = ExactBoardKeyHash{}(k.state);
            if (k.has) {
                h ^= ExactBoardKeyHash{}(k.parent) + 0x9E3779B97F4A7C15ULL + (h << 6) + (h >> 2);
                h ^= (static_cast<size_t>(k.a.to_sq) << 8 | k.a.from_sq) + (h << 6) + (h >> 2);
            }
            return h;
        }
    };
    auto memo_key = [](const ExactBoardKey& st, const PriceCtx& ctx) {
        return ctx.has ? MemoKey{st, true, ctx.parent, ctx.a} : MemoKey{st, false, {}, {}};
    };
    std::unordered_map<MemoKey, MemoVal, MemoKeyHash> memo;
    std::vector<ExactBoardKey> active;
    std::vector<uint64_t> active_hashes;

    uint64_t visits = 0;
    uint64_t raw_edges = 0;
    bool aborted = false;
    VerificationFailureKind abort_kind = VerificationFailureKind::NONE;
    std::string abort_msg;
    bool used_fallback = false;

    auto check_budget = [&]() -> bool {
        if (aborted) return false;
        if (req.budget.external_stop && req.budget.external_stop->load(std::memory_order_relaxed)) {
            aborted = true;
            abort_kind = VerificationFailureKind::VERIFY_EXTERNAL_STOP;
            abort_msg = "external stop requested during extraction";
            return false;
        }
        if (req.budget.force_deadline_expired) {
            aborted = true;
            abort_kind = VerificationFailureKind::VERIFY_TIME_LIMIT;
            abort_msg = "deadline expired during extraction";
            return false;
        }
        if (has_deadline && (visits & 255u) == 0) {
            if (std::chrono::steady_clock::now() >= deadline) {
                aborted = true;
                abort_kind = VerificationFailureKind::VERIFY_TIME_LIMIT;
                abort_msg = "time limit exceeded during extraction";
                return false;
            }
        }
        if (raw_nodes.size() >= req.budget.max_nodes) {
            aborted = true;
            abort_kind = VerificationFailureKind::VERIFY_NODE_LIMIT;
            abort_msg = "node limit exceeded during extraction";
            return false;
        }
        if (raw_edges >= req.budget.max_edges) {
            aborted = true;
            abort_kind = VerificationFailureKind::VERIFY_NODE_LIMIT;
            abort_msg = "edge limit exceeded during extraction";
            return false;
        }
        return true;
    };

    struct DfsRes {
        bool ok = false;
        NodeId id = 0;
        uint32_t ub_plies = 0;
    };

    auto alloc_node = [&](DagNodeKind kind, std::vector<DagEdge> edges,
                          std::vector<uint64_t> rhashes, bool rover) -> NodeId {
        NodeId id = static_cast<NodeId>(raw_nodes.size());
        raw_edges += edges.size();
        DagNode n;
        n.id = id;
        n.kind = kind;
        n.path_dependent = false;
        n.edges = std::move(edges);
        n.is_known_kind = true;
        raw_nodes.push_back(std::move(n));
        reach_hashes.push_back(std::move(rhashes));
        reach_overflow.push_back(rover ? 1 : 0);
        return id;
    };

    auto merge_reach = [&](uint64_t self_hash, const std::vector<NodeId>& child_ids,
                           std::vector<uint64_t>& out_hashes, bool& out_over) {
        out_hashes.clear();
        out_over = false;
        out_hashes.push_back(self_hash);
        for (NodeId cid : child_ids) {
            if (reach_overflow[cid]) {
                out_over = true;
                out_hashes.clear();
                return;
            }
            const auto& ch = reach_hashes[cid];
            if (out_hashes.size() + ch.size() > REACH_HASH_CAP) {
                out_over = true;
                out_hashes.clear();
                return;
            }
            out_hashes.insert(out_hashes.end(), ch.begin(), ch.end());
        }
        std::sort(out_hashes.begin(), out_hashes.end());
        out_hashes.erase(std::unique(out_hashes.begin(), out_hashes.end()), out_hashes.end());
    };

    auto can_share_memo = [&](NodeId cid) -> bool {
        if (reach_overflow[cid]) return false;
        const auto& rh = reach_hashes[cid];
        for (uint64_t ah : active_hashes) {
            if (std::binary_search(rh.begin(), rh.end(), ah)) {
                return false;
            }
        }
        for (uint64_t ih : initial_rec_hashes) {
            if (std::binary_search(rh.begin(), rh.end(), ih)) {
                return false;
            }
        }
        return true;
    };

    std::function<DfsRes(const ExactBoardKey&, uint32_t, const PriceCtx&)> dfs =
        [&](const ExactBoardKey& state, uint32_t depth, const PriceCtx& ctx) -> DfsRes {
        ++visits;
        if (!check_budget()) return {};
        if (depth > max_allowed_depth) return {};

        if (initial_rec.count(state) > 0) return {};
        for (const auto& a : active) {
            if (a == state) return {};
        }

        const MemoKey mkey = memo_key(state, ctx);
        if (auto mit = memo.find(mkey); mit != memo.end()) {
            const MemoVal& mv = mit->second;
            if (mv.ub_plies <= max_allowed_depth && depth <= max_allowed_depth - mv.ub_plies && can_share_memo(mv.id)) {
                return {true, mv.id, mv.ub_plies};
            }
        }

        const uint64_t shash = ExactBoardKeyHash{}(state);
        active.push_back(state);
        active_hashes.push_back(shash);

        auto pop_active = [&]() {
            active.pop_back();
            active_hashes.pop_back();
        };

        if (state.turn == hdr.attacker) {
            // Unpriced: every check costs 1. Priced: a 0-cost capture may still fit.
            if (!priced && depth >= max_allowed_depth) {
                pop_active();
                return {};
            }
            auto checks = rules::generate_legal_checks(state, hdr.ruleset);
            if (root_move.has_value() && active.size() == 1) {
                const bool legal = std::find(checks.begin(), checks.end(), *root_move) != checks.end();
                checks.clear();
                if (legal) checks.push_back(*root_move);
            }
            if (checks.empty()) {
                pop_active();
                return {};
            }

            std::vector<rules::UsiMove> ordered;
            ordered.reserve(checks.size());
            std::vector<uint8_t> used(checks.size(), 0);

            if (req.hint_fn) {
                int rem = static_cast<int>(max_allowed_depth - depth);
                auto hints = req.hint_fn(state, rem);
                for (const auto& hu : hints) {
                    auto hm = rules::parse_usi_move(hu);
                    if (!hm.has_value()) continue;
                    for (size_t i = 0; i < checks.size(); ++i) {
                        if (!used[i] && checks[i] == *hm) {
                            ordered.push_back(checks[i]);
                            used[i] = 1;
                            break;
                        }
                    }
                }
            }

            const size_t hinted_count = ordered.size();
            const bool allow_fallback = !req.strict_hint_only &&
                                        (req.allow_unhinted_fallback || !req.hint_fn);
            if (allow_fallback) {
                for (size_t i = 0; i < checks.size(); ++i) {
                    if (used[i]) continue;
                    ExactBoardKey child = rules::apply_move(state, checks[i]);
                    if (rules::generate_legal_evasions(child, hdr.ruleset).empty()) {
                        ordered.push_back(checks[i]);
                        used[i] = 1;
                    }
                }
                for (size_t i = 0; i < checks.size(); ++i) {
                    if (!used[i]) ordered.push_back(checks[i]);
                }
            }

            if (priced) {
                std::stable_partition(ordered.begin(), ordered.end(),
                                      [&](const rules::UsiMove& m) { return move_cost(ctx, m) == 0u; });
            }

            for (size_t idx = 0; idx < ordered.size(); ++idx) {
                if (aborted) break;
                const auto& m = ordered[idx];
                const uint32_t w = move_cost(ctx, m);
                if (depth + w > max_allowed_depth) continue;
                if (req.hint_fn && idx >= hinted_count) {
                    used_fallback = true;
                }
                ExactBoardKey child = rules::apply_move(state, m);
                DfsRes sub = dfs(child, depth + w, PriceCtx{});
                if (sub.ok) {
                    std::vector<uint64_t> rh;
                    bool rover = false;
                    merge_reach(shash, {sub.id}, rh, rover);
                    std::vector<DagEdge> edges;
                    edges.push_back({rules::format_usi_move(m), sub.id});
                    NodeId my_id = alloc_node(DagNodeKind::ATTACK_OR, std::move(edges),
                                              std::move(rh), rover);
                    uint32_t my_ub = sub.ub_plies + w;
                    if (!rover) {
                        memo[mkey] = {my_id, my_ub};
                    }
                    pop_active();
                    return {true, my_id, my_ub};
                }
            }
            pop_active();
            return {};
        } else {
            if (!rules::is_in_check(state, opp(hdr.attacker))) {
                pop_active();
                return {};
            }
            auto evasions = rules::generate_legal_evasions(state, hdr.ruleset);
            if (evasions.empty()) {
                std::vector<uint64_t> rh = {shash};
                NodeId my_id = alloc_node(DagNodeKind::MATED, {}, std::move(rh), false);
                memo[mkey] = {my_id, 0u};
                pop_active();
                return {true, my_id, 0u};
            }
            if (depth >= max_allowed_depth) {
                pop_active();
                return {};
            }

            std::vector<DagEdge> edges;
            edges.reserve(evasions.size());
            std::vector<NodeId> child_ids;
            child_ids.reserve(evasions.size());
            uint32_t max_child_ub = 0;

            for (const auto& m : evasions) {
                if (aborted) {
                    pop_active();
                    return {};
                }
                ExactBoardKey child = rules::apply_move(state, m);
                DfsRes sub = dfs(child, depth + 1, make_ctx(state, m, child));
                if (!sub.ok) {
                    pop_active();
                    return {};
                }
                edges.push_back({rules::format_usi_move(m), sub.id});
                child_ids.push_back(sub.id);
                if (sub.ub_plies > max_child_ub) max_child_ub = sub.ub_plies;
            }

            std::vector<uint64_t> rh;
            bool rover = false;
            merge_reach(shash, child_ids, rh, rover);
            NodeId my_id = alloc_node(DagNodeKind::DEFEND_AND, std::move(edges),
                                      std::move(rh), rover);
            uint32_t my_ub = max_child_ub + 1u;
            if (!rover) {
                memo[mkey] = {my_id, my_ub};
            }
            pop_active();
            return {true, my_id, my_ub};
        }
    };

    DfsRes root_res = dfs(p0, 0, root_ctx);
    if (!root_res.ok) {
        out.status = aborted ? ExtractionStatus::BUDGET_EXHAUSTED : ExtractionStatus::FAILED;
        out.failure_kind = aborted ? abort_kind : VerificationFailureKind::VERIFY_NODE_LIMIT;
        out.message = aborted ? abort_msg
                              : "failed to reconstruct exact-state acyclic mate DAG (e.g. hand_ge cut dependency or cycle)";
        out.used_unhinted_fallback = used_fallback;
        return out;
    }

    // Compact reachable nodes from root_res.id so there are zero UNREACHABLE_NODEs
    std::vector<int32_t> remap(raw_nodes.size(), -1);
    std::vector<NodeId> bfs;
    bfs.push_back(root_res.id);
    remap[root_res.id] = 0;
    for (size_t qi = 0; qi < bfs.size(); ++qi) {
        const DagNode& n = raw_nodes[bfs[qi]];
        for (const auto& e : n.edges) {
            if (remap[e.child] < 0) {
                remap[e.child] = static_cast<int32_t>(bfs.size());
                bfs.push_back(e.child);
            }
        }
    }

    ProofCertificate cert;
    cert.header = std::move(hdr);
    cert.dag.root = 0;
    cert.dag.nodes.resize(bfs.size());
    uint64_t final_edges = 0;
    for (size_t i = 0; i < bfs.size(); ++i) {
        DagNode n = raw_nodes[bfs[i]];
        n.id = static_cast<NodeId>(i);
        for (auto& e : n.edges) {
            e.child = static_cast<NodeId>(remap[e.child]);
        }
        final_edges += n.edges.size();
        cert.dag.nodes[i] = std::move(n);
    }

    if (priced) {
        if (auto ar = pricing::assign_edge_costs(cert); ar.status != VerificationStatus::VALID) {
            out.status = ExtractionStatus::FAILED;
            out.failure_kind = ar.failure_kind;
            out.message = "price assignment failed: " + ar.message;
            return out;
        }
    }

    out.status = ExtractionStatus::EXTRACTED;
    out.failure_kind = VerificationFailureKind::NONE;
    out.cert = std::move(cert);
    out.nodes_built = bfs.size();
    out.edges_built = final_edges;
    out.max_plies_proven = root_res.ub_plies;
    out.used_unhinted_fallback = used_fallback;
    return out;
}

std::optional<std::string> ProofStore::certificate_to_json(const ProofCertificate& cert) {
    if (cert.header.ruleset.king_mode != KingMode::SINGLE_KING &&
        cert.header.ruleset.king_mode != KingMode::DUAL_KING) {
        return std::nullopt;
    }
    if (cert.header.ruleset.defender_hand_mode != DefenderHandMode::REMAINING) {
        return std::nullopt;
    }
    if (cert.header.ruleset.history_contract != HistoryContract::CONTRACT_A &&
        cert.header.ruleset.history_contract != HistoryContract::CONTRACT_B) {
        return std::nullopt;
    }
    if (cert.header.ruleset.mudaai_mode != MudaaiMode::NONE_BASE_MODEL) {
        return std::nullopt;
    }
    if (cert.header.ruleset.uchifuzume != UchifuzumeMode::FORBIDDEN) {
        return std::nullopt;
    }
    if (cert.header.attacker != Color::BLACK && cert.header.attacker != Color::WHITE) {
        return std::nullopt;
    }
    switch (cert.header.certificate_kind) {
        case CertificateKind::MATE:
        case CertificateKind::NO_MATE:
        case CertificateKind::VALUE_UPPER_BOUND:
        case CertificateKind::VALUE_LOWER_BOUND:
            break;
        default:
            return std::nullopt;
    }
    switch (cert.header.claim) {
        case ClaimKind::FORCED_MATE:
        case ClaimKind::UNBOUNDED_NO_MATE:
        case ClaimKind::MATE_UPPER_BOUND:
        case ClaimKind::MATE_LOWER_BOUND:
            break;
        default:
            return std::nullopt;
    }
    switch (cert.header.claim_scope) {
        case ClaimScope::POSITIONAL_AND_HISTORY:
        case ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY:
            break;
        default:
            return std::nullopt;
    }
    for (const auto& n : cert.dag.nodes) {
        switch (n.kind) {
            case DagNodeKind::MATED:
            case DagNodeKind::ATTACK_OR:
            case DagNodeKind::DEFEND_AND:
            case DagNodeKind::NO_CHECKS:
            case DagNodeKind::REPETITION:
            case DagNodeKind::BOUND_EXHAUSTED:
            case DagNodeKind::ATTACK_ALL:
            case DagNodeKind::DEFEND_CHOICE:
                break;
            default:
                return std::nullopt;
        }
    }

    std::string out;
    out.reserve(512 + cert.dag.nodes.size() * 64);
    out += "{\n";
    out += "  \"format_version\": " + json_escape(cert.header.format_version) + ",\n";
    out += "  \"certificate_kind\": " + json_escape(cert_kind_str(cert.header.certificate_kind)) + ",\n";
    out += "  \"ruleset\": {\n";
    out += "    \"king_mode\": " + json_escape(cert.header.ruleset.king_mode == KingMode::DUAL_KING ? "dual_king" : "single_king") + ",\n";
    out += "    \"defender_hand_mode\": \"remaining\",\n";
    out += "    \"history_contract\": " + json_escape(cert.header.ruleset.history_contract == HistoryContract::CONTRACT_A ? "contract_a" : "contract_b") + ",\n";
    out += "    \"mudaai_mode\": \"none_base_model\",\n";
    out += "    \"uchifuzume\": \"forbidden\"\n";
    out += "  },\n";
    out += "  \"initial_sfen\": " + json_escape(cert.header.initial_sfen) + ",\n";
    out += "  \"initial_history_moves\": [";
    for (size_t i = 0; i < cert.header.initial_history_moves.size(); ++i) {
        if (i > 0) out += ", ";
        out += json_escape(cert.header.initial_history_moves[i]);
    }
    out += "],\n";
    out += "  \"attacker\": " + json_escape(cert.header.attacker == Color::BLACK ? "black" : "white") + ",\n";
    if (cert.header.bound_plies.has_value()) {
        out += "  \"bound_plies\": " + std::to_string(*cert.header.bound_plies) + ",\n";
    } else {
        out += "  \"bound_plies\": null,\n";
    }
    out += "  \"claim\": " + json_escape(claim_str(cert.header.claim)) + ",\n";
    out += "  \"claim_scope\": " + json_escape(claim_scope_str(cert.header.claim_scope)) + ",\n";
    const bool is_v2 = (cert.header.format_version == CERT_FORMAT_V2);
    if (is_v2 != (cert.header.price.mode != PriceMode::NONE)) return std::nullopt;
    if (is_v2 && cert.header.root_move.has_value()) {
        out += "  \"root_move\": " + json_escape(*cert.header.root_move) + ",\n";
    }
    if (is_v2) {
        out += "  \"price\": {\"mode\": ";
        out += json_escape(cert.header.price.mode == PriceMode::ZERO_SET ? "zero_set" : "one_set");
        out += ", \"pairs\": [";
        for (size_t i = 0; i < cert.header.price.pairs.size(); ++i) {
            const auto& pp = cert.header.price.pairs[i];
            if (i > 0) out += ", ";
            out += "{\"parent_sfen\": " + json_escape(pp.parent_sfen) +
                   ", \"interposition\": " + json_escape(pp.interposition) +
                   ", \"capture\": " + json_escape(pp.capture) + "}";
        }
        out += "]},\n";
    }
    out += "  \"dag\": {\n";
    out += "    \"root\": " + std::to_string(cert.dag.root) + ",\n";
    out += "    \"nodes\": [\n";
    for (size_t i = 0; i < cert.dag.nodes.size(); ++i) {
        const auto& n = cert.dag.nodes[i];
        out += "      {\"id\": " + std::to_string(n.id) +
               ", \"kind\": " + json_escape(node_kind_str(n.kind)) +
               ", \"path_dependent\": " + (n.path_dependent ? "true" : "false") +
               ", \"edges\": [";
        for (size_t j = 0; j < n.edges.size(); ++j) {
            if (j > 0) out += ", ";
            out += "{\"move\": " + json_escape(n.edges[j].move) +
                   ", \"child\": " + std::to_string(n.edges[j].child);
            if (is_v2) out += ", \"cost\": " + std::to_string(static_cast<unsigned>(n.edges[j].cost));
            out += "}";
        }
        out += "]}";
        if (i + 1 < cert.dag.nodes.size()) out += ",";
        out += "\n";
    }
    out += "    ]\n";
    out += "  }\n";
    out += "}\n";
    return out;
}

ProofSaveResult ProofStore::save_json_atomic(
    const std::string& path,
    const std::string& json_text,
    bool simulate_failure) {
    if (simulate_failure) {
        return {false, "simulated proof store write failure", 0};
    }
    if (path.empty()) {
        return {false, "empty proof store path", 0};
    }
    static std::atomic<uint64_t> tmp_seq{0};
    const uint64_t seq = tmp_seq.fetch_add(1, std::memory_order_relaxed);
    const std::string tmp_path = path + ".tmp." + std::to_string(static_cast<long>(::getpid())) + "." + std::to_string(seq);
    int fd = ::open(tmp_path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd < 0) {
        return {false, std::string("open failed: ") + std::strerror(errno), 0};
    }
    size_t written = 0;
    while (written < json_text.size()) {
        ssize_t n = ::write(fd, json_text.data() + written, json_text.size() - written);
        if (n < 0) {
            if (errno == EINTR) continue;
            int err = errno;
            ::close(fd);
            ::unlink(tmp_path.c_str());
            return {false, std::string("write failed: ") + std::strerror(err), 0};
        }
        written += static_cast<size_t>(n);
    }
    if (::close(fd) != 0) {
        int err = errno;
        ::unlink(tmp_path.c_str());
        return {false, std::string("close failed: ") + std::strerror(err), 0};
    }
    if (::rename(tmp_path.c_str(), path.c_str()) != 0) {
        int err = errno;
        ::unlink(tmp_path.c_str());
        return {false, std::string("rename failed: ") + std::strerror(err), 0};
    }
    return {true, {}, written};
}

} // namespace kagero::proof
