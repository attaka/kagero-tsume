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

inline int find_king_sq(const ExactBoardKey& k, Color c) {
    const Piece target_king = make_piece(c, PieceType::KING);
    for (int sq = 0; sq < 81; ++sq) {
        if (k.board[static_cast<size_t>(sq)] == target_king) {
            return sq;
        }
    }
    return -1;
}

inline int find_checkers(const ExactBoardKey& k, Color defender, int king_sq, int out_sqs[2]) {
    if (king_sq < 0) return 0;
    const int kx = king_sq % 9;
    const int ky = king_sq / 9;
    const Color attacker = opp(defender);
    const int ac = static_cast<int>(attacker);
    int count = 0;

    const int knight_from_dy = (attacker == Color::BLACK) ? 2 : -2;
    for (int dx : {-1, 1}) {
        const int fx = kx + dx;
        const int fy = ky + knight_from_dy;
        if (fx >= 0 && fx < 9 && fy >= 0 && fy < 9) {
            const int sq = fy * 9 + fx;
            const Piece p = k.board[static_cast<size_t>(sq)];
            if (p != EMPTY_PIECE && piece_color(p) == attacker && piece_type(p) == PieceType::KNIGHT) {
                if (count < 2) out_sqs[count] = sq;
                ++count;
            }
        }
    }

    for (int d = 0; d < 8; ++d) {
        const int opp_d = (d + 4) & 7;
        const uint8_t od_bit = static_cast<uint8_t>(1u << opp_d);
        int x = kx + DX[d];
        int y = ky + DY[d];
        int dist = 1;
        while (x >= 0 && x < 9 && y >= 0 && y < 9) {
            const int sq = y * 9 + x;
            const Piece p = k.board[static_cast<size_t>(sq)];
            if (p != EMPTY_PIECE) {
                if (piece_color(p) == attacker) {
                    const auto pt = static_cast<size_t>(piece_type(p));
                    if ((dist == 1 && (STEP_MASK[ac][pt] & od_bit) != 0) ||
                        (SLIDE_MASK[ac][pt] & od_bit) != 0) {
                        if (count < 2) out_sqs[count] = sq;
                        ++count;
                    }
                }
                break;
            }
            x += DX[d];
            y += DY[d];
            ++dist;
        }
    }
    return count;
}

bool has_any_legal_evasion_impl(const ExactBoardKey& k, const Ruleset& r, int uchi_depth);

std::vector<UsiMove> generate_shogi_legal_moves_impl(
    const ExactBoardKey& k, const Ruleset& r, int uchi_depth) {
    std::vector<UsiMove> out;
    const Color side = k.turn;
    const Color def = opp(side);
    const int my_ksq = find_king_sq(k, side);
    const int enemy_ksq = find_king_sq(k, def);
    const int ekx = (enemy_ksq >= 0) ? (enemy_ksq % 9) : -1;
    const int eky = (enemy_ksq >= 0) ? (enemy_ksq / 9) : -1;

    auto pseudo = generate_pseudo_legal_moves(k);
    out.reserve(pseudo.size());
    for (const UsiMove& m : pseudo) {
        ExactBoardKey nk = apply_move(k, m);
        int after_ksq = my_ksq;
        if (!m.is_drop && piece_type(k.board[m.from_sq]) == PieceType::KING) {
            after_ksq = static_cast<int>(m.to_sq);
        }
        if (after_ksq >= 0 &&
            detail::is_square_attacked_naive(nk, after_ksq % 9, after_ksq / 9, def)) {
            continue;
        }
        if (uchi_depth > 0 &&
            r.uchifuzume == UchifuzumeMode::FORBIDDEN &&
            m.is_drop && m.drop_pt == PieceType::PAWN &&
            enemy_ksq >= 0 &&
            detail::is_square_attacked_naive(nk, ekx, eky, side) &&
            !has_any_legal_evasion_impl(nk, r, uchi_depth - 1)) {
            continue; // uchifuzume forbidden (attacker and defender)
        }
        out.push_back(m);
    }
    return out;
}

template <bool EarlyExit>
bool process_evasions_impl(
    const ExactBoardKey& k, const Ruleset& r, int uchi_depth, std::vector<UsiMove>* out) {
    const Color side = k.turn;
    const Color def = opp(side);
    const int si = static_cast<int>(side);
    const int my_ksq = find_king_sq(k, side);

    int chk_sqs[2] = {-1, -1};
    const int chk_cnt = find_checkers(k, side, my_ksq, chk_sqs);

    if (chk_cnt == 0) {
        auto all_legal = generate_shogi_legal_moves_impl(k, r, uchi_depth);
        if constexpr (EarlyExit) {
            return !all_legal.empty();
        } else {
            *out = std::move(all_legal);
            return !out->empty();
        }
    }

    const int kx = my_ksq % 9;
    const int ky = my_ksq / 9;

    auto try_king_moves = [&]() -> bool {
        for (int d = 0; d < 8; ++d) {
            const int tx = kx + DX[d];
            const int ty = ky + DY[d];
            if (tx < 0 || tx >= 9 || ty < 0 || ty >= 9) continue;
            const uint8_t to_sq = static_cast<uint8_t>(ty * 9 + tx);
            const Piece tp = k.board[to_sq];
            if (tp != EMPTY_PIECE && piece_color(tp) == side) continue;
            UsiMove m;
            m.is_drop = false;
            m.promote = false;
            m.from_sq = static_cast<uint8_t>(my_ksq);
            m.to_sq = to_sq;
            ExactBoardKey nk = apply_move(k, m);
            if (detail::is_square_attacked_naive(nk, tx, ty, def)) continue;
            if constexpr (EarlyExit) {
                return true;
            } else {
                out->push_back(m);
            }
        }
        return false;
    };

    if constexpr (EarlyExit) {
        if (try_king_moves()) return true;
        if (chk_cnt >= 2) return false;
    }

    if (chk_cnt >= 2) {
        try_king_moves();
        return !out->empty();
    }

    // Single check: compute allowed destinations (capture checker or strict between squares)
    const int csq = chk_sqs[0];
    const int cx = csq % 9;
    const int cy = csq / 9;
    bool allowed[81] = {};
    allowed[csq] = true;

    uint8_t between_empty_sqs[7] = {};
    int n_between_empty = 0;
    {
        const int dx = cx - kx;
        const int dy = cy - ky;
        if (dx == 0 || dy == 0 || std::abs(dx) == std::abs(dy)) {
            const int sx = (dx > 0) ? 1 : (dx < 0 ? -1 : 0);
            const int sy = (dy > 0) ? 1 : (dy < 0 ? -1 : 0);
            int bx = kx + sx;
            int by = ky + sy;
            while (bx != cx || by != cy) {
                const int bsq = by * 9 + bx;
                allowed[bsq] = true;
                if (k.board[static_cast<size_t>(bsq)] == EMPTY_PIECE) {
                    between_empty_sqs[n_between_empty++] = static_cast<uint8_t>(bsq);
                }
                bx += sx;
                by += sy;
            }
        }
    }

    const int enemy_ksq = find_king_sq(k, def);
    const int ekx = (enemy_ksq >= 0) ? (enemy_ksq % 9) : -1;
    const int eky = (enemy_ksq >= 0) ? (enemy_ksq / 9) : -1;

    // 1. Drops on strict between-squares
    if (n_between_empty > 0) {
        bool pawn_file[9] = {};
        if (k.hand_count(side, PieceType::PAWN) > 0) {
            for (int sq = 0; sq < 81; ++sq) {
                const Piece p = k.board[static_cast<size_t>(sq)];
                if (p != EMPTY_PIECE && piece_color(p) == side && piece_type(p) == PieceType::PAWN) {
                    pawn_file[sq % 9] = true;
                }
            }
        }
        for (int pti = 1; pti <= 7; ++pti) {
            const PieceType pt = static_cast<PieceType>(pti);
            if (k.hand_count(side, pt) == 0) continue;
            for (int bi = 0; bi < n_between_empty; ++bi) {
                const uint8_t bsq = between_empty_sqs[bi];
                const int bx = bsq % 9;
                const int by = bsq / 9;
                if (must_promote(side, pt, by)) continue;
                if (pt == PieceType::PAWN && pawn_file[bx]) continue;
                UsiMove m;
                m.is_drop = true;
                m.drop_pt = pt;
                m.to_sq = bsq;
                ExactBoardKey nk = apply_move(k, m);
                if (detail::is_square_attacked_naive(nk, kx, ky, def)) continue;
                if (uchi_depth > 0 &&
                    r.uchifuzume == UchifuzumeMode::FORBIDDEN &&
                    pt == PieceType::PAWN &&
                    enemy_ksq >= 0 &&
                    detail::is_square_attacked_naive(nk, ekx, eky, side) &&
                    !has_any_legal_evasion_impl(nk, r, uchi_depth - 1)) {
                    continue;
                }
                if constexpr (EarlyExit) {
                    return true;
                } else {
                    out->push_back(m);
                }
            }
        }
    }

    // 2. Non-king board moves resolving the single check
    for (int fy = 0; fy < 9; ++fy) {
        for (int fx = 0; fx < 9; ++fx) {
            const int from_sq = fy * 9 + fx;
            const Piece p = k.board[static_cast<size_t>(from_sq)];
            if (p == EMPTY_PIECE || piece_color(p) != side) continue;
            const PieceType pt = piece_type(p);
            if (pt == PieceType::KING) continue;

            auto try_dest = [&](int tx, int ty) -> bool {
                const uint8_t to_sq = static_cast<uint8_t>(ty * 9 + tx);
                if (!allowed[to_sq]) return false;

                UsiMove base;
                base.is_drop = false;
                base.from_sq = static_cast<uint8_t>(from_sq);
                base.to_sq = to_sq;

                const bool can_p = can_promote(pt) && (in_promo_zone(side, fy) || in_promo_zone(side, ty));
                if (can_p) {
                    UsiMove pm = base;
                    pm.promote = true;
                    ExactBoardKey nk = apply_move(k, pm);
                    if (!detail::is_square_attacked_naive(nk, kx, ky, def)) {
                        if constexpr (EarlyExit) {
                            return true;
                        } else {
                            out->push_back(pm);
                        }
                    }
                }
                if (!must_promote(side, pt, ty)) {
                    ExactBoardKey nk = apply_move(k, base);
                    if (!detail::is_square_attacked_naive(nk, kx, ky, def)) {
                        if constexpr (EarlyExit) {
                            return true;
                        } else {
                            out->push_back(base);
                        }
                    }
                }
                return false;
            };

            if (pt == PieceType::KNIGHT) {
                const int ty = fy + ((side == Color::BLACK) ? -2 : 2);
                if (ty >= 0 && ty < 9) {
                    for (int dx : {-1, 1}) {
                        const int tx = fx + dx;
                        if (tx >= 0 && tx < 9) {
                            const Piece tp = k.board[static_cast<size_t>(ty * 9 + tx)];
                            if (tp == EMPTY_PIECE || piece_color(tp) != side) {
                                if (try_dest(tx, ty)) {
                                    if constexpr (EarlyExit) return true;
                                }
                            }
                        }
                    }
                }
                continue;
            }

            const auto pti = static_cast<size_t>(pt);
            const uint8_t step_m = STEP_MASK[si][pti];
            const uint8_t slide_m = SLIDE_MASK[si][pti];
            for (int d = 0; d < 8; ++d) {
                const uint8_t bit = static_cast<uint8_t>(1u << d);
                const bool can_step = (step_m & bit) != 0;
                const bool can_slide = (slide_m & bit) != 0;
                if (!can_step && !can_slide) continue;
                int tx = fx + DX[d];
                int ty = fy + DY[d];
                while (tx >= 0 && tx < 9 && ty >= 0 && ty < 9) {
                    const Piece tp = k.board[static_cast<size_t>(ty * 9 + tx)];
                    if (tp == EMPTY_PIECE) {
                        if (try_dest(tx, ty)) {
                            if constexpr (EarlyExit) return true;
                        }
                    } else {
                        if (piece_color(tp) != side) {
                            if (try_dest(tx, ty)) {
                                if constexpr (EarlyExit) return true;
                            }
                        }
                        break;
                    }
                    if (!can_slide) break;
                    tx += DX[d];
                    ty += DY[d];
                }
            }
        }
    }

    if constexpr (!EarlyExit) {
        try_king_moves();
        return !out->empty();
    } else {
        return false;
    }
}

bool has_any_legal_evasion_impl(const ExactBoardKey& k, const Ruleset& r, int uchi_depth) {
    return process_evasions_impl<true>(k, r, uchi_depth, nullptr);
}

} // namespace

std::vector<UsiMove> generate_shogi_legal_moves(const ExactBoardKey& k, const Ruleset& r) {
    return generate_shogi_legal_moves_impl(k, r, 4);
}

std::vector<UsiMove> generate_legal_evasions(const ExactBoardKey& k, const Ruleset& r) {
    std::vector<UsiMove> out;
    process_evasions_impl<false>(k, r, 4, &out);
    return out;
}

std::vector<UsiMove> generate_legal_checks(const ExactBoardKey& k, const Ruleset& r) {
    std::vector<UsiMove> out;
    const Color side = k.turn;
    const Color def = opp(side);
    const int si = static_cast<int>(side);

    const int enemy_ksq = find_king_sq(k, def);
    if (enemy_ksq < 0) return out;
    const int ekx = enemy_ksq % 9;
    const int eky = enemy_ksq / 9;
    if (detail::is_square_attacked_naive(k, ekx, eky, side)) {
        // Enemy king is already in check on side's turn: almost any legal move leaves it in check.
        auto all_legal = generate_shogi_legal_moves_impl(k, r, 4);
        for (const UsiMove& m : all_legal) {
            if (static_cast<int>(m.to_sq) != enemy_ksq &&
                detail::is_square_attacked_naive(apply_move(k, m), ekx, eky, side)) {
                out.push_back(m);
            }
        }
        return out;
    }
    const int my_ksq = find_king_sq(k, side);

    // Precompute geometric check bitmasks & discovered-check candidate sources around enemy king.
    uint16_t check_pt_mask[81] = {};
    bool is_discovered_from[81] = {};
    struct DropCand {
        uint8_t sq;
        uint8_t pt_mask; // bit (pti - 1) set for PieceType 1..7 that give direct check if dropped at sq
    };
    DropCand drop_cands[40] = {};
    int n_drop_cands = 0;

    // Knight check squares relative to enemy king
    const int knight_from_dy = (side == Color::BLACK) ? 2 : -2;
    for (int dx : {-1, 1}) {
        const int fx = ekx + dx;
        const int fy = eky + knight_from_dy;
        if (fx >= 0 && fx < 9 && fy >= 0 && fy < 9) {
            const uint8_t sq = static_cast<uint8_t>(fy * 9 + fx);
            check_pt_mask[sq] |= static_cast<uint16_t>(1u << static_cast<int>(PieceType::KNIGHT));
            if (k.board[sq] == EMPTY_PIECE) {
                drop_cands[n_drop_cands++] = {sq, static_cast<uint8_t>(1u << (static_cast<int>(PieceType::KNIGHT) - 1))};
            }
        }
    }

    // 8 rays radiating from enemy king
    for (int d = 0; d < 8; ++d) {
        const int opp_d = (d + 4) & 7;
        const uint8_t od_bit = static_cast<uint8_t>(1u << opp_d);
        uint16_t step_bits = 0;
        uint16_t slide_bits = 0;
        uint8_t drop_step_mask = 0;
        uint8_t drop_slide_mask = 0;
        for (int pti = 1; pti <= 14; ++pti) {
            const bool st = (STEP_MASK[si][pti] & od_bit) != 0;
            const bool sl = (SLIDE_MASK[si][pti] & od_bit) != 0;
            if (st) {
                step_bits |= static_cast<uint16_t>(1u << pti);
                if (pti <= 7) drop_step_mask |= static_cast<uint8_t>(1u << (pti - 1));
            }
            if (sl) {
                slide_bits |= static_cast<uint16_t>(1u << pti);
                if (pti <= 7) drop_slide_mask |= static_cast<uint8_t>(1u << (pti - 1));
            }
        }

        int tx = ekx + DX[d];
        int ty = eky + DY[d];
        int dist = 1;
        int blockers = 0;
        int first_blocker_sq = -1;
        while (tx >= 0 && tx < 9 && ty >= 0 && ty < 9) {
            const uint8_t sq = static_cast<uint8_t>(ty * 9 + tx);
            check_pt_mask[sq] |= (dist == 1) ? static_cast<uint16_t>(step_bits | slide_bits) : slide_bits;

            const Piece p = k.board[sq];
            if (p == EMPTY_PIECE) {
                if (blockers == 0) {
                    const uint8_t dm = (dist == 1)
                                           ? static_cast<uint8_t>(drop_step_mask | drop_slide_mask)
                                           : drop_slide_mask;
                    if (dm != 0) {
                        drop_cands[n_drop_cands++] = {sq, dm};
                    }
                }
            } else {
                if (blockers == 0) {
                    blockers = 1;
                    first_blocker_sq = sq;
                } else if (blockers == 1) {
                    blockers = 2;
                    if (piece_color(k.board[first_blocker_sq]) == side &&
                        piece_color(p) == side &&
                        (SLIDE_MASK[si][static_cast<size_t>(piece_type(p))] & od_bit) != 0) {
                        is_discovered_from[first_blocker_sq] = true;
                    }
                }
            }
            tx += DX[d];
            ty += DY[d];
            ++dist;
        }
    }

    // 1. Targeted drops that directly check enemy king
    bool pawn_file[9] = {};
    if (k.hand_count(side, PieceType::PAWN) > 0) {
        for (int sq = 0; sq < 81; ++sq) {
            const Piece p = k.board[static_cast<size_t>(sq)];
            if (p != EMPTY_PIECE && piece_color(p) == side && piece_type(p) == PieceType::PAWN) {
                pawn_file[sq % 9] = true;
            }
        }
    }
    for (int pti = 1; pti <= 7; ++pti) {
        const PieceType pt = static_cast<PieceType>(pti);
        if (k.hand_count(side, pt) == 0) continue;
        const uint8_t pt_bit = static_cast<uint8_t>(1u << (pti - 1));
        for (int di = 0; di < n_drop_cands; ++di) {
            if ((drop_cands[di].pt_mask & pt_bit) == 0) continue;
            const uint8_t to_sq = drop_cands[di].sq;
            const int tx = to_sq % 9;
            const int ty = to_sq / 9;
            if (must_promote(side, pt, ty)) continue;
            if (pt == PieceType::PAWN && pawn_file[tx]) continue;
            UsiMove m;
            m.is_drop = true;
            m.drop_pt = pt;
            m.to_sq = to_sq;
            ExactBoardKey nk = apply_move(k, m);
            if (my_ksq >= 0 &&
                detail::is_square_attacked_naive(nk, my_ksq % 9, my_ksq / 9, def)) {
                continue;
            }
            if (!detail::is_square_attacked_naive(nk, ekx, eky, side)) continue;
            if (r.uchifuzume == UchifuzumeMode::FORBIDDEN &&
                pt == PieceType::PAWN &&
                !has_any_legal_evasion_impl(nk, r, 4)) {
                continue; // uchifuzume illegal
            }
            out.push_back(m);
        }
    }

    // 2. Targeted board moves (direct checks via check_pt_mask or discovered checks)
    for (int fy = 0; fy < 9; ++fy) {
        for (int fx = 0; fx < 9; ++fx) {
            const int from_sq = fy * 9 + fx;
            const Piece p = k.board[static_cast<size_t>(from_sq)];
            if (p == EMPTY_PIECE || piece_color(p) != side) continue;
            const PieceType pt = piece_type(p);
            const bool disc = is_discovered_from[from_sq];

            auto try_dest = [&](int tx, int ty) {
                const uint8_t to_sq = static_cast<uint8_t>(ty * 9 + tx);
                const uint16_t mask = check_pt_mask[to_sq];
                const bool can_p = can_promote(pt) && (in_promo_zone(side, fy) || in_promo_zone(side, ty));
                const bool want_p = can_p && (disc || (mask & (1u << static_cast<int>(promote_pt(pt)))) != 0);
                const bool want_np = !must_promote(side, pt, ty) && (disc || (mask & (1u << static_cast<int>(pt))) != 0);
                if (!want_p && !want_np) return;

                UsiMove base;
                base.is_drop = false;
                base.from_sq = static_cast<uint8_t>(from_sq);
                base.to_sq = to_sq;

                const int after_my_ksq = (pt == PieceType::KING) ? static_cast<int>(to_sq) : my_ksq;
                if (want_p) {
                    UsiMove pm = base;
                    pm.promote = true;
                    ExactBoardKey nk = apply_move(k, pm);
                    if ((after_my_ksq < 0 ||
                         !detail::is_square_attacked_naive(nk, after_my_ksq % 9, after_my_ksq / 9, def)) &&
                        detail::is_square_attacked_naive(nk, ekx, eky, side)) {
                        out.push_back(pm);
                    }
                }
                if (want_np) {
                    ExactBoardKey nk = apply_move(k, base);
                    if ((after_my_ksq < 0 ||
                         !detail::is_square_attacked_naive(nk, after_my_ksq % 9, after_my_ksq / 9, def)) &&
                        detail::is_square_attacked_naive(nk, ekx, eky, side)) {
                        out.push_back(base);
                    }
                }
            };

            if (pt == PieceType::KNIGHT) {
                const int ty = fy + ((side == Color::BLACK) ? -2 : 2);
                if (ty >= 0 && ty < 9) {
                    for (int dx : {-1, 1}) {
                        const int tx = fx + dx;
                        if (tx >= 0 && tx < 9) {
                            const Piece tp = k.board[static_cast<size_t>(ty * 9 + tx)];
                            if (tp == EMPTY_PIECE || piece_color(tp) != side) {
                                try_dest(tx, ty);
                            }
                        }
                    }
                }
                continue;
            }

            const auto pti = static_cast<size_t>(pt);
            const uint8_t step_m = STEP_MASK[si][pti];
            const uint8_t slide_m = SLIDE_MASK[si][pti];
            for (int d = 0; d < 8; ++d) {
                const uint8_t bit = static_cast<uint8_t>(1u << d);
                const bool can_step = (step_m & bit) != 0;
                const bool can_slide = (slide_m & bit) != 0;
                if (!can_step && !can_slide) continue;
                int tx = fx + DX[d];
                int ty = fy + DY[d];
                while (tx >= 0 && tx < 9 && ty >= 0 && ty < 9) {
                    const Piece tp = k.board[static_cast<size_t>(ty * 9 + tx)];
                    if (tp == EMPTY_PIECE) {
                        try_dest(tx, ty);
                    } else {
                        if (piece_color(tp) != side) {
                            try_dest(tx, ty);
                        }
                        break;
                    }
                    if (!can_slide) break;
                    tx += DX[d];
                    ty += DY[d];
                }
            }
        }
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
