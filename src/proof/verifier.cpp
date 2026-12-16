#include "verifier.hpp"

#include <algorithm>
#include <chrono>
#include <unordered_map>
#include <unordered_set>

namespace kagero::proof {
namespace rules {

namespace {

constexpr int DX[8] = {0, 1, 1, 1, 0, -1, -1, -1};
constexpr int DY[8] = {-1, -1, 0, 1, 1, 1, 0, -1};

// Bit d corresponds to direction (DX[d], DY[d]) from piece to target square:
// 0:N(0,-1), 1:NE(1,-1), 2:E(1,0), 3:SE(1,1), 4:S(0,1), 5:SW(-1,1), 6:W(-1,0), 7:NW(-1,-1)
constexpr uint8_t STEP_MASK[2][15] = {
    {0x00, 0x01, 0x00, 0x00, 0xAB, 0xD7, 0x00, 0x00, 0xFF, 0xD7, 0xD7, 0xD7, 0xD7, 0x55, 0xAA},
    {0x00, 0x10, 0x00, 0x00, 0xBA, 0x7D, 0x00, 0x00, 0xFF, 0x7D, 0x7D, 0x7D, 0x7D, 0x55, 0xAA}
};
constexpr uint8_t SLIDE_MASK[2][15] = {
    {0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0xAA, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0xAA, 0x55},
    {0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0xAA, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0xAA, 0x55}
};

inline bool in_promo_zone(Color c, int y) {
    return (c == Color::BLACK) ? (y <= 2) : (y >= 6);
}

inline bool must_promote(Color c, PieceType pt, int ty) {
    if (pt == PieceType::PAWN || pt == PieceType::LANCE) {
        return (c == Color::BLACK) ? (ty == 0) : (ty == 8);
    }
    if (pt == PieceType::KNIGHT) {
        return (c == Color::BLACK) ? (ty <= 1) : (ty >= 7);
    }
    return false;
}

inline std::optional<PieceType> char_to_drop_pt(char ch) {
    switch (ch) {
        case 'P': return PieceType::PAWN;
        case 'L': return PieceType::LANCE;
        case 'N': return PieceType::KNIGHT;
        case 'S': return PieceType::SILVER;
        case 'G': return PieceType::GOLD;
        case 'B': return PieceType::BISHOP;
        case 'R': return PieceType::ROOK;
        default:  return std::nullopt;
    }
}

inline char pt_to_drop_char(PieceType pt) {
    switch (pt) {
        case PieceType::PAWN:   return 'P';
        case PieceType::LANCE:  return 'L';
        case PieceType::KNIGHT: return 'N';
        case PieceType::SILVER: return 'S';
        case PieceType::GOLD:   return 'G';
        case PieceType::BISHOP: return 'B';
        case PieceType::ROOK:   return 'R';
        default:                return '?';
    }
}

std::vector<UsiMove> generate_pseudo_legal_moves(const ExactBoardKey& k) {
    std::vector<UsiMove> out;
    const Color side = k.turn;
    const int si = static_cast<int>(side);

    // Track files with an unpromoted pawn of `side` for nifu check
    bool pawn_file[9] = {};
    for (int y = 0; y < 9; ++y) {
        for (int x = 0; x < 9; ++x) {
            Piece p = k.board[static_cast<size_t>(y * 9 + x)];
            if (p != EMPTY_PIECE && piece_color(p) == side && piece_type(p) == PieceType::PAWN) {
                pawn_file[x] = true;
            }
        }
    }

    // 1. Drops
    for (int pti = 1; pti <= 7; ++pti) {
        PieceType pt = static_cast<PieceType>(pti);
        if (k.hand_count(side, pt) == 0) continue;
        for (int y = 0; y < 9; ++y) {
            if (must_promote(side, pt, y)) continue; // dead-end drop forbidden
            for (int x = 0; x < 9; ++x) {
                if (k.board[static_cast<size_t>(y * 9 + x)] != EMPTY_PIECE) continue;
                if (pt == PieceType::PAWN && pawn_file[x]) continue; // nifu forbidden
                UsiMove m;
                m.is_drop = true;
                m.drop_pt = pt;
                m.to_sq = static_cast<uint8_t>(y * 9 + x);
                out.push_back(m);
            }
        }
    }

    // 2. Board moves
    for (int fy = 0; fy < 9; ++fy) {
        for (int fx = 0; fx < 9; ++fx) {
            Piece p = k.board[static_cast<size_t>(fy * 9 + fx)];
            if (p == EMPTY_PIECE || piece_color(p) != side) continue;
            PieceType pt = piece_type(p);
            const auto pti = static_cast<size_t>(pt);

            auto add_dest = [&](int tx, int ty) {
                UsiMove base;
                base.is_drop = false;
                base.from_sq = static_cast<uint8_t>(fy * 9 + fx);
                base.to_sq = static_cast<uint8_t>(ty * 9 + tx);
                const bool can_p = can_promote(pt) && (in_promo_zone(side, fy) || in_promo_zone(side, ty));
                if (can_p) {
                    UsiMove pm = base;
                    pm.promote = true;
                    out.push_back(pm);
                }
                if (!must_promote(side, pt, ty)) {
                    out.push_back(base);
                }
            };

            if (pt == PieceType::KNIGHT) {
                const int ty = fy + ((side == Color::BLACK) ? -2 : 2);
                if (ty >= 0 && ty < 9) {
                    for (int dx : {-1, 1}) {
                        int tx = fx + dx;
                        if (tx >= 0 && tx < 9) {
                            Piece tp = k.board[static_cast<size_t>(ty * 9 + tx)];
                            if (tp == EMPTY_PIECE || piece_color(tp) != side) {
                                add_dest(tx, ty);
                            }
                        }
                    }
                }
                continue;
            }

            const uint8_t step_m = STEP_MASK[si][pti];
            const uint8_t slide_m = SLIDE_MASK[si][pti];
            for (int d = 0; d < 8; ++d) {
                const uint8_t bit = static_cast<uint8_t>(1u << d);
                const bool can_step = (step_m & bit) != 0;
                const bool can_slide = (slide_m & bit) != 0;
                if (!can_step && !can_slide) continue;
                int tx = fx + DX[d];
                int ty = fy + DY[d];
                int dist = 1;
                while (tx >= 0 && tx < 9 && ty >= 0 && ty < 9) {
                    Piece tp = k.board[static_cast<size_t>(ty * 9 + tx)];
                    if (tp == EMPTY_PIECE) {
                        add_dest(tx, ty);
                    } else {
                        if (piece_color(tp) != side) {
                            add_dest(tx, ty);
                        }
                        break;
                    }
                    if (!can_slide) break;
                    tx += DX[d];
                    ty += DY[d];
                    ++dist;
                    (void)dist;
                }
            }
        }
    }
    return out;
}

} // namespace

std::optional<UsiMove> parse_usi_move(const std::string& s) {
    if (s.size() == 4 && s[1] == '*') {
        auto pt = char_to_drop_pt(s[0]);
        if (!pt.has_value()) return std::nullopt;
        if (s[2] < '1' || s[2] > '9' || s[3] < 'a' || s[3] > 'i') return std::nullopt;
        int tx = 9 - (s[2] - '0');
        int ty = s[3] - 'a';
        UsiMove m;
        m.is_drop = true;
        m.drop_pt = *pt;
        m.to_sq = static_cast<uint8_t>(ty * 9 + tx);
        return m;
    }
    if (s.size() == 4 || (s.size() == 5 && s[4] == '+')) {
        if (s[0] < '1' || s[0] > '9' || s[1] < 'a' || s[1] > 'i') return std::nullopt;
        if (s[2] < '1' || s[2] > '9' || s[3] < 'a' || s[3] > 'i') return std::nullopt;
        int fx = 9 - (s[0] - '0');
        int fy = s[1] - 'a';
        int tx = 9 - (s[2] - '0');
        int ty = s[3] - 'a';
        if (fx == tx && fy == ty) return std::nullopt;
        UsiMove m;
        m.is_drop = false;
        m.promote = (s.size() == 5);
        m.from_sq = static_cast<uint8_t>(fy * 9 + fx);
        m.to_sq = static_cast<uint8_t>(ty * 9 + tx);
        return m;
    }
    return std::nullopt;
}

std::string format_usi_move(const UsiMove& m) {
    int tx = m.to_sq % 9;
    int ty = m.to_sq / 9;
    char tf = static_cast<char>('0' + (9 - tx));
    char tr = static_cast<char>('a' + ty);
    if (m.is_drop) {
        return std::string{pt_to_drop_char(m.drop_pt), '*', tf, tr};
    }
    int fx = m.from_sq % 9;
    int fy = m.from_sq / 9;
    char ff = static_cast<char>('0' + (9 - fx));
    char fr = static_cast<char>('a' + fy);
    if (m.promote) return std::string{ff, fr, tf, tr, '+'};
    return std::string{ff, fr, tf, tr};
}

bool is_in_check(const ExactBoardKey& k, Color defender) {
    const Piece target_king = make_piece(defender, PieceType::KING);
    for (int y = 0; y < 9; ++y) {
        for (int x = 0; x < 9; ++x) {
            if (k.board[static_cast<size_t>(y * 9 + x)] == target_king) {
                return detail::is_square_attacked_naive(k, x, y, opp(defender));
            }
        }
    }
    return false;
}

ExactBoardKey apply_move(const ExactBoardKey& k, const UsiMove& m) {
    ExactBoardKey nk = k;
    const Color side = k.turn;
    if (m.is_drop) {
        uint8_t cnt = nk.hand_count(side, m.drop_pt);
        if (cnt > 0) nk.set_hand_count(side, m.drop_pt, static_cast<uint8_t>(cnt - 1));
        nk.board[m.to_sq] = make_piece(side, m.drop_pt);
    } else {
        Piece moving = nk.board[m.from_sq];
        Piece captured = nk.board[m.to_sq];
        nk.board[m.from_sq] = EMPTY_PIECE;
        if (captured != EMPTY_PIECE) {
            PieceType cap_pt = unpromote_pt(piece_type(captured));
            uint8_t cnt = nk.hand_count(side, cap_pt);
            nk.set_hand_count(side, cap_pt, static_cast<uint8_t>(cnt + 1));
        }
        PieceType pt = piece_type(moving);
        if (m.promote) pt = promote_pt(pt);
        nk.board[m.to_sq] = make_piece(side, pt);
    }
    nk.turn = opp(side);
    nk.normalize_unused_slots();
    return nk;
}

namespace {

std::vector<UsiMove> generate_shogi_legal_moves_impl(
    const ExactBoardKey& k, const Ruleset& r, int uchi_depth) {
    std::vector<UsiMove> out;
    const Color def = opp(k.turn);
    auto pseudo = generate_pseudo_legal_moves(k);
    out.reserve(pseudo.size());
    for (const UsiMove& m : pseudo) {
        ExactBoardKey nk = apply_move(k, m);
        if (is_in_check(nk, k.turn)) continue;
        if (uchi_depth > 0 &&
            r.uchifuzume == UchifuzumeMode::FORBIDDEN &&
            m.is_drop && m.drop_pt == PieceType::PAWN &&
            is_in_check(nk, def) &&
            generate_shogi_legal_moves_impl(nk, r, uchi_depth - 1).empty()) {
            continue; // uchifuzume forbidden (attacker and defender)
        }
        out.push_back(m);
    }
    return out;
}

} // namespace

std::vector<UsiMove> generate_shogi_legal_moves(const ExactBoardKey& k, const Ruleset& r) {
    return generate_shogi_legal_moves_impl(k, r, 4);
}

std::vector<UsiMove> generate_legal_evasions(const ExactBoardKey& k, const Ruleset& r) {
    return generate_shogi_legal_moves(k, r);
}

std::vector<UsiMove> generate_legal_checks(const ExactBoardKey& k, const Ruleset& r) {
    std::vector<UsiMove> out;
    const Color def = opp(k.turn);
    auto pseudo = generate_pseudo_legal_moves(k);
    for (const UsiMove& m : pseudo) {
        ExactBoardKey nk = apply_move(k, m);
        if (is_in_check(nk, k.turn)) continue;   // self-check illegal
        if (!is_in_check(nk, def)) continue;     // must give check
        if (r.uchifuzume == UchifuzumeMode::FORBIDDEN &&
            m.is_drop && m.drop_pt == PieceType::PAWN) {
            if (generate_legal_evasions(nk, r).empty()) {
                continue; // uchifuzume illegal
            }
        }
        out.push_back(m);
    }
    return out;
}

} // namespace rules

namespace {

struct BudgetTracker {
    const VerifyBudget& budget;
    std::chrono::steady_clock::time_point start_tp;
    uint64_t nodes_visited = 0;
    uint64_t bytes_used = 0;

    explicit BudgetTracker(const VerifyBudget& b)
        : budget(b), start_tp(std::chrono::steady_clock::now()) {}

    std::optional<VerificationResult> check_common() const {
        if (budget.external_stop && budget.external_stop->load(std::memory_order_relaxed)) {
            return VerificationResult::make_failure(
                VerificationFailureKind::VERIFY_EXTERNAL_STOP, "external_stop triggered");
        }
        if (budget.force_deadline_expired) {
            return VerificationResult::make_failure(
                VerificationFailureKind::VERIFY_TIME_LIMIT, "verification deadline expired");
        }
        if (budget.max_time_ms > 0.0) {
            auto now = std::chrono::steady_clock::now();
            double elapsed_ms = std::chrono::duration<double, std::milli>(now - start_tp).count();
            if (elapsed_ms > budget.max_time_ms) {
                return VerificationResult::make_failure(
                    VerificationFailureKind::VERIFY_TIME_LIMIT, "max_time_ms exceeded");
            }
        }
        if (nodes_visited > budget.max_verify_nodes) {
            return VerificationResult::make_failure(
                VerificationFailureKind::VERIFY_NODE_LIMIT, "max_verify_nodes exceeded");
        }
        if (bytes_used > budget.max_verify_bytes) {
            return VerificationResult::make_failure(
                VerificationFailureKind::VERIFY_MEMORY_LIMIT, "max_verify_bytes exceeded");
        }
        return std::nullopt;
    }

    std::optional<VerificationResult> charge_node(uint64_t extra_bytes = 0) {
        ++nodes_visited;
        bytes_used += extra_bytes;
        return check_common();
    }

    std::optional<VerificationResult> charge_bytes(uint64_t extra_bytes) {
        bytes_used += extra_bytes;
        return check_common();
    }
};

inline bool is_node_kind_allowed(CertificateKind ck, DagNodeKind nk) {
    switch (ck) {
        case CertificateKind::MATE:
        case CertificateKind::VALUE_UPPER_BOUND:
            return nk == DagNodeKind::MATED ||
                   nk == DagNodeKind::ATTACK_OR ||
                   nk == DagNodeKind::DEFEND_AND;
        case CertificateKind::VALUE_LOWER_BOUND:
            return nk == DagNodeKind::ATTACK_ALL ||
                   nk == DagNodeKind::DEFEND_CHOICE ||
                   nk == DagNodeKind::NO_CHECKS ||
                   nk == DagNodeKind::REPETITION ||
                   nk == DagNodeKind::BOUND_EXHAUSTED;
        case CertificateKind::NO_MATE:
            return nk == DagNodeKind::ATTACK_ALL ||
                   nk == DagNodeKind::DEFEND_CHOICE ||
                   nk == DagNodeKind::NO_CHECKS;
    }
    return false;
}

inline bool is_acyclic_certificate(CertificateKind ck) {
    return ck != CertificateKind::NO_MATE;
}

} // namespace

VerificationResult IndependentVerifier::verify(
    const ProofCertificate& cert,
    const VerifyBudget& budget,
    ProfileScope scope) {
    BudgetTracker tracker(budget);
    if (auto err = tracker.check_common()) return *err;

    // Steps 1-3: format_version -> ruleset/profile -> header metadata
    if (auto hdr_res = validate_header_metadata(cert.header, scope);
        hdr_res.status != VerificationStatus::VALID) {
        return hdr_res;
    }

    // Step 4a: Unknown node kinds -> UNKNOWN(UNSUPPORTED_PROOF_RULE)
    for (const auto& node : cert.dag.nodes) {
        if (!node.is_known_kind) {
            return VerificationResult::make_failure(
                VerificationFailureKind::UNSUPPORTED_PROOF_RULE, "unknown DAG node kind");
        }
    }

    // Step 4b: DAG non-empty, root in range, node IDs unique/in-range, edge children in range
    const size_t n_nodes = cert.dag.nodes.size();
    if (n_nodes == 0) {
        return VerificationResult::make_failure(
            VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, "DAG nodes must not be empty");
    }

    uint64_t total_edges = 0;
    for (const auto& node : cert.dag.nodes) {
        total_edges += node.edges.size();
    }
    if (auto err = tracker.charge_bytes(
            static_cast<uint64_t>(n_nodes) * sizeof(ExactBoardKey) +
            total_edges * 32ULL)) {
        return *err;
    }

    std::vector<size_t> id_to_idx(n_nodes, n_nodes);
    for (size_t i = 0; i < n_nodes; ++i) {
        NodeId id = cert.dag.nodes[i].id;
        if (id >= n_nodes) {
            return VerificationResult::make_failure(
                VerificationFailureKind::NODE_ID_OUT_OF_RANGE, "node id out of range");
        }
        if (id_to_idx[id] != n_nodes) {
            return VerificationResult::make_failure(
                VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, "duplicate node id");
        }
        id_to_idx[id] = i;
    }
    if (cert.dag.root >= n_nodes) {
        return VerificationResult::make_failure(
            VerificationFailureKind::NODE_ID_OUT_OF_RANGE, "root NodeId out of range");
    }
    const size_t root_idx = id_to_idx[cert.dag.root];

    for (const auto& node : cert.dag.nodes) {
        for (const auto& edge : node.edges) {
            if (edge.child >= n_nodes) {
                return VerificationResult::make_failure(
                    VerificationFailureKind::NODE_ID_OUT_OF_RANGE, "edge child NodeId out of range");
            }
        }
    }

    // Step 4c: Parse initial_sfen & replay initial_history_moves (5 conditions)
    const auto& hist_moves = cert.header.initial_history_moves;
    const Color start_turn = ((hist_moves.size() % 2u) == 0u)
                                 ? cert.header.attacker
                                 : opp(cert.header.attacker);
    auto sfen_res = parse_sfen_checked(
        cert.header.initial_sfen, cert.header.ruleset, cert.header.attacker, scope, start_turn);
    if (sfen_res.status.status != VerificationStatus::VALID) {
        return sfen_res.status;
    }

    std::vector<ExactBoardKey> prefix_states;
    prefix_states.reserve(hist_moves.size() + 1);
    ExactBoardKey cur = sfen_res.key;
    prefix_states.push_back(cur);

    for (size_t hi = 0; hi < hist_moves.size(); ++hi) {
        if (auto err = tracker.check_common()) return *err;
        auto mv_opt = rules::parse_usi_move(hist_moves[hi]);
        if (!mv_opt.has_value()) {
            return VerificationResult::make_failure(
                VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, "invalid USI move in initial_history_moves");
        }
        auto legal = rules::generate_shogi_legal_moves(cur, cert.header.ruleset);
        if (std::find(legal.begin(), legal.end(), *mv_opt) == legal.end()) {
            return VerificationResult::make_failure(
                VerificationFailureKind::ILLEGAL_MOVE, "illegal move in initial_history_moves");
        }
        // Condition 3: prefix states Q_0 .. Q_{r-1} must be non-terminal (legal_shogi != empty)
        cur = rules::apply_move(cur, *mv_opt);
        prefix_states.push_back(cur);
    }

    // Condition 2: P_0 = Q_r must have turn == attacker and non-mover not in check
    if (cur.turn != cert.header.attacker || rules::is_in_check(cur, opp(cur.turn))) {
        return VerificationResult::make_failure(
            VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, "P_0 invalid turn or non-mover in check");
    }

    // Condition 3 (explicit check for Q_{r-1} / Q_0..Q_{r-1} non-terminal)
    for (size_t i = 0; i + 1 < prefix_states.size(); ++i) {
        if (rules::generate_shogi_legal_moves(prefix_states[i], cert.header.ruleset).empty()) {
            return VerificationResult::make_failure(
                VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, "terminal state inside initial_history_moves prefix");
        }
    }

    // Condition 4 & 5: prefix repetition under history_contract
    const HistoryContract hc = cert.header.ruleset.history_contract;
    const size_t rec_start = (hc == HistoryContract::CONTRACT_B) ? 0 : 1;
    std::unordered_set<ExactBoardKey, ExactBoardKeyHash> initial_rec;
    if (prefix_states.size() > 1) {
        for (size_t i = rec_start; i + 1 < prefix_states.size(); ++i) {
            if (!initial_rec.insert(prefix_states[i]).second) {
                return VerificationResult::make_failure(
                    VerificationFailureKind::HISTORY_REVISIT, "repetition already occurred inside initial_history_moves");
            }
        }
        // Also check real-shogi 4-fold repetition inside prefix (including Q_0)
        std::unordered_map<ExactBoardKey, int, ExactBoardKeyHash> freq;
        for (size_t i = 0; i + 1 < prefix_states.size(); ++i) {
            if (++freq[prefix_states[i]] >= 4) {
                return VerificationResult::make_failure(
                    VerificationFailureKind::HISTORY_REVISIT, "4-fold repetition inside initial_history_moves");
            }
        }
    }

    const ExactBoardKey& p0 = prefix_states.back();
    if (initial_rec.count(p0) > 0) {
        if (cert.header.certificate_kind != CertificateKind::VALUE_LOWER_BOUND ||
            cert.dag.nodes[root_idx].kind != DagNodeKind::REPETITION) {
            return VerificationResult::make_failure(
                VerificationFailureKind::HISTORY_REVISIT, "P_0 repeats initial_history_moves prefix");
        }
    }

    // Step 4d: Check allowed node kinds, iterative DFS reachability, STATE_MISMATCH, and cycles
    for (const auto& node : cert.dag.nodes) {
        if (!is_node_kind_allowed(cert.header.certificate_kind, node.kind)) {
            return VerificationResult::make_failure(
                VerificationFailureKind::FORBIDDEN_NODE_KIND, "node kind forbidden for certificate_kind");
        }
    }

    std::vector<uint8_t> color(n_nodes, 0); // 0=unvisited, 1=visiting, 2=visited
    std::vector<ExactBoardKey> node_state(n_nodes);
    std::vector<uint32_t> in_degree(n_nodes, 0);
    std::vector<size_t> topo_postorder;
    topo_postorder.reserve(n_nodes);

    struct Frame {
        size_t idx;
        size_t edge_pos;
    };
    std::vector<Frame> stack;
    stack.push_back({root_idx, 0});
    node_state[root_idx] = p0;
    color[root_idx] = 1;
    if (auto err = tracker.charge_node(sizeof(Frame))) return *err;

    while (!stack.empty()) {
        Frame& top = stack.back();
        const DagNode& u = cert.dag.nodes[top.idx];
        if (top.edge_pos < u.edges.size()) {
            const DagEdge& e = u.edges[top.edge_pos++];
            auto mv_opt = rules::parse_usi_move(e.move);
            if (!mv_opt.has_value()) {
                return VerificationResult::make_failure(
                    VerificationFailureKind::ILLEGAL_MOVE, "malformed USI move in DAG edge");
            }
            ExactBoardKey expected_child = rules::apply_move(node_state[top.idx], *mv_opt);
            const size_t v_idx = id_to_idx[e.child];
            ++in_degree[v_idx];

            if (color[v_idx] == 0) {
                node_state[v_idx] = expected_child;
                color[v_idx] = 1;
                stack.push_back({v_idx, 0});
                if (auto err = tracker.charge_node(sizeof(Frame))) return *err;
            } else {
                if (node_state[v_idx] != expected_child) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::STATE_MISMATCH, "inconsistent ExactBoardKey across incoming edges");
                }
                if (color[v_idx] == 1 && is_acyclic_certificate(cert.header.certificate_kind)) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::CYCLE_DETECTED, "cycle detected in acyclic certificate");
                }
            }
        } else {
            color[top.idx] = 2;
            topo_postorder.push_back(top.idx);
            stack.pop_back();
        }
    }

    // Step 4e: Verify legal moves, terminals, and branch completeness for every reachable node
    const Color atk = cert.header.attacker;
    const Color def = opp(atk);
    for (size_t i = 0; i < n_nodes; ++i) {
        if (color[i] != 2) continue;
        if (auto err = tracker.charge_node()) return *err;
        const DagNode& u = cert.dag.nodes[i];
        const ExactBoardKey& st = node_state[i];

        switch (u.kind) {
            case DagNodeKind::MATED: {
                if (!u.edges.empty()) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH, "MATED must have 0 edges");
                }
                if (st.turn != def || !rules::is_in_check(st, def) ||
                    !rules::generate_legal_evasions(st, cert.header.ruleset).empty()) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::INVALID_TERMINAL, "position is not MATED");
                }
                break;
            }
            case DagNodeKind::ATTACK_OR: {
                if (u.edges.empty()) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::MISSING_BRANCH, "ATTACK_OR must have 1 edge");
                }
                if (u.edges.size() > 1) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH, "ATTACK_OR must have exactly 1 edge");
                }
                if (st.turn != atk) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::ILLEGAL_MOVE, "ATTACK_OR requires attacker turn");
                }
                auto mv_opt = rules::parse_usi_move(u.edges[0].move);
                auto legal = rules::generate_legal_checks(st, cert.header.ruleset);
                if (!mv_opt.has_value() || std::find(legal.begin(), legal.end(), *mv_opt) == legal.end()) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::ILLEGAL_MOVE, "ATTACK_OR move is not a legal check");
                }
                break;
            }
            case DagNodeKind::DEFEND_AND: {
                if (st.turn != def || !rules::is_in_check(st, def)) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::INVALID_TERMINAL, "DEFEND_AND requires defender in check");
                }
                auto legal = rules::generate_legal_evasions(st, cert.header.ruleset);
                if (legal.empty()) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::INVALID_TERMINAL, "DEFEND_AND on MATED position");
                }
                std::unordered_set<std::string> seen;
                seen.reserve(u.edges.size());
                for (const auto& e : u.edges) {
                    auto mv_opt = rules::parse_usi_move(e.move);
                    if (!mv_opt.has_value() || std::find(legal.begin(), legal.end(), *mv_opt) == legal.end()) {
                        return VerificationResult::make_failure(
                            VerificationFailureKind::ILLEGAL_MOVE, "illegal evasion in DEFEND_AND");
                    }
                    std::string canon = rules::format_usi_move(*mv_opt);
                    if (!seen.insert(canon).second) {
                        return VerificationResult::make_failure(
                            VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH, "duplicate evasion in DEFEND_AND");
                    }
                }
                if (seen.size() != legal.size()) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::MISSING_BRANCH, "missing legal evasion in DEFEND_AND");
                }
                break;
            }
            case DagNodeKind::NO_CHECKS: {
                if (!u.edges.empty()) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH, "NO_CHECKS must have 0 edges");
                }
                if (st.turn != atk || !rules::generate_legal_checks(st, cert.header.ruleset).empty()) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::INVALID_TERMINAL, "position still has legal checks");
                }
                break;
            }
            case DagNodeKind::BOUND_EXHAUSTED: {
                if (!u.edges.empty()) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH, "BOUND_EXHAUSTED must have 0 edges");
                }
                if (st.turn != atk) {
                    if (!rules::is_in_check(st, def) ||
                        rules::generate_legal_evasions(st, cert.header.ruleset).empty()) {
                        return VerificationResult::make_failure(
                            VerificationFailureKind::INVALID_TERMINAL, "BOUND_EXHAUSTED on MATED/non-check position");
                    }
                }
                break;
            }
            case DagNodeKind::REPETITION: {
                if (!u.edges.empty()) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH, "REPETITION must have 0 edges");
                }
                break;
            }
            case DagNodeKind::ATTACK_ALL: {
                // Check edges.empty() FIRST to prevent vacuous truth (ADV-03D)
                if (u.edges.empty()) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::MISSING_BRANCH, "ATTACK_ALL must have >= 1 edge");
                }
                if (st.turn != atk) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::ILLEGAL_MOVE, "ATTACK_ALL requires attacker turn");
                }
                auto legal = rules::generate_legal_checks(st, cert.header.ruleset);
                if (legal.empty()) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::INVALID_TERMINAL, "ATTACK_ALL on NO_CHECKS position");
                }
                std::unordered_set<std::string> seen;
                seen.reserve(u.edges.size());
                for (const auto& e : u.edges) {
                    auto mv_opt = rules::parse_usi_move(e.move);
                    if (!mv_opt.has_value() || std::find(legal.begin(), legal.end(), *mv_opt) == legal.end()) {
                        return VerificationResult::make_failure(
                            VerificationFailureKind::ILLEGAL_MOVE, "illegal check in ATTACK_ALL");
                    }
                    std::string canon = rules::format_usi_move(*mv_opt);
                    if (!seen.insert(canon).second) {
                        return VerificationResult::make_failure(
                            VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH, "duplicate check in ATTACK_ALL");
                    }
                }
                if (seen.size() != legal.size()) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::MISSING_BRANCH, "missing legal check in ATTACK_ALL");
                }
                break;
            }
            case DagNodeKind::DEFEND_CHOICE: {
                if (u.edges.empty()) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::MISSING_BRANCH, "DEFEND_CHOICE must have 1 edge");
                }
                if (u.edges.size() > 1) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH, "DEFEND_CHOICE must have exactly 1 edge");
                }
                if (st.turn != def || !rules::is_in_check(st, def)) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::INVALID_TERMINAL, "DEFEND_CHOICE requires defender in check");
                }
                auto mv_opt = rules::parse_usi_move(u.edges[0].move);
                auto legal = rules::generate_legal_evasions(st, cert.header.ruleset);
                if (!mv_opt.has_value() || std::find(legal.begin(), legal.end(), *mv_opt) == legal.end()) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::ILLEGAL_MOVE, "DEFEND_CHOICE move is not a legal evasion");
                }
                break;
            }
        }
    }

    for (size_t i = 0; i < n_nodes; ++i) {
        if (color[i] != 2) {
            return VerificationResult::make_failure(
                VerificationFailureKind::UNREACHABLE_NODE, "unreachable node in DAG");
        }
    }

    // Step 4f: Certificate-kind-specific global proofs
    if (cert.header.certificate_kind == CertificateKind::MATE ||
        cert.header.certificate_kind == CertificateKind::VALUE_UPPER_BOUND) {
        // History revisit check via AncUnion
        bool single_pos_normalized = true;
        if (hc == HistoryContract::CONTRACT_B && hist_moves.empty()) {
            std::unordered_set<ExactBoardKey, ExactBoardKeyHash> unique_keys;
            unique_keys.reserve(n_nodes);
            for (const auto& st : node_state) {
                if (!unique_keys.insert(st).second) {
                    single_pos_normalized = false;
                    break;
                }
            }
        } else {
            single_pos_normalized = false;
        }

        if (!single_pos_normalized) {
            // General topological AncUnion propagation
            std::vector<std::unordered_set<ExactBoardKey, ExactBoardKeyHash>> anc_union(n_nodes);
            anc_union[root_idx] = initial_rec;

            // topo_postorder is reverse topological order -> iterate backwards
            for (auto it = topo_postorder.rbegin(); it != topo_postorder.rend(); ++it) {
                size_t u_idx = *it;
                if (auto err = tracker.charge_node()) return *err;
                if (anc_union[u_idx].count(node_state[u_idx]) > 0) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::HISTORY_REVISIT, "history revisit detected via AncUnion");
                }
                const bool inject_u = !(hc == HistoryContract::CONTRACT_A && hist_moves.empty() && u_idx == root_idx);
                for (const auto& e : cert.dag.nodes[u_idx].edges) {
                    size_t v_idx = id_to_idx[e.child];
                    for (const auto& k : anc_union[u_idx]) {
                        if (anc_union[v_idx].insert(k).second) {
                            if (auto err = tracker.charge_bytes(sizeof(ExactBoardKey))) return *err;
                        }
                    }
                    if (inject_u) {
                        if (anc_union[v_idx].insert(node_state[u_idx]).second) {
                            if (auto err = tracker.charge_bytes(sizeof(ExactBoardKey))) return *err;
                        }
                    }
                }
            }
        }

        // Bottom-up longest path h(v)
        std::vector<uint64_t> longest_path(n_nodes, 0);
        for (size_t u_idx : topo_postorder) {
            uint64_t mx = 0;
            bool has_child = false;
            for (const auto& e : cert.dag.nodes[u_idx].edges) {
                has_child = true;
                size_t v_idx = id_to_idx[e.child];
                mx = std::max(mx, longest_path[v_idx]);
            }
            longest_path[u_idx] = has_child ? (1ULL + mx) : 0ULL;
        }
        const uint64_t root_h = longest_path[root_idx];
        if (cert.header.certificate_kind == CertificateKind::VALUE_UPPER_BOUND) {
            if (root_h > static_cast<uint64_t>(*cert.header.bound_plies)) {
                return VerificationResult::make_failure(
                    VerificationFailureKind::BOUND_VIOLATION, "longest path exceeds bound_plies");
            }
        }
        uint32_t ub_u32 = (root_h > std::numeric_limits<uint32_t>::max())
                              ? std::numeric_limits<uint32_t>::max()
                              : static_cast<uint32_t>(root_h);
        return VerificationResult::make_valid(tracker.nodes_visited, total_edges, SatBound::zero(), ub_u32);
    }

    if (cert.header.certificate_kind == CertificateKind::VALUE_LOWER_BOUND) {
        if (budget.simulate_sat_bound_overflow) {
            return VerificationResult::make_failure(
                VerificationFailureKind::VERIFY_BOUND_OVERFLOW, "simulated SatBound overflow");
        }

        // Bottom-up Dep(v) & SatBound proven_lb(v)
        std::vector<std::unordered_set<ExactBoardKey, ExactBoardKeyHash>> dep(n_nodes);
        std::vector<SatBound> proven_lb(n_nodes, SatBound::zero());
        bool has_repetition_leaf = false;

        for (size_t u_idx : topo_postorder) {
            if (auto err = tracker.charge_node()) return *err;
            const DagNode& u = cert.dag.nodes[u_idx];
            switch (u.kind) {
                case DagNodeKind::BOUND_EXHAUSTED:
                    proven_lb[u_idx] = BOUND_EXHAUSTED_LB;
                    break;
                case DagNodeKind::NO_CHECKS:
                    proven_lb[u_idx] = NO_CHECKS_LB;
                    break;
                case DagNodeKind::REPETITION:
                    has_repetition_leaf = true;
                    dep[u_idx].insert(node_state[u_idx]);
                    proven_lb[u_idx] = REPETITION_LB;
                    break;
                case DagNodeKind::ATTACK_ALL: {
                    SatBound min_c = SatBound::infinite();
                    for (const auto& e : u.edges) {
                        size_t v_idx = id_to_idx[e.child];
                        min_c = sat_min(min_c, proven_lb[v_idx]);
                        for (const auto& dk : dep[v_idx]) {
                            if (dep[u_idx].insert(dk).second) {
                                if (auto err = tracker.charge_bytes(sizeof(ExactBoardKey))) return *err;
                            }
                        }
                    }
                    auto add_res = sat_add1(min_c);
                    if (add_res.overflow) {
                        return VerificationResult::make_failure(
                            VerificationFailureKind::VERIFY_BOUND_OVERFLOW, "SatBound overflow in ATTACK_ALL");
                    }
                    proven_lb[u_idx] = add_res.bound;
                    break;
                }
                case DagNodeKind::DEFEND_CHOICE: {
                    size_t v_idx = id_to_idx[u.edges[0].child];
                    dep[u_idx] = dep[v_idx];
                    auto add_res = sat_add1(proven_lb[v_idx]);
                    if (add_res.overflow) {
                        return VerificationResult::make_failure(
                            VerificationFailureKind::VERIFY_BOUND_OVERFLOW, "SatBound overflow in DEFEND_CHOICE");
                    }
                    proven_lb[u_idx] = add_res.bound;
                    break;
                }
                default:
                    break;
            }

            // Enforce Dep(v) & path_dependent & no sharing (in_degree > 1)
            if (!dep[u_idx].empty()) {
                if (!u.path_dependent) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::PATH_DEPENDENT_SHARING, "path_dependent=false with non-empty Dep(v)");
                }
                if (in_degree[u_idx] > 1) {
                    return VerificationResult::make_failure(
                        VerificationFailureKind::PATH_DEPENDENT_SHARING, "shared node (in_degree > 1) with non-empty Dep(v)");
                }
            }
        }

        // Verify every REPETITION leaf actually appears in Rec(pi) along its unique path
        if (has_repetition_leaf) {
            struct PathFrame {
                size_t idx;
                size_t edge_pos;
                bool inserted_self;
            };
            std::unordered_map<ExactBoardKey, int, ExactBoardKeyHash> path_rec;
            for (const auto& k : initial_rec) {
                ++path_rec[k];
            }
            std::vector<PathFrame> pstack;
            pstack.push_back({root_idx, 0, false});
            while (!pstack.empty()) {
                PathFrame& top = pstack.back();
                const DagNode& u = cert.dag.nodes[top.idx];
                if (top.edge_pos == 0) {
                    if (u.kind == DagNodeKind::REPETITION) {
                        if (path_rec[node_state[top.idx]] <= 0) {
                            return VerificationResult::make_failure(
                                VerificationFailureKind::INVALID_TERMINAL, "REPETITION leaf not in Rec(pi)");
                        }
                    }
                    const bool inject_u = !(hc == HistoryContract::CONTRACT_A && hist_moves.empty() && top.idx == root_idx);
                    if (inject_u && !u.edges.empty()) {
                        ++path_rec[node_state[top.idx]];
                        top.inserted_self = true;
                    }
                }
                if (top.edge_pos < u.edges.size()) {
                    size_t v_idx = id_to_idx[u.edges[top.edge_pos++].child];
                    if (!dep[v_idx].empty()) {
                        pstack.push_back({v_idx, 0, false});
                    }
                } else {
                    if (top.inserted_self) {
                        auto it = path_rec.find(node_state[top.idx]);
                        if (it != path_rec.end() && --(it->second) == 0) {
                            path_rec.erase(it);
                        }
                    }
                    pstack.pop_back();
                }
            }
        }

        if (!meets_lower_bound(proven_lb[root_idx], *cert.header.bound_plies)) {
            return VerificationResult::make_failure(
                VerificationFailureKind::BOUND_VIOLATION, "proven_lower_bound < required bound_plies");
        }
        return VerificationResult::make_valid(tracker.nodes_visited, total_edges, proven_lb[root_idx], 0);
    }

    // NO_MATE: all nodes already verified for FORBIDDEN_NODE_KIND, STATE_MISMATCH, UNREACHABLE_NODE, and branches
    return VerificationResult::make_valid(tracker.nodes_visited, total_edges, SatBound::infinite(), 0);
}

VerificationResult verify_certificate_json(
    const std::string& json_text,
    const VerifyBudget& budget,
    ProfileScope scope) {
    ProofCertificate cert;
    auto parse_res = parse_certificate_json(json_text, cert, scope, budget);
    if (parse_res.status != VerificationStatus::VALID) {
        return parse_res;
    }
    return IndependentVerifier::verify(cert, budget, scope);
}

} // namespace kagero::proof
