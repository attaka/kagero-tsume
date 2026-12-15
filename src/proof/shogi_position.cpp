#include "shogi_position.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace kagero::proof {

namespace {

struct Dir {
    int df;
    int dr;
};

constexpr Dir kStepPawn[] = {{0, -1}};
constexpr Dir kStepKnight[] = {{-1, -2}, {1, -2}};
constexpr Dir kStepSilver[] = {{-1, -1}, {0, -1}, {1, -1}, {-1, 1}, {1, 1}};
constexpr Dir kStepGold[] = {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {0, 1}};
constexpr Dir kStepKing[] = {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}};
constexpr Dir kStepOrth[] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
constexpr Dir kStepDiag[] = {{-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
constexpr Dir kRayLance[] = {{0, -1}};
constexpr Dir kRayRook[] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
constexpr Dir kRayBishop[] = {{-1, -1}, {1, -1}, {-1, 1}, {1, 1}};

template <size_t N>
using DirArray = std::array<Dir, N>;

struct MoveDirs {
    const Dir* steps = nullptr;
    size_t n_steps = 0;
    const Dir* rays = nullptr;
    size_t n_rays = 0;
};

MoveDirs dirs_for(PieceType pt) {
    switch (pt) {
        case PAWN: return {kStepPawn, 1, nullptr, 0};
        case LANCE: return {nullptr, 0, kRayLance, 1};
        case KNIGHT: return {kStepKnight, 2, nullptr, 0};
        case SILVER: return {kStepSilver, 5, nullptr, 0};
        case GOLD:
        case PRO_PAWN:
        case PRO_LANCE:
        case PRO_KNIGHT:
        case PRO_SILVER:
            return {kStepGold, 6, nullptr, 0};
        case KING: return {kStepKing, 8, nullptr, 0};
        case BISHOP: return {nullptr, 0, kRayBishop, 4};
        case HORSE: return {kStepOrth, 4, kRayBishop, 4};
        case ROOK: return {nullptr, 0, kRayRook, 4};
        case DRAGON: return {kStepDiag, 4, kRayRook, 4};
        default: return {};
    }
}

int sign_for(Color c) { return c == BLACK ? 1 : -1; }

int file_of(int sq) { return sq % 9 + 1; }
int rank_of(int sq) { return sq / 9 + 1; }

bool on_board(int f, int r) { return f >= 1 && f <= 9 && r >= 1 && r <= 9; }

bool in_promo_zone(Color c, int rank) { return c == BLACK ? rank <= 3 : rank >= 7; }

bool is_dead_square(Color c, PieceType pt, int rank) {
    if (c == BLACK) {
        if ((pt == PAWN || pt == LANCE) && rank == 1) return true;
        if (pt == KNIGHT && rank <= 2) return true;
    } else {
        if ((pt == PAWN || pt == LANCE) && rank == 9) return true;
        if (pt == KNIGHT && rank >= 8) return true;
    }
    return false;
}

char piece_letter(PieceType pt) {
    switch (base_type(pt)) {
        case PAWN: return 'P';
        case LANCE: return 'L';
        case KNIGHT: return 'N';
        case SILVER: return 'S';
        case GOLD: return 'G';
        case BISHOP: return 'B';
        case ROOK: return 'R';
        case KING: return 'K';
        default: return '?';
    }
}

bool piece_from_char(char ch, PieceType& out) {
    switch (ch) {
        case 'P': out = PAWN; return true;
        case 'L': out = LANCE; return true;
        case 'N': out = KNIGHT; return true;
        case 'S': out = SILVER; return true;
        case 'G': out = GOLD; return true;
        case 'B': out = BISHOP; return true;
        case 'R': out = ROOK; return true;
        case 'K': out = KING; return true;
        default: return false;
    }
}

std::string sq_usi(int sq) {
    std::string s;
    s.push_back(static_cast<char>('0' + file_of(sq)));
    s.push_back(static_cast<char>('a' + rank_of(sq) - 1));
    return s;
}

void emit_board_move(const Position& pos, int from, int to, PieceType pt,
                     std::vector<std::string>& out) {
    const Color us = pos.side;
    const uint8_t dst = pos.board[to];
    if (dst != 0 && piece_color(dst) == us) return;
    // Capturing a king is never a shogi move; such a position is already illegal.
    if (dst != 0 && piece_type(dst) == KING) return;
    const int from_rank = rank_of(from);
    const int to_rank = rank_of(to);
    const bool can_promote = is_promotable(pt) &&
                             (in_promo_zone(us, from_rank) || in_promo_zone(us, to_rank));
    const std::string base = sq_usi(from) + sq_usi(to);
    if (can_promote) out.push_back(base + "+");
    if (!is_dead_square(us, pt, to_rank)) out.push_back(base);
}

std::vector<std::string> pseudo_legal_moves(const Position& pos) {
    const Color us = pos.side;
    const int sign = sign_for(us);
    std::vector<std::string> out;

    for (int sq = 0; sq < 81; ++sq) {
        const uint8_t p = pos.board[sq];
        if (p == 0 || piece_color(p) != us) continue;
        const PieceType pt = piece_type(p);
        const MoveDirs md = dirs_for(pt);
        const int f = file_of(sq);
        const int r = rank_of(sq);
        for (size_t i = 0; i < md.n_steps; ++i) {
            const int tf = f + md.steps[i].df;
            const int tr = r + md.steps[i].dr * sign;
            if (on_board(tf, tr)) emit_board_move(pos, sq, make_square(tf, tr), pt, out);
        }
        for (size_t i = 0; i < md.n_rays; ++i) {
            int cf = f + md.rays[i].df;
            int cr = r + md.rays[i].dr * sign;
            while (on_board(cf, cr)) {
                const int csq = make_square(cf, cr);
                const uint8_t dst = pos.board[csq];
                if (dst != 0 && piece_color(dst) == us) break;
                emit_board_move(pos, sq, csq, pt, out);
                if (dst != 0) break;
                cf += md.rays[i].df;
                cr += md.rays[i].dr * sign;
            }
        }
    }

    bool pawn_on_file[10] = {};
    for (int sq = 0; sq < 81; ++sq) {
        const uint8_t p = pos.board[sq];
        if (p != 0 && piece_color(p) == us && piece_type(p) == PAWN) {
            pawn_on_file[file_of(sq)] = true;
        }
    }
    for (PieceType pt : {PAWN, LANCE, KNIGHT, SILVER, GOLD, BISHOP, ROOK}) {
        if (pos.hand[us][pt] == 0) continue;
        for (int r = 1; r <= 9; ++r) {
            if (is_dead_square(us, pt, r)) continue;
            for (int f = 1; f <= 9; ++f) {
                const int sq = make_square(f, r);
                if (pos.board[sq] != 0) continue;
                if (pt == PAWN && pawn_on_file[f]) continue;
                std::string mv;
                mv.push_back(piece_letter(pt));
                mv.push_back('*');
                mv += sq_usi(sq);
                out.push_back(std::move(mv));
            }
        }
    }
    return out;
}

bool move_is_pawn_drop(const std::string& m) {
    return m.size() >= 4 && m[0] == 'P' && m[1] == '*';
}

bool has_any_legal_evasion(const Position& pos, int depth) {
    const Color us = pos.side;
    const Color them = opposite(us);
    for (const std::string& m : pseudo_legal_moves(pos)) {
        Position nxt;
        if (!apply_usi_move(pos, m, nxt)) continue;
        if (in_check(nxt, us)) continue;
        if (move_is_pawn_drop(m) && in_check(nxt, them)) {
            if (depth < 18 && !has_any_legal_evasion(nxt, depth + 1)) continue;
        }
        return true;
    }
    return false;
}

} // namespace

size_t ExactBoardKeyHash::operator()(const ExactBoardKey& k) const noexcept {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](uint8_t b) {
        h ^= b;
        h *= 1099511628211ull;
    };
    for (uint8_t b : k.board) mix(b);
    for (uint8_t b : k.hand_black) mix(b);
    for (uint8_t b : k.hand_white) mix(b);
    mix(k.side);
    return static_cast<size_t>(h);
}

ExactBoardKey exact_key(const Position& pos) {
    ExactBoardKey k;
    k.board = pos.board;
    k.hand_black = pos.hand[BLACK];
    k.hand_white = pos.hand[WHITE];
    k.side = static_cast<uint8_t>(pos.side);
    return k;
}

bool attacks_square(const Position& pos, int target_sq, Color by) {
    const int tf = file_of(target_sq);
    const int tr = rank_of(target_sq);
    const int sign = sign_for(by);
    for (int sq = 0; sq < 81; ++sq) {
        const uint8_t p = pos.board[sq];
        if (p == 0 || piece_color(p) != by) continue;
        const PieceType pt = piece_type(p);
        const MoveDirs md = dirs_for(pt);
        const int f = file_of(sq);
        const int r = rank_of(sq);
        for (size_t i = 0; i < md.n_steps; ++i) {
            if (f + md.steps[i].df == tf && r + md.steps[i].dr * sign == tr) return true;
        }
        for (size_t i = 0; i < md.n_rays; ++i) {
            int cf = f + md.rays[i].df;
            int cr = r + md.rays[i].dr * sign;
            while (on_board(cf, cr)) {
                if (cf == tf && cr == tr) return true;
                if (pos.board[make_square(cf, cr)] != 0) break;
                cf += md.rays[i].df;
                cr += md.rays[i].dr * sign;
            }
        }
    }
    return false;
}

bool in_check(const Position& pos, Color color) {
    int king_sq = -1;
    for (int sq = 0; sq < 81; ++sq) {
        const uint8_t p = pos.board[sq];
        if (p != 0 && piece_color(p) == color && piece_type(p) == KING) {
            king_sq = sq;
            break;
        }
    }
    if (king_sq < 0) return false;
    return attacks_square(pos, king_sq, opposite(color));
}

int count_kings(const Position& pos, Color color) {
    int n = 0;
    for (int sq = 0; sq < 81; ++sq) {
        const uint8_t p = pos.board[sq];
        if (p != 0 && piece_color(p) == color && piece_type(p) == KING) ++n;
    }
    return n;
}

bool parse_sfen_strict(const std::string& sfen, Position& out, std::string& err) {
    // Split on whitespace.
    std::vector<std::string> parts;
    {
        size_t i = 0;
        while (i < sfen.size()) {
            while (i < sfen.size() && std::isspace(static_cast<unsigned char>(sfen[i]))) ++i;
            size_t j = i;
            while (j < sfen.size() && !std::isspace(static_cast<unsigned char>(sfen[j]))) ++j;
            if (j > i) parts.push_back(sfen.substr(i, j - i));
            i = j;
        }
    }
    if (parts.size() != 3 && parts.size() != 4) {
        err = "invalid SFEN token count";
        return false;
    }
    if (parts.size() == 4) {
        if (parts[3].empty()) {
            err = "invalid move count";
            return false;
        }
        uint64_t mv = 0;
        for (char ch : parts[3]) {
            if (ch < '0' || ch > '9') {
                err = "invalid move count";
                return false;
            }
            if (mv > (UINT64_MAX - static_cast<uint64_t>(ch - '0')) / 10) {
                err = "invalid move count";
                return false;
            }
            mv = mv * 10 + static_cast<uint64_t>(ch - '0');
        }
        if (mv < 1) {
            err = "invalid move count";
            return false;
        }
    }
    // Side token
    if (parts[1].size() != 1) {
        err = "invalid side";
        return false;
    }
    char side_ch = static_cast<char>(std::tolower(static_cast<unsigned char>(parts[1][0])));
    if (side_ch != 'b' && side_ch != 'w') {
        err = "invalid side";
        return false;
    }
    const Color side = side_ch == 'b' ? BLACK : WHITE;

    Position pos;
    pos.side = side;

    // Board ranks
    std::vector<std::string> ranks;
    {
        size_t start = 0;
        for (size_t i = 0; i <= parts[0].size(); ++i) {
            if (i == parts[0].size() || parts[0][i] == '/') {
                ranks.push_back(parts[0].substr(start, i - start));
                start = i + 1;
            }
        }
    }
    if (ranks.size() != 9) {
        err = "board must have 9 ranks";
        return false;
    }
    std::array<uint8_t, 8> board_counts{};
    int king_count[2] = {0, 0};
    bool pawn_file_seen[2][10] = {};

    for (int ri = 0; ri < 9; ++ri) {
        const std::string& rank_str = ranks[ri];
        const int rank = ri + 1;
        int file_val = 9;
        bool promo = false;
        bool prev_digit = false;
        for (char ch : rank_str) {
            if (ch >= '1' && ch <= '9') {
                if (promo || prev_digit) {
                    err = "invalid digit placement";
                    return false;
                }
                file_val -= (ch - '0');
                if (file_val < 0) {
                    err = "rank overflow";
                    return false;
                }
                prev_digit = true;
            } else if (ch == '+') {
                if (promo) {
                    err = "double +";
                    return false;
                }
                promo = true;
                prev_digit = false;
            } else {
                if (file_val < 1) {
                    err = "rank overflow";
                    return false;
                }
                const bool upper = ch >= 'A' && ch <= 'Z';
                const bool lower = ch >= 'a' && ch <= 'z';
                if (!upper && !lower) {
                    err = "unknown piece char";
                    return false;
                }
                const Color c = upper ? BLACK : WHITE;
                PieceType base_pt = PT_NONE;
                const char up = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                if (!piece_from_char(up, base_pt)) {
                    err = "unknown piece";
                    return false;
                }
                if (base_pt == KING && promo) {
                    err = "cannot promote";
                    return false;
                }
                PieceType pt = base_pt;
                if (promo) {
                    if (!is_promotable(base_pt)) {
                        err = "cannot promote";
                        return false;
                    }
                    pt = promoted_type(base_pt);
                }
                if (pt == KING) {
                    ++king_count[c];
                } else {
                    if (board_counts[base_type(pt)] >= kTotalPieces[base_type(pt)]) {
                        // Defer exact over-count to the final check for consistent error text.
                    }
                    ++board_counts[base_type(pt)];
                    if (pt == PAWN) {
                        if (pawn_file_seen[c][file_val]) {
                            err = "initial nifu";
                            return false;
                        }
                        pawn_file_seen[c][file_val] = true;
                    }
                    if (is_dead_square(c, pt, rank)) {
                        err = "dead-end piece on board";
                        return false;
                    }
                }
                const int sq = make_square(file_val, rank);
                pos.board[sq] = make_piece(c, pt);
                --file_val;
                promo = false;
                prev_digit = false;
            }
        }
        if (file_val != 0 || promo) {
            err = "invalid rank width";
            return false;
        }
    }
    if (king_count[WHITE] > 1 || king_count[BLACK] > 1 ||
        king_count[WHITE] + king_count[BLACK] == 0) {
        err = "invalid king count";
        return false;
    }

    // Hand token.  Both hands are stored exactly as written; the `remaining`
    // profile completion is a separate step (apply_remaining_hand) because the
    // defender colour is not derivable from the SFEN alone.
    bool seen_hand[2][8] = {};
    const std::string& hand_str = parts[2];
    if (hand_str != "-") {
        int pending = 0;
        bool have_digits = false;
        for (char ch : hand_str) {
            if (ch >= '0' && ch <= '9') {
                if (!have_digits && ch == '0') {
                    err = "leading zero in hand";
                    return false;
                }
                pending = pending * 10 + (ch - '0');
                have_digits = true;
                if (pending > 18) {
                    err = "hand count > 18";
                    return false;
                }
            } else {
                if (have_digits && pending < 2) {
                    err = "1P form not allowed";
                    return false;
                }
                const int n = have_digits ? pending : 1;
                have_digits = false;
                pending = 0;
                const bool upper = ch >= 'A' && ch <= 'Z';
                const bool lower = ch >= 'a' && ch <= 'z';
                if (!upper && !lower) {
                    err = "invalid hand piece";
                    return false;
                }
                const Color c = upper ? BLACK : WHITE;
                PieceType pt = PT_NONE;
                const char up = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                if (!piece_from_char(up, pt) || pt == KING) {
                    err = "invalid hand piece";
                    return false;
                }
                if (seen_hand[c][pt]) {
                    err = "duplicate hand piece";
                    return false;
                }
                seen_hand[c][pt] = true;
                const int total = static_cast<int>(pos.hand[c][pt]) + n;
                if (total > 18) {
                    err = "hand count > 18";
                    return false;
                }
                pos.hand[c][pt] = static_cast<uint8_t>(total);
            }
        }
        if (have_digits) {
            err = "dangling digits in hand";
            return false;
        }
    }

    for (PieceType pt : {PAWN, LANCE, KNIGHT, SILVER, GOLD, BISHOP, ROOK}) {
        const int used = static_cast<int>(board_counts[pt]) +
                         static_cast<int>(pos.hand[BLACK][pt]) +
                         static_cast<int>(pos.hand[WHITE][pt]);
        if (used > static_cast<int>(kTotalPieces[pt])) {
            err = "piece count exceeds total";
            return false;
        }
    }

    // Root/pre-start validity: the non-mover king must not already be in check.
    if (in_check(pos, opposite(pos.side))) {
        err = "non-mover king already in check";
        return false;
    }

    out = pos;
    return true;
}

bool apply_remaining_hand(Position& pos, Color defender, std::string& err) {
    for (PieceType pt : {PAWN, LANCE, KNIGHT, SILVER, GOLD, BISHOP, ROOK}) {
        int board_count = 0;
        for (uint8_t p : pos.board) {
            if (p != 0 && base_type(piece_type(p)) == pt) ++board_count;
        }
        const int attacker_hand = static_cast<int>(pos.hand[opposite(defender)][pt]);
        const int explicit_defender = static_cast<int>(pos.hand[defender][pt]);
        const int s = board_count + attacker_hand + explicit_defender;
        if (s > static_cast<int>(kTotalPieces[pt])) {
            err = "piece count exceeds total";
            return false;
        }
        // `remaining`: fill the defender with every non-attacker piece that is
        // not on the board.  This never shrinks an explicitly written hand.
        pos.hand[defender][pt] =
            static_cast<uint8_t>(static_cast<int>(kTotalPieces[pt]) - board_count - attacker_hand);
    }
    return true;
}

std::vector<std::string> legal_general_moves(const Position& pos) {
    const Color us = pos.side;
    const Color them = opposite(us);
    std::vector<std::string> out;
    for (const std::string& m : pseudo_legal_moves(pos)) {
        Position nxt;
        if (!apply_usi_move(pos, m, nxt)) continue;
        if (in_check(nxt, us)) continue;
        if (move_is_pawn_drop(m) && in_check(nxt, them)) {
            if (!has_any_legal_evasion(nxt, 1)) continue;
        }
        out.push_back(m);
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> legal_tsume_checks(const Position& pos) {
    const Color us = pos.side;
    const Color them = opposite(us);
    std::vector<std::string> out;
    for (const std::string& m : pseudo_legal_moves(pos)) {
        Position nxt;
        if (!apply_usi_move(pos, m, nxt)) continue;
        if (!in_check(nxt, them)) continue;
        if (in_check(nxt, us)) continue;
        if (move_is_pawn_drop(m)) {
            if (!has_any_legal_evasion(nxt, 1)) continue;
        }
        out.push_back(m);
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> legal_tsume_evasions(const Position& pos) {
    if (!in_check(pos, pos.side)) return {};
    return legal_general_moves(pos);
}

bool apply_usi_move(const Position& pos, const std::string& usi, Position& out) {
    if (usi.size() < 4) return false;
    Position next = pos;
    const Color us = pos.side;
    if (usi[1] == '*') {
        if (usi.size() != 4) return false;
        PieceType pt = PT_NONE;
        if (!piece_from_char(usi[0], pt) || pt == KING) return false;
        if (usi[2] < '1' || usi[2] > '9') return false;
        if (usi[3] < 'a' || usi[3] > 'i') return false;
        const int f = usi[2] - '0';
        const int r = usi[3] - 'a' + 1;
        const int sq = make_square(f, r);
        if (next.board[sq] != 0) return false;
        if (is_dead_square(us, pt, r)) return false;
        if (next.hand[us][pt] == 0) return false;
        next.hand[us][pt] -= 1;
        next.board[sq] = make_piece(us, pt);
        next.side = opposite(us);
        out = next;
        return true;
    }
    if (usi[0] < '1' || usi[0] > '9' || usi[1] < 'a' || usi[1] > 'i' ||
        usi[2] < '1' || usi[2] > '9' || usi[3] < 'a' || usi[3] > 'i') {
        return false;
    }
    bool promote = false;
    if (usi.size() == 5) {
        if (usi[4] != '+') return false;
        promote = true;
    } else if (usi.size() != 4) {
        return false;
    }
    const int ff = usi[0] - '0';
    const int fr = usi[1] - 'a' + 1;
    const int tf = usi[2] - '0';
    const int tr = usi[3] - 'a' + 1;
    const int from = make_square(ff, fr);
    const int to = make_square(tf, tr);
    const uint8_t p = next.board[from];
    if (p == 0 || piece_color(p) != us) return false;
    const uint8_t dst = next.board[to];
    if (dst != 0 && piece_color(dst) == us) return false;
    if (dst != 0 && piece_type(dst) == KING) return false;
    const PieceType pt = piece_type(p);
    next.board[from] = 0;
    if (dst != 0) {
        const PieceType cap_pt = piece_type(dst);
        if (cap_pt != KING) {
            const PieceType base = base_type(cap_pt);
            if (base >= PAWN && base <= ROOK) {
                next.hand[us][base] = static_cast<uint8_t>(next.hand[us][base] + 1);
            }
        }
    }
    PieceType final_pt = pt;
    if (promote) {
        if (!is_promotable(pt)) return false;
        if (!in_promo_zone(us, fr) && !in_promo_zone(us, tr)) return false;
        final_pt = promoted_type(pt);
    } else if (is_dead_square(us, pt, tr)) {
        return false;
    }
    next.board[to] = make_piece(us, final_pt);
    next.side = opposite(us);
    out = next;
    return true;
}

} // namespace kagero::proof
