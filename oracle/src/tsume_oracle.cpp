// ============================================================================
// Kagero-Tsume Independent Reference Oracle (Full-Width AND/OR Tree Search)
// ============================================================================
// Design principles:
//   - 100% independent from src/kagero_tsume.cpp (own board, rules, move gen)
//   - Plain 9x9 array board + generate-and-test move generation (auditability first)
//   - Pure full-width AND/OR tree search:
//       * NO Transposition Table (TT / BoundedTT)
//       * NO hand dominance / proof_hand / disproof_hand
//       * NO df-pn / pn-dn heuristics
//       * NO staged interposition expansion or muda-ai skipping
//   - Distinguishes MATE / BOUNDED_NO_MATE / UNBOUNDED_NO_MATE / UNKNOWN
//   - Explicit path-history stack with exact board+hand+side equality
//   - Provisional mathematical semantics exposed as explicit, testable policies
// ============================================================================

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace oracle {

// ============================================================================
// 1. Basic Types & Provisional Semantics Policy
// ============================================================================

enum class Color : uint8_t { BLACK = 0, WHITE = 1 };

inline constexpr Color opp(Color c) {
    return (c == Color::BLACK) ? Color::WHITE : Color::BLACK;
}

enum class PieceType : uint8_t {
    NONE = 0,
    PAWN = 1,
    LANCE = 2,
    KNIGHT = 3,
    SILVER = 4,
    GOLD = 5,
    BISHOP = 6,
    ROOK = 7,
    KING = 8,
    PRO_PAWN = 9,
    PRO_LANCE = 10,
    PRO_KNIGHT = 11,
    PRO_SILVER = 12,
    HORSE = 13,
    DRAGON = 14
};

inline constexpr std::array<int, 9> TOTAL_PIECES = {0, 18, 4, 4, 4, 4, 2, 2, 2};

inline constexpr bool can_promote(PieceType pt) {
    switch (pt) {
        case PieceType::PAWN:
        case PieceType::LANCE:
        case PieceType::KNIGHT:
        case PieceType::SILVER:
        case PieceType::BISHOP:
        case PieceType::ROOK:
            return true;
        default:
            return false;
    }
}

inline constexpr PieceType promote_pt(PieceType pt) {
    switch (pt) {
        case PieceType::PAWN:   return PieceType::PRO_PAWN;
        case PieceType::LANCE:  return PieceType::PRO_LANCE;
        case PieceType::KNIGHT: return PieceType::PRO_KNIGHT;
        case PieceType::SILVER: return PieceType::PRO_SILVER;
        case PieceType::BISHOP: return PieceType::HORSE;
        case PieceType::ROOK:   return PieceType::DRAGON;
        default:                return pt;
    }
}

inline constexpr PieceType unpromote_pt(PieceType pt) {
    switch (pt) {
        case PieceType::PRO_PAWN:   return PieceType::PAWN;
        case PieceType::PRO_LANCE:  return PieceType::LANCE;
        case PieceType::PRO_KNIGHT: return PieceType::KNIGHT;
        case PieceType::PRO_SILVER: return PieceType::SILVER;
        case PieceType::HORSE:      return PieceType::BISHOP;
        case PieceType::DRAGON:     return PieceType::ROOK;
        default:                    return pt;
    }
}

struct Cell {
    Color color = Color::BLACK;
    PieceType pt = PieceType::NONE;

    constexpr bool empty() const { return pt == PieceType::NONE; }
    constexpr bool operator==(const Cell& o) const {
        if (pt == PieceType::NONE && o.pt == PieceType::NONE) return true;
        return pt == o.pt && color == o.color;
    }
    constexpr bool operator!=(const Cell& o) const { return !(*this == o); }
};

// Provisional semantics configuration (all undecided mathematical semantics are
// explicitly parameterized here so compliance can be re-verified once finalized).
enum class HistoryContract : uint8_t {
    CONTRACT_B = 0, // Include P_start (index 0) in recorded ancestors [default]
    CONTRACT_A = 1  // Exclude P_start (index 0); record P_1..P_{k-1} only
};

enum class RepetitionKeyPolicy : uint8_t {
    EXACT = 0,        // Board + side + exact hand equality [default]
    INFERIOR_HAND = 1 // Board + side equal AND cur_black_hand <= anc_black_hand
};

enum class WhiteHandPolicy : uint8_t {
    REMAINING = 0, // Tsume-shogi convention: all remaining pieces go to WHITE [default]
    EXPLICIT = 1   // Use only WHITE hand pieces explicitly listed in SFEN
};

enum class DefUchifuzumePolicy : uint8_t {
    FORBID = 0, // Forbid defender pawn-drop interposition that mates attacker king [default]
    ALLOW = 1   // Do not forbid defender pawn-drop interposition on double-king
};

enum class TerminalOrderPolicy : uint8_t {
    REP_FIRST = 0,   // At plies_left==0: check MATED -> REPETITION -> BOUND_EXHAUSTED [default]
    BOUND_FIRST = 1  // At plies_left==0: check MATED -> BOUND_EXHAUSTED (before REPETITION)
};

struct SemanticsPolicy {
    HistoryContract history_contract = HistoryContract::CONTRACT_B;
    int rep_threshold = 2; // 2 = first revisit (standard tsume-shogi), 4 = standard shogi 4-fold
    RepetitionKeyPolicy rep_key = RepetitionKeyPolicy::EXACT;
    WhiteHandPolicy white_hand = WhiteHandPolicy::REMAINING;
    DefUchifuzumePolicy def_uchifuzume = DefUchifuzumePolicy::FORBID;
    TerminalOrderPolicy terminal_order = TerminalOrderPolicy::REP_FIRST;

    std::string to_json() const {
        std::ostringstream oss;
        oss << "{"
            << "\"history_contract\":\"" << (history_contract == HistoryContract::CONTRACT_B ? "contract_b" : "contract_a") << "\","
            << "\"rep_threshold\":" << rep_threshold << ","
            << "\"rep_key\":\"" << (rep_key == RepetitionKeyPolicy::EXACT ? "exact" : "inferior_hand") << "\","
            << "\"white_hand\":\"" << (white_hand == WhiteHandPolicy::REMAINING ? "remaining" : "explicit") << "\","
            << "\"def_uchifuzume\":\"" << (def_uchifuzume == DefUchifuzumePolicy::FORBID ? "forbid" : "allow") << "\","
            << "\"terminal_order\":\"" << (terminal_order == TerminalOrderPolicy::REP_FIRST ? "rep_first" : "bound_first") << "\","
            << "\"model\":\"strict\""
            << "}";
        return oss.str();
    }
};

// ============================================================================
// 2. Move Representation & Exact State
// ============================================================================

struct Move {
    bool is_drop = false;
    int from_x = -1, from_y = -1; // x=0..8 (file 9..1), y=0..8 (rank 1..9)
    int to_x = -1, to_y = -1;
    PieceType drop_pt = PieceType::NONE;
    bool promo = false;

    std::string to_usi() const {
        static constexpr char DROP_CH[8] = {' ', 'P', 'L', 'N', 'S', 'G', 'B', 'R'};
        std::string s;
        if (is_drop) {
            s += DROP_CH[static_cast<int>(drop_pt)];
            s += '*';
        } else {
            s += static_cast<char>('0' + (9 - from_x));
            s += static_cast<char>('a' + from_y);
        }
        s += static_cast<char>('0' + (9 - to_x));
        s += static_cast<char>('a' + to_y);
        if (promo) s += '+';
        return s;
    }

    bool operator==(const Move& o) const {
        return is_drop == o.is_drop && from_x == o.from_x && from_y == o.from_y &&
               to_x == o.to_x && to_y == o.to_y && drop_pt == o.drop_pt && promo == o.promo;
    }
    bool operator<(const Move& o) const {
        return to_usi() < o.to_usi();
    }
};

struct Position {
    std::array<std::array<Cell, 9>, 9> board{}; // board[y][x]
    std::array<std::array<int, 8>, 2> hand{};   // hand[color][pt] for pt=1..7
    Color side = Color::BLACK;

    bool operator==(const Position& o) const {
        return side == o.side && hand == o.hand && board == o.board;
    }

    bool board_and_side_equal(const Position& o) const {
        return side == o.side && board == o.board;
    }

    // Returns true iff this->hand[BLACK] <= other.hand[BLACK] component-wise
    bool black_hand_le(const Position& o) const {
        for (int pt = 1; pt <= 7; ++pt) {
            if (hand[0][pt] > o.hand[0][pt]) return false;
        }
        return true;
    }

    bool find_king(Color c, int& kx, int& ky) const {
        for (int y = 0; y < 9; ++y) {
            for (int x = 0; x < 9; ++x) {
                if (board[y][x].pt == PieceType::KING && board[y][x].color == c) {
                    kx = x;
                    ky = y;
                    return true;
                }
            }
        }
        kx = -1;
        ky = -1;
        return false;
    }

    int hand_total(Color c) const {
        int s = 0;
        for (int pt = 1; pt <= 7; ++pt) s += hand[static_cast<int>(c)][pt];
        return s;
    }
};

inline bool on_board(int x, int y) {
    return x >= 0 && x < 9 && y >= 0 && y < 9;
}

inline bool in_promo_zone(Color c, int y) {
    return (c == Color::BLACK) ? (y <= 2) : (y >= 6);
}

inline bool is_dead_square(Color c, PieceType pt, int y) {
    if (c == Color::BLACK) {
        if ((pt == PieceType::PAWN || pt == PieceType::LANCE) && y == 0) return true;
        if (pt == PieceType::KNIGHT && y <= 1) return true;
    } else {
        if ((pt == PieceType::PAWN || pt == PieceType::LANCE) && y == 8) return true;
        if (pt == PieceType::KNIGHT && y >= 7) return true;
    }
    return false;
}

// ============================================================================
// 3. Independent Rule Engine (Plain 9x9 Scan, Zero Bitboards)
// ============================================================================

inline bool piece_attacks_target(const Position& pos, int fx, int fy, int tx, int ty) {
    const Cell& cell = pos.board[fy][fx];
    if (cell.empty() || (fx == tx && fy == ty)) return false;

    const Color c = cell.color;
    const PieceType pt = cell.pt;
    const int fwd = (c == Color::BLACK) ? -1 : 1;
    const int dx = tx - fx;
    const int dy = ty - fy;

    auto check_slide = [&](int sdx, int sdy) -> bool {
        int x = fx + sdx;
        int y = fy + sdy;
        while (on_board(x, y)) {
            if (x == tx && y == ty) return true;
            if (!pos.board[y][x].empty()) return false;
            x += sdx;
            y += sdy;
        }
        return false;
    };

    switch (pt) {
        case PieceType::PAWN:
            return dx == 0 && dy == fwd;
        case PieceType::LANCE:
            return dx == 0 && ((fwd < 0 && dy < 0) || (fwd > 0 && dy > 0)) && check_slide(0, fwd);
        case PieceType::KNIGHT:
            return (dx == -1 || dx == 1) && dy == 2 * fwd;
        case PieceType::SILVER:
            return (dy == fwd && (dx == -1 || dx == 0 || dx == 1)) ||
                   (dy == -fwd && (dx == -1 || dx == 1));
        case PieceType::GOLD:
        case PieceType::PRO_PAWN:
        case PieceType::PRO_LANCE:
        case PieceType::PRO_KNIGHT:
        case PieceType::PRO_SILVER:
            return (dy == fwd && (dx == -1 || dx == 0 || dx == 1)) ||
                   (dy == 0 && (dx == -1 || dx == 1)) ||
                   (dy == -fwd && dx == 0);
        case PieceType::BISHOP:
            if (std::abs(dx) != std::abs(dy)) return false;
            return check_slide(dx > 0 ? 1 : -1, dy > 0 ? 1 : -1);
        case PieceType::ROOK:
            if (dx != 0 && dy != 0) return false;
            return check_slide(dx == 0 ? 0 : (dx > 0 ? 1 : -1),
                               dy == 0 ? 0 : (dy > 0 ? 1 : -1));
        case PieceType::HORSE:
            if (std::abs(dx) <= 1 && std::abs(dy) <= 1) return true;
            if (std::abs(dx) == std::abs(dy)) {
                return check_slide(dx > 0 ? 1 : -1, dy > 0 ? 1 : -1);
            }
            return false;
        case PieceType::DRAGON:
            if (std::abs(dx) <= 1 && std::abs(dy) <= 1) return true;
            if (dx == 0 || dy == 0) {
                return check_slide(dx == 0 ? 0 : (dx > 0 ? 1 : -1),
                                   dy == 0 ? 0 : (dy > 0 ? 1 : -1));
            }
            return false;
        case PieceType::KING:
            return std::abs(dx) <= 1 && std::abs(dy) <= 1;
        default:
            return false;
    }
}

inline bool is_square_attacked(const Position& pos, int tx, int ty, Color attacker) {
    for (int y = 0; y < 9; ++y) {
        for (int x = 0; x < 9; ++x) {
            if (!pos.board[y][x].empty() && pos.board[y][x].color == attacker) {
                if (piece_attacks_target(pos, x, y, tx, ty)) return true;
            }
        }
    }
    return false;
}

inline bool in_check(const Position& pos, Color defender) {
    int kx, ky;
    if (!pos.find_king(defender, kx, ky)) return false;
    return is_square_attacked(pos, kx, ky, opp(defender));
}

inline Position apply_move(const Position& pos, const Move& m) {
    Position nxt = pos;
    const Color us = pos.side;
    const int us_i = static_cast<int>(us);
    if (m.is_drop) {
        nxt.hand[us_i][static_cast<int>(m.drop_pt)] -= 1;
        nxt.board[m.to_y][m.to_x] = Cell{us, m.drop_pt};
    } else {
        Cell moving = nxt.board[m.from_y][m.from_x];
        nxt.board[m.from_y][m.from_x] = Cell{};
        Cell target = nxt.board[m.to_y][m.to_x];
        if (!target.empty() && target.pt != PieceType::KING) {
            PieceType raw = unpromote_pt(target.pt);
            nxt.hand[us_i][static_cast<int>(raw)] += 1;
        }
        PieceType final_pt = m.promo ? promote_pt(moving.pt) : moving.pt;
        nxt.board[m.to_y][m.to_x] = Cell{us, final_pt};
    }
    nxt.side = opp(us);
    return nxt;
}

inline bool has_unpromoted_pawn_on_file(const Position& pos, Color c, int x) {
    for (int y = 0; y < 9; ++y) {
        if (pos.board[y][x].pt == PieceType::PAWN && pos.board[y][x].color == c) {
            return true;
        }
    }
    return false;
}

// Generate all pseudo-legal moves for `pos.side` (board moves + drops),
// enforcing piece movement geometry, promotion rules, dead-square rules, and nifu.
// Self-check and uchifuzume are checked separately in the caller.
inline std::vector<Move> generate_pseudo_legal_moves(const Position& pos) {
    std::vector<Move> out;
    const Color us = pos.side;
    const int us_i = static_cast<int>(us);
    const int fwd = (us == Color::BLACK) ? -1 : 1;

    auto add_board_move = [&](int fx, int fy, int tx, int ty, PieceType pt) {
        if (!on_board(tx, ty)) return;
        const Cell& dst = pos.board[ty][tx];
        if (!dst.empty() && dst.color == us) return;

        bool promo_ok = can_promote(pt) && (in_promo_zone(us, fy) || in_promo_zone(us, ty));
        bool unpromo_ok = !is_dead_square(us, pt, ty);
        if (promo_ok) {
            out.push_back(Move{false, fx, fy, tx, ty, PieceType::NONE, true});
        }
        if (unpromo_ok) {
            out.push_back(Move{false, fx, fy, tx, ty, PieceType::NONE, false});
        }
    };

    auto add_slide = [&](int fx, int fy, int dx, int dy, PieceType pt) {
        int x = fx + dx, y = fy + dy;
        while (on_board(x, y)) {
            const Cell& dst = pos.board[y][x];
            if (!dst.empty() && dst.color == us) break;
            add_board_move(fx, fy, x, y, pt);
            if (!dst.empty()) break;
            x += dx;
            y += dy;
        }
    };

    // 1. Board moves
    for (int y = 0; y < 9; ++y) {
        for (int x = 0; x < 9; ++x) {
            const Cell& c = pos.board[y][x];
            if (c.empty() || c.color != us) continue;
            PieceType pt = c.pt;
            switch (pt) {
                case PieceType::PAWN:
                    add_board_move(x, y, x, y + fwd, pt);
                    break;
                case PieceType::LANCE:
                    add_slide(x, y, 0, fwd, pt);
                    break;
                case PieceType::KNIGHT:
                    add_board_move(x, y, x - 1, y + 2 * fwd, pt);
                    add_board_move(x, y, x + 1, y + 2 * fwd, pt);
                    break;
                case PieceType::SILVER:
                    add_board_move(x, y, x - 1, y + fwd, pt);
                    add_board_move(x, y, x,     y + fwd, pt);
                    add_board_move(x, y, x + 1, y + fwd, pt);
                    add_board_move(x, y, x - 1, y - fwd, pt);
                    add_board_move(x, y, x + 1, y - fwd, pt);
                    break;
                case PieceType::GOLD:
                case PieceType::PRO_PAWN:
                case PieceType::PRO_LANCE:
                case PieceType::PRO_KNIGHT:
                case PieceType::PRO_SILVER:
                    add_board_move(x, y, x - 1, y + fwd, pt);
                    add_board_move(x, y, x,     y + fwd, pt);
                    add_board_move(x, y, x + 1, y + fwd, pt);
                    add_board_move(x, y, x - 1, y,       pt);
                    add_board_move(x, y, x + 1, y,       pt);
                    add_board_move(x, y, x,     y - fwd, pt);
                    break;
                case PieceType::BISHOP:
                    add_slide(x, y, -1, -1, pt);
                    add_slide(x, y,  1, -1, pt);
                    add_slide(x, y, -1,  1, pt);
                    add_slide(x, y,  1,  1, pt);
                    break;
                case PieceType::ROOK:
                    add_slide(x, y,  0, -1, pt);
                    add_slide(x, y,  0,  1, pt);
                    add_slide(x, y, -1,  0, pt);
                    add_slide(x, y,  1,  0, pt);
                    break;
                case PieceType::HORSE:
                    add_slide(x, y, -1, -1, pt);
                    add_slide(x, y,  1, -1, pt);
                    add_slide(x, y, -1,  1, pt);
                    add_slide(x, y,  1,  1, pt);
                    add_board_move(x, y, x,     y - 1, pt);
                    add_board_move(x, y, x,     y + 1, pt);
                    add_board_move(x, y, x - 1, y,     pt);
                    add_board_move(x, y, x + 1, y,     pt);
                    break;
                case PieceType::DRAGON:
                    add_slide(x, y,  0, -1, pt);
                    add_slide(x, y,  0,  1, pt);
                    add_slide(x, y, -1,  0, pt);
                    add_slide(x, y,  1,  0, pt);
                    add_board_move(x, y, x - 1, y - 1, pt);
                    add_board_move(x, y, x + 1, y - 1, pt);
                    add_board_move(x, y, x - 1, y + 1, pt);
                    add_board_move(x, y, x + 1, y + 1, pt);
                    break;
                case PieceType::KING:
                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            if (dx == 0 && dy == 0) continue;
                            add_board_move(x, y, x + dx, y + dy, pt);
                        }
                    }
                    break;
                default:
                    break;
            }
        }
    }

    // 2. Drop moves
    for (int pti = 1; pti <= 7; ++pti) {
        if (pos.hand[us_i][pti] <= 0) continue;
        PieceType pt = static_cast<PieceType>(pti);
        for (int y = 0; y < 9; ++y) {
            if (is_dead_square(us, pt, y)) continue;
            for (int x = 0; x < 9; ++x) {
                if (!pos.board[y][x].empty()) continue;
                if (pt == PieceType::PAWN && has_unpromoted_pawn_on_file(pos, us, x)) continue;
                out.push_back(Move{true, -1, -1, x, y, pt, false});
            }
        }
    }

    return out;
}

// Well-founded termination measure for uchifuzume mutual recursion:
// Every recursive call is triggered strictly by a non-capturing pawn drop (`P*`),
// which strictly decreases `total_hand_pawns(pos)` by 1 on the natural numbers N.
// Therefore termination is guaranteed mathematically without any numeric depth cap.
inline int total_hand_pawns(const Position& pos) {
    return pos.hand[0][static_cast<int>(PieceType::PAWN)] +
           pos.hand[1][static_cast<int>(PieceType::PAWN)];
}

// Forward declaration for mutual recursion (uchifuzume check)
inline bool has_any_legal_general_evasion(const Position& pos, const SemanticsPolicy& pol);

// Standard shogi legal moves for `pos.side` (used both for defender evasions and
// for checking whether a pawn drop is uchifuzume).
inline std::vector<Move> generate_legal_general_moves(const Position& pos,
                                                      const SemanticsPolicy& pol,
                                                      bool check_uchifuzume = true) {
    std::vector<Move> legal;
    const Color us = pos.side;
    const Color them = opp(us);
    const int cur_pawns = total_hand_pawns(pos);
    auto pseudo = generate_pseudo_legal_moves(pos);
    for (const Move& m : pseudo) {
        Position nxt = apply_move(pos, m);
        // Self-king must not remain in check
        if (in_check(nxt, us)) continue;
        // Uchifuzume check on pawn drop
        if (check_uchifuzume && m.is_drop && m.drop_pt == PieceType::PAWN) {
            if (in_check(nxt, them)) {
                bool apply_rule = (us == Color::BLACK) ||
                                  (pol.def_uchifuzume == DefUchifuzumePolicy::FORBID);
                if (apply_rule) {
                    assert(total_hand_pawns(nxt) == cur_pawns - 1);
                    if (!has_any_legal_general_evasion(nxt, pol)) {
                        continue; // uchifuzume!
                    }
                }
            }
        }
        legal.push_back(m);
    }
    return legal;
}

inline bool has_any_legal_general_evasion(const Position& pos, const SemanticsPolicy& pol) {
    const Color us = pos.side;
    const Color them = opp(us);
    const int cur_pawns = total_hand_pawns(pos);
    auto pseudo = generate_pseudo_legal_moves(pos);
    for (const Move& m : pseudo) {
        Position nxt = apply_move(pos, m);
        if (in_check(nxt, us)) continue;
        if (m.is_drop && m.drop_pt == PieceType::PAWN && in_check(nxt, them)) {
            bool apply_rule = (us == Color::BLACK) ||
                              (pol.def_uchifuzume == DefUchifuzumePolicy::FORBID);
            if (apply_rule) {
                assert(total_hand_pawns(nxt) == cur_pawns - 1);
                if (!has_any_legal_general_evasion(nxt, pol)) {
                    continue;
                }
            }
        }
        return true;
    }
    return false;
}

// Tsume-shogi legal moves for OR node (attacker BLACK): must check WHITE king
inline std::vector<Move> generate_tsume_checks(const Position& pos, const SemanticsPolicy& pol) {
    std::vector<Move> checks;
    const Color us = pos.side;
    const Color them = opp(us);
    const int cur_pawns = total_hand_pawns(pos);
    auto pseudo = generate_pseudo_legal_moves(pos);
    for (const Move& m : pseudo) {
        Position nxt = apply_move(pos, m);
        // 1. Must give check to defender king
        if (!in_check(nxt, them)) continue;
        // 2. Must not leave own king in check (double-king)
        if (in_check(nxt, us)) continue;
        // 3. Uchifuzume prohibition
        if (m.is_drop && m.drop_pt == PieceType::PAWN) {
            assert(total_hand_pawns(nxt) == cur_pawns - 1);
            if (!has_any_legal_general_evasion(nxt, pol)) continue;
        }
        checks.push_back(m);
    }
    std::sort(checks.begin(), checks.end());
    return checks;
}

// Tsume-shogi legal evasions for AND node (defender WHITE, precondition: in_check(WHITE))
inline std::vector<Move> generate_tsume_evasions(const Position& pos, const SemanticsPolicy& pol) {
    if (!in_check(pos, pos.side)) return {};
    auto evasions = generate_legal_general_moves(pos, pol, true);
    std::sort(evasions.begin(), evasions.end());
    return evasions;
}

// ============================================================================
// 4. Strict SFEN Parser & USI Move Applier
// ============================================================================

inline bool parse_sfen(const std::string& sfen, Position& pos, const SemanticsPolicy& pol,
                       std::string* err = nullptr) {
    pos = Position{};
    std::istringstream iss(sfen);
    std::string board_str, side_str, hand_str;
    if (!(iss >> board_str >> side_str >> hand_str)) {
        if (err) *err = "missing required SFEN tokens";
        return false;
    }
    std::string ply_str, extra_tok;
    if (iss >> ply_str) {
        for (char ch : ply_str) {
            if (ch < '0' || ch > '9') {
                if (err) *err = "non-numeric move count";
                return false;
            }
        }
        try {
            if (std::stoll(ply_str) < 1) {
                if (err) *err = "move count < 1";
                return false;
            }
        } catch (...) {
            if (err) *err = "move count overflow";
            return false;
        }
        if (iss >> extra_tok) {
            if (err) *err = "extra trailing token";
            return false;
        }
    }

    int x = 0, y = 0;
    bool promo = false;
    bool prev_digit = false;
    int king_cnt[2] = {0, 0};
    int board_pt_cnt[9] = {};
    bool pawn_on_file[2][9] = {};

    for (char ch : board_str) {
        if (ch == '/') {
            if (x != 9 || promo) {
                if (err) *err = "invalid rank width";
                return false;
            }
            x = 0;
            y++;
            prev_digit = false;
        } else if (ch >= '1' && ch <= '9') {
            if (promo || prev_digit) {
                if (err) *err = "consecutive digits or + before digit";
                return false;
            }
            x += (ch - '0');
            if (x > 9) {
                if (err) *err = "rank overflow";
                return false;
            }
            prev_digit = true;
        } else if (ch == '+') {
            if (promo) {
                if (err) *err = "double +";
                return false;
            }
            promo = true;
            prev_digit = false;
        } else {
            if (x >= 9 || y >= 9) {
                if (err) *err = "board coordinate out of bounds";
                return false;
            }
            Color c = (ch >= 'A' && ch <= 'Z') ? Color::BLACK : Color::WHITE;
            int ci = static_cast<int>(c);
            char u = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
            PieceType pt = PieceType::NONE;
            switch (u) {
                case 'P': pt = PieceType::PAWN; break;
                case 'L': pt = PieceType::LANCE; break;
                case 'N': pt = PieceType::KNIGHT; break;
                case 'S': pt = PieceType::SILVER; break;
                case 'G': pt = PieceType::GOLD; break;
                case 'B': pt = PieceType::BISHOP; break;
                case 'R': pt = PieceType::ROOK; break;
                case 'K': pt = PieceType::KING; break;
                default:
                    if (err) *err = "unknown piece char";
                    return false;
            }
            if (promo) {
                if (!can_promote(pt)) {
                    if (err) *err = "cannot promote piece";
                    return false;
                }
                pt = promote_pt(pt);
            }
            if (pt == PieceType::KING) {
                king_cnt[ci]++;
                board_pt_cnt[8]++;
            } else {
                board_pt_cnt[static_cast<int>(unpromote_pt(pt))]++;
                if (pt == PieceType::PAWN) {
                    if (pawn_on_file[ci][x]) {
                        if (err) *err = "initial nifu";
                        return false;
                    }
                    pawn_on_file[ci][x] = true;
                }
                if (is_dead_square(c, pt, y)) {
                    if (err) *err = "dead-end piece on board";
                    return false;
                }
            }
            pos.board[y][x] = Cell{c, pt};
            x++;
            promo = false;
            prev_digit = false;
        }
    }
    if (y != 8 || x != 9 || promo) {
        if (err) *err = "incomplete board";
        return false;
    }
    if (king_cnt[1] != 1 || king_cnt[0] > 1) {
        if (err) *err = "invalid king count";
        return false;
    }

    if (side_str == "b" || side_str == "B") pos.side = Color::BLACK;
    else if (side_str == "w" || side_str == "W") pos.side = Color::WHITE;
    else {
        if (err) *err = "invalid side";
        return false;
    }

    int explicit_white_hand[8] = {};
    bool seen_hand[2][8] = {};
    if (hand_str != "-") {
        int count = 0;
        bool has_digits = false;
        for (char ch : hand_str) {
            if (ch >= '0' && ch <= '9') {
                if (!has_digits && ch == '0') {
                    if (err) *err = "leading zero in hand";
                    return false;
                }
                has_digits = true;
                count = count * 10 + (ch - '0');
                if (count > 18) {
                    if (err) *err = "hand count > 18";
                    return false;
                }
            } else {
                if (has_digits && count < 2) {
                    if (err) *err = "1P form not allowed";
                    return false;
                }
                int n = has_digits ? count : 1;
                count = 0;
                has_digits = false;
                Color c = (ch >= 'A' && ch <= 'Z') ? Color::BLACK : Color::WHITE;
                int ci = static_cast<int>(c);
                char u = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                PieceType pt = PieceType::NONE;
                switch (u) {
                    case 'P': pt = PieceType::PAWN; break;
                    case 'L': pt = PieceType::LANCE; break;
                    case 'N': pt = PieceType::KNIGHT; break;
                    case 'S': pt = PieceType::SILVER; break;
                    case 'G': pt = PieceType::GOLD; break;
                    case 'B': pt = PieceType::BISHOP; break;
                    case 'R': pt = PieceType::ROOK; break;
                    default:
                        if (err) *err = "unknown hand piece";
                        return false;
                }
                int pti = static_cast<int>(pt);
                if (seen_hand[ci][pti]) {
                    if (err) *err = "duplicate hand piece type";
                    return false;
                }
                seen_hand[ci][pti] = true;
                if (c == Color::BLACK) {
                    pos.hand[0][pti] += n;
                } else {
                    explicit_white_hand[pti] += n;
                }
            }
        }
        if (has_digits) {
            if (err) *err = "dangling digits in hand";
            return false;
        }
    }

    for (int pt = 1; pt <= 7; ++pt) {
        int used = board_pt_cnt[pt] + pos.hand[0][pt] + explicit_white_hand[pt];
        if (used > TOTAL_PIECES[pt]) {
            if (err) *err = "piece count exceeds standard total";
            return false;
        }
        if (pol.white_hand == WhiteHandPolicy::REMAINING) {
            pos.hand[1][pt] = TOTAL_PIECES[pt] - board_pt_cnt[pt] - pos.hand[0][pt];
        } else {
            pos.hand[1][pt] = explicit_white_hand[pt];
        }
    }

    if (in_check(pos, opp(pos.side))) {
        if (err) *err = "non-mover king already in check";
        return false;
    }
    return true;
}

inline bool apply_usi_move_checked(Position& pos, const std::string& usi,
                                   const SemanticsPolicy& pol, bool require_tsume_check = false) {
    std::vector<Move> legal;
    if (require_tsume_check && pos.side == Color::BLACK) {
        legal = generate_tsume_checks(pos, pol);
    } else if (pos.side == Color::WHITE && in_check(pos, Color::WHITE)) {
        legal = generate_tsume_evasions(pos, pol);
    } else {
        legal = generate_legal_general_moves(pos, pol, true);
    }
    for (const Move& m : legal) {
        if (m.to_usi() == usi) {
            pos = apply_move(pos, m);
            return true;
        }
    }
    return false;
}

// ============================================================================
// 5. Pure Full-Width AND/OR Tree Search Oracle
// ============================================================================

enum class OracleVerdict : uint8_t {
    MATE = 0,              // Forced mate proven within max_plies
    BOUNDED_NO_MATE = 1,   // Disproven within max_plies (relied on bound exhaustion)
    UNBOUNDED_NO_MATE = 2, // Disproven without ever hitting max_plies (pure NO_CHECKS / REPETITION)
    UNKNOWN = 3            // Search aborted (node_limit / time_limit) before deciding
};

inline const char* verdict_str(OracleVerdict v) {
    switch (v) {
        case OracleVerdict::MATE:              return "MATE";
        case OracleVerdict::BOUNDED_NO_MATE:   return "BOUNDED_NO_MATE";
        case OracleVerdict::UNBOUNDED_NO_MATE: return "UNBOUNDED_NO_MATE";
        case OracleVerdict::UNKNOWN:           return "UNKNOWN";
    }
    return "UNKNOWN";
}

enum class OracleAbortReason : uint8_t {
    NONE = 0,
    NODE_LIMIT = 1,
    TIME_LIMIT = 2
};

inline const char* abort_str(OracleAbortReason r) {
    switch (r) {
        case OracleAbortReason::NONE:       return "none";
        case OracleAbortReason::NODE_LIMIT: return "node_limit";
        case OracleAbortReason::TIME_LIMIT: return "time_limit";
    }
    return "none";
}

enum class CertNodeKind : uint8_t {
    OR_CHOICE = 0,
    AND_ALL = 1,
    MATED = 2,
    OR_ALL = 3,
    AND_CHOICE = 4,
    NO_CHECKS = 5,
    REPETITION = 6,
    BOUND_EXHAUSTED = 7
};

inline const char* cert_kind_str(CertNodeKind k) {
    switch (k) {
        case CertNodeKind::OR_CHOICE:       return "OR_CHOICE";
        case CertNodeKind::AND_ALL:         return "AND_ALL";
        case CertNodeKind::MATED:           return "MATED";
        case CertNodeKind::OR_ALL:          return "OR_ALL";
        case CertNodeKind::AND_CHOICE:      return "AND_CHOICE";
        case CertNodeKind::NO_CHECKS:       return "NO_CHECKS";
        case CertNodeKind::REPETITION:      return "REPETITION";
        case CertNodeKind::BOUND_EXHAUSTED: return "BOUND_EXHAUSTED";
    }
    return "UNKNOWN";
}

struct CertNode {
    CertNodeKind kind = CertNodeKind::MATED;
    int plies_left = 0;
    std::string chosen_move; // for OR_CHOICE / AND_CHOICE
    std::unique_ptr<CertNode> single_child; // for OR_CHOICE / AND_CHOICE
    std::vector<std::pair<std::string, std::unique_ptr<CertNode>>> branches; // for AND_ALL / OR_ALL
    std::vector<size_t> matched_ancestors; // for REPETITION
};

inline void serialize_cert_node(std::ostringstream& oss, const CertNode& n) {
    oss << "{\"kind\":\"" << cert_kind_str(n.kind) << "\",\"plies_left\":" << n.plies_left;
    if (n.kind == CertNodeKind::OR_CHOICE || n.kind == CertNodeKind::AND_CHOICE) {
        oss << ",\"move\":\"" << n.chosen_move << "\",\"child\":";
        if (n.single_child) serialize_cert_node(oss, *n.single_child);
        else oss << "null";
    } else if (n.kind == CertNodeKind::AND_ALL || n.kind == CertNodeKind::OR_ALL) {
        oss << ",\"branches\":[";
        for (size_t i = 0; i < n.branches.size(); ++i) {
            if (i > 0) oss << ",";
            oss << "{\"move\":\"" << n.branches[i].first << "\",\"child\":";
            if (n.branches[i].second) serialize_cert_node(oss, *n.branches[i].second);
            else oss << "null";
            oss << "}";
        }
        oss << "]";
    } else if (n.kind == CertNodeKind::REPETITION) {
        oss << ",\"matched_ancestor_indices\":[";
        for (size_t i = 0; i < n.matched_ancestors.size(); ++i) {
            if (i > 0) oss << ",";
            oss << n.matched_ancestors[i];
        }
        oss << "]";
    }
    oss << "}";
}

struct OracleConfig {
    int max_plies = 7;
    uint64_t max_nodes = 2000000;
    double max_time_ms = 0.0; // <= 0 means unlimited
    bool exact_shortest = true; // true: explore all OR branches to guarantee exact shortest ply
    bool build_cert = false; // true: construct full-width AND/OR proof tree certificate
    SemanticsPolicy policy{};
};

struct OracleStats {
    uint64_t nodes = 0;
    uint64_t mate_leaves = 0;
    uint64_t no_check_leaves = 0;
    uint64_t rep_leaves = 0;
    uint64_t bound_exhausted_leaves = 0;
    double elapsed_ms = 0.0;
};

struct OracleResult {
    OracleVerdict verdict = OracleVerdict::UNKNOWN;
    OracleAbortReason abort_reason = OracleAbortReason::NONE;
    int plies = -1;            // Exact shortest plies if MATE & shortest_guaranteed, else upper bound
    bool shortest_guaranteed = false;
    bool path_dependent = false; // Whether any repetition cut contributed to this outcome
    int surplus_count = -1;
    std::vector<Move> pv;
    std::unique_ptr<CertNode> cert;
    OracleStats stats;
};

class FullWidthOracle {
public:
    OracleResult solve(const Position& root_pos,
                       const OracleConfig& cfg,
                       const std::vector<Position>& prefix_history = {}) {
        auto t0 = std::chrono::steady_clock::now();
        cfg_ = cfg;
        stats_ = OracleStats{};
        abort_reason_ = OracleAbortReason::NONE;
        has_deadline_ = (cfg.max_time_ms > 0.0);
        if (has_deadline_) {
            deadline_ = t0 + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                std::chrono::duration<double, std::milli>(cfg.max_time_ms));
        }

        // Build initial history stack: prefix_history contains [P_start, ..., P_{r-1}]
        // (states strictly prior to root_pos). Current state root_pos will be pushed on entry.
        path_ = prefix_history;

        NodeRes r = search(root_pos, cfg.max_plies);

        OracleResult out;
        out.verdict = r.verdict;
        out.abort_reason = abort_reason_;
        out.plies = (r.verdict == OracleVerdict::MATE) ? r.plies : -1;
        out.shortest_guaranteed = (r.verdict == OracleVerdict::MATE) ? r.shortest_exact : false;
        out.path_dependent = r.path_dep;
        out.surplus_count = (r.verdict == OracleVerdict::MATE) ? r.surplus : -1;
        out.pv = std::move(r.pv);
        if (r.verdict != OracleVerdict::UNKNOWN) {
            out.cert = std::move(r.cert);
        }
        stats_.elapsed_ms = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - t0).count();
        out.stats = stats_;
        return out;
    }

private:
    struct NodeRes {
        OracleVerdict verdict = OracleVerdict::UNKNOWN;
        int plies = 0;
        int surplus = 0;
        bool shortest_exact = true;
        bool path_dep = false;
        std::vector<Move> pv;
        std::unique_ptr<CertNode> cert;
    };

    OracleConfig cfg_;
    OracleStats stats_;
    OracleAbortReason abort_reason_ = OracleAbortReason::NONE;
    bool has_deadline_ = false;
    std::chrono::steady_clock::time_point deadline_{};
    std::vector<Position> path_;

    bool check_budget() {
        if (stats_.nodes >= cfg_.max_nodes) {
            if (abort_reason_ == OracleAbortReason::NONE) abort_reason_ = OracleAbortReason::NODE_LIMIT;
            return true;
        }
        if (has_deadline_ && (stats_.nodes & 255u) == 0) {
            if (std::chrono::steady_clock::now() >= deadline_) {
                if (abort_reason_ == OracleAbortReason::NONE) abort_reason_ = OracleAbortReason::TIME_LIMIT;
                return true;
            }
        }
        return false;
    }

    // Count how many times `pos` matches recorded ancestors in `path_`
    // under the configured HistoryContract and RepetitionKeyPolicy.
    bool is_repetition(const Position& pos, std::vector<size_t>* matched_out = nullptr) const {
        const size_t start_idx =
            (cfg_.policy.history_contract == HistoryContract::CONTRACT_A) ? 1u : 0u;
        int matches = 0;
        if (matched_out) matched_out->clear();
        for (size_t i = start_idx; i < path_.size(); ++i) {
            bool hit = false;
            if (cfg_.policy.rep_key == RepetitionKeyPolicy::EXACT) {
                hit = (pos == path_[i]);
            } else {
                // INFERIOR_HAND: board + side equal AND cur_black_hand <= anc_black_hand
                hit = pos.board_and_side_equal(path_[i]) && pos.black_hand_le(path_[i]);
            }
            if (hit) {
                if (matched_out) matched_out->push_back(i);
                matches++;
                if (matches + 1 >= cfg_.policy.rep_threshold) return true;
            }
        }
        return false;
    }

    std::unique_ptr<CertNode> make_leaf(CertNodeKind k, int plies_left,
                                        std::vector<size_t> matched = {}) const {
        if (!cfg_.build_cert) return nullptr;
        auto n = std::make_unique<CertNode>();
        n->kind = k;
        n->plies_left = plies_left;
        n->matched_ancestors = std::move(matched);
        return n;
    }

    NodeRes search(const Position& pos, int plies_left) {
        if (check_budget()) {
            return NodeRes{OracleVerdict::UNKNOWN, 0, 0, false, false, {}, nullptr};
        }
        stats_.nodes++;

        const bool is_or = (pos.side == Color::BLACK);

        // 1. Checkmate leaf (defender in check with zero legal evasions)
        if (!is_or) {
            if (!in_check(pos, Color::WHITE)) {
                // Should never happen in valid tsume search; treat defensively as unbounded no mate
                return NodeRes{OracleVerdict::UNBOUNDED_NO_MATE, 0, 0, true, false, {}, nullptr};
            }
            auto evasions = generate_tsume_evasions(pos, cfg_.policy);
            if (evasions.empty()) {
                // Even if plies_left == 0, an already-checkmated position is MATED (0 plies left).
                // Per PROOF_MODEL: a checkmated position cannot have appeared earlier on a legal path.
                std::vector<size_t> matched;
                if (is_repetition(pos, cfg_.build_cert ? &matched : nullptr)) {
                    stats_.rep_leaves++;
                    return NodeRes{OracleVerdict::UNBOUNDED_NO_MATE, 0, 0, true, true, {},
                                   make_leaf(CertNodeKind::REPETITION, plies_left, std::move(matched))};
                }
                stats_.mate_leaves++;
                return NodeRes{OracleVerdict::MATE, 0, pos.hand_total(Color::BLACK), true, false, {},
                               make_leaf(CertNodeKind::MATED, plies_left)};
            }

            // Non-mated AND node: apply terminal order policy when plies_left <= 0
            if (cfg_.policy.terminal_order == TerminalOrderPolicy::BOUND_FIRST && plies_left <= 0) {
                stats_.bound_exhausted_leaves++;
                return NodeRes{OracleVerdict::BOUNDED_NO_MATE, 0, 0, true, false, {},
                               make_leaf(CertNodeKind::BOUND_EXHAUSTED, plies_left)};
            }
            std::vector<size_t> matched;
            if (is_repetition(pos, cfg_.build_cert ? &matched : nullptr)) {
                stats_.rep_leaves++;
                return NodeRes{OracleVerdict::UNBOUNDED_NO_MATE, 0, 0, true, true, {},
                               make_leaf(CertNodeKind::REPETITION, plies_left, std::move(matched))};
            }
            if (plies_left <= 0) {
                stats_.bound_exhausted_leaves++;
                return NodeRes{OracleVerdict::BOUNDED_NO_MATE, 0, 0, true, false, {},
                               make_leaf(CertNodeKind::BOUND_EXHAUSTED, plies_left)};
            }

            // Expand ALL legal evasions (AND node)
            path_.push_back(pos);
            int worst_plies = -1;
            int worst_surplus = -1;
            bool all_mate = true;
            bool all_exact = true;
            bool any_bounded_nm = false;
            bool any_bounded_pdep = false;
            std::vector<Move> worst_pv;

            std::vector<std::pair<std::string, std::unique_ptr<CertNode>>> mate_branches;
            std::string bounded_escape_move;
            std::unique_ptr<CertNode> bounded_escape_cert;

            for (const Move& m : evasions) {
                Position nxt = apply_move(pos, m);
                NodeRes ch = search(nxt, plies_left - 1);

                if (ch.verdict == OracleVerdict::UNBOUNDED_NO_MATE) {
                    // An independent mathematical refutation wins immediately at AND node!
                    path_.pop_back();
                    std::unique_ptr<CertNode> cnode;
                    if (cfg_.build_cert) {
                        cnode = std::make_unique<CertNode>();
                        cnode->kind = CertNodeKind::AND_CHOICE;
                        cnode->plies_left = plies_left;
                        cnode->chosen_move = m.to_usi();
                        cnode->single_child = std::move(ch.cert);
                    }
                    return NodeRes{OracleVerdict::UNBOUNDED_NO_MATE, 0, 0, true, ch.path_dep, {}, std::move(cnode)};
                } else if (ch.verdict == OracleVerdict::BOUNDED_NO_MATE) {
                    all_mate = false;
                    if (!any_bounded_nm) {
                        any_bounded_nm = true;
                        if (cfg_.build_cert) {
                            bounded_escape_move = m.to_usi();
                            bounded_escape_cert = std::move(ch.cert);
                        }
                    }
                    if (ch.path_dep) any_bounded_pdep = true;
                    // Keep scanning so a later sibling with UNBOUNDED_NO_MATE can still be found.
                } else if (ch.verdict == OracleVerdict::UNKNOWN) {
                    all_mate = false;
                    if (abort_reason_ != OracleAbortReason::NONE) break;
                } else {
                    // MATE
                    if (!ch.shortest_exact) all_exact = false;
                    int cand_plies = ch.plies + 1;
                    if (cand_plies > worst_plies ||
                        (cand_plies == worst_plies && ch.surplus > worst_surplus)) {
                        worst_plies = cand_plies;
                        worst_surplus = ch.surplus;
                        worst_pv.clear();
                        worst_pv.push_back(m);
                        worst_pv.insert(worst_pv.end(), ch.pv.begin(), ch.pv.end());
                    }
                    if (cfg_.build_cert && all_mate) {
                        mate_branches.emplace_back(m.to_usi(), std::move(ch.cert));
                    }
                }
            }
            path_.pop_back();

            if (all_mate) {
                std::unique_ptr<CertNode> cnode;
                if (cfg_.build_cert) {
                    cnode = std::make_unique<CertNode>();
                    cnode->kind = CertNodeKind::AND_ALL;
                    cnode->plies_left = plies_left;
                    cnode->branches = std::move(mate_branches);
                }
                return NodeRes{OracleVerdict::MATE, worst_plies, worst_surplus, all_exact, false,
                               std::move(worst_pv), std::move(cnode)};
            }
            if (any_bounded_nm) {
                std::unique_ptr<CertNode> cnode;
                if (cfg_.build_cert) {
                    cnode = std::make_unique<CertNode>();
                    cnode->kind = CertNodeKind::AND_CHOICE;
                    cnode->plies_left = plies_left;
                    cnode->chosen_move = bounded_escape_move;
                    cnode->single_child = std::move(bounded_escape_cert);
                }
                return NodeRes{OracleVerdict::BOUNDED_NO_MATE, 0, 0, true, any_bounded_pdep, {}, std::move(cnode)};
            }
            return NodeRes{OracleVerdict::UNKNOWN, 0, 0, false, false, {}, nullptr};
        } else {
            // OR node (attacker BLACK)
            if (cfg_.policy.terminal_order == TerminalOrderPolicy::BOUND_FIRST && plies_left <= 0) {
                stats_.bound_exhausted_leaves++;
                return NodeRes{OracleVerdict::BOUNDED_NO_MATE, 0, 0, true, false, {},
                               make_leaf(CertNodeKind::BOUND_EXHAUSTED, plies_left)};
            }
            std::vector<size_t> matched;
            if (is_repetition(pos, cfg_.build_cert ? &matched : nullptr)) {
                stats_.rep_leaves++;
                return NodeRes{OracleVerdict::UNBOUNDED_NO_MATE, 0, 0, true, true, {},
                               make_leaf(CertNodeKind::REPETITION, plies_left, std::move(matched))};
            }
            auto checks = generate_tsume_checks(pos, cfg_.policy);
            if (checks.empty()) {
                stats_.no_check_leaves++;
                return NodeRes{OracleVerdict::UNBOUNDED_NO_MATE, 0, 0, true, false, {},
                               make_leaf(CertNodeKind::NO_CHECKS, plies_left)};
            }
            if (plies_left <= 0) {
                stats_.bound_exhausted_leaves++;
                return NodeRes{OracleVerdict::BOUNDED_NO_MATE, 0, 0, true, false, {},
                               make_leaf(CertNodeKind::BOUND_EXHAUSTED, plies_left)};
            }

            path_.push_back(pos);
            bool found_mate = false;
            int best_plies = std::numeric_limits<int>::max();
            int best_surplus = std::numeric_limits<int>::max();
            bool best_exact = true;
            std::vector<Move> best_pv;
            std::string best_mate_move;
            std::unique_ptr<CertNode> best_mate_cert;

            bool any_unknown = false;
            bool any_bounded_nm = false;
            bool any_pdep = false;
            std::vector<std::pair<std::string, std::unique_ptr<CertNode>>> nomate_branches;

            for (const Move& m : checks) {
                Position nxt = apply_move(pos, m);
                NodeRes ch = search(nxt, plies_left - 1);

                if (ch.verdict == OracleVerdict::MATE) {
                    int cand_plies = ch.plies + 1;
                    if (!found_mate || cand_plies < best_plies ||
                        (cand_plies == best_plies && ch.surplus < best_surplus)) {
                        found_mate = true;
                        best_plies = cand_plies;
                        best_surplus = ch.surplus;
                        best_exact = ch.shortest_exact;
                        best_pv.clear();
                        best_pv.push_back(m);
                        best_pv.insert(best_pv.end(), ch.pv.begin(), ch.pv.end());
                        if (cfg_.build_cert) {
                            best_mate_move = m.to_usi();
                            best_mate_cert = std::move(ch.cert);
                        }
                    }
                    if (!cfg_.exact_shortest) {
                        path_.pop_back();
                        std::unique_ptr<CertNode> cnode;
                        if (cfg_.build_cert) {
                            cnode = std::make_unique<CertNode>();
                            cnode->kind = CertNodeKind::OR_CHOICE;
                            cnode->plies_left = plies_left;
                            cnode->chosen_move = best_mate_move;
                            cnode->single_child = std::move(best_mate_cert);
                        }
                        return NodeRes{OracleVerdict::MATE, best_plies, best_surplus, false, false,
                                       std::move(best_pv), std::move(cnode)};
                    }
                } else if (ch.verdict == OracleVerdict::UNBOUNDED_NO_MATE) {
                    if (ch.path_dep) any_pdep = true;
                    if (cfg_.build_cert && !found_mate) {
                        nomate_branches.emplace_back(m.to_usi(), std::move(ch.cert));
                    }
                } else if (ch.verdict == OracleVerdict::BOUNDED_NO_MATE) {
                    any_bounded_nm = true;
                    if (ch.path_dep) any_pdep = true;
                    if (cfg_.build_cert && !found_mate) {
                        nomate_branches.emplace_back(m.to_usi(), std::move(ch.cert));
                    }
                } else {
                    any_unknown = true;
                    if (abort_reason_ != OracleAbortReason::NONE) break;
                }
            }
            path_.pop_back();

            if (found_mate) {
                bool exact = best_exact && (!any_unknown || best_plies == 1);
                std::unique_ptr<CertNode> cnode;
                if (cfg_.build_cert) {
                    cnode = std::make_unique<CertNode>();
                    cnode->kind = CertNodeKind::OR_CHOICE;
                    cnode->plies_left = plies_left;
                    cnode->chosen_move = best_mate_move;
                    cnode->single_child = std::move(best_mate_cert);
                }
                return NodeRes{OracleVerdict::MATE, best_plies, best_surplus, exact, false,
                               std::move(best_pv), std::move(cnode)};
            }
            if (any_unknown) {
                return NodeRes{OracleVerdict::UNKNOWN, 0, 0, false, any_pdep, {}, nullptr};
            }
            std::unique_ptr<CertNode> cnode;
            if (cfg_.build_cert) {
                cnode = std::make_unique<CertNode>();
                cnode->kind = CertNodeKind::OR_ALL;
                cnode->plies_left = plies_left;
                cnode->branches = std::move(nomate_branches);
            }
            if (any_bounded_nm) {
                return NodeRes{OracleVerdict::BOUNDED_NO_MATE, 0, 0, true, any_pdep, {}, std::move(cnode)};
            }
            return NodeRes{OracleVerdict::UNBOUNDED_NO_MATE, 0, 0, true, any_pdep, {}, std::move(cnode)};
        }
    }
};

// ============================================================================
// 6. Independent PV Verifier & Boundary Sweep Helpers
// ============================================================================

inline bool verify_pv_independently(const Position& root_pos,
                                    const std::vector<std::string>& usi_moves,
                                    const SemanticsPolicy& pol,
                                    std::string& detail) {
    Position cur = root_pos;
    for (size_t i = 0; i < usi_moves.size(); ++i) {
        const bool is_atk = (cur.side == Color::BLACK);
        auto legal = is_atk ? generate_tsume_checks(cur, pol) : generate_tsume_evasions(cur, pol);
        bool found = false;
        Move chosen{};
        for (const Move& m : legal) {
            if (m.to_usi() == usi_moves[i]) {
                chosen = m;
                found = true;
                break;
            }
        }
        if (!found) {
            detail = "illegal move at ply " + std::to_string(i + 1) + ": " + usi_moves[i];
            return false;
        }
        cur = apply_move(cur, chosen);
    }
    if (cur.side != Color::WHITE || !in_check(cur, Color::WHITE)) {
        detail = "terminal position is not defender-in-check";
        return false;
    }
    auto evasions = generate_tsume_evasions(cur, pol);
    if (!evasions.empty()) {
        detail = "terminal position is not checkmate (" + std::to_string(evasions.size()) + " evasions remain)";
        return false;
    }
    detail = "ok";
    return true;
}

inline std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (c == '\n') out += "\\n";
        else out += c;
    }
    return out;
}

inline std::string format_result_json(const std::string& sfen,
                                      int max_plies,
                                      const OracleConfig& cfg,
                                      const OracleResult& r) {
    std::ostringstream oss;
    oss << "{"
        << "\"sfen\":\"" << json_escape(sfen) << "\","
        << "\"max_plies\":" << max_plies << ","
        << "\"verdict\":\"" << verdict_str(r.verdict) << "\","
        << "\"abort_reason\":\"" << abort_str(r.abort_reason) << "\","
        << "\"plies\":" << r.plies << ","
        << "\"shortest_guaranteed\":" << (r.shortest_guaranteed ? "true" : "false") << ","
        << "\"path_dependent\":" << (r.path_dependent ? "true" : "false") << ","
        << "\"surplus_count\":" << r.surplus_count << ","
        << "\"pv\":[";
    for (size_t i = 0; i < r.pv.size(); ++i) {
        if (i > 0) oss << ",";
        oss << "\"" << r.pv[i].to_usi() << "\"";
    }
    oss << "],"
        << "\"stats\":{"
        << "\"nodes\":" << r.stats.nodes << ","
        << "\"mate_leaves\":" << r.stats.mate_leaves << ","
        << "\"no_check_leaves\":" << r.stats.no_check_leaves << ","
        << "\"rep_leaves\":" << r.stats.rep_leaves << ","
        << "\"bound_exhausted_leaves\":" << r.stats.bound_exhausted_leaves << ","
        << "\"elapsed_ms\":" << std::fixed << std::setprecision(3) << r.stats.elapsed_ms
        << "},"
        << "\"policy\":" << cfg.policy.to_json()
        << "}";
    return oss.str();
}

// ============================================================================
// 7. Built-in Oracle Self-Tests (Rules, Path Dependence, Bounds, Semantics)
// ============================================================================

inline int run_self_tests() {
    int passed = 0, failed = 0;
    auto check = [&](const std::string& name, bool cond, const std::string& info = "") {
        if (cond) {
            ++passed;
            std::cout << "[PASS] " << name << "\n";
        } else {
            ++failed;
            std::cout << "[FAIL] " << name << (info.empty() ? "" : " : " + info) << "\n";
        }
    };

    FullWidthOracle oracle;

    // 1. Mate in 1 (head gold)
    {
        Position p;
        OracleConfig cfg; cfg.max_plies = 3;
        bool ok = parse_sfen("4k4/9/4G4/9/9/9/9/9/9 b G 1", p, cfg.policy);
        auto r = oracle.solve(p, cfg);
        check("O01_mate1_head_gold", ok && r.verdict == OracleVerdict::MATE && r.plies == 1 && r.shortest_guaranteed);
    }

    // 2. Uchifuzume prohibited (pawn drop is the only check, illegal -> UNBOUNDED_NO_MATE)
    {
        Position p;
        OracleConfig cfg; cfg.max_plies = 3;
        bool ok = parse_sfen("7lk/7p1/8K/9/9/9/9/9/9 b P 1", p, cfg.policy);
        auto r = oracle.solve(p, cfg);
        check("O02_uchifuzume_illegal", ok && r.verdict == OracleVerdict::UNBOUNDED_NO_MATE);
    }

    // 3. Avoid uchifuzume in 3 plies
    {
        Position p;
        OracleConfig cfg; cfg.max_plies = 5;
        bool ok = parse_sfen("7kl/9/7G1/9/9/9/9/9/9 b RP 1", p, cfg.policy);
        auto r = oracle.solve(p, cfg);
        check("O03_avoid_uchifuzume_3ply", ok && r.verdict == OracleVerdict::MATE && r.plies == 3);
    }

    // 4. Ply boundary distinction: 3-ply mate at max_plies=1 -> BOUNDED_NO_MATE; at max_plies=3 -> MATE(3)
    {
        Position p;
        OracleConfig cfg; cfg.max_plies = 1;
        bool ok = parse_sfen("7kl/9/7G1/9/9/9/9/9/9 b RP 1", p, cfg.policy);
        auto r1 = oracle.solve(p, cfg);
        cfg.max_plies = 2;
        auto r2 = oracle.solve(p, cfg);
        cfg.max_plies = 3;
        auto r3 = oracle.solve(p, cfg);
        check("O04_ply_boundary_1_2_3",
              ok && r1.verdict == OracleVerdict::BOUNDED_NO_MATE &&
              r2.verdict == OracleVerdict::BOUNDED_NO_MATE &&
              r3.verdict == OracleVerdict::MATE && r3.plies == 3);
    }

    // 5. Unbounded no mate vs Bounded no mate (no legal checks at all)
    {
        Position p;
        OracleConfig cfg; cfg.max_plies = 1;
        bool ok = parse_sfen("4k4/9/9/9/9/9/9/9/9 b - 1", p, cfg.policy);
        auto r = oracle.solve(p, cfg);
        check("O05_no_checks_unbounded_nomate", ok && r.verdict == OracleVerdict::UNBOUNDED_NO_MATE);
    }

    // 6. Repetition (perpetual check) -> UNBOUNDED_NO_MATE with path_dependent=true
    {
        Position p;
        OracleConfig cfg; cfg.max_plies = 7;
        bool ok = parse_sfen("8k/9/7G1/9/9/9/9/9/9 b - 1", p, cfg.policy);
        // Only gold at 2c checking 1a king? No, 2c gold doesn't check 1a directly; put gold at 2b or rook.
        // Better: king on 1a, rook on 2b, white pawn on 1c blocking? Let's use king on 1a, gold on 2c, black gold in hand? No, just king on 1a, white pawn on 1c, black gold on 2b -> 2b2a / 1a1b loop:
        // Wait: 8k/7G1/8p/9/9/9/9/9/9 b - 1 -> 2b is already checking 1a (illegal initial SFEN).
        // Use 8k/9/7G1/8p/9/9/9/9/9 b - 1: Black plays 2c2b (check), White plays 1a1b, Black 2b2c (not check).
        // Perpetual check example: 7k1/9/7S1/9/9/9/9/9/9 b - 1 -> no mate, finite checks.
        // True perpetual check loop: King on 9a, white gold on 7a, white pawns on 7b, 8c, 9c; black rook on 9b? Wait:
        // King 1a, white lance 1c (blocks 1c), white rook 3a, white pawns 3b,3c; black rook on 2b -> 2b2a (check), 1a1b, 2a2b (check), 1b1a (back to root!).
        ok = parse_sfen("6r1k/6pR1/6p1l/9/9/9/9/9/9 b - 1", p, cfg.policy);
        // Wait: rook on 2b doesn't check 1a. Rook moves 2b2a+ (dragon checks 1a), 1a1b, 2a2b? No, 2b2a (unpromoted) checks 1a, 1a1b, 2a2b checks 1b, 1b1a -> exact loop back to root!
        // Make sure 2b2a+ also doesn't mate: 1a1b, 2a2b? Dragon on 2a covers 1b! So put white rook on 3a covering 2a? No, 3a rook would capture 2a.
        // Put black gold on 2c, white king on 1a, white pawns on 1c, 3a, 3b -> no, even simpler:
        // 8k/6p2/7Rp/9/9/9/9/9/9 b - 1 -> 2c2a checks? No, 2c1c is white pawn.
        // Let's test HistoryContract B vs A cleanly with a forced 2-ply cycle back to P_start:
        // King at 1a, White pawns at 3a,3b,1c; Black Rook at 2c? Wait:
        // P_start: "8k/8p/9/9/9/9/9/9/8R b - 1" -> Black has rook on 1i, no.
        // Simplest 4-ply perpetual check cycle:
        // King at 1a, White pawn at 3b, White pawn at 3a, Black Rook at 2i (cannot promote on 2c/2b? No, 2b is promo zone).
        // Use a Gold! Gold cannot promote.
        // King at 1a, White Silver at 3a, White Pawns at 3b, 3c; Black Gold at 2c:
        // Wait: 2c->2b checks 1a. King -> 1b. Gold 2b->2a doesn't check 1b.
        // Use King at 5a, White pawns at 3a,3b,7a,7b, Black Rook at 5i? No, rook on 5i is already checking 5a.
        // Use King at 5a, Black Gold at 4c, Black Gold at 6c -> no, use 1-step loop via prefix_history!
        // Even better: King at 9a, Black Horse at 7c, White pawns at 8c, 9c -> 7c8b (check), 9a9b, 8b7c (check), 9b9a (revisits P_start!).
        // Check: Horse at 7c attacks 8b, 9a? Wait: 7c->9a is diagonal! So Horse at 7c already checks 9a.
        // Put Horse at 7d (doesn't check 9a): 7d8c (check? 8c->9b no, 8c->9a no).
        // Put Horse at 8d: 8d8b (doesn't reach).
        // Put Bishop at 7b (attacks 8a, 9c, not 9a): 7b8a (unpromoted, checks 9a? No, 8a->9a is orthogonal!).
        // Put Dragon at 7b (attacks 7-file, b-rank, 8a, 8c, 6a, 6c -> doesn't attack 9a!):
        //   1. 7b8a (checks 9a orthogonally) -> 9a9b
        //   2. 8a7b (checks 9b orthogonally via b-rank!) -> 9b9a (EXACT P_start!)
        // Wait: on 8a, Dragon also attacks 9b diagonally! So 9a9b is illegal.
        // Put Rook (unpromoted? No, in promo zone) -> Rook on 7d (outside promo zone y=3):
        //   King at 9e (y=4, x=0). Rook at 8f (y=5, x=1).
        //   1. 8f9f (checks 9e!) -> 9e9d (king moves up)
        //   2. 9f8f? Doesn't check 9d.
        //   Instead: King at 5e (x=4,y=4), Black Rook at 4f (x=5,y=5):
        //   1. 4f5f (checks 5e) -> 5e4e -> 5f4f (checks 4e) -> 4e5e (EXACT P_start!).
        //   Surround 5e/4e so only 5e<->4e is safe: put white pawns/lances or black gold?
        //   With empty board and `max_plies = 4`, if Black plays 4f5f, White plays 5e4e, Black plays 5f4f, White plays 4e5e -> back to P_start!
        ok = parse_sfen("9/9/9/9/4k4/3R5/9/9/9 b - 1", p, cfg.policy);
        // Test ContractB vs ContractA on a 4-ply revisit to P_start:
        // Force P_start to be revisited via prefix_history = [P_start]
        Position p_mid = p;
        bool m1 = apply_usi_move_checked(p_mid, "6f5f", cfg.policy, true);  // 4f is x=3 (file 6), y=5 (rank f)
        bool m2 = apply_usi_move_checked(p_mid, "5e6e", cfg.policy, false);
        bool m3 = apply_usi_move_checked(p_mid, "5f6f", cfg.policy, true);
        bool m4 = apply_usi_move_checked(p_mid, "6e5e", cfg.policy, false);
        check("O06_cycle_back_to_start", ok && m1 && m2 && m3 && m4 && (p_mid == p));

        // Now test HistoryContract B vs A directly:
        // If prefix_history = [P_start, P_1, P_2, P_3] and root_pos = P_start (4th ply):
        // Under ContractB: P_start is in Rec_B -> immediate REPETITION (UNBOUNDED_NO_MATE, rep_leaves=1)
        // Under ContractA: P_start (index 0) is excluded from Rec_A -> not yet repetition at root!
        Position p_start;
        parse_sfen("4k4/9/4G4/9/9/9/9/9/9 b G 1", p_start, cfg.policy);
        // Suppose P_start is in prefix_history[0], and we evaluate P_start again at depth 0:
        std::vector<Position> hist = {p_start};
        OracleConfig cfg_b; cfg_b.max_plies = 1; cfg_b.policy.history_contract = HistoryContract::CONTRACT_B;
        OracleConfig cfg_a; cfg_a.max_plies = 1; cfg_a.policy.history_contract = HistoryContract::CONTRACT_A;
        auto rb = oracle.solve(p_start, cfg_b, hist);
        auto ra = oracle.solve(p_start, cfg_a, hist);
        check("O07_history_contract_B_vs_A",
              rb.verdict == OracleVerdict::UNBOUNDED_NO_MATE && rb.path_dependent && rb.stats.rep_leaves == 1 &&
              ra.verdict == OracleVerdict::MATE && ra.plies == 1);

        // Test rep_threshold 2 vs 4 on the same history:
        OracleConfig cfg_r4; cfg_r4.max_plies = 1; cfg_r4.policy.rep_threshold = 4;
        auto rr4 = oracle.solve(p_start, cfg_r4, hist);
        check("O08_rep_threshold_2_vs_4",
              rb.verdict == OracleVerdict::UNBOUNDED_NO_MATE &&
              rr4.verdict == OracleVerdict::MATE && rr4.plies == 1);

        // Test rep_key EXACT vs INFERIOR_HAND:
        // Ancestor has 2G in hand; current state has same board & side but 1G in hand (strictly inferior).
        Position p_anc;
        parse_sfen("4k4/9/4G4/9/9/9/9/9/9 b 2G 1", p_anc, cfg.policy);
        std::vector<Position> hist_inf = {p_anc};
        OracleConfig cfg_ex; cfg_ex.max_plies = 1; cfg_ex.policy.rep_key = RepetitionKeyPolicy::EXACT;
        OracleConfig cfg_in; cfg_in.max_plies = 1; cfg_in.policy.rep_key = RepetitionKeyPolicy::INFERIOR_HAND;
        auto rex = oracle.solve(p_start, cfg_ex, hist_inf);
        auto rin = oracle.solve(p_start, cfg_in, hist_inf);
        check("O09_rep_key_exact_vs_inferior_hand",
              rex.verdict == OracleVerdict::MATE && rex.plies == 1 &&
              rin.verdict == OracleVerdict::UNBOUNDED_NO_MATE && rin.path_dependent);
    }

    // 10. WhiteHandPolicy REMAINING vs EXPLICIT (discovered distant rook check with interpose squares)
    {
        // 5a=k, 4a=l, 6a=l, 4b=p, 6b=p, 5d=G, 5e=R.
        // Black moves 5d Gold off 5-file -> discovered check from 5e Rook along 5-file.
        // With EXPLICIT (empty white hand): no interposition -> MATE in 1.
        // With REMAINING (white has pieces): white interposes on 5b/5c/5d -> BOUNDED_NO_MATE at max_plies=3.
        std::string sfen = "3lkl3/3p1p3/9/4G4/4R4/9/9/9/9 b - 1";
        Position p_rem, p_exp;
        OracleConfig cfg_rem; cfg_rem.max_plies = 3; cfg_rem.policy.white_hand = WhiteHandPolicy::REMAINING;
        OracleConfig cfg_exp; cfg_exp.max_plies = 3; cfg_exp.policy.white_hand = WhiteHandPolicy::EXPLICIT;
        bool ok1 = parse_sfen(sfen, p_rem, cfg_rem.policy);
        bool ok2 = parse_sfen(sfen, p_exp, cfg_exp.policy);
        auto r_rem = oracle.solve(p_rem, cfg_rem);
        auto r_exp = oracle.solve(p_exp, cfg_exp);
        check("O10_white_hand_remaining_vs_explicit",
              ok1 && ok2 &&
              r_rem.verdict == OracleVerdict::BOUNDED_NO_MATE &&
              r_exp.verdict == OracleVerdict::MATE && r_exp.plies == 1);
    }

    // 11. Node limit -> UNKNOWN (never false NO_MATE)
    {
        Position p;
        OracleConfig cfg; cfg.max_plies = 5; cfg.max_nodes = 2;
        bool ok = parse_sfen("7kl/9/7G1/9/9/9/9/9/9 b RP 1", p, cfg.policy);
        auto r = oracle.solve(p, cfg);
        check("O11_node_limit_unknown",
              ok && r.verdict == OracleVerdict::UNKNOWN && r.abort_reason == OracleAbortReason::NODE_LIMIT);
    }

    // 12. Double-king: attacker cannot leave own king in check
    {
        // White king at 1a, Black king at 9i, White rook at 9a, Black gold at 9h (pinned to Black king!),
        // Black also has Gold in hand. Moving 9h gold exposes Black king to 9a rook -> illegal.
        // Only G*2a/G*1b is legal.
        Position p;
        OracleConfig cfg; cfg.max_plies = 1;
        bool ok = parse_sfen("r7k/9/8G/9/9/9/9/G8/K8 b G 1", p, cfg.policy);
        auto checks = generate_tsume_checks(p, cfg.policy);
        bool moved_pinned_gold = false;
        for (const Move& m : checks) {
            if (!m.is_drop && m.from_x == 0 && m.from_y == 7) moved_pinned_gold = true;
        }
        auto r = oracle.solve(p, cfg);
        check("O12_double_king_self_check_guard",
              ok && !moved_pinned_gold && r.verdict == OracleVerdict::MATE && r.plies == 1);
    }

    // 13. Double-king: defender pawn-drop interposition uchifuzume policy (FORBID vs ALLOW)
    {
        // White king at 5a, White golds at 4a, 6a; Black Rook at 5e (wait: initial check!).
        // Setup before check: White king at 5a, White golds at 4a, 6a; Black king at 5c surrounded by
        // White silver/gold? If White drops pawn at 5b, it blocks 5e rook AND checks 5c Black king!
        // Surround Black king at 5c so White P*5b is mate on Black king:
        // Black king at 5c (x=4,y=2); White rooks/golds covering 4b,6b,4c,6c,4d,5d,6d.
        // Put White Golds at 4d, 6d (cover 4c,5c,6c? No, white gold at 4d covers 5d,5e,4e,3e,3d,4c — not 5c).
        // Put White King at 5a, White Golds at 4a, 6a; Black King at 5c, White Golds at 4b, 6b (wait: white gold at 4b covers 5c! That's initial check on Black king).
        // Instead: White Golds at 4d, 6d (cover 4d..6d), White Pawns at 4c, 6c (no, black can capture).
        // Put Black pieces blocking Black king's escapes: Black Pawns at 4b, 6b, 4c, 6c, 4d, 5d, 6d (nifu? Use Lances/Knights/Silvers!).
        // Black pieces at 4b(N), 6b(N), 4c(L), 6c(L), 4d(N), 5d(G), 6d(N); White Rook at 1c? No, then 5c is in check.
        // Put White Gold at 5a's side? No, if White drops P*5b, White Pawn at 5b needs support so Black King can't capture 5b!
        // Support 5b from 4a and 6a (White Golds at 4a and 6a cover 5b!).
        // And Black King at 5c is surrounded on all 7 other squares by Black pieces (cannot move there, cannot capture 5b because 4a/6a golds defend it, and no Black piece can capture 5b!).
        // Wait: Black's 5d Gold doesn't attack 5b; Black's 4b/6b Knights don't attack 5b; Black's 4c/6c Lances don't attack 5b; Black's 4d/6d Knights don't attack 5b!
        // Now Black drops Rook at 5e (wait: 5d has Black Gold, so put Black Rook at 5d? No, 5d must be empty or Rook moves to 5e? Wait: if 5d is Black Rook, 5c is between 5a and 5d, so 5d Rook doesn't check 5a!).
        // Ah! Put White King at 5a, Black King at 5c, and Black Rook drops on 5b? No, interpose square must be 5b!
        // For 5b to be between White King (5a) and attacker, attacker must be on 5c..5i! Since Black King is at 5c, attacker can't be on 5d..5i (blocked by Black King).
        // So put attacker on diagonal! Black Bishop drops at 3c (x=6,y=2) -> checks 5a via 4b!
        // Wait: 4b is the interpose square! Put Black King at 4c (x=5,y=2)!
        // Let's check geometry:
        //   White King at 5a (x=4,y=0), White Golds at 4a (x=5,y=0) and 6a (x=3,y=0).
        //   4a Gold (WHITE) moves fwd=+1: attacks 5a,3a,5b,4b,3b (so 4b IS defended by 4a Gold!).
        //   Wait: 4b is directly north of 4c (Black King)!
        //   So if White drops P*4b to block Black's Bishop at 3c (x=6,y=2):
        //     - 4b is between 5a(4,0) and 3c(6,2): yes! (5,1) = 4b.
        //     - White Pawn at 4b(5,1) attacks 4c(5,2) = Black King!
        //     - White Gold at 4a(5,0) defends 4b(5,1), so Black King cannot take 4b!
        //     - Surround Black King at 4c(5,2) with Black pieces that cannot take 4b:
        //       3b(6,1)=N, 5b(4,1)=N, 3c(6,2)=empty(Bishop drops here!), 5c(4,2)=L,
        //       3d(6,3)=N, 4d(5,3)=L, 5d(4,3)=N.
        //     - Wait: Black Bishop at 3c(6,2) CAN capture 4b(5,1)! So P*4b wouldn't mate Black King if 3c Bishop can take 4b.
        //     - Use a Black Bishop at 2d (x=7,y=3) checking 5a(4,0) through 3c(6,2) and 4b(5,1), and put a White Gold at 4a defending 4b, while Black Bishop at 2d is pinned? Even simpler: 3c is empty, Black drops Bishop at 2d... no, 2d Bishop can still take 4b!
        //     - Make Black's checking piece unable to take 4b? A slider checking through 4b ALWAYS attacks 4b!
        //     - UNLESS Black's 2d Bishop is pinned to Black King at 4c? No, 2d and 4c aren't aligned.
        //     - Can a slider check 5a through 4b while being pinned to Black King?
        //       Wait: Black King at 4c(5,2), White Rook at 4i(5,8) -> pins anything on 4-file.
        //       No, if Black Bishop at 3c(6,2) is pinned by White Rook at 1c(8,2) to Black King at 4c(5,2)!!
        //       YES!! Look at rank c (y=2): Black King at 4c(5,2), Black Bishop at 3c(6,2), White Rook at 1c(8,2)!
        //       Then Black Bishop at 3c is PINNED horizontally on rank c, so it CANNOT capture 4b(5,1)!!
        //       Brilliant! Let's verify:
        //       Initially: Black Bishop at 3d(6,3) -> moves to 3c(6,2) (wait: if 3c is empty initially, 1c Rook already checks 4c King!).
        //       So start with Black Gold/Pawn at 3c? No, start with Black Bishop ALREADY at 3c? No, then 5a is already in check.
        //       Wait: Black has Black King at 4c, Black Bishop at 2d(7,3) -> no, discovered check!
        //       Start with White King at 5a(4,0), Black Bishop at 2d(7,3) (blocked by Black Silver at 3c(6,2)? No, 3c is on rank c).
        //       Put White Rook at 1d(8,3), Black Bishop at 2d(7,3), Black King at 4d(5,3)? No, then P*4b doesn't check 4d.
        //       Put White Rook at 8e(1,4), Black King at 4c(5,2)... wait: pin 2d(7,3) to 4c(5,2) isn't on a line.
        //       Pin 3c(6,2) to 4c(5,2) via White Rook at 1c(8,2):
        //       Initial position (before Black's check): White King at 5a(4,0), Black Bishop at 3c(6,2) is blocked by... Black Knight at 4b(5,1)!
        //       1. Black moves 4b Knight? Wait: Knight at 4b(5,1) cannot move (y=1 is dead for Black Knight).
        //       Use Black Gold at 4b(5,1) -> moves to 5b(4,1) (gives discovered check from 3c Bishop AND direct check from 5b Gold? No, that's double check, no interposition).
        //       Instead: Black Gold at 4b(5,1) moves to 3b(6,1) (discovered check ONLY from 3c Bishop to 5a King!).
        //       Wait: then 3b Gold can capture 4b! So use Black Silver at 4b moving to 3a(6,0) (unpromoted Silver at 3a does NOT attack 4b!).
        //       Let's verify!
        //       - White King at 5a(4,0), White Golds at 4a(5,0), 6a(3,0) (covering 5b,4b,6b, and blocking 4a,6a).
        //         Wait: 5a King can't escape to 5b because 6a Gold? No, White Gold doesn't block White King from 5b, Black piece must cover 5b.
        //         Put Black Pawn at 5c(4,2) -> covers 5b! Wait: 5b is covered by Black Pawn at 5c(4,2)? No, Black Pawn at 5c covers 5b(4,1)!
        //       - White Rook at 1c(8,2) pins Black Bishop at 3c(6,2) to Black King at 4c(5,2).
        //       - Black Silver at 4b(5,1) moves to 3a(6,0) (unpromoted, attacks 4a? Doesn't matter, doesn't attack 4b!).
        //         Wait: 4b->3a is legal for Black Silver (dx=+1, dy=-1).
        //         At 3a(6,0), Black Silver attacks 4a(5,0)? No, Black Silver at (6,0) attacks (5,-1),(6,-1),(7,-1) off-board and (5,1)=4b! Oh, Silver attacks diagonally backwards!
        //         Use Black Pawn at 4b(5,1) -> moves to 4a+ (captures 4a)? No.
        //         Use Black Lance at 4b? No, moves north.
        //         Use Black Gold at 4b(5,1) -> moves to 3a(6,0): Black Gold at (6,0) attacks (5,0)=4a, (7,0)=2a, (6,1)=3b — NOT (5,1)=4b!!
        //         YES!! Gold at 3a does NOT attack 4b!
        //       - Let's check Black King at 4c(5,2) escapes when White drops P*4b(5,1):
        //         Surrounding squares of 4c(5,2):
        //         5b(4,1)=Black Pawn (Wait: Black Pawn at 5b covers 5a? No, 5b is next to 5a). Put Black Lance at 5b(4,1)? Then it checks 5a!
        //         Put Black Knight at 5b(4,1)? Dead square for Black Knight.
        //         Put Black Gold at 5b(4,1)? Attacks 5a.
        //         Put Black Silver at 5b(4,1)? Attacks 5a.
        //         Wait: White King is at 5a(4,0), so ANY Black piece on 5b? A Black Bishop at 5b(4,1) does NOT attack 5a(4,0)!
        //         And 5b Bishop attacks 4c? No, 4c is orthogonal. 5b Bishop attacks 4a, 6a, 4c? No! (4,1)->(5,2) IS diagonal!
        //         Wait: 5b(4,1) to 4b(5,1) is orthogonal, so Black Bishop at 5b does NOT attack 4b(5,1)!
        //         And put Black Silver at 5c(4,2) (attacks 4b? (4,2)->(5,1) YES!). Put Black Lance at 5c(4,2) (does NOT attack 4b!).
        //         Put Black Lance at 3d(6,3), Black Lance at 4d(5,3), Black Lance at 5d(4,3) (none attacks 4b!).
        //         Put Black Pawn at 3b(6,1)? No, 3a Gold covers 3b.
        //         Let's test this exact position in unit test with WhiteHandPolicy::EXPLICIT (White has ONLY 1 pawn in hand)!
        //         If DEF_UCHIFUZUME == FORBID: White has no legal evasion (P*4b is uchifuzume!) -> Black wins in 1 ply (4b3a)!
        //         If DEF_UCHIFUZUME == ALLOW: White can drop P*4b (which actually mates Black, or at least avoids mate in 1) -> NOT mate in 1!
        //       Let's double check 5a King escapes after 4b3a:
        //         4a: White Gold (occupied)
        //         6a: White Gold (occupied)
        //         6b: White Gold? Put White Pawn at 6b (occupied)
        //         5b: Black Bishop (defended by Black Lance at 5c! Wait: 5b is defended by 5c Lance, so 5a King cannot capture 5b!)
        //         4b: attacked by 3c Bishop! So 5a King cannot move to 4b!
        //         Can White capture 3c Bishop? 4a Gold doesn't attack 3c; 1c Rook CAN capture 3c!
        //         Put a White Pawn at 2c(7,2)? No, then 1c Rook doesn't pin 3c Bishop!
        //         Put a Black Pawn at 2c? No, then 1c Rook doesn't pin 3c Bishop!
        //         Aha, if 1c Rook pins 3c Bishop, 1c Rook can capture 3c Bishop!
        //         So just give White ONLY the P*4b test at the AND node directly (generate_tsume_evasions)!
        //         Even cleaner: test `generate_tsume_evasions` directly on the position where 3c Bishop is checking 5a King,
        //         White has ONLY 1 pawn in hand, and compare `FORBID` vs `ALLOW` for `P*4b`!
        std::string sfen_du = "3gkg3/4B4/4LKB1r/4LLL2/9/9/9/9/9 w p 1";
        // Rank 1 (y=0): 3 empty (9a,8a,7a), g(6a), k(5a), g(4a), 3 empty -> 3gkg3
        // Rank 2 (y=1): 4 empty (9b,8b,7b,6b), B(5b), 4 empty (4b,3b,2b,1b) -> 4B4
        // Rank 3 (y=2): 4 empty, L(5c), K(4c), B(3c), 1 empty(2c), r(1c) -> 4LKB1r
        // Rank 4 (y=3): 4 empty, L(5d), L(4d), L(3d), 2 empty -> 4LLL2
        // Wait: 3c(6,2) Black Bishop attacks 4b(5,1) and 5a(4,0) = White King!
        // Does 1c White Rook attack 4c Black King? 3c Black Bishop is between 1c and 4c -> pins 3c Bishop!
        // Does Black King at 4c(5,2) have any move if White drops P*4b(5,1)?
        //   5b(4,1)=B, 4b(5,1)=p(defended by 4a gold), 3b(6,1)=empty! Put Black Pawn at 3b(6,1)? No, Black Pawn at 3b doesn't attack 4b!
        //   Let's put Black Pawn at 3b(6,1): Rank 2 = "4B1P2"
        sfen_du = "3gkg3/4B1P2/4LKB1r/4LLL2/9/9/9/9/9 w p 1";
        Position p_f, p_a;
        SemanticsPolicy pol_f; pol_f.white_hand = WhiteHandPolicy::EXPLICIT; pol_f.def_uchifuzume = DefUchifuzumePolicy::FORBID;
        SemanticsPolicy pol_a; pol_a.white_hand = WhiteHandPolicy::EXPLICIT; pol_a.def_uchifuzume = DefUchifuzumePolicy::ALLOW;
        bool ok_f = parse_sfen(sfen_du, p_f, pol_f);
        bool ok_a = parse_sfen(sfen_du, p_a, pol_a);
        auto ev_f = generate_tsume_evasions(p_f, pol_f);
        auto ev_a = generate_tsume_evasions(p_a, pol_a);
        auto has_p4b = [](const std::vector<Move>& ms) {
            for (const auto& m : ms) if (m.to_usi() == "P*4b") return true;
            return false;
        };
        check("O13_def_uchifuzume_policy_forbid_vs_allow",
              ok_f && ok_a && !has_p4b(ev_f) && has_p4b(ev_a));
    }

    // 14. Strict SFEN validation (reject malformed inputs)
    {
        Position p;
        SemanticsPolicy pol;
        bool r1 = !parse_sfen("4k4/9/4G4/9/9/9/9/9/9 b 0P 1", p, pol);
        bool r2 = !parse_sfen("4k4/9/4G4/9/9/9/9/9/9 b 1P 1", p, pol);
        bool r3 = !parse_sfen("4k4/9/4G4/9/9/9/9/9/9 b PP 1", p, pol);
        bool r4 = !parse_sfen("4k4/9/4P4/4P4/9/9/9/9/9 b - 1", p, pol); // nifu
        bool r5 = !parse_sfen("4k4/9/9/9/9/9/9/9/9 b - 1 extra", p, pol);
        bool r6 = !parse_sfen("4k4/4G4/9/9/9/9/9/9/9 b - 1", p, pol); // non-mover already in check
        check("O14_sfen_strict_rejection", r1 && r2 && r3 && r4 && r5 && r6);
    }

    // 15. TASK-06: Well-founded termination measure (total_hand_pawns strictly decreases, zero depth cap)
    {
        Position p;
        SemanticsPolicy pol;
        pol.white_hand = WhiteHandPolicy::EXPLICIT;
        // Black has 18 pawns in hand (maximum possible in shogi), White king at 1a, Black king at 1c, White lance at 2a, White pawn at 2b -> P*1b is uchifuzume
        bool ok = parse_sfen("7lk/7p1/8K/9/9/9/9/9/9 b 17P 1", p, pol);
        int before_pawns = total_hand_pawns(p);
        auto checks = generate_tsume_checks(p, pol);
        Move drop_p1b{true, -1, -1, 8, 1, PieceType::PAWN, false};
        Position nxt = apply_move(p, drop_p1b);
        int after_pawns = total_hand_pawns(nxt);
        check("O15_uchifuzume_no_depth_cap_variant",
              ok && before_pawns == 17 && after_pawns == 16 && checks.empty());
    }

    std::cout << "\nOracle Self-Test Summary: " << passed << "/" << (passed + failed) << " PASS\n";
    return (failed == 0) ? 0 : 1;
}

} // namespace oracle

// ============================================================================
// 8. CLI Entrypoint
// ============================================================================

static void print_usage() {
    std::cout
        << "Kagero-Tsume Independent Reference Oracle (Full-Width AND/OR Search)\n"
        << "Usage:\n"
        << "  tsume_oracle --self-test\n"
        << "  tsume_oracle --sfen \"<SFEN>\" [options]\n"
        << "  tsume_oracle --batch <sfen_list_file> [options]\n"
        << "  tsume_oracle --list-moves --sfen \"<SFEN>\" [policy options]\n"
        << "  tsume_oracle --verify-pv --sfen \"<SFEN>\" --pv \"m1 m2 ...\" [policy options]\n"
        << "Options:\n"
        << "  --max-plies N                  Ply bound (default: 7)\n"
        << "  --max-nodes N                  Node budget (default: 2000000)\n"
        << "  --max-ms MS                    Time budget in ms (default: 0 = unlimited)\n"
        << "  --any-mate                     Disable exact shortest-mate guarantee (stop at first mate)\n"
        << "  --check-bounds                 Sweep plies d=0..max_plies and verify monotonicity\n"
        << "  --prefix-moves \"m1 m2 ...\"     Apply prerequisite moves from SFEN (builds history stack)\n"
        << "  --history-contract b|a         History contract: b=include P_start (default), a=exclude\n"
        << "  --rep-threshold 2|4            Repetition occurrence threshold (default: 2)\n"
        << "  --rep-key exact|inferior_hand  Repetition state key (default: exact)\n"
        << "  --white-hand remaining|explicit Defender hand completion (default: remaining)\n"
        << "  --def-uchifuzume forbid|allow  Double-king defender pawn-drop mate rule (default: forbid)\n"
        << "  --terminal-order rep_first|bound_first Terminal precedence at plies_left==0 (default: rep_first)\n";
}

int main(int argc, char** argv) {
    using namespace oracle;

    bool do_self_test = false;
    bool do_list_moves = false;
    bool do_verify_pv = false;
    bool do_check_bounds = false;
    std::string sfen;
    std::string batch_file;
    std::string prefix_moves_str;
    std::string pv_str;
    std::string emit_cert_path;
    OracleConfig cfg;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto need = [&](const char* opt) -> std::string {
            if (i + 1 >= argc) {
                std::cerr << "Missing value for " << opt << "\n";
                std::exit(2);
            }
            return argv[++i];
        };
        if (arg == "--help" || arg == "-h") { print_usage(); return 0; }
        else if (arg == "--self-test") do_self_test = true;
        else if (arg == "--list-moves") do_list_moves = true;
        else if (arg == "--verify-pv") do_verify_pv = true;
        else if (arg == "--check-bounds") do_check_bounds = true;
        else if (arg == "--any-mate") cfg.exact_shortest = false;
        else if (arg == "--emit-cert") { emit_cert_path = need("--emit-cert"); cfg.build_cert = true; }
        else if (arg == "--sfen") sfen = need("--sfen");
        else if (arg == "--batch") batch_file = need("--batch");
        else if (arg == "--prefix-moves") prefix_moves_str = need("--prefix-moves");
        else if (arg == "--pv") pv_str = need("--pv");
        else if (arg == "--max-plies") cfg.max_plies = std::stoi(need("--max-plies"));
        else if (arg == "--max-nodes") cfg.max_nodes = std::stoull(need("--max-nodes"));
        else if (arg == "--max-ms") cfg.max_time_ms = std::stod(need("--max-ms"));
        else if (arg == "--history-contract") {
            std::string v = need("--history-contract");
            if (v == "b" || v == "contract_b") cfg.policy.history_contract = HistoryContract::CONTRACT_B;
            else if (v == "a" || v == "contract_a") cfg.policy.history_contract = HistoryContract::CONTRACT_A;
            else { std::cerr << "Invalid --history-contract: " << v << "\n"; return 2; }
        } else if (arg == "--rep-threshold") {
            cfg.policy.rep_threshold = std::stoi(need("--rep-threshold"));
            if (cfg.policy.rep_threshold < 2) { std::cerr << "Invalid --rep-threshold\n"; return 2; }
        } else if (arg == "--rep-key") {
            std::string v = need("--rep-key");
            if (v == "exact") cfg.policy.rep_key = RepetitionKeyPolicy::EXACT;
            else if (v == "inferior_hand") cfg.policy.rep_key = RepetitionKeyPolicy::INFERIOR_HAND;
            else { std::cerr << "Invalid --rep-key: " << v << "\n"; return 2; }
        } else if (arg == "--white-hand") {
            std::string v = need("--white-hand");
            if (v == "remaining") cfg.policy.white_hand = WhiteHandPolicy::REMAINING;
            else if (v == "explicit") cfg.policy.white_hand = WhiteHandPolicy::EXPLICIT;
            else { std::cerr << "Invalid --white-hand: " << v << "\n"; return 2; }
        } else if (arg == "--def-uchifuzume") {
            std::string v = need("--def-uchifuzume");
            if (v == "forbid") cfg.policy.def_uchifuzume = DefUchifuzumePolicy::FORBID;
            else if (v == "allow") cfg.policy.def_uchifuzume = DefUchifuzumePolicy::ALLOW;
            else { std::cerr << "Invalid --def-uchifuzume: " << v << "\n"; return 2; }
        } else if (arg == "--terminal-order") {
            std::string v = need("--terminal-order");
            if (v == "rep_first") cfg.policy.terminal_order = TerminalOrderPolicy::REP_FIRST;
            else if (v == "bound_first") cfg.policy.terminal_order = TerminalOrderPolicy::BOUND_FIRST;
            else { std::cerr << "Invalid --terminal-order: " << v << "\n"; return 2; }
        } else {
            std::cerr << "Unknown option: " << arg << "\n";
            return 2;
        }
    }

    if (do_self_test) {
        return run_self_tests();
    }

    auto parse_with_prefix = [&](const std::string& s, Position& out_pos, std::vector<Position>& out_hist, std::string& err) -> bool {
        if (!parse_sfen(s, out_pos, cfg.policy, &err)) return false;
        out_hist.clear();
        if (!prefix_moves_str.empty()) {
            std::istringstream mss(prefix_moves_str);
            std::string tok;
            while (mss >> tok) {
                out_hist.push_back(out_pos);
                if (!apply_usi_move_checked(out_pos, tok, cfg.policy, false)) {
                    err = "illegal prefix move: " + tok;
                    return false;
                }
            }
        }
        return true;
    };

    if (do_list_moves) {
        Position p;
        std::vector<Position> hist;
        std::string err;
        if (!parse_with_prefix(sfen, p, hist, err)) {
            std::cerr << "{\"error\":\"" << json_escape(err) << "\"}\n";
            return 1;
        }
        auto moves = (p.side == Color::BLACK) ? generate_tsume_checks(p, cfg.policy)
                                              : generate_tsume_evasions(p, cfg.policy);
        std::cout << "{\"count\":" << moves.size() << ",\"moves\":[";
        for (size_t i = 0; i < moves.size(); ++i) {
            if (i > 0) std::cout << ",";
            std::cout << "\"" << moves[i].to_usi() << "\"";
        }
        std::cout << "]}\n";
        return 0;
    }

    if (do_verify_pv) {
        Position p;
        std::vector<Position> hist;
        std::string err;
        if (!parse_with_prefix(sfen, p, hist, err)) {
            std::cout << "{\"ok\":false,\"detail\":\"" << json_escape(err) << "\"}\n";
            return 1;
        }
        std::vector<std::string> moves;
        std::istringstream pss(pv_str);
        std::string tok;
        while (pss >> tok) moves.push_back(tok);
        std::string detail;
        bool ok = verify_pv_independently(p, moves, cfg.policy, detail);
        std::cout << "{\"ok\":" << (ok ? "true" : "false")
                  << ",\"plies\":" << moves.size()
                  << ",\"detail\":\"" << json_escape(detail) << "\"}\n";
        return ok ? 0 : 1;
    }

    FullWidthOracle oracle;

    if (!batch_file.empty()) {
        std::ifstream fin(batch_file);
        if (!fin) {
            std::cerr << "Failed to open batch file: " << batch_file << "\n";
            return 1;
        }
        std::string line;
        while (std::getline(fin, line)) {
            if (line.empty() || line[0] == '#') continue;
            Position p;
            std::string err;
            if (!parse_sfen(line, p, cfg.policy, &err)) {
                std::cout << "{\"sfen\":\"" << json_escape(line) << "\",\"error\":\"" << json_escape(err) << "\"}\n";
                continue;
            }
            auto r = oracle.solve(p, cfg);
            std::cout << format_result_json(line, cfg.max_plies, cfg, r) << "\n";
        }
        return 0;
    }

    if (sfen.empty()) {
        print_usage();
        return 1;
    }

    Position p;
    std::vector<Position> hist;
    std::string err;
    if (!parse_with_prefix(sfen, p, hist, err)) {
        std::cout << "{\"sfen\":\"" << json_escape(sfen) << "\",\"error\":\"" << json_escape(err) << "\"}\n";
        return 1;
    }

    if (do_check_bounds) {
        bool monotonic = true;
        int first_mate_ply = -1;
        bool saw_unbounded_nm = false;
        std::cout << "{\"sfen\":\"" << json_escape(sfen) << "\",\"sweep\":[";
        for (int d = 0; d <= cfg.max_plies; ++d) {
            OracleConfig dcfg = cfg;
            dcfg.max_plies = d;
            dcfg.build_cert = false;
            auto r = oracle.solve(p, dcfg, hist);
            if (d > 0) std::cout << ",";
            std::cout << format_result_json(sfen, d, dcfg, r);

            if (r.verdict == OracleVerdict::MATE) {
                if (saw_unbounded_nm) monotonic = false;
                if (first_mate_ply < 0) {
                    first_mate_ply = d;
                    if (r.plies != d) monotonic = false;
                } else {
                    if (r.plies != first_mate_ply) monotonic = false;
                }
            } else if (r.verdict == OracleVerdict::UNBOUNDED_NO_MATE) {
                if (first_mate_ply >= 0) monotonic = false;
                saw_unbounded_nm = true;
            } else if (r.verdict == OracleVerdict::BOUNDED_NO_MATE) {
                if (first_mate_ply >= 0) monotonic = false;
            }
        }
        std::cout << "],\"monotonic\":" << (monotonic ? "true" : "false")
                  << ",\"first_mate_ply\":" << first_mate_ply << "}\n";
        return monotonic ? 0 : 1;
    }

    auto r = oracle.solve(p, cfg, hist);
    if (!emit_cert_path.empty()) {
        std::string prefix_json;
        {
            std::ostringstream pj;
            pj << "[";
            if (!prefix_moves_str.empty()) {
                std::istringstream pss(prefix_moves_str);
                std::string tok;
                bool first = true;
                while (pss >> tok) {
                    if (!first) pj << ",";
                    first = false;
                    pj << "\"" << json_escape(tok) << "\"";
                }
            }
            pj << "]";
            prefix_json = pj.str();
        }

        // TASK-07: If claiming shortest_guaranteed on a MATE_PROOF with plies >= 3,
        // emit a companion BOUNDED_NO_MATE_PROOF at max_plies = plies - 2 so a zero-trust
        // verifier can independently confirm minimality without trusting the solver.
        bool emit_shortest = r.shortest_guaranteed;
        int ref_bound = -1;
        OracleResult ref_res;
        bool has_shorter_ref = false;
        if (r.verdict == OracleVerdict::MATE && emit_shortest && r.plies >= 2) {
            const bool parity_ok = (p.side == Color::BLACK) ? ((r.plies % 2) == 1) : ((r.plies % 2) == 0);
            if (!parity_ok) {
                emit_shortest = false;
            } else {
                ref_bound = r.plies - 2;
                OracleConfig rcfg = cfg;
                rcfg.max_plies = ref_bound;
                rcfg.build_cert = true;
                rcfg.exact_shortest = true;
                ref_res = oracle.solve(p, rcfg, hist);
                if (ref_res.verdict == OracleVerdict::BOUNDED_NO_MATE && ref_res.cert) {
                    has_shorter_ref = true;
                } else {
                    // Never emit an unbacked shortest_guaranteed=true claim
                    emit_shortest = false;
                }
            }
        }

        std::ostringstream coss;
        const char* cert_kind = "NONE";
        if (r.verdict == OracleVerdict::MATE) cert_kind = "MATE_PROOF";
        else if (r.verdict == OracleVerdict::UNBOUNDED_NO_MATE) cert_kind = "UNBOUNDED_NO_MATE_PROOF";
        else if (r.verdict == OracleVerdict::BOUNDED_NO_MATE) cert_kind = "BOUNDED_NO_MATE_PROOF";

        coss << "{\"schema\":\"oracle.cert.v1\","
             << "\"cert_kind\":\"" << cert_kind << "\","
             << "\"initial_sfen\":\"" << json_escape(sfen) << "\","
             << "\"prefix_moves\":" << prefix_json << ","
             << "\"max_plies\":" << cfg.max_plies << ","
             << "\"claimed_verdict\":\"" << verdict_str(r.verdict) << "\","
             << "\"claimed_plies\":" << r.plies << ","
             << "\"claimed_shortest_guaranteed\":" << (emit_shortest ? "true" : "false") << ","
             << "\"claimed_path_dependent\":" << (r.path_dependent ? "true" : "false") << ","
             << "\"policy\":" << cfg.policy.to_json() << ","
             << "\"root\":";
        if (r.cert) serialize_cert_node(coss, *r.cert);
        else coss << "null";
        coss << ",\"shorter_refutation\":";
        if (has_shorter_ref) {
            coss << "{\"schema\":\"oracle.cert.v1\","
                 << "\"cert_kind\":\"BOUNDED_NO_MATE_PROOF\","
                 << "\"initial_sfen\":\"" << json_escape(sfen) << "\","
                 << "\"prefix_moves\":" << prefix_json << ","
                 << "\"max_plies\":" << ref_bound << ","
                 << "\"claimed_verdict\":\"BOUNDED_NO_MATE\","
                 << "\"claimed_plies\":-1,"
                 << "\"claimed_shortest_guaranteed\":false,"
                 << "\"claimed_path_dependent\":" << (ref_res.path_dependent ? "true" : "false") << ","
                 << "\"policy\":" << cfg.policy.to_json() << ","
                 << "\"root\":";
            serialize_cert_node(coss, *ref_res.cert);
            coss << ",\"shorter_refutation\":null}";
        } else {
            coss << "null";
        }
        coss << "}\n";

        if (emit_cert_path == "-") {
            std::cout << coss.str();
            return 0;
        } else {
            std::ofstream fout(emit_cert_path);
            if (!fout) {
                std::cerr << "Failed to write certificate to: " << emit_cert_path << "\n";
                return 1;
            }
            fout << coss.str();
        }
    }
    std::cout << format_result_json(sfen, cfg.max_plies, cfg, r) << "\n";
    return 0;
}
