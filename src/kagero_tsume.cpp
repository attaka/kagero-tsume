// Kagero-Tsume (陽炎詰) v0.6.3 (M2 NEON + #222 Nominal + REQ-003 Eval) - Standalone Zero-Dependency C++20 Tsume-Shogi Solver
// Architecture:
//   - Bit-packed 28-bit Hand with O(1) dominance check (superiority/inferiority)
//   - Exact Tsume-Shogi rule engine (uchifuzume, nifu, pins, double-check, white remaining hand)
//   - Fast Mate-in-1 detector
//   - Cluster-based Transposition Table with Proof Hand & Disproof Hand dominance + min_depth (TCA)
//   - df-pn+ (distance-aware edge cost + TCA threshold control + 1+eps hysteresis)
//   - Sound Proof-Hand-Based Futile Interposition (Muda-ai) Dominance Skipping
//   - Path-stack loop/GHI guard (path-dependent disproofs never pollute TT)
//   - Bounded Memoized Shortest-Mate Extractor
//   - Independent Proof-DAG Verifier (strictly checks ALL legal evasions, guarantees zero false mates)
//   - CLI (--self-test, --bench, --sfen) & USI protocol (--usi)

#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <map>
#include <mutex>
#include <pthread.h>
#if defined(__APPLE__)
#include <pthread/qos.h>
#endif
#include <thread>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#include <unordered_map>
#include <utility>
#include <vector>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

#include "proof/extractor_mate.hpp"
#include "proof/extractor_lb.hpp"
#include "proof/extractor_nomate.hpp"
#include "proof/nominal.hpp"
#include "proof/completeness_cert.hpp"

namespace kagero {

// ============================================================================
// 1. Basic Types & Constants
// ============================================================================

enum Color : uint8_t { BLACK = 0, WHITE = 1 };

inline constexpr Color opp(Color c) { return static_cast<Color>(c ^ 1); }

enum PieceType : uint8_t {
    PT_NONE = 0,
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
    DRAGON = 14,
    PT_NB = 15
};

// Piece encoding: 0 = empty, 1..14 = BLACK, 17..30 = WHITE (bit 4 = color)
using Piece = uint8_t;
inline constexpr Piece EMPTY = 0;
inline constexpr Piece make_piece(Color c, PieceType pt) {
    return static_cast<Piece>((static_cast<uint8_t>(c) << 4) | static_cast<uint8_t>(pt));
}
inline constexpr Color piece_color(Piece p) { return static_cast<Color>((p >> 4) & 1); }
inline constexpr PieceType piece_type(Piece p) { return static_cast<PieceType>(p & 0x0F); }
inline constexpr bool can_promote(PieceType pt) {
    return pt == PAWN || pt == LANCE || pt == KNIGHT || pt == SILVER || pt == BISHOP || pt == ROOK;
}
inline constexpr PieceType promote_pt(PieceType pt) {
    switch (pt) {
        case PAWN:   return PRO_PAWN;
        case LANCE:  return PRO_LANCE;
        case KNIGHT: return PRO_KNIGHT;
        case SILVER: return PRO_SILVER;
        case BISHOP: return HORSE;
        case ROOK:   return DRAGON;
        default:     return pt;
    }
}
inline constexpr PieceType unpromote_pt(PieceType pt) {
    switch (pt) {
        case PRO_PAWN:   return PAWN;
        case PRO_LANCE:  return LANCE;
        case PRO_KNIGHT: return KNIGHT;
        case PRO_SILVER: return SILVER;
        case HORSE:      return BISHOP;
        case DRAGON:     return ROOK;
        default:         return pt;
    }
}

inline constexpr std::array<int, 9> TOTAL_PIECES = {0, 18, 4, 4, 4, 4, 2, 2, 2};

// Square: sq = y * 9 + x, where x=0..8 (file 9..1), y=0..8 (rank 1..9)
using Square = int8_t;
inline constexpr Square SQ_NONE = -1;
inline constexpr Square make_sq(int x, int y) { return static_cast<Square>(y * 9 + x); }
inline constexpr int sq_x(Square sq) { return sq % 9; }
inline constexpr int sq_y(Square sq) { return sq / 9; }
inline constexpr int sq_file(Square sq) { return 9 - sq_x(sq); }
inline constexpr int sq_rank(Square sq) { return sq_y(sq) + 1; }
inline constexpr bool on_board(int x, int y) { return x >= 0 && x < 9 && y >= 0 && y < 9; }
inline constexpr bool in_promo_zone(Color c, int y) { return c == BLACK ? (y <= 2) : (y >= 6); }

// ============================================================================
// 2. Bit-Packed 28-bit Hand with O(1) Dominance Check
// ============================================================================
using Hand = uint32_t;
inline constexpr Hand HAND_EMPTY = 0;

inline constexpr std::array<uint8_t, 8> HAND_SHIFT = {0, 0, 6, 10, 14, 18, 22, 25};
inline constexpr std::array<uint32_t, 8> HAND_MASK = {0, 0x1F, 0x07, 0x07, 0x07, 0x07, 0x03, 0x03};
inline constexpr std::array<uint32_t, 8> HAND_INC = {
    0, 1u << 0, 1u << 6, 1u << 10, 1u << 14, 1u << 18, 1u << 22, 1u << 25
};
inline constexpr uint32_t HAND_BORROW_MASK =
    (1u << 5) | (1u << 9) | (1u << 13) | (1u << 17) | (1u << 21) | (1u << 24) | (1u << 27);

inline constexpr int hand_count(Hand h, PieceType pt) {
    return static_cast<int>((h >> HAND_SHIFT[pt]) & HAND_MASK[pt]);
}
inline constexpr int hand_total(Hand h) {
    return hand_count(h, PAWN) + hand_count(h, LANCE) + hand_count(h, KNIGHT) +
           hand_count(h, SILVER) + hand_count(h, GOLD) + hand_count(h, BISHOP) + hand_count(h, ROOK);
}
inline constexpr Hand hand_add(Hand h, PieceType pt, int n = 1) {
    return h + static_cast<uint32_t>(n) * HAND_INC[pt];
}
inline constexpr Hand hand_sub(Hand h, PieceType pt, int n = 1) {
    return h - static_cast<uint32_t>(n) * HAND_INC[pt];
}
inline constexpr Hand hand_sub_clamped(Hand h, PieceType pt) {
    return hand_count(h, pt) > 0 ? hand_sub(h, pt) : h;
}
inline constexpr Hand hand_set(Hand h, PieceType pt, int n) {
    return (h & ~(HAND_MASK[pt] << HAND_SHIFT[pt])) | (static_cast<uint32_t>(n) << HAND_SHIFT[pt]);
}
inline constexpr bool hand_ge(Hand a, Hand b) {
    return ((a - b) & HAND_BORROW_MASK) == 0;
}
inline constexpr Hand hand_max(Hand a, Hand b) {
    Hand res = 0;
    for (int pt = PAWN; pt <= ROOK; ++pt) {
        int ca = hand_count(a, static_cast<PieceType>(pt));
        int cb = hand_count(b, static_cast<PieceType>(pt));
        res |= static_cast<uint32_t>(ca > cb ? ca : cb) << HAND_SHIFT[pt];
    }
    return res;
}
inline constexpr Hand hand_min(Hand a, Hand b) {
    Hand res = 0;
    for (int pt = PAWN; pt <= ROOK; ++pt) {
        int ca = hand_count(a, static_cast<PieceType>(pt));
        int cb = hand_count(b, static_cast<PieceType>(pt));
        res |= static_cast<uint32_t>(ca < cb ? ca : cb) << HAND_SHIFT[pt];
    }
    return res;
}

// ============================================================================
// 3. Move Representation (32-bit)
// ============================================================================
struct Move {
    uint32_t v = 0;

    static constexpr Move none() { return Move{0}; }
    static constexpr Move make_move(Square from, Square to, PieceType moved, PieceType cap, bool promo) {
        return Move{
            static_cast<uint32_t>(to) |
            (static_cast<uint32_t>(from) << 7) |
            (static_cast<uint32_t>(promo ? 1 : 0) << 15) |
            (static_cast<uint32_t>(moved) << 16) |
            (static_cast<uint32_t>(cap) << 21)
        };
    }
    static constexpr Move make_drop(PieceType pt, Square to) {
        return Move{
            static_cast<uint32_t>(to) |
            (static_cast<uint32_t>(pt) << 7) |
            (1u << 14) |
            (static_cast<uint32_t>(pt) << 16)
        };
    }

    constexpr bool is_none() const { return v == 0; }
    constexpr Square to() const { return static_cast<Square>(v & 0x7F); }
    constexpr Square from() const { return static_cast<Square>((v >> 7) & 0x7F); }
    constexpr PieceType drop_pt() const { return static_cast<PieceType>((v >> 7) & 0x7F); }
    constexpr bool is_drop() const { return ((v >> 14) & 1) != 0; }
    constexpr bool is_promo() const { return ((v >> 15) & 1) != 0; }
    constexpr PieceType moved_pt() const { return static_cast<PieceType>((v >> 16) & 0x1F); }
    constexpr PieceType captured_pt() const { return static_cast<PieceType>((v >> 21) & 0x1F); }
    constexpr uint32_t pack24() const {
        return (v & 0xFFFFu) |
               (static_cast<uint32_t>(moved_pt() & 0x0Fu) << 16) |
               (static_cast<uint32_t>(captured_pt() & 0x0Fu) << 20);
    }
    static constexpr Move unpack24(uint32_t p) {
        return Move{
            (p & 0xFFFFu) |
            (((p >> 16) & 0x0Fu) << 16) |
            (((p >> 20) & 0x0Fu) << 21)
        };
    }
    constexpr bool operator==(const Move& o) const { return v == o.v; }
    constexpr bool operator!=(const Move& o) const { return v != o.v; }
    constexpr bool is_promo_partner(const Move& o) const {
        return !is_drop() && !o.is_drop() &&
               from() == o.from() && to() == o.to() &&
               moved_pt() == o.moved_pt() && captured_pt() == o.captured_pt() &&
               is_promo() != o.is_promo();
    }

    std::string to_usi() const {
        if (is_none()) return "none";
        static constexpr char DROP_CH[8] = {' ', 'P', 'L', 'N', 'S', 'G', 'B', 'R'};
        std::string s;
        if (is_drop()) {
            s += DROP_CH[drop_pt()];
            s += '*';
        } else {
            s += static_cast<char>('0' + sq_file(from()));
            s += static_cast<char>('a' + sq_y(from()));
        }
        s += static_cast<char>('0' + sq_file(to()));
        s += static_cast<char>('a' + sq_y(to()));
        if (is_promo()) s += '+';
        return s;
    }

    std::string to_jp(Color side, Square prev_to = SQ_NONE) const {
        if (is_none()) return "(なし)";
        static const char* FILE_JP[10] = {"", "１", "２", "３", "４", "５", "６", "７", "８", "９"};
        static const char* RANK_JP[10] = {"", "一", "二", "三", "四", "五", "六", "七", "八", "九"};
        static const char* PT_JP[15] = {
            "", "歩", "香", "桂", "銀", "金", "角", "飛", "玉",
            "と", "成香", "成桂", "成銀", "馬", "龍"
        };
        std::string s = (side == BLACK) ? "▲" : "△";
        if (prev_to == to()) {
            s += "同";
        } else {
            s += FILE_JP[sq_file(to())];
            s += RANK_JP[sq_rank(to())];
        }
        s += PT_JP[moved_pt()];
        if (is_drop()) s += "打";
        else if (is_promo()) s += "成";
        return s;
    }
};

// ============================================================================
// 4. Zobrist Hashing & Attack Geometry Tables
// ============================================================================

struct Zobrist {
    uint64_t psq[32][81]{};
    uint64_t side = 0;

    Zobrist() {
        uint64_t seed = 0x9E3779B97F4A7C15ULL;
        auto next = [&]() -> uint64_t {
            seed += 0x9E3779B97F4A7C15ULL;
            uint64_t z = seed;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
            return z ^ (z >> 31);
        };
        for (int p = 0; p < 32; ++p)
            for (int sq = 0; sq < 81; ++sq)
                psq[p][sq] = next();
        side = next();
    }
};

inline const Zobrist& zobrist() {
    static const Zobrist z;
    return z;
}

inline constexpr int DIR_DX[8] = {0, 1, 1, 1, 0, -1, -1, -1};
inline constexpr int DIR_DY[8] = {-1, -1, 0, 1, 1, 1, 0, -1};

inline constexpr uint8_t STEP_MASK[2][15] = {
    {0x00, 0x01, 0x00, 0x00, 0xAB, 0xD7, 0x00, 0x00, 0xFF, 0xD7, 0xD7, 0xD7, 0xD7, 0x55, 0xAA},
    {0x00, 0x10, 0x00, 0x00, 0xBA, 0x7D, 0x00, 0x00, 0xFF, 0x7D, 0x7D, 0x7D, 0x7D, 0x55, 0xAA}
};

inline constexpr uint8_t SLIDE_MASK[2][15] = {
    {0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0xAA, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0xAA, 0x55},
    {0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0xAA, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0xAA, 0x55}
};

inline constexpr int opp_dir(int d) { return (d + 4) & 7; }

using BB = __uint128_t;

inline constexpr BB bb_sq(Square sq) {
    return static_cast<BB>(1) << sq;
}

inline Square lsb128(BB b) {
    uint64_t lo = static_cast<uint64_t>(b);
    if (lo) return static_cast<Square>(__builtin_ctzll(lo));
    uint64_t hi = static_cast<uint64_t>(b >> 64);
    return static_cast<Square>(64 + __builtin_ctzll(hi));
}

inline Square msb128(BB b) {
    uint64_t hi = static_cast<uint64_t>(b >> 64);
    if (hi) return static_cast<Square>(127 - __builtin_clzll(hi));
    uint64_t lo = static_cast<uint64_t>(b);
    return static_cast<Square>(63 - __builtin_clzll(lo));
}

inline Square pop_lsb128(BB& b) {
    Square s = lsb128(b);
    b &= (b - 1);
    return s;
}

// Directions 2(E),3(SE),4(S),5(SW) increase square index -> lsb128; others decrease -> msb128.
inline Square first_blocker(int d, BB blockers) {
    return ((0x3Cu >> d) & 1u) ? lsb128(blockers) : msb128(blockers);
}

#if defined(__ARM_NEON)
inline uint64x2_t bb_to_u64x2(BB x) {
    uint64x2_t v;
    std::memcpy(&v, &x, sizeof(v));
    return v;
}

inline BB u64x2_to_bb(uint64x2_t v) {
    BB x;
    std::memcpy(&x, &v, sizeof(x));
    return x;
}

inline bool neon_u64x2_nonzero(uint64x2_t v) {
    return vmaxvq_u32(vreinterpretq_u32_u64(v)) != 0;
}
#endif

struct MoveList {
    // Standard Shogi theoretical max legal moves = 593 (tsume-shogi checks/evasions <= 593).
    // Inline capacity 600 avoids heap allocations for all legal positions; any overflow
    // spills into overflow_buf and sets overflowed=true so legal moves are never silently dropped.
    static constexpr int CAP = 600;
    Move buf[CAP];
    int n = 0;
    bool overflowed = false;
    std::vector<Move> overflow_buf;

    void clear() { n = 0; overflowed = false; overflow_buf.clear(); }
    void push_back(Move m) {
        if (n < CAP) {
            buf[n++] = m;
        } else {
            overflowed = true;
            overflow_buf.push_back(m);
        }
    }
    bool empty() const { return n == 0 && overflow_buf.empty(); }
    // Size of the inline buffer only. Valid as the full size once `overflowed` has been
    // rejected; the explicit bound lets the compiler see that per-child arrays sized
    // MoveList::CAP are never indexed out of range (silences GCC -Warray-bounds).
    size_t inline_size() const {
        if (n < 0 || n > CAP) __builtin_unreachable();
        return static_cast<size_t>(n);
    }
    size_t size() const { return static_cast<size_t>(n) + overflow_buf.size(); }
    Move& operator[](size_t i) {
        return (i < static_cast<size_t>(CAP)) ? buf[i] : overflow_buf[i - static_cast<size_t>(CAP)];
    }
    const Move& operator[](size_t i) const {
        return (i < static_cast<size_t>(CAP)) ? buf[i] : overflow_buf[i - static_cast<size_t>(CAP)];
    }
    struct Iter {
        MoveList* ml;
        size_t idx;
        Move& operator*() const { return (*ml)[idx]; }
        Iter& operator++() { ++idx; return *this; }
        bool operator!=(const Iter& o) const { return idx != o.idx; }
    };
    struct ConstIter {
        const MoveList* ml;
        size_t idx;
        const Move& operator*() const { return (*ml)[idx]; }
        ConstIter& operator++() { ++idx; return *this; }
        bool operator!=(const ConstIter& o) const { return idx != o.idx; }
    };
    Iter begin() { return Iter{this, 0}; }
    Iter end() { return Iter{this, size()}; }
    ConstIter begin() const { return ConstIter{this, 0}; }
    ConstIter end() const { return ConstIter{this, size()}; }
};

struct Geometry {
    int8_t dir_between[81][81]{};
    int8_t knight_to[2][81][2]{};
    uint8_t knight_cnt[2][81]{};
    int8_t knight_from[2][81][2]{};
    uint8_t knight_from_cnt[2][81]{};

    BB sq_bb[81]{};
    BB ray_bb[8][81]{};
    BB orth_rays[81]{};
    BB diag_rays[81]{};
    BB between_bb[81][81]{};
    BB file_bb[9]{};

    // Reverse step attack masks: squares from which `attacker`'s piece attacks `sq`
    BB att_knight[2][81]{};
    BB att_pawn[2][81]{};
    BB att_gold[2][81]{};
    BB att_silver[2][81]{};
    BB att_king[81]{};
    BB att_orth1[81]{};
    BB att_diag1[81]{};

    Geometry() {
        for (int a = 0; a < 81; ++a)
            for (int b = 0; b < 81; ++b)
                dir_between[a][b] = -1;

        for (int x = 0; x < 9; ++x) {
            BB fb = 0;
            for (int y = 0; y < 9; ++y) fb |= bb_sq(make_sq(x, y));
            file_bb[x] = fb;
        }

        for (int a = 0; a < 81; ++a) {
            sq_bb[a] = bb_sq(static_cast<Square>(a));
            int ax = sq_x(a), ay = sq_y(a);
            for (int d = 0; d < 8; ++d) {
                int x = ax + DIR_DX[d], y = ay + DIR_DY[d];
                BB ray = 0;
                BB cur_between = 0;
                int dist = 1;
                while (on_board(x, y)) {
                    Square b = make_sq(x, y);
                    dir_between[a][b] = static_cast<int8_t>(d);
                    between_bb[a][b] = cur_between;
                    BB bbit = bb_sq(b);
                    ray |= bbit;
                    cur_between |= bbit;
                    if (dist == 1) {
                        att_king[a] |= bbit;
                        if ((d & 1) == 0) att_orth1[a] |= bbit;
                        else att_diag1[a] |= bbit;
                        uint8_t od_bit = static_cast<uint8_t>(1u << opp_dir(d));
                        for (int c = 0; c < 2; ++c) {
                            if (STEP_MASK[c][PAWN] & od_bit) att_pawn[c][a] |= bbit;
                            if (STEP_MASK[c][GOLD] & od_bit) att_gold[c][a] |= bbit;
                            if (STEP_MASK[c][SILVER] & od_bit) att_silver[c][a] |= bbit;
                        }
                    }
                    x += DIR_DX[d];
                    y += DIR_DY[d];
                    dist++;
                }
                ray_bb[d][a] = ray;
                if ((d & 1) == 0) orth_rays[a] |= ray;
                else diag_rays[a] |= ray;
            }
            for (int c = 0; c < 2; ++c) {
                int dy = (c == BLACK) ? -2 : 2;
                int rdy = -dy;
                for (int dx : {-1, 1}) {
                    if (on_board(ax + dx, ay + dy)) {
                        knight_to[c][a][knight_cnt[c][a]++] = make_sq(ax + dx, ay + dy);
                    }
                    if (on_board(ax + dx, ay + rdy)) {
                        Square f = make_sq(ax + dx, ay + rdy);
                        knight_from[c][a][knight_from_cnt[c][a]++] = f;
                        att_knight[c][a] |= bb_sq(f);
                    }
                }
            }
        }
    }
};

inline const Geometry& geom() {
    static const Geometry g;
    return g;
}

// ============================================================================
// 5. Position State & Exact Rule Engine
// ============================================================================

struct Position {
    std::array<Piece, 81> board{};
    Hand hand[2] = {HAND_EMPTY, HAND_EMPTY};
    Square king_sq[2] = {SQ_NONE, SQ_NONE};
    Color side = BLACK;
    uint64_t board_hash = 0;
    std::array<int8_t, 9> board_pt_count{};

    // 128-bit Bitboards (O(1) attack/pin/file queries)
    BB occ[2]{};
    BB occ_all = 0;
    BB pawn_bb[2]{};
    BB lance_bb[2]{};
    BB knight_bb[2]{};
    BB silver_bb[2]{};
    BB gold_bb[2]{};      // G, +P, +L, +N, +S
    BB orth_sliders[2]{}; // R, +R
    BB diag_sliders[2]{}; // B, +B
    BB dragon_bb[2]{};    // +R (for 1-step diag)
    BB horse_bb[2]{};     // +B (for 1-step orth)
    BB king_bb[2]{};

    void clear() {
        board.fill(EMPTY);
        hand[0] = hand[1] = HAND_EMPTY;
        king_sq[0] = king_sq[1] = SQ_NONE;
        side = BLACK;
        board_hash = 0;
        board_pt_count.fill(0);
        occ[0] = occ[1] = occ_all = 0;
        for (int c = 0; c < 2; ++c) {
            pawn_bb[c] = lance_bb[c] = knight_bb[c] = silver_bb[c] = 0;
            gold_bb[c] = orth_sliders[c] = diag_sliders[c] = 0;
            dragon_bb[c] = horse_bb[c] = king_bb[c] = 0;
        }
    }

    inline void toggle_bb(Color c, PieceType pt, BB bit) {
        occ[c] ^= bit;
        occ_all ^= bit;
        switch (pt) {
            case PAWN: pawn_bb[c] ^= bit; break;
            case LANCE: lance_bb[c] ^= bit; break;
            case KNIGHT: knight_bb[c] ^= bit; break;
            case SILVER: silver_bb[c] ^= bit; break;
            case GOLD:
            case PRO_PAWN:
            case PRO_LANCE:
            case PRO_KNIGHT:
            case PRO_SILVER: gold_bb[c] ^= bit; break;
            case BISHOP: diag_sliders[c] ^= bit; break;
            case ROOK: orth_sliders[c] ^= bit; break;
            case HORSE: diag_sliders[c] ^= bit; horse_bb[c] ^= bit; break;
            case DRAGON: orth_sliders[c] ^= bit; dragon_bb[c] ^= bit; break;
            case KING: king_bb[c] ^= bit; break;
            default: break;
        }
    }

    void put_piece(Square sq, Piece p) {
        board[sq] = p;
        board_hash ^= zobrist().psq[p][sq];
        Color c = piece_color(p);
        PieceType pt = piece_type(p);
        toggle_bb(c, pt, bb_sq(sq));
        if (pt == KING) {
            king_sq[c] = sq;
            board_pt_count[KING]++;
        } else {
            board_pt_count[unpromote_pt(pt)]++;
        }
    }

    void remove_piece(Square sq) {
        Piece p = board[sq];
        board_hash ^= zobrist().psq[p][sq];
        board[sq] = EMPTY;
        Color c = piece_color(p);
        PieceType pt = piece_type(p);
        toggle_bb(c, pt, bb_sq(sq));
        if (pt == KING) {
            king_sq[c] = SQ_NONE;
            board_pt_count[KING]--;
        } else {
            board_pt_count[unpromote_pt(pt)]--;
        }
    }

    Hand compute_white_hand() const {
        Hand wh = HAND_EMPTY;
        for (int pt = PAWN; pt <= ROOK; ++pt) {
            int rem = TOTAL_PIECES[pt] - board_pt_count[pt] - hand_count(hand[BLACK], static_cast<PieceType>(pt));
            if (rem > 0) wh = hand_add(wh, static_cast<PieceType>(pt), rem);
        }
        return wh;
    }

    bool parse_sfen(const std::string& sfen) {
        clear();
        std::istringstream iss(sfen);
        std::string board_str, side_str, hand_str;
        if (!(iss >> board_str >> side_str >> hand_str)) return false;
        std::string ply_str, extra_tok;
        if (iss >> ply_str) {
            // Optional 4th token: positive integer move number
            if (ply_str.empty()) return false;
            for (char ch : ply_str) {
                if (ch < '0' || ch > '9') return false;
            }
            try {
                long long mv = std::stoll(ply_str);
                if (mv < 1) return false;
            } catch (...) {
                return false;
            }
            if (iss >> extra_tok) return false; // Reject unexpected 5th+ tokens
        }

        int x = 0, y = 0;
        bool promo = false;
        bool prev_digit = false;
        int king_cnt[2] = {0, 0};
        bool pawn_on_file[2][9] = {};
        for (char ch : board_str) {
            if (ch == '/') {
                if (x != 9 || promo) return false;
                x = 0;
                y++;
                prev_digit = false;
            } else if (ch >= '1' && ch <= '9') {
                if (promo || prev_digit) return false; // Reject consecutive empty-square digits
                x += (ch - '0');
                if (x > 9) return false;
                prev_digit = true;
            } else if (ch == '+') {
                if (promo) return false;
                promo = true;
                prev_digit = false;
            } else {
                if (x >= 9 || y >= 9) return false;
                Color c = (ch >= 'A' && ch <= 'Z') ? BLACK : WHITE;
                char u = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                PieceType pt = PT_NONE;
                switch (u) {
                    case 'P': pt = PAWN; break;
                    case 'L': pt = LANCE; break;
                    case 'N': pt = KNIGHT; break;
                    case 'S': pt = SILVER; break;
                    case 'G': pt = GOLD; break;
                    case 'B': pt = BISHOP; break;
                    case 'R': pt = ROOK; break;
                    case 'K': pt = KING; break;
                    default: return false;
                }
                if (promo) {
                    if (pt == GOLD || pt == KING) return false;
                    pt = promote_pt(pt);
                }
                if (pt == KING) {
                    king_cnt[c]++;
                } else if (pt == PAWN) {
                    if (pawn_on_file[c][x]) return false; // initial nifu
                    pawn_on_file[c][x] = true;
                    if ((c == BLACK && y == 0) || (c == WHITE && y == 8)) return false; // dead-end pawn
                } else if (pt == LANCE) {
                    if ((c == BLACK && y == 0) || (c == WHITE && y == 8)) return false; // dead-end lance
                } else if (pt == KNIGHT) {
                    if ((c == BLACK && y <= 1) || (c == WHITE && y >= 7)) return false; // dead-end knight
                }
                put_piece(make_sq(x, y), make_piece(c, pt));
                x++;
                promo = false;
                prev_digit = false;
            }
        }
        if (y != 8 || x != 9 || promo) return false;
        // Tsume-shogi allows single-king (BLACK king omitted); general shogi has both kings.
        if (king_cnt[WHITE] != 1 || king_cnt[BLACK] > 1) return false;

        if (side_str == "w") side = WHITE;
        else if (side_str == "b") side = BLACK;
        else return false;
        if (side == WHITE) board_hash ^= zobrist().side;

        int explicit_white_hand[9] = {};
        bool seen_hand[2][9] = {};
        if (hand_str != "-") {
            int count = 0;
            bool has_digits = false;
            for (char ch : hand_str) {
                if (ch >= '0' && ch <= '9') {
                    if (!has_digits && ch == '0') return false; // Reject leading zero / "0P"
                    has_digits = true;
                    count = count * 10 + (ch - '0');
                    if (count > 18) return false;
                } else {
                    if (has_digits && count < 2) return false; // Reject "1P"
                    int n = has_digits ? count : 1;
                    count = 0;
                    has_digits = false;
                    Color c = (ch >= 'A' && ch <= 'Z') ? BLACK : WHITE;
                    char u = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
                    PieceType pt = PT_NONE;
                    switch (u) {
                        case 'P': pt = PAWN; break;
                        case 'L': pt = LANCE; break;
                        case 'N': pt = KNIGHT; break;
                        case 'S': pt = SILVER; break;
                        case 'G': pt = GOLD; break;
                        case 'B': pt = BISHOP; break;
                        case 'R': pt = ROOK; break;
                        default: return false;
                    }
                    if (seen_hand[c][pt]) return false; // Reject duplicate piece types in hand
                    seen_hand[c][pt] = true;
                    if (c == BLACK) {
                        if (hand_count(hand[BLACK], pt) + n > TOTAL_PIECES[pt]) return false;
                        hand[BLACK] = hand_add(hand[BLACK], pt, n);
                    } else {
                        explicit_white_hand[pt] += n;
                    }
                }
            }
            if (has_digits) return false;
        }
        for (int pt = PAWN; pt <= ROOK; ++pt) {
            int used = board_pt_count[pt] + hand_count(hand[BLACK], static_cast<PieceType>(pt)) + explicit_white_hand[pt];
            if (used > TOTAL_PIECES[pt]) return false;
        }
        hand[WHITE] = compute_white_hand();
        if (in_check(opp(side))) return false; // non-mover king cannot already be in check
        return king_sq[WHITE] != SQ_NONE;
    }

    // Parse and validate a single USI move string (e.g., "2b2a+", "G*2b") and apply it if legal.
    bool parse_and_apply_usi_move(const std::string& usi) {
        if (usi.size() < 4 || usi.size() > 5) return false;
        const Color us = side;
        const Color them = opp(us);
        auto parse_sq = [](char f, char r) -> Square {
            if (f < '1' || f > '9' || r < 'a' || r > 'i') return SQ_NONE;
            int x = 9 - (f - '0');
            int y = r - 'a';
            return make_sq(x, y);
        };

        if (usi[1] == '*') {
            if (usi.size() != 4) return false;
            PieceType pt = PT_NONE;
            switch (usi[0]) {
                case 'P': pt = PAWN; break;
                case 'L': pt = LANCE; break;
                case 'N': pt = KNIGHT; break;
                case 'S': pt = SILVER; break;
                case 'G': pt = GOLD; break;
                case 'B': pt = BISHOP; break;
                case 'R': pt = ROOK; break;
                default: return false;
            }
            Square to = parse_sq(usi[2], usi[3]);
            if (to == SQ_NONE || board[to] != EMPTY) return false;
            if (hand_count(hand[us], pt) == 0) return false;
            int ty = sq_y(to);
            if (pt == PAWN || pt == LANCE) {
                if ((us == BLACK && ty == 0) || (us == WHITE && ty == 8)) return false;
            } else if (pt == KNIGHT) {
                if ((us == BLACK && ty <= 1) || (us == WHITE && ty >= 7)) return false;
            }
            if (pt == PAWN) {
                int tx = sq_x(to);
                for (int y = 0; y < 9; ++y) {
                    Piece p = board[make_sq(tx, y)];
                    if (p != EMPTY && piece_color(p) == us && piece_type(p) == PAWN) return false; // nifu
                }
            }
            Move m = Move::make_drop(pt, to);
            do_move(m);
            bool ok = true;
            if (king_sq[us] != SQ_NONE && in_check(us)) ok = false;
            if (ok && pt == PAWN && king_sq[them] != SQ_NONE && in_check(them) && !has_any_evasion(them)) {
                ok = false; // uchifuzume
            }
            if (!ok) {
                undo_move(m);
                return false;
            }
            return true;
        }

        if (usi.size() == 5 && usi[4] != '+') return false;
        bool promo = (usi.size() == 5);
        Square from = parse_sq(usi[0], usi[1]);
        Square to = parse_sq(usi[2], usi[3]);
        if (from == SQ_NONE || to == SQ_NONE || from == to) return false;
        Piece moved = board[from];
        if (moved == EMPTY || piece_color(moved) != us) return false;
        Piece cap = board[to];
        if (cap != EMPTY && piece_color(cap) == us) return false;
        PieceType pt = piece_type(moved);
        PieceType cap_pt = (cap == EMPTY) ? PT_NONE : piece_type(cap);

        // Verify move geometry via piece_attacks_sq
        if (!piece_attacks_sq(us, pt, from, to)) return false;

        int fy = sq_y(from), ty = sq_y(to);
        bool in_pzone = (us == BLACK) ? (fy <= 2 || ty <= 2) : (fy >= 6 || ty >= 6);
        if (promo) {
            if (!can_promote(pt) || !in_pzone) return false;
        } else {
            if ((pt == PAWN || pt == LANCE) && ((us == BLACK && ty == 0) || (us == WHITE && ty == 8))) return false;
            if (pt == KNIGHT && ((us == BLACK && ty <= 1) || (us == WHITE && ty >= 7))) return false;
        }

        Move m = Move::make_move(from, to, pt, cap_pt, promo);
        do_move(m);
        if (king_sq[us] != SQ_NONE && in_check(us)) {
            undo_move(m);
            return false;
        }
        return true;
    }

    void do_move(Move m) {
        Color us = side;
        if (m.is_drop()) {
            PieceType pt = m.drop_pt();
            hand[us] = hand_sub(hand[us], pt);
            put_piece(m.to(), make_piece(us, pt));
        } else {
            Square from = m.from();
            Square to = m.to();
            Piece moved = board[from];
            PieceType pt = piece_type(moved);
            remove_piece(from);
            if (board[to] != EMPTY) {
                PieceType cap_pt = piece_type(board[to]);
                remove_piece(to);
                if (cap_pt != KING) {
                    hand[us] = hand_add(hand[us], unpromote_pt(cap_pt));
                }
            }
            if (m.is_promo()) pt = promote_pt(pt);
            put_piece(to, make_piece(us, pt));
        }
        side = opp(us);
        board_hash ^= zobrist().side;
    }

    void undo_move(Move m) {
        side = opp(side);
        board_hash ^= zobrist().side;
        Color us = side;
        if (m.is_drop()) {
            PieceType pt = m.drop_pt();
            remove_piece(m.to());
            hand[us] = hand_add(hand[us], pt);
        } else {
            Square from = m.from();
            Square to = m.to();
            PieceType moved_pt = m.moved_pt();
            remove_piece(to);
            put_piece(from, make_piece(us, moved_pt));
            PieceType cap_pt = m.captured_pt();
            if (cap_pt != PT_NONE) {
                put_piece(to, make_piece(opp(us), cap_pt));
                if (cap_pt != KING) {
                    hand[us] = hand_sub(hand[us], unpromote_pt(cap_pt));
                }
            }
        }
    }

    inline uint64_t child_board_hash(Move m) const {
        const auto& z = zobrist();
        uint64_t h = board_hash ^ z.side;
        if (m.is_drop()) {
            h ^= z.psq[make_piece(side, m.drop_pt())][m.to()];
        } else {
            Square from = m.from();
            Square to = m.to();
            Piece moved = board[from];
            PieceType pt = piece_type(moved);
            PieceType new_pt = m.is_promo() ? promote_pt(pt) : pt;
            h ^= z.psq[moved][from] ^ z.psq[make_piece(side, new_pt)][to];
            PieceType cap_pt = m.captured_pt();
            if (cap_pt != PT_NONE) {
                h ^= z.psq[make_piece(opp(side), cap_pt)][to];
            }
        }
        return h;
    }

    inline Hand child_black_hand(Move m) const {
        if (side == WHITE) return hand[BLACK];
        if (m.is_drop()) return hand_sub(hand[BLACK], m.drop_pt());
        PieceType cap_pt = m.captured_pt();
        if (cap_pt != PT_NONE && cap_pt != KING) {
            return hand_add(hand[BLACK], unpromote_pt(cap_pt));
        }
        return hand[BLACK];
    }

    bool is_attacked(Square sq, Color attacker, Square ignore_sq = SQ_NONE) const {
        const auto& g = geom();
        const BB mask_ign = (ignore_sq == SQ_NONE) ? ~BB(0) : ~g.sq_bb[ignore_sq];

#if defined(__ARM_NEON)
        const uint64x2_t vmask = bb_to_u64x2(mask_ign);
        uint64x2_t vstep = vorrq_u64(
            vorrq_u64(
                vandq_u64(bb_to_u64x2(g.att_knight[attacker][sq]), bb_to_u64x2(knight_bb[attacker])),
                vandq_u64(bb_to_u64x2(g.att_pawn[attacker][sq]),   bb_to_u64x2(pawn_bb[attacker]))),
            vorrq_u64(
                vandq_u64(bb_to_u64x2(g.att_gold[attacker][sq]),   bb_to_u64x2(gold_bb[attacker])),
                vandq_u64(bb_to_u64x2(g.att_silver[attacker][sq]), bb_to_u64x2(silver_bb[attacker]))));
        vstep = vorrq_u64(vstep,
            vorrq_u64(
                vandq_u64(bb_to_u64x2(g.att_king[sq]),  bb_to_u64x2(king_bb[attacker])),
                vorrq_u64(
                    vandq_u64(bb_to_u64x2(g.att_diag1[sq]), bb_to_u64x2(dragon_bb[attacker])),
                    vandq_u64(bb_to_u64x2(g.att_orth1[sq]), bb_to_u64x2(horse_bb[attacker])))));
        if (neon_u64x2_nonzero(vandq_u64(vstep, vmask))) {
            return true;
        }

        const BB occ_m = occ_all & mask_ign;
        const int lance_dir = (attacker == BLACK) ? 4 : 0;
        uint64x2_t vcand = vorrq_u64(
            vandq_u64(bb_to_u64x2(orth_sliders[attacker]), bb_to_u64x2(g.orth_rays[sq])),
            vorrq_u64(
                vandq_u64(bb_to_u64x2(lance_bb[attacker]),     bb_to_u64x2(g.ray_bb[lance_dir][sq])),
                vandq_u64(bb_to_u64x2(diag_sliders[attacker]), bb_to_u64x2(g.diag_rays[sq]))));
        BB cand_sliders = u64x2_to_bb(vandq_u64(vcand, vmask));
#else
        if (((g.att_knight[attacker][sq] & knight_bb[attacker]) |
             (g.att_pawn[attacker][sq]   & pawn_bb[attacker])   |
             (g.att_gold[attacker][sq]   & gold_bb[attacker])   |
             (g.att_silver[attacker][sq] & silver_bb[attacker]) |
             (g.att_king[sq]             & king_bb[attacker])   |
             (g.att_diag1[sq]            & dragon_bb[attacker]) |
             (g.att_orth1[sq]            & horse_bb[attacker])) & mask_ign) {
            return true;
        }

        const BB occ_m = occ_all & mask_ign;
        const int lance_dir = (attacker == BLACK) ? 4 : 0;
        BB cand_sliders = ((orth_sliders[attacker] & g.orth_rays[sq]) |
                           (lance_bb[attacker] & g.ray_bb[lance_dir][sq]) |
                           (diag_sliders[attacker] & g.diag_rays[sq])) & mask_ign;
#endif
        while (cand_sliders) {
            Square s = pop_lsb128(cand_sliders);
            if ((g.between_bb[sq][s] & occ_m) == 0) return true;
        }
        return false;
    }

    bool in_check(Color c) const {
        Square ksq = king_sq[c];
        return ksq != SQ_NONE && is_attacked(ksq, opp(c));
    }

    int find_checkers(Color defender, Square checkers[2]) const {
        Square ksq = king_sq[defender];
        if (ksq == SQ_NONE) return 0;
        const Color attacker = opp(defender);
        const auto& g = geom();
        int cnt = 0;

#if defined(__ARM_NEON)
        uint64x2_t vstep = vorrq_u64(
            vorrq_u64(
                vandq_u64(bb_to_u64x2(g.att_knight[attacker][ksq]), bb_to_u64x2(knight_bb[attacker])),
                vandq_u64(bb_to_u64x2(g.att_pawn[attacker][ksq]),   bb_to_u64x2(pawn_bb[attacker]))),
            vorrq_u64(
                vandq_u64(bb_to_u64x2(g.att_gold[attacker][ksq]),   bb_to_u64x2(gold_bb[attacker])),
                vandq_u64(bb_to_u64x2(g.att_silver[attacker][ksq]), bb_to_u64x2(silver_bb[attacker]))));
        vstep = vorrq_u64(vstep,
            vorrq_u64(
                vandq_u64(bb_to_u64x2(g.att_king[ksq]),  bb_to_u64x2(king_bb[attacker])),
                vorrq_u64(
                    vandq_u64(bb_to_u64x2(g.att_diag1[ksq]), bb_to_u64x2(dragon_bb[attacker])),
                    vandq_u64(bb_to_u64x2(g.att_orth1[ksq]), bb_to_u64x2(horse_bb[attacker])))));
        BB step_hits = u64x2_to_bb(vstep);
#else
        BB step_hits = (g.att_knight[attacker][ksq] & knight_bb[attacker]) |
                       (g.att_pawn[attacker][ksq]   & pawn_bb[attacker])   |
                       (g.att_gold[attacker][ksq]   & gold_bb[attacker])   |
                       (g.att_silver[attacker][ksq] & silver_bb[attacker]) |
                       (g.att_king[ksq]             & king_bb[attacker])   |
                       (g.att_diag1[ksq]            & dragon_bb[attacker]) |
                       (g.att_orth1[ksq]            & horse_bb[attacker]);
#endif
        while (step_hits) {
            checkers[cnt++] = pop_lsb128(step_hits);
            if (cnt == 2) return 2;
        }

        const int lance_dir = (attacker == BLACK) ? 4 : 0;
#if defined(__ARM_NEON)
        uint64x2_t vcand = vorrq_u64(
            vandq_u64(bb_to_u64x2(orth_sliders[attacker]), bb_to_u64x2(g.orth_rays[ksq])),
            vorrq_u64(
                vandq_u64(bb_to_u64x2(lance_bb[attacker]),     bb_to_u64x2(g.ray_bb[lance_dir][ksq])),
                vandq_u64(bb_to_u64x2(diag_sliders[attacker]), bb_to_u64x2(g.diag_rays[ksq]))));
        BB cand_sliders = u64x2_to_bb(vcand);
#else
        BB cand_sliders = (orth_sliders[attacker] & g.orth_rays[ksq]) |
                          (lance_bb[attacker] & g.ray_bb[lance_dir][ksq]) |
                          (diag_sliders[attacker] & g.diag_rays[ksq]);
#endif
        while (cand_sliders) {
            Square s = pop_lsb128(cand_sliders);
            if ((g.between_bb[ksq][s] & occ_all) == 0) {
                checkers[cnt++] = s;
                if (cnt == 2) return 2;
            }
        }
        return cnt;
    }

    int pin_axis(Square sq, Color defender) const {
        Square ksq = king_sq[defender];
        if (ksq == SQ_NONE || sq == ksq) return -1;
        const auto& g = geom();
        int d = g.dir_between[ksq][sq];
        if (d < 0) return -1;
        if (g.between_bb[ksq][sq] & occ_all) return -1;

        const Color attacker = opp(defender);
        BB r = g.ray_bb[d][sq];
        BB cand = ((d & 1) == 0)
                      ? ((orth_sliders[attacker] |
                          ((d == ((attacker == BLACK) ? 4 : 0)) ? lance_bb[attacker] : BB(0))) & r)
                      : (diag_sliders[attacker] & r);
        if (!cand) return -1;
        Square blk = first_blocker(d, r & occ_all);
        if (cand & bb_sq(blk)) return d & 3;
        return -1;
    }

    inline bool has_unpromoted_pawn_on_file(Color c, int x) const {
        return (pawn_bb[c] & geom().file_bb[x]) != 0;
    }

    bool is_dead_square(Color c, PieceType pt, int y) const {
        if (c == BLACK) {
            if ((pt == PAWN || pt == LANCE) && y == 0) return true;
            if (pt == KNIGHT && y <= 1) return true;
        } else {
            if ((pt == PAWN || pt == LANCE) && y == 8) return true;
            if (pt == KNIGHT && y >= 7) return true;
        }
        return false;
    }

    // Double-king uchifuzume check for a pawn-drop interposition by `dropper` onto `to`.
    // Zero-cost fast reject unless `king_sq[opp(dropper)]` sits directly ahead of `to`.
    bool is_pawn_drop_mate_for(Color dropper, Square to) const {
        Color target = opp(dropper);
        Square tksq = king_sq[target];
        if (tksq == SQ_NONE) return false;
        int dy = (dropper == BLACK) ? -1 : 1;
        if (sq_x(tksq) != sq_x(to) || sq_y(tksq) != sq_y(to) + dy) return false;
        Position tmp = *this;
        tmp.side = dropper;
        tmp.do_move(Move::make_drop(PAWN, to));
        return !tmp.has_any_evasion(target);
    }

    bool has_any_evasion(Color defender) const {
        Square ksq = king_sq[defender];
        if (ksq == SQ_NONE) return false;
        Color attacker = opp(defender);
        Square checkers[2];
        int nchk = find_checkers(defender, checkers);
        if (nchk == 0) return true;

        int kx = sq_x(ksq), ky = sq_y(ksq);
        for (int d = 0; d < 8; ++d) {
            int nx = kx + DIR_DX[d], ny = ky + DIR_DY[d];
            if (!on_board(nx, ny)) continue;
            Square to = make_sq(nx, ny);
            Piece tp = board[to];
            if (tp != EMPTY && piece_color(tp) == defender) continue;
            if (!is_attacked(to, attacker, ksq)) return true;
        }
        if (nchk >= 2) return false;

        Square csq = checkers[0];
        const auto& g = geom();
        for (int i = 0; i < g.knight_from_cnt[defender][csq]; ++i) {
            Square f = g.knight_from[defender][csq][i];
            Piece p = board[f];
            if (p != EMPTY && piece_color(p) == defender && piece_type(p) == KNIGHT) {
                if (pin_axis(f, defender) < 0) return true;
            }
        }
        int cx = sq_x(csq), cy = sq_y(csq);
        for (int d = 0; d < 8; ++d) {
            int x = cx + DIR_DX[d], y = cy + DIR_DY[d];
            int dist = 1;
            uint8_t od_bit = static_cast<uint8_t>(1u << opp_dir(d));
            while (on_board(x, y)) {
                Square f = make_sq(x, y);
                Piece p = board[f];
                if (p != EMPTY) {
                    if (piece_color(p) == defender && piece_type(p) != KING) {
                        PieceType pt = piece_type(p);
                        if ((dist == 1 && (STEP_MASK[defender][pt] & od_bit)) ||
                            (SLIDE_MASK[defender][pt] & od_bit)) {
                            int pa = pin_axis(f, defender);
                            if (pa < 0 || pa == (d & 3)) return true;
                        }
                    }
                    break;
                }
                x += DIR_DX[d];
                y += DIR_DY[d];
                dist++;
            }
        }

        int d = g.dir_between[ksq][csq];
        if (d >= 0) {
            int x = kx + DIR_DX[d], y = ky + DIR_DY[d];
            while (make_sq(x, y) != csq) {
                Square mid = make_sq(x, y);
                for (int pt = PAWN; pt <= ROOK; ++pt) {
                    PieceType ptype = static_cast<PieceType>(pt);
                    if (hand_count(hand[defender], ptype) == 0) continue;
                    if (is_dead_square(defender, ptype, y)) continue;
                    if (ptype == PAWN) {
                        if (has_unpromoted_pawn_on_file(defender, x)) continue;
                        if (is_pawn_drop_mate_for(defender, mid)) continue;
                    }
                    return true;
                }
                for (int i = 0; i < g.knight_from_cnt[defender][mid]; ++i) {
                    Square f = g.knight_from[defender][mid][i];
                    Piece p = board[f];
                    if (p != EMPTY && piece_color(p) == defender && piece_type(p) == KNIGHT) {
                        if (pin_axis(f, defender) < 0) return true;
                    }
                }
                for (int md = 0; md < 8; ++md) {
                    int mx = x + DIR_DX[md], my = y + DIR_DY[md];
                    int dist = 1;
                    uint8_t od_bit = static_cast<uint8_t>(1u << opp_dir(md));
                    while (on_board(mx, my)) {
                        Square f = make_sq(mx, my);
                        Piece p = board[f];
                        if (p != EMPTY) {
                            if (piece_color(p) == defender && piece_type(p) != KING) {
                                PieceType pt = piece_type(p);
                                if ((dist == 1 && (STEP_MASK[defender][pt] & od_bit)) ||
                                    (SLIDE_MASK[defender][pt] & od_bit)) {
                                    int pa = pin_axis(f, defender);
                                    if (pa < 0 || pa == (md & 3)) return true;
                                }
                            }
                            break;
                        }
                        mx += DIR_DX[md];
                        my += DIR_DY[md];
                        dist++;
                    }
                }
                x += DIR_DX[d];
                y += DIR_DY[d];
            }
        }
        return false;
    }

    bool piece_attacks_sq(Color c, PieceType pt, Square sq, Square target, Square ignore_sq = SQ_NONE) const {
        if (sq == target) return false;
        const auto& g = geom();
        if (pt == KNIGHT) {
            return (g.att_knight[c][target] & bb_sq(sq)) != 0;
        }
        int d = g.dir_between[sq][target];
        if (d < 0) return false;
        uint8_t d_bit = static_cast<uint8_t>(1u << d);
        BB between = g.between_bb[sq][target];
        if (between == 0) {
            return ((STEP_MASK[c][pt] | SLIDE_MASK[c][pt]) & d_bit) != 0;
        }
        if ((SLIDE_MASK[c][pt] & d_bit) == 0) return false;
        BB occ_m = occ_all & ((ignore_sq == SQ_NONE) ? ~BB(0) : ~bb_sq(ignore_sq));
        return (between & occ_m) == 0;
    }

    template <typename Vec>
    void generate_checks(Vec& out) {
        out.clear();
        const Color us = side;
        const Color them = opp(us);
        const Square ksq = king_sq[them];
        if (ksq == SQ_NONE) return;
        const int kx = sq_x(ksq), ky = sq_y(ksq);

        bool is_dc_blocker[81]{};
        int8_t dc_axis[81];
        std::memset(dc_axis, -1, sizeof(dc_axis));
        for (int d = 0; d < 8; ++d) {
            int x = kx + DIR_DX[d], y = ky + DIR_DY[d];
            Square first = SQ_NONE;
            while (on_board(x, y)) {
                Square sq = make_sq(x, y);
                Piece p = board[sq];
                if (p != EMPTY) {
                    if (first == SQ_NONE) {
                        if (piece_color(p) == us) first = sq;
                        else break;
                    } else {
                        if (piece_color(p) == us &&
                            (SLIDE_MASK[us][piece_type(p)] & (1u << opp_dir(d)))) {
                            is_dc_blocker[first] = true;
                            dc_axis[first] = static_cast<int8_t>(d & 3);
                        }
                        break;
                    }
                }
                x += DIR_DX[d];
                y += DIR_DY[d];
            }
        }

        const bool has_own_king = (king_sq[us] != SQ_NONE);

        auto try_add_move = [&](Move m) {
            if (has_own_king) {
                do_move(m);
                bool illegal = in_check(us);
                undo_move(m);
                if (illegal) return;
            }
            out.push_back(m);
        };

        BB ours_bb = occ[us];
        while (ours_bb) {
            Square from = pop_lsb128(ours_bb);
            Piece p = board[from];
            PieceType pt = piece_type(p);
            int fx = sq_x(from), fy = sq_y(from);

            auto consider_dest = [&](Square to) {
                Piece tp = board[to];
                if (tp != EMPTY && piece_color(tp) == us) return;
                PieceType cap = (tp == EMPTY) ? PT_NONE : piece_type(tp);
                int ty = sq_y(to);

                bool discovered = false;
                if (is_dc_blocker[from]) {
                    int move_dir = geom().dir_between[from][to];
                    if (move_dir < 0 || (move_dir & 3) != dc_axis[from]) discovered = true;
                }

                bool promo_ok = can_promote(pt) && (in_promo_zone(us, fy) || in_promo_zone(us, ty));
                bool unpromo_ok = !is_dead_square(us, pt, ty);

                if (promo_ok) {
                    PieceType ppt = promote_pt(pt);
                    if (discovered || piece_attacks_sq(us, ppt, to, ksq, from)) {
                        try_add_move(Move::make_move(from, to, pt, cap, true));
                    }
                }
                if (unpromo_ok) {
                    if (discovered || piece_attacks_sq(us, pt, to, ksq, from)) {
                        try_add_move(Move::make_move(from, to, pt, cap, false));
                    }
                }
            };

            if (pt == KNIGHT) {
                const auto& g = geom();
                for (int i = 0; i < g.knight_cnt[us][from]; ++i) {
                    consider_dest(g.knight_to[us][from][i]);
                }
            } else {
                uint8_t sm = STEP_MASK[us][pt];
                uint8_t lm = SLIDE_MASK[us][pt];
                for (int d = 0; d < 8; ++d) {
                    uint8_t db = static_cast<uint8_t>(1u << d);
                    if (lm & db) {
                        int x = fx + DIR_DX[d], y = fy + DIR_DY[d];
                        while (on_board(x, y)) {
                            Square to = make_sq(x, y);
                            consider_dest(to);
                            if (board[to] != EMPTY) break;
                            x += DIR_DX[d];
                            y += DIR_DY[d];
                        }
                    } else if (sm & db) {
                        int x = fx + DIR_DX[d], y = fy + DIR_DY[d];
                        if (on_board(x, y)) consider_dest(make_sq(x, y));
                    }
                }
            }
        }

        // Pawn drop (strict uchifuzume check)
        if (hand_count(hand[us], PAWN) > 0) {
            int py = (us == BLACK) ? ky + 1 : ky - 1;
            if (on_board(kx, py)) {
                Square to = make_sq(kx, py);
                if (board[to] == EMPTY && !has_unpromoted_pawn_on_file(us, kx)) {
                    Move m = Move::make_drop(PAWN, to);
                    do_move(m);
                    bool illegal = (has_own_king && in_check(us)) || !has_any_evasion(them);
                    undo_move(m);
                    if (!illegal) out.push_back(m);
                }
            }
        }

        // Knight drop
        if (hand_count(hand[us], KNIGHT) > 0) {
            const auto& g = geom();
            for (int i = 0; i < g.knight_from_cnt[us][ksq]; ++i) {
                Square to = g.knight_from[us][ksq][i];
                if (board[to] == EMPTY) {
                    try_add_move(Move::make_drop(KNIGHT, to));
                }
            }
        }

        // Other drops (distance 1 first for better move ordering)
        for (int pass = 0; pass < 2; ++pass) {
            for (int d = 0; d < 8; ++d) {
                int x = kx + DIR_DX[d], y = ky + DIR_DY[d];
                int dist = 1;
                uint8_t od_bit = static_cast<uint8_t>(1u << opp_dir(d));
                while (on_board(x, y)) {
                    Square to = make_sq(x, y);
                    if (board[to] != EMPTY) break;
                    if ((pass == 0 && dist == 1) || (pass == 1 && dist >= 2)) {
                        for (PieceType pt : {GOLD, SILVER, ROOK, BISHOP, LANCE}) {
                            if (hand_count(hand[us], pt) == 0) continue;
                            if (is_dead_square(us, pt, y)) continue;
                            bool hits = (dist == 1 && (STEP_MASK[us][pt] & od_bit)) ||
                                        (SLIDE_MASK[us][pt] & od_bit);
                            if (hits) {
                                try_add_move(Move::make_drop(pt, to));
                            }
                        }
                    }
                    if (pass == 0) break;
                    x += DIR_DX[d];
                    y += DIR_DY[d];
                    dist++;
                }
            }
        }
    }

    template <typename Vec>
    void generate_evasions(Vec& out) const {
        out.clear();
        const Color us = side;
        const Color them = opp(us);
        const Square ksq = king_sq[us];
        if (ksq == SQ_NONE) return;
        const int kx = sq_x(ksq), ky = sq_y(ksq);

        Square checkers[2];
        int nchk = find_checkers(us, checkers);
        if (nchk == 0) return;

        for (int d = 0; d < 8; ++d) {
            int nx = kx + DIR_DX[d], ny = ky + DIR_DY[d];
            if (!on_board(nx, ny)) continue;
            Square to = make_sq(nx, ny);
            Piece tp = board[to];
            if (tp != EMPTY && piece_color(tp) == us) continue;
            if (!is_attacked(to, them, ksq)) {
                PieceType cap = (tp == EMPTY) ? PT_NONE : piece_type(tp);
                out.push_back(Move::make_move(ksq, to, KING, cap, false));
            }
        }
        if (nchk >= 2) return;

        auto add_moves_to = [&](Square to) {
            Piece tp = board[to];
            PieceType cap = (tp == EMPTY) ? PT_NONE : piece_type(tp);
            int tx = sq_x(to), ty = sq_y(to);
            const auto& g = geom();

            for (int i = 0; i < g.knight_from_cnt[us][to]; ++i) {
                Square f = g.knight_from[us][to][i];
                Piece p = board[f];
                if (p != EMPTY && piece_color(p) == us && piece_type(p) == KNIGHT) {
                    if (pin_axis(f, us) < 0) {
                        bool promo_ok = in_promo_zone(us, sq_y(f)) || in_promo_zone(us, ty);
                        if (promo_ok) out.push_back(Move::make_move(f, to, KNIGHT, cap, true));
                        if (!is_dead_square(us, KNIGHT, ty))
                            out.push_back(Move::make_move(f, to, KNIGHT, cap, false));
                    }
                }
            }
            for (int d = 0; d < 8; ++d) {
                int x = tx + DIR_DX[d], y = ty + DIR_DY[d];
                int dist = 1;
                uint8_t od_bit = static_cast<uint8_t>(1u << opp_dir(d));
                while (on_board(x, y)) {
                    Square f = make_sq(x, y);
                    Piece p = board[f];
                    if (p != EMPTY) {
                        if (piece_color(p) == us && piece_type(p) != KING) {
                            PieceType pt = piece_type(p);
                            if ((dist == 1 && (STEP_MASK[us][pt] & od_bit)) ||
                                (SLIDE_MASK[us][pt] & od_bit)) {
                                int pa = pin_axis(f, us);
                                if (pa < 0 || pa == (d & 3)) {
                                    bool promo_ok = can_promote(pt) &&
                                                    (in_promo_zone(us, sq_y(f)) || in_promo_zone(us, ty));
                                    if (promo_ok) out.push_back(Move::make_move(f, to, pt, cap, true));
                                    if (!is_dead_square(us, pt, ty))
                                        out.push_back(Move::make_move(f, to, pt, cap, false));
                                }
                            }
                        }
                        break;
                    }
                    x += DIR_DX[d];
                    y += DIR_DY[d];
                    dist++;
                }
            }
        };

        Square csq = checkers[0];
        add_moves_to(csq);

        int d = geom().dir_between[ksq][csq];
        if (d >= 0) {
            int x = kx + DIR_DX[d], y = ky + DIR_DY[d];
            while (make_sq(x, y) != csq) {
                Square mid = make_sq(x, y);
                add_moves_to(mid);
                for (PieceType pt : {PAWN, LANCE, KNIGHT, SILVER, GOLD, BISHOP, ROOK}) {
                    if (hand_count(hand[us], pt) == 0) continue;
                    if (is_dead_square(us, pt, y)) continue;
                    if (pt == PAWN) {
                        if (has_unpromoted_pawn_on_file(us, x)) continue;
                        if (is_pawn_drop_mate_for(us, mid)) continue;
                    }
                    out.push_back(Move::make_drop(pt, mid));
                }
                x += DIR_DX[d];
                y += DIR_DY[d];
            }
        }
    }

    Move find_mate_in_1() {
        MoveList checks;
        generate_checks(checks);
        Color them = opp(side);
        for (Move m : checks) {
            do_move(m);
            bool mated = !has_any_evasion(them);
            undo_move(m);
            if (mated) return m;
        }
        return Move::none();
    }
};

// ============================================================================
// 6. Cluster Transposition Table with Proof/Disproof Hand & TCA min_depth
// ============================================================================

inline constexpr uint32_t INF_PN = 100000000u;

enum EntryStatus : uint8_t {
    ST_EMPTY = 0,
    ST_WORKING = 1,
    ST_PROVEN = 2,
    ST_DISPROVEN = 3
};

struct TTEntry {
    std::atomic<uint64_t> board_hash{0};
    // lo: hand(28) | status(2) | pn(27) | age(7)
    // hi: dn(27) | best_move24(24) | min_depth(13)
    std::atomic<uint64_t> lo{0};
    std::atomic<uint64_t> hi{0};

    static inline Hand decode_hand(uint64_t lo_v) { return static_cast<Hand>(lo_v & 0x0FFFFFFFULL); }
    static inline EntryStatus decode_status(uint64_t lo_v) { return static_cast<EntryStatus>((lo_v >> 28) & 0x3ULL); }
    static inline uint32_t decode_pn(uint64_t lo_v) { return static_cast<uint32_t>((lo_v >> 30) & 0x07FFFFFFULL); }
    static inline uint16_t decode_age(uint64_t lo_v) { return static_cast<uint16_t>((lo_v >> 57) & 0x7FULL); }
    static inline uint32_t decode_dn(uint64_t hi_v) { return static_cast<uint32_t>(hi_v & 0x07FFFFFFULL); }
    static inline Move decode_best_move(uint64_t hi_v) { return Move::unpack24(static_cast<uint32_t>((hi_v >> 27) & 0xFFFFFFULL)); }
    static inline uint16_t decode_min_depth(uint64_t hi_v) { return static_cast<uint16_t>((hi_v >> 51) & 0x1FFFULL); }

    static inline uint64_t encode_lo(Hand h, EntryStatus st, uint32_t pn_v, uint16_t age_v) {
        return (static_cast<uint64_t>(h) & 0x0FFFFFFFULL) |
               ((static_cast<uint64_t>(st) & 0x3ULL) << 28) |
               ((static_cast<uint64_t>(pn_v) & 0x07FFFFFFULL) << 30) |
               ((static_cast<uint64_t>(age_v) & 0x7FULL) << 57);
    }
    static inline uint64_t encode_hi(uint32_t dn_v, Move bm, uint16_t md) {
        return (static_cast<uint64_t>(dn_v) & 0x07FFFFFFULL) |
               ((static_cast<uint64_t>(bm.pack24()) & 0xFFFFFFULL) << 27) |
               ((static_cast<uint64_t>(md) & 0x1FFFULL) << 51);
    }

    inline uint64_t hash_relaxed() const { return board_hash.load(std::memory_order_relaxed); }
    inline uint64_t lo_relaxed() const { return lo.load(std::memory_order_relaxed); }
    inline uint64_t hi_relaxed() const { return hi.load(std::memory_order_relaxed); }

    inline Hand hand() const { return decode_hand(lo_relaxed()); }
    inline EntryStatus status() const { return decode_status(lo_relaxed()); }
    inline uint32_t pn() const { return decode_pn(lo_relaxed()); }
    inline uint16_t age() const { return decode_age(lo_relaxed()); }
    inline uint32_t dn() const { return decode_dn(hi_relaxed()); }
    inline Move best_move() const { return decode_best_move(hi_relaxed()); }
    inline uint16_t min_depth() const { return decode_min_depth(hi_relaxed()); }

    inline void clear() {
        board_hash.store(0, std::memory_order_relaxed);
        lo.store(0, std::memory_order_relaxed);
        hi.store(0, std::memory_order_relaxed);
    }
    inline void set(uint64_t bhash, Hand h, EntryStatus st, uint32_t pn_v, uint32_t dn_v,
                    Move bm, uint16_t age_v, uint16_t md) {
        board_hash.store(bhash, std::memory_order_relaxed);
        lo.store(encode_lo(h, st, pn_v, age_v), std::memory_order_relaxed);
        hi.store(encode_hi(dn_v, bm, md), std::memory_order_relaxed);
    }
    inline void set_lo(Hand h, EntryStatus st, uint32_t pn_v, uint16_t age_v) {
        lo.store(encode_lo(h, st, pn_v, age_v), std::memory_order_relaxed);
    }
    inline void set_hi(uint32_t dn_v, Move bm, uint16_t md) {
        hi.store(encode_hi(dn_v, bm, md), std::memory_order_relaxed);
    }
};
static_assert(sizeof(TTEntry) == 24, "TTEntry must be 24 bytes");

class TranspositionTable {
public:
    static constexpr size_t CLUSTER_SIZE = 5;

    struct alignas(128) TTCluster {
        TTEntry entries[CLUSTER_SIZE];
        std::atomic<uint64_t> seq{0};
        TTEntry* begin() { return entries; }
        TTEntry* end() { return entries + CLUSTER_SIZE; }
        const TTEntry* begin() const { return entries; }
        const TTEntry* end() const { return entries + CLUSTER_SIZE; }
        TTEntry& operator[](size_t i) { return entries[i]; }
        const TTEntry& operator[](size_t i) const { return entries[i]; }
    };
    static_assert(sizeof(TTCluster) == 128, "TTCluster must be 128 bytes");

    explicit TranspositionTable(size_t num_clusters = (1u << 17)) {
        size_t n = 2;
        while (n < num_clusters) n <<= 1;
        // Split total cluster budget 50/50: dom_clusters_ (bhash-indexed ST_PROVEN/ST_DISPROVEN)
        // and work_clusters_ ((bhash, hand)-indexed ST_WORKING to prevent same-bhash hand thrashing).
        const size_t half = n >> 1;
        dom_clusters_ = std::make_unique<TTCluster[]>(half);
        work_clusters_ = std::make_unique<TTCluster[]>(half);
        dom_num_clusters_ = half;
        work_num_clusters_ = half;
        dom_mask_ = half - 1;
        work_mask_ = half - 1;
    }

    void clear() {
        for (size_t i = 0; i < dom_num_clusters_; ++i) {
            dom_clusters_[i].seq.store(0, std::memory_order_relaxed);
            for (auto& e : dom_clusters_[i]) e.clear();
        }
        for (size_t i = 0; i < work_num_clusters_; ++i) {
            work_clusters_[i].seq.store(0, std::memory_order_relaxed);
            for (auto& e : work_clusters_[i]) e.clear();
        }
        for (size_t i = 0; i < PROOF_SHARDS; ++i) {
            std::lock_guard<std::mutex> lk(proof_locks_[i].mtx);
            proof_shards_[i].clear();
        }
        generation_ = 1;
    }

    void new_search() {
        generation_ = static_cast<uint16_t>((generation_ + 1) & 0x7Fu);
        if (generation_ == 0) generation_ = 1;
    }
    void set_thread_safe(bool on) { thread_safe_ = on; }
    // Ablation (Phase 6): off = a proven/disproven entry answers only an identical hand, never a dominating one.
    void set_hand_dominance(bool on) { hand_dominance_ = on; }

    struct LookupResult {
        uint32_t pn = 1;
        uint32_t dn = 1;
        Hand dom_hand = HAND_EMPTY;
        Move best_move = Move::none();
        uint16_t min_depth = 0x1FFF;
        bool found = false;
        EntryStatus status = ST_EMPTY;
    };

    static inline uint64_t work_hash(uint64_t bhash, Hand black_hand) {
        uint64_t h = bhash ^ (static_cast<uint64_t>(black_hand) * 0x9e3779b97f4a7c15ULL);
        h ^= (h >> 30);
        return h;
    }

    LookupResult probe_dom(uint64_t bhash, Hand black_hand) const {
        const auto& cl = dom_clusters_[bhash & dom_mask_];
        if (!thread_safe_) {
            for (const auto& e : cl) {
                const uint64_t lo_v = e.lo_relaxed();
                const EntryStatus st = TTEntry::decode_status(lo_v);
                if (st == ST_EMPTY || e.hash_relaxed() != bhash) continue;
                const Hand eh = TTEntry::decode_hand(lo_v);
                const uint64_t hi_v = e.hi_relaxed();
                if (st == ST_PROVEN) {
                    if (hand_dominance_ ? hand_ge(black_hand, eh) : black_hand == eh) {
                        return {0, INF_PN, eh, TTEntry::decode_best_move(hi_v), TTEntry::decode_min_depth(hi_v), true, ST_PROVEN};
                    }
                } else if (st == ST_DISPROVEN) {
                    if (hand_dominance_ ? hand_ge(eh, black_hand) : black_hand == eh) {
                        return {INF_PN, 0, eh, Move::none(), TTEntry::decode_min_depth(hi_v), true, ST_DISPROVEN};
                    }
                }
            }
            return {};
        }
        for (;;) {
            const uint64_t s1 = cl.seq.load(std::memory_order_acquire);
            if (s1 & 1ULL) {
#if defined(__aarch64__)
                asm volatile("yield" ::: "memory");
#endif
                continue;
            }
            uint64_t snap_hash[CLUSTER_SIZE];
            uint64_t snap_lo[CLUSTER_SIZE];
            uint64_t snap_hi[CLUSTER_SIZE];
            for (size_t i = 0; i < CLUSTER_SIZE; ++i) {
                snap_hash[i] = cl.entries[i].hash_relaxed();
                snap_lo[i]   = cl.entries[i].lo_relaxed();
                snap_hi[i]   = cl.entries[i].hi_relaxed();
            }
            std::atomic_thread_fence(std::memory_order_acquire);
            const uint64_t s2 = cl.seq.load(std::memory_order_relaxed);
            if (s1 == s2) {
                for (size_t i = 0; i < CLUSTER_SIZE; ++i) {
                    const uint64_t lo_v = snap_lo[i];
                    const EntryStatus st = TTEntry::decode_status(lo_v);
                    if (st == ST_EMPTY || snap_hash[i] != bhash) continue;
                    const Hand eh = TTEntry::decode_hand(lo_v);
                    const uint64_t hi_v = snap_hi[i];
                    if (st == ST_PROVEN) {
                        if (hand_dominance_ ? hand_ge(black_hand, eh) : black_hand == eh) {
                            return {0, INF_PN, eh, TTEntry::decode_best_move(hi_v), TTEntry::decode_min_depth(hi_v), true, ST_PROVEN};
                        }
                    } else if (st == ST_DISPROVEN) {
                        if (hand_dominance_ ? hand_ge(eh, black_hand) : black_hand == eh) {
                            return {INF_PN, 0, eh, Move::none(), TTEntry::decode_min_depth(hi_v), true, ST_DISPROVEN};
                        }
                    }
                }
                return {};
            }
        }
    }

    LookupResult probe(uint64_t bhash, Hand black_hand) const {
        auto dom_res = probe_dom(bhash, black_hand);
        if (dom_res.found) return dom_res;

        const auto& cl = work_clusters_[work_hash(bhash, black_hand) & work_mask_];
        if (!thread_safe_) {
            for (const auto& e : cl) {
                const uint64_t lo_v = e.lo_relaxed();
                const EntryStatus st = TTEntry::decode_status(lo_v);
                if (st != ST_WORKING || e.hash_relaxed() != bhash) continue;
                const Hand eh = TTEntry::decode_hand(lo_v);
                if (eh == black_hand) {
                    const uint64_t hi_v = e.hi_relaxed();
                    return {TTEntry::decode_pn(lo_v), TTEntry::decode_dn(hi_v), eh,
                            TTEntry::decode_best_move(hi_v), TTEntry::decode_min_depth(hi_v), true, ST_WORKING};
                }
            }
            return {};
        }
        for (;;) {
            const uint64_t s1 = cl.seq.load(std::memory_order_acquire);
            if (s1 & 1ULL) {
#if defined(__aarch64__)
                asm volatile("yield" ::: "memory");
#endif
                continue;
            }
            uint64_t snap_hash[CLUSTER_SIZE];
            uint64_t snap_lo[CLUSTER_SIZE];
            uint64_t snap_hi[CLUSTER_SIZE];
            for (size_t i = 0; i < CLUSTER_SIZE; ++i) {
                snap_hash[i] = cl.entries[i].hash_relaxed();
                snap_lo[i]   = cl.entries[i].lo_relaxed();
                snap_hi[i]   = cl.entries[i].hi_relaxed();
            }
            std::atomic_thread_fence(std::memory_order_acquire);
            const uint64_t s2 = cl.seq.load(std::memory_order_relaxed);
            if (s1 == s2) {
                for (size_t i = 0; i < CLUSTER_SIZE; ++i) {
                    const uint64_t lo_v = snap_lo[i];
                    const EntryStatus st = TTEntry::decode_status(lo_v);
                    if (st != ST_WORKING || snap_hash[i] != bhash) continue;
                    const Hand eh = TTEntry::decode_hand(lo_v);
                    if (eh == black_hand) {
                        const uint64_t hi_v = snap_hi[i];
                        return {TTEntry::decode_pn(lo_v), TTEntry::decode_dn(hi_v), eh,
                                TTEntry::decode_best_move(hi_v), TTEntry::decode_min_depth(hi_v), true, ST_WORKING};
                    }
                }
                return {};
            }
        }
    }

    // Eviction-free proof lookup for independent Proof-DAG verification
    LookupResult probe_proven(uint64_t bhash, Hand black_hand) const {
        auto lr = probe_dom(bhash, black_hand);
        if (lr.found && lr.status == ST_PROVEN) return lr;
        const size_t sh = bhash & (PROOF_SHARDS - 1);
        std::unique_lock<std::mutex> lk;
        if (thread_safe_) lk = std::unique_lock<std::mutex>(proof_locks_[sh].mtx);
        auto it = proof_shards_[sh].find(bhash);
        if (it != proof_shards_[sh].end()) {
            for (const auto& pe : it->second) {
                if (hand_ge(black_hand, pe.hand)) {
                    return {0, INF_PN, pe.hand, pe.best_move, 0, true, ST_PROVEN};
                }
            }
        }
        return lr;
    }

    size_t proof_store_count() const {
        size_t tot = 0;
        for (size_t i = 0; i < PROOF_SHARDS; ++i) tot += proof_shards_[i].size();
        return tot;
    }

    inline void prefetch(uint64_t bhash) const {
        __builtin_prefetch(&dom_clusters_[bhash & dom_mask_], 0, 1);
    }
    inline void prefetch(uint64_t bhash, Hand black_hand) const {
        __builtin_prefetch(&dom_clusters_[bhash & dom_mask_], 0, 1);
        __builtin_prefetch(&work_clusters_[work_hash(bhash, black_hand) & work_mask_], 0, 1);
    }

    void record_proof_locked(uint64_t bhash, Hand h, Move best_move) {
        const size_t sh = bhash & (PROOF_SHARDS - 1);
        std::unique_lock<std::mutex> lk;
        if (thread_safe_) lk = std::unique_lock<std::mutex>(proof_locks_[sh].mtx);
        auto& vec = proof_shards_[sh][bhash];
        for (auto& pe : vec) {
            if (hand_ge(pe.hand, h)) {
                pe.hand = h;
                if (!best_move.is_none()) pe.best_move = best_move;
                return;
            }
            if (hand_ge(h, pe.hand)) {
                if (pe.best_move.is_none() && !best_move.is_none()) pe.best_move = best_move;
                return;
            }
        }
        if (vec.size() < 32) {
            vec.push_back({h, best_move});
        }
    }

    void store(uint64_t bhash, Hand h, uint32_t pn, uint32_t dn, Move best_move,
               EntryStatus st, uint16_t depth) {
        const uint16_t d13 = std::min<uint16_t>(depth, 0x1FFFu);
        if (st == ST_WORKING) {
            const size_t idx = work_hash(bhash, h) & work_mask_;
            std::unique_lock<std::mutex> lk;
            if (thread_safe_) lk = std::unique_lock<std::mutex>(work_locks_[idx & (NUM_LOCKS - 1)].mtx);
            auto& cl = work_clusters_[idx];
            auto write_with_seq = [&](auto&& fn) {
                if (!thread_safe_) {
                    fn();
                } else {
                    const uint64_t s = cl.seq.load(std::memory_order_relaxed);
                    cl.seq.store(s + 1, std::memory_order_relaxed);
                    std::atomic_thread_fence(std::memory_order_release);
                    fn();
                    cl.seq.store(s + 2, std::memory_order_release);
                }
            };
            for (auto& e : cl) {
                const uint64_t lo_v = e.lo_relaxed();
                const EntryStatus est = TTEntry::decode_status(lo_v);
                if (est != ST_WORKING || e.hash_relaxed() != bhash) continue;
                if (TTEntry::decode_hand(lo_v) == h) {
                    const uint64_t hi_v = e.hi_relaxed();
                    const uint16_t md = std::min(TTEntry::decode_min_depth(hi_v), d13);
                    Move bm = best_move.is_none() ? TTEntry::decode_best_move(hi_v) : best_move;
                    write_with_seq([&]() {
                        e.set_lo(h, ST_WORKING, pn, generation_);
                        e.set_hi(dn, bm, md);
                    });
                    return;
                }
            }
            size_t victim = 0;
            int best_score = std::numeric_limits<int>::max();
            for (size_t i = 0; i < CLUSTER_SIZE; ++i) {
                const uint64_t ilo = cl[i].lo_relaxed();
                const EntryStatus ist = TTEntry::decode_status(ilo);
                if (ist == ST_EMPTY) {
                    victim = i;
                    break;
                }
                const uint64_t ihi = cl[i].hi_relaxed();
                int score = (TTEntry::decode_age(ilo) == generation_) ? 2000 : 0;
                uint16_t emd = TTEntry::decode_min_depth(ihi);
                score += (emd < 64) ? static_cast<int>(64 - emd) * 16 : 0;
                uint32_t sum = TTEntry::decode_pn(ilo) + TTEntry::decode_dn(ihi);
                score += static_cast<int>(sum > 500 ? 500 : sum);
                if (score < best_score) {
                    best_score = score;
                    victim = i;
                }
            }
            write_with_seq([&]() {
                cl[victim].set(bhash, h, ST_WORKING, pn, dn, best_move, generation_, d13);
            });
            return;
        }

        const size_t idx = bhash & dom_mask_;
        bool need_record_proof = (st == ST_PROVEN);
        {
            std::unique_lock<std::mutex> lk;
            if (thread_safe_) lk = std::unique_lock<std::mutex>(dom_locks_[idx & (NUM_LOCKS - 1)].mtx);
            auto& cl = dom_clusters_[idx];

            auto write_with_seq = [&](auto&& fn) {
                if (!thread_safe_) {
                    fn();
                } else {
                    const uint64_t s = cl.seq.load(std::memory_order_relaxed);
                    cl.seq.store(s + 1, std::memory_order_relaxed);
                    std::atomic_thread_fence(std::memory_order_release);
                    fn();
                    cl.seq.store(s + 2, std::memory_order_release);
                }
            };

            for (auto& e : cl) {
                const uint64_t lo_v = e.lo_relaxed();
                const EntryStatus est = TTEntry::decode_status(lo_v);
                if (est == ST_EMPTY || e.hash_relaxed() != bhash) continue;
                const Hand eh = TTEntry::decode_hand(lo_v);
                const uint64_t hi_v = e.hi_relaxed();
                const uint16_t md = std::min(TTEntry::decode_min_depth(hi_v), d13);
                if (st == ST_PROVEN && est == ST_PROVEN) {
                    if (hand_ge(h, eh)) {
                        // Already proven in TT with superior or equal hand (and therefore in ProofStore)
                        const Move ebm = TTEntry::decode_best_move(hi_v);
                        if (!ebm.is_none() || best_move.is_none()) {
                            need_record_proof = false;
                            return;
                        }
                        write_with_seq([&]() {
                            e.set_hi(INF_PN, best_move, md);
                        });
                        goto done_cluster;
                    }
                    if (hand_ge(eh, h)) {
                        Move bm = best_move.is_none() ? TTEntry::decode_best_move(hi_v) : best_move;
                        write_with_seq([&]() {
                            e.set_lo(h, ST_PROVEN, 0, generation_);
                            e.set_hi(INF_PN, bm, md);
                        });
                        goto done_cluster;
                    }
                } else if (st == ST_DISPROVEN && est == ST_DISPROVEN) {
                    if (hand_ge(h, eh)) {
                        write_with_seq([&]() {
                            e.set_lo(h, ST_DISPROVEN, INF_PN, generation_);
                            e.set_hi(0, Move::none(), md);
                        });
                        return;
                    }
                    if (hand_ge(eh, h)) return;
                } else if (eh == h) {
                    Move bm = best_move.is_none() ? TTEntry::decode_best_move(hi_v) : best_move;
                    write_with_seq([&]() {
                        e.set_lo(h, st, pn, generation_);
                        e.set_hi(dn, bm, md);
                    });
                    goto done_cluster;
                }
            }

            size_t victim = 0;
            int best_score = std::numeric_limits<int>::max();
            for (size_t i = 0; i < CLUSTER_SIZE; ++i) {
                const uint64_t ilo = cl[i].lo_relaxed();
                const EntryStatus ist = TTEntry::decode_status(ilo);
                if (ist == ST_EMPTY) {
                    victim = i;
                    break;
                }
                int score = (ist == ST_PROVEN) ? 100000 : 10000;
                if (TTEntry::decode_age(ilo) == generation_) score += 1000;
                uint16_t emd = TTEntry::decode_min_depth(cl[i].hi_relaxed());
                score += (emd < 64) ? static_cast<int>(64 - emd) * 8 : 0;
                if (score < best_score) {
                    best_score = score;
                    victim = i;
                }
            }

            write_with_seq([&]() {
                cl[victim].set(bhash, h, st, pn, dn, best_move, generation_, d13);
            });
        }
    done_cluster:
        if (need_record_proof) {
            record_proof_locked(bhash, h, best_move);
        }
    }

private:
    struct ProofEntry {
        Hand hand = HAND_EMPTY;
        Move best_move = Move::none();
    };
    struct alignas(128) AlignedMutex {
        std::mutex mtx;
    };
    static constexpr size_t NUM_LOCKS = 256;
    static constexpr size_t PROOF_SHARDS = 256;
    std::unique_ptr<TTCluster[]> dom_clusters_;
    std::unique_ptr<TTCluster[]> work_clusters_;
    size_t dom_num_clusters_ = 0;
    size_t work_num_clusters_ = 0;
    mutable std::array<AlignedMutex, NUM_LOCKS> dom_locks_;
    mutable std::array<AlignedMutex, NUM_LOCKS> work_locks_;
    std::array<std::unordered_map<uint64_t, std::vector<ProofEntry>>, PROOF_SHARDS> proof_shards_;
    mutable std::array<AlignedMutex, PROOF_SHARDS> proof_locks_;
    size_t dom_mask_ = 0;
    size_t work_mask_ = 0;
    uint16_t generation_ = 1;
    bool thread_safe_ = false;
    bool hand_dominance_ = true;
};

// ============================================================================
// 7. df-pn+ (with TCA & Sound Muda-ai Dominance) + Independent Verifier
// ============================================================================

enum class Verdict { MATE, NO_MATE, UNKNOWN };

struct SolveStats {
    uint64_t nodes = 0;
    uint64_t tt_hits = 0;
    uint64_t mate1_hits = 0;
    uint64_t loop_cuts = 0;
    uint64_t mudaai_skips = 0;
    uint64_t tca_bumps = 0;
    uint64_t staged_inter_nodes = 0;
    uint64_t staged_inter_opened = 0;
    uint64_t staged_inter_total = 0;
    double search_ms = 0.0;
    double verify_ms = 0.0;
    double elapsed_ms = 0.0;
};

struct SakuiCandidate {
    std::vector<Move> pv;
    int plies = 0;
    int surplus_count = 0;
    uint8_t enum_tier = 0; // 0: primary/1A/1B, 1: 1C same-to alternative
};

// WP-5-1C Fix C: Secure all deduplicated Phase 1 candidates first, fill only remaining
// slots up to `cap` with deduplicated Phase 2 candidates, mark `truncated = true` if any
// candidate is omitted by `cap`, and rank the finalized adopted set afterwards.
inline std::vector<SakuiCandidate> merge_sakui_phase1_phase2(
    std::vector<SakuiCandidate>& phase1,
    std::vector<SakuiCandidate>& phase2,
    bool phase2_ok,
    size_t cap,
    bool& truncated) {
    auto rank_cmp = [](const SakuiCandidate& a, const SakuiCandidate& b) {
        if (a.surplus_count != b.surplus_count) return a.surplus_count < b.surplus_count;
        if (a.enum_tier != b.enum_tier) return a.enum_tier < b.enum_tier;
        return a.plies < b.plies;
    };

    std::vector<SakuiCandidate> uniq;
    uniq.reserve(std::min(cap, phase1.size() + phase2.size()));
    for (auto& c : phase1) {
        bool dup = false;
        for (const auto& u : uniq) {
            if (u.pv == c.pv) { dup = true; break; }
        }
        if (!dup) uniq.push_back(std::move(c));
    }
    if (uniq.size() > cap) {
        std::stable_sort(uniq.begin(), uniq.end(), rank_cmp);
        uniq.resize(cap);
        truncated = true;
    }

    if (!phase2_ok || phase2.empty()) {
        truncated = true;
    } else {
        std::vector<SakuiCandidate> p2_only;
        p2_only.reserve(phase2.size());
        for (auto& c : phase2) {
            bool dup = false;
            for (const auto& u : uniq) {
                if (u.pv == c.pv) { dup = true; break; }
            }
            if (!dup) {
                for (const auto& u : p2_only) {
                    if (u.pv == c.pv) { dup = true; break; }
                }
            }
            if (!dup) p2_only.push_back(std::move(c));
        }
        if (!p2_only.empty()) {
            std::stable_sort(p2_only.begin(), p2_only.end(), rank_cmp);
            const size_t rem = (uniq.size() < cap) ? (cap - uniq.size()) : 0;
            const size_t take = std::min(rem, p2_only.size());
            for (size_t i = 0; i < take; ++i) {
                uniq.push_back(std::move(p2_only[i]));
            }
            if (p2_only.size() > take) {
                truncated = true;
            }
        }
    }

    std::stable_sort(uniq.begin(), uniq.end(), rank_cmp);
    return uniq;
}

enum class AbortReason : uint8_t {
    NONE = 0,
    NODE_LIMIT,
    TIME_LIMIT,
    DEPTH_LIMIT,
    EXTERNAL_STOP,
    VERIFICATION_FAILED,
    MOVELIST_OVERFLOW
};

inline const char* abort_reason_str(AbortReason r) {
    switch (r) {
        case AbortReason::NONE: return "none";
        case AbortReason::NODE_LIMIT: return "node_limit";
        case AbortReason::TIME_LIMIT: return "time_limit";
        case AbortReason::DEPTH_LIMIT: return "depth_limit";
        case AbortReason::EXTERNAL_STOP: return "external_stop";
        case AbortReason::VERIFICATION_FAILED: return "verification_failed";
        case AbortReason::MOVELIST_OVERFLOW: return "movelist_overflow";
    }
    return "unknown";
}

struct SolveResult {
    Verdict verdict = Verdict::UNKNOWN;
    AbortReason abort_reason = AbortReason::NONE;
    std::vector<Move> pv;
    std::vector<Move> mudaai_excluded_pv;
    bool verified = false;
    bool shortest_proven = false;
    bool surplus = false;
    int surplus_count = 0;
    bool mudaai_excluded_surplus = false;
    int mudaai_excluded_surplus_count = 0;
    std::string strict_claim = "unknown";
    std::string mudaai_claim = "operational_mudaai_length";
    std::string mudaai_method = "same_as_strict";
    // D5 (Phase 3): OPERATIONAL when the operational search finished its length descent,
    // UNKNOWN when it was skipped, disabled or ran out of budget (value is then an upper bound).
    std::string mudaai_status = "OPERATIONAL";
    std::string mudaai_reason = "none";
    uint64_t nominal_nodes = 0;
    int verified_max_plies = 0;
    int mudaai_excluded_plies = 0;
    int mudaai_removed_pairs = 0;
    int mudaai_cut_plies = 0;
    std::vector<SakuiCandidate> sakui_candidates;
    bool sakui_truncated = false;
    std::string sakui_source = "none";
    uint64_t sakui_probe_nodes = 0;
    SolveStats stats;

    // Stage 2C: Independent proof certificate generation & ProofStore status
    proof::VerificationStatus proof_status = proof::VerificationStatus::UNKNOWN;
    proof::VerificationFailureKind proof_failure_kind = proof::VerificationFailureKind::NONE;
    std::string proof_message;
    std::optional<proof::ProofCertificate> proof_cert;
    std::string proof_cert_json;
    double cert_build_ms = 0.0;
    double cert_verify_ms = 0.0;
    bool proof_saved = false;
    size_t proof_dag_nodes = 0;
    size_t proof_dag_edges = 0;

    // Stage 2D: Lower-bound proof & shortest-mate upper/lower bound integration
    proof::VerificationStatus lb_proof_status = proof::VerificationStatus::UNKNOWN;
    proof::VerificationFailureKind lb_proof_failure_kind = proof::VerificationFailureKind::NONE;
    std::string lb_proof_message;
    std::optional<proof::ProofCertificate> lb_proof_cert;
    std::string lb_proof_cert_json;
    double lb_cert_build_ms = 0.0;
    double lb_cert_verify_ms = 0.0;
    bool lb_proof_saved = false;
    size_t lb_proof_dag_nodes = 0;
    size_t lb_proof_dag_edges = 0;

    proof::ShortestProofStatus shortest_proof_status = proof::ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED;
    std::optional<uint32_t> shortest_certified_plies;
    std::string shortest_proof_message;
};

struct SolverConfig {
    uint64_t max_nodes = 5000000;
    int max_depth = 200;
    int num_threads = 1;
    double max_time_ms = 0.0; // <= 0 means unlimited
    bool force_deadline_expired = false; // deterministic test hook: sets deadline strictly in the past
    std::atomic<bool>* external_stop = nullptr;
    bool find_shortest = false;
    bool verify_proof = true;
    bool find_nominal = false;
    bool staged_interpositions = true;
    // Phase 6 ablation switches (docs/PHASE6_SPEC.md). Each only changes search order/efficiency,
    // never the semantics of a verdict: every verdict is still proven or verified independently.
    bool opt_tca = true;        // df-pn+ threshold control: bump thresholds once before returning to the parent
    bool opt_mate1 = true;      // immediate mate-in-1 detection at OR nodes of the unbounded search only (the bounded search depends on it for correctness)
    bool opt_hysteresis = true; // 1+eps threshold hysteresis (off: +1 only)
    bool opt_portfolio = true;  // shallow-depth move-order diversification of non-zero workers
    bool opt_hand_dominance = true; // TT hits by hand dominance (off: identical hand only)
    bool opt_bounded_hand_dominance = true; // same for the bounded (--shortest) TT dominance table
    bool sakui_mode = false;
    size_t sakui_max_pvs = 32;
    uint64_t nominal_max_nodes = 3000000;
    double nominal_time_ms = 3000.0;

    // Stage 2C: Proof certificate extraction & ProofStore boundary
    bool generate_proof_cert = false;
    proof::CertificateKind proof_cert_kind = proof::CertificateKind::MATE;
    std::optional<uint32_t> proof_bound_plies;
    bool export_proof_json = false;
    std::string proof_store_path;
    bool simulate_proof_save_failure = false;
    bool strict_proof_hint_only = false;
    proof::ExtractionBudget proof_extract_budget{};
    proof::VerifyBudget proof_verify_budget{};

    // Stage 2D: Shortest-mate (UB + LB) proof integration
    bool generate_shortest_proof = false;
    std::string lb_proof_store_path;
};

class DfPnSolver {
public:
    using Config = SolverConfig;

    explicit DfPnSolver(size_t tt_clusters = (1u << 17)) : tt_(tt_clusters) {}

    void clear_tables() {
        tt_.clear();
        btt_.reset();
        bdom_.reset();
        btt_valid_for_current_solve_ = false;
        for (auto& sh : bproof_shards_) sh.clear();
    }

    bool test_bounded_proof_hand_regression(Position p_mate, Position p_nomate, int num_threads) {
        stats_ = SolveStats{};
        max_nodes_ = 200000;
        max_depth_ = 200;
        aborted_ = false;
        btt_thread_safe_ = (num_threads > 1);
        init_bounded_tt();
        BoundedOutcome r1 = (num_threads > 1)
            ? solve_bounded_parallel(p_mate, 3, num_threads)
            : mid_bounded(p_mate, INF_PN - 1, INF_PN - 1, 3);
        BoundedOutcome r2 = (num_threads > 1)
            ? solve_bounded_parallel(p_nomate, 3, num_threads)
            : mid_bounded(p_nomate, INF_PN - 1, INF_PN - 1, 3);
        return (r1.pn == 0 && r2.dn == 0 && r2.pn != 0 && !aborted_);
    }

    // Regression: verify NominalExclusionSolver::select_nominal_pv descends from incumbent 3-ply
    // down to 1-ply nominal mate (requires lb = -1 in descend_from_best) and matches end-to-end solve.
    bool test_nominal_descend_3to1_regression(Position pos, int num_threads) {
        Config cfg;
        cfg.max_nodes = 200000;
        cfg.num_threads = num_threads;
        cfg.find_shortest = true;
        cfg.verify_proof = true;
        cfg.find_nominal = true;
        auto res = solve(pos, cfg);
        if (res.verdict != Verdict::MATE || !res.verified || res.verified_max_plies != 3 || !res.shortest_proven) {
            return false;
        }
        if (res.mudaai_excluded_plies != 1) return false;
        // Force start_depth = 3 (as when incumbent is 3-ply) so descend_from_best must test d = 1.
        auto nom = NominalExclusionSolver::select_nominal_pv(pos, res.pv, 3, 200000, 2000.0, this);
        if (!(nom.found && nom.pv.size() == 1)) return false;
        // Nominal TT sizing: the default budget keeps 2^17 clusters; long searches get a larger table
        // (capped), and the large-table path must give the same answer.
        if (NominalExclusionSolver::nominal_tt_clusters_for_budget(3000000) != (size_t{1} << 17) ||
            NominalExclusionSolver::nominal_tt_clusters_for_budget(80000000) != (size_t{1} << 20) ||
            NominalExclusionSolver::nominal_tt_clusters_for_budget(UINT64_MAX) != (size_t{1} << 20)) {
            return false;
        }
        auto nom_big = NominalExclusionSolver::select_nominal_pv(pos, res.pv, 3, 80000000, 2000.0, this);
        return (nom_big.found && nom_big.pv == nom.pv);
    }

    // Regression: verify minimax-sound PV minimization never over-shortens a line below
    // an ancestor AND-node's longest non-futile defense (1T/4T).
    bool test_pv_minimax_ancestor_regression(Position pos, int num_threads) {
        Config cfg;
        cfg.max_nodes = 200000;
        cfg.num_threads = num_threads;
        cfg.find_shortest = true;
        cfg.verify_proof = true;
        cfg.find_nominal = true;
        auto res = solve(pos, cfg);
        if (res.verdict != Verdict::MATE || !res.verified || !res.shortest_proven ||
            res.verified_max_plies != 5 || res.mudaai_excluded_plies != 5) {
            return false;
        }
        // Build a legal 5-ply PV taking shorter ply-2 defense 3b3a (mate in 3 via G*2b)
        // while ancestor AND-node j=1 has 5-ply defense L*2b.
        static const char* usi_line[5] = {"R*1b", "3b3a", "1b1a+", "3a3b", "G*3c"};
        std::vector<Move> crafted;
        crafted.reserve(5);
        Position cur = pos;
        MoveList legal;
        for (const char* u : usi_line) {
            if (cur.side == BLACK) cur.generate_checks(legal);
            else cur.generate_evasions(legal);
            Move found = Move::none();
            for (Move m : legal) {
                if (m.to_usi() == u) { found = m; break; }
            }
            if (found.is_none()) return false;
            crafted.push_back(found);
            cur.do_move(found);
        }
        if (!verify_line_modulo(pos, crafted)) return false;
        // Must refuse to over-shorten 5 -> 3 (ancestor j=1 has 5-ply L*2b).
        bool ch = NominalExclusionSolver::minimize_nominal_pv(pos, crafted, this);
        return (!ch && crafted.size() == 5);
    }

    // Regression: poisoned ST_PROVEN TT entry that fails proof verification must downgrade
    // public verdict from MATE to UNKNOWN with AbortReason::VERIFICATION_FAILED.
    bool test_verification_failure_downgrade_regression(Position pos) {
        clear_tables();
        tt_.store(pos.board_hash, pos.hand[BLACK], 0, INF_PN, Move::none(), ST_PROVEN, 0);
        Config cfg;
        cfg.max_nodes = 10000;
        cfg.num_threads = 1;
        cfg.verify_proof = true;
        cfg.find_shortest = false;
        auto res = solve(pos, cfg);
        return (res.verdict == Verdict::UNKNOWN && !res.verified &&
                res.abort_reason == AbortReason::VERIFICATION_FAILED &&
                res.strict_claim == "unknown");
    }

    // Regression: minimize_strict_pv must honor external_stop and never clear aborted_ state.
    bool test_minimize_respects_stop_regression(Position pos, std::vector<Move> pv) {
        std::atomic<bool> stop_flag{true};
        external_stop_ = &stop_flag;
        has_deadline_ = false;
        aborted_ = false;
        abort_reason_ = AbortReason::NONE;
        const size_t orig_len = pv.size();
        bool changed = minimize_strict_pv(pos, pv);
        bool ok = (!changed && pv.size() == orig_len && aborted_ &&
                   abort_reason_ == AbortReason::EXTERNAL_STOP);
        external_stop_ = nullptr;
        return ok;
    }

    SolveResult solve(Position pos, const Config& cfg = Config{}) {
        auto t0 = std::chrono::steady_clock::now();
        SolveResult res;
        stats_ = SolveStats{};
        max_nodes_ = cfg.max_nodes;
        max_depth_ = cfg.max_depth;
        staged_interpositions_ = cfg.staged_interpositions;
        opt_tca_ = cfg.opt_tca;
        opt_mate1_ = cfg.opt_mate1;
        opt_hysteresis_ = cfg.opt_hysteresis;
        opt_portfolio_ = cfg.opt_portfolio;
        tt_.set_hand_dominance(cfg.opt_hand_dominance);
        opt_bhand_dominance_ = cfg.opt_bounded_hand_dominance;
        aborted_ = false;
        abort_reason_ = AbortReason::NONE;
        btt_valid_for_current_solve_ = false;
        external_stop_ = cfg.external_stop;
        has_deadline_ = (cfg.force_deadline_expired || cfg.max_time_ms > 0.0);
        if (cfg.force_deadline_expired) {
            deadline_ = t0 - std::chrono::seconds(1);
        } else if (has_deadline_) {
            deadline_ = t0 + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                std::chrono::duration<double, std::milli>(cfg.max_time_ms));
        }
        path_.clear();
        tt_.new_search();

        auto finalize = [&]() -> SolveResult {
            if (!cfg.verify_proof && !cfg.generate_proof_cert && !cfg.generate_shortest_proof) {
                res.verified = false;
                if (res.verdict == Verdict::MATE || res.verdict == Verdict::NO_MATE) {
                    res.strict_claim = "unverified_search_only";
                } else {
                    res.strict_claim = "unknown";
                }
            }
            res.stats = stats_;
            res.stats.elapsed_ms = elapsed_ms(t0);
            return res;
        };

        if (!cfg.verify_proof && (cfg.generate_proof_cert || cfg.generate_shortest_proof)) {
            res.verdict = Verdict::UNKNOWN;
            res.verified = false;
            res.strict_claim = "unknown";
            res.abort_reason = AbortReason::VERIFICATION_FAILED;
            res.proof_status = proof::VerificationStatus::UNKNOWN;
            res.proof_failure_kind = proof::VerificationFailureKind::UNSUPPORTED_PROFILE;
            res.proof_message = "verify_proof=false cannot be combined with certificate generation (GMN-00 R3)";
            res.lb_proof_status = proof::VerificationStatus::UNKNOWN;
            res.lb_proof_failure_kind = proof::VerificationFailureKind::UNSUPPORTED_PROFILE;
            res.lb_proof_message = res.proof_message;
            res.shortest_proof_status = proof::ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED;
            res.shortest_proof_message = res.proof_message;
            return finalize();
        }

        if (pos.side != BLACK || pos.king_sq[WHITE] == SQ_NONE) {
            res.verdict = Verdict::UNKNOWN;
            return finalize();
        }
        AbortReason pre_abort = AbortReason::NONE;
        if (check_time_or_stop(pre_abort)) {
            record_abort(pre_abort);
            res.verdict = Verdict::UNKNOWN;
            res.abort_reason = abort_reason_;
            return finalize();
        }

        Move m1 = pos.find_mate_in_1();
        if (!m1.is_none()) {
            stats_.nodes++;
            stats_.mate1_hits++;
            res.verdict = Verdict::MATE;
            // Prefer a mate-in-1 that minimizes attacker's remaining hand count r
            Move best_m1 = m1;
            int best_sur_r = 999;
            {
                MoveList checks;
                pos.generate_checks(checks);
                for (Move cm : checks) {
                    pos.do_move(cm);
                    bool mated = !pos.has_any_evasion(WHITE);
                    int sur_r = hand_total(pos.hand[BLACK]);
                    pos.undo_move(cm);
                    if (mated && sur_r < best_sur_r) {
                        best_m1 = cm;
                        best_sur_r = sur_r;
                        if (best_sur_r == 0) break;
                    }
                }
            }
            if (best_sur_r == 999) best_sur_r = hand_total(pos.hand[BLACK]);
            res.pv = {best_m1};
            if (cfg.verify_proof) {
                auto vr = verify_mate_pv_or_tt(pos, res.pv, true);
                res.verified = vr.ok;
                res.verified_max_plies = vr.plies;
                res.surplus_count = vr.ok ? vr.surplus_count : best_sur_r;
                res.surplus = (res.surplus_count > 0);
                if (res.verified) {
                    res.mudaai_excluded_pv = res.pv;
                    res.mudaai_excluded_plies = res.verified_max_plies;
                    res.mudaai_excluded_surplus_count = res.surplus_count;
                    res.mudaai_excluded_surplus = res.surplus;
                    res.mudaai_method = "same_as_strict";
                    if (cfg.find_shortest) res.shortest_proven = true;
                    res.strict_claim = res.shortest_proven ? "strict_mate_exact" : "strict_mate_upper_bound";
                    res.mudaai_claim = "operational_mudaai_length";
                    if (cfg.sakui_mode && !res.pv.empty()) {
                        size_t cap = std::max<size_t>(1, std::min<size_t>(256, cfg.sakui_max_pvs));
                        MoveList checks;
                        pos.generate_checks(checks);
                        std::vector<SakuiCandidate> m1;
                        m1.push_back({res.pv, res.verified_max_plies, res.surplus_count});
                        Move pv0 = res.pv.front();
                        for (Move m : checks) {
                            if (m == pv0) continue;
                            pos.do_move(m);
                            bool mated = !pos.has_any_evasion(WHITE);
                            int sur_r = hand_total(pos.hand[BLACK]);
                            pos.undo_move(m);
                            if (mated) {
                                m1.push_back({{m}, 1, sur_r});
                            }
                        }
                        std::stable_sort(m1.begin(), m1.end(), [](const SakuiCandidate& a, const SakuiCandidate& b) {
                            return a.surplus_count < b.surplus_count;
                        });
                        if (m1.size() > cap) {
                            m1.resize(cap);
                            res.sakui_truncated = true;
                        }
                        res.sakui_candidates = std::move(m1);
                        res.sakui_source = "mate1";
                    }
                } else {
                    res.verdict = Verdict::UNKNOWN;
                    res.abort_reason = (abort_reason_ != AbortReason::NONE)
                        ? abort_reason_ : AbortReason::VERIFICATION_FAILED;
                    res.strict_claim = "unknown";
                    res.pv.clear();
                }
            } else {
                res.strict_claim = "unverified_search_only";
            }
            if (cfg.generate_proof_cert || cfg.generate_shortest_proof) {
                extract_and_verify_proof_cert(pos, cfg, res);
            }
            return finalize();
        }

        auto t_search = std::chrono::steady_clock::now();
        NodeOutcome root;
        if (cfg.num_threads > 1) {
            root = solve_parallel(pos, cfg.num_threads);
        } else {
            worker_id_ = 0;
            root = mid(pos, INF_PN - 1, INF_PN - 1, 0);
        }
        stats_.search_ms = elapsed_ms(t_search);

        bool proof_cert_extracted = false;
        if (root.pn == 0) {
            if (cfg.verify_proof) {
                auto t_ver = std::chrono::steady_clock::now();
                auto vr = verify_from_tt(pos);
                stats_.verify_ms = elapsed_ms(t_ver);
                res.verified = vr.ok;
                if (vr.ok) {
                    res.verdict = Verdict::MATE;
                    res.pv = vr.pv;
                    res.verified_max_plies = vr.plies;
                    res.surplus_count = vr.surplus_count;
                    res.surplus = (vr.surplus_count > 0);
                } else {
                    res.verdict = Verdict::UNKNOWN;
                    res.abort_reason = (abort_reason_ != AbortReason::NONE)
                        ? abort_reason_ : AbortReason::VERIFICATION_FAILED;
                    res.strict_claim = "unknown";
                }
            } else {
                res.verdict = Verdict::MATE;
                res.strict_claim = "unverified_search_only";
            }
            if (cfg.find_shortest && res.verified) {
                int best_plies = res.verified_max_plies;
                if (best_plies <= 1) {
                    res.shortest_proven = true;
                } else {
                    init_bounded_tt();
                    int lb = 1; // mate-in-1 already checked above
                    int last_proven_target = 0;
                    // Step down by -2 from best_plies instead of midpoint jumps:
                    // overshooting below strict_shortest wastes bounded disproof nodes that
                    // cannot be reused for larger limits, whereas proofs at best_plies - 2
                    // reuse bproof_ and fast early-verify (deep_tiebreak_nodes=0) tightens
                    // best_plies immediately whenever a shorter proof tree was found.
                    while (best_plies > 1 && best_plies - 2 > lb && !aborted_) {
                        int target = best_plies - 2;
                        BoundedOutcome bo = (cfg.num_threads > 1)
                            ? solve_bounded_parallel(pos, target, cfg.num_threads)
                            : mid_bounded(pos, INF_PN - 1, INF_PN - 1, target);
                        if (bo.pn == 0) {
                            auto vr = verify_from_bounded_tt(pos, target, /*deep_tiebreak_nodes=*/0, /*allow_surplus_tiebreak=*/false);
                            if (vr.ok && vr.plies <= target) {
                                res.pv = std::move(vr.pv);
                                res.verified_max_plies = vr.plies;
                                res.surplus_count = vr.surplus_count;
                                res.surplus = (vr.surplus_count > 0);
                                best_plies = vr.plies;
                                last_proven_target = vr.plies;
                            } else {
                                // Verification failed for bounded target; keep prior verified mate conservatively
                                res.shortest_proven = false;
                                break;
                            }
                        } else if (bo.dn == 0 && !aborted_) {
                            lb = std::max(lb, target);
                        } else {
                            break;
                        }
                    }
                    if (last_proven_target > 0) {
                        auto vr = verify_from_bounded_tt(pos, last_proven_target);
                        if (vr.ok && vr.plies <= last_proven_target) {
                            res.pv = std::move(vr.pv);
                            res.verified_max_plies = vr.plies;
                            res.surplus_count = vr.surplus_count;
                            res.surplus = (vr.surplus_count > 0);
                            best_plies = vr.plies;
                        }
                    }
                    if (!aborted_ && (best_plies <= 1 || best_plies - 2 <= lb)) {
                        res.shortest_proven = true;
                    }
                }
                if (res.pv.size() >= 3 && minimize_strict_pv(pos, res.pv)) {
                    res.verified_max_plies = static_cast<int>(res.pv.size());
                    res.surplus_count = compute_pv_surplus_count(pos, res.pv);
                    res.surplus = (res.surplus_count > 0);
                }
                if (res.shortest_proven && res.surplus_count > 0 && !aborted_) {
                    // When the first line found is already the shortest, no bounded proof has compared the
                    // attacker's other mates of that length. Do it here, every node counted against `cap`; the
                    // line is replaced only by an equally long one that leaves fewer pieces.
                    std::unordered_map<BoundedVerifyKey, BoundedMemoEntry, BoundedVerifyKeyHash> memo;
                    std::vector<ExactVerifyKey> active;
                    uint64_t blo = 0, bhi = 0;
                    size_t cap = 1500;
                    auto vr = verify_bounded_rec(pos, res.verified_max_plies, memo, active, blo, bhi, cap,
                                                 /*in_deep_tiebreak=*/true, /*allow_surplus_tiebreak=*/true);
                    if (vr.ok && vr.plies == res.verified_max_plies && vr.surplus_count < res.surplus_count) {
                        res.pv = std::move(vr.pv);
                        res.surplus_count = vr.surplus_count;
                        res.surplus = (vr.surplus_count > 0);
                    }
                }
            }
            if (res.verified) {
                res.strict_claim = res.shortest_proven ? "strict_mate_exact" : "strict_mate_upper_bound";
                res.mudaai_claim = "operational_mudaai_length";
                if (res.verified_max_plies <= 1) {
                    res.mudaai_excluded_pv = res.pv;
                    res.mudaai_excluded_plies = res.verified_max_plies;
                    res.mudaai_excluded_surplus_count = res.surplus_count;
                    res.mudaai_excluded_surplus = res.surplus;
                    res.mudaai_method = "same_as_strict";
                    if (cfg.sakui_mode && !res.pv.empty()) {
                        size_t cap = std::max<size_t>(1, std::min<size_t>(256, cfg.sakui_max_pvs));
                        MoveList checks;
                        pos.generate_checks(checks);
                        std::vector<SakuiCandidate> m1;
                        m1.push_back({res.pv, res.verified_max_plies, res.surplus_count});
                        Move pv0 = res.pv.front();
                        for (Move m : checks) {
                            if (m == pv0) continue;
                            pos.do_move(m);
                            bool mated = !pos.has_any_evasion(WHITE);
                            int sur_r = hand_total(pos.hand[BLACK]);
                            pos.undo_move(m);
                            if (mated) {
                                m1.push_back({{m}, 1, sur_r});
                            }
                        }
                        std::stable_sort(m1.begin(), m1.end(), [](const SakuiCandidate& a, const SakuiCandidate& b) {
                            return a.surplus_count < b.surplus_count;
                        });
                        if (m1.size() > cap) {
                            m1.resize(cap);
                            res.sakui_truncated = true;
                        }
                        res.sakui_candidates = std::move(m1);
                        res.sakui_source = "mate1";
                    }
                } else {
                    auto mf = filter_and_truncate_pv(pos, res.pv);
                    res.mudaai_excluded_pv = mf.pv;
                    res.mudaai_removed_pairs = mf.removed_pairs;
                    res.mudaai_cut_plies = mf.cut_plies;
                    res.mudaai_method = (res.mudaai_excluded_pv != res.pv) ? "post_filter" : "same_as_strict";
                    double eff_nom_ms = cfg.nominal_time_ms;
                    bool skip_nom = false;
                    if (external_stop_ && external_stop_->load(std::memory_order_relaxed)) {
                        skip_nom = true;
                        record_abort(AbortReason::EXTERNAL_STOP);
                    } else if (has_deadline_) {
                        double rem_ms = std::chrono::duration<double, std::milli>(
                            deadline_ - std::chrono::steady_clock::now()).count();
                        if (rem_ms <= 0.0) {
                            skip_nom = true;
                            record_abort(AbortReason::TIME_LIMIT);
                        } else {
                            eff_nom_ms = std::min(eff_nom_ms, rem_ms);
                        }
                    }
                    bool nom_exact = false;
                    if (skip_nom) {
                        res.mudaai_reason = (abort_reason_ == AbortReason::EXTERNAL_STOP)
                            ? "external_stop" : "time_limit";
                    } else if (!(cfg.find_nominal || cfg.sakui_mode)) {
                        res.mudaai_reason = "nominal_disabled";
                    }
                    if (!skip_nom && (cfg.find_nominal || cfg.sakui_mode)) {
                        auto nom = NominalExclusionSolver::select_nominal_pv(
                            pos, res.mudaai_excluded_pv, res.verified_max_plies,
                            cfg.nominal_max_nodes, eff_nom_ms, this,
                            cfg.sakui_mode, cfg.sakui_max_pvs);
                        res.nominal_nodes = nom.nodes;
                        nom_exact = nom.found && !nom.pv.empty() && nom.length_exact;
                        if (!nom_exact) res.mudaai_reason = "nominal_budget_exhausted";
                        if (nom.found && !nom.pv.empty()) {
                            if (nom.pv != res.mudaai_excluded_pv) {
                                res.mudaai_excluded_pv = std::move(nom.pv);
                                res.mudaai_removed_pairs = 0;
                                res.mudaai_cut_plies = 0;
                                res.mudaai_method = (res.mudaai_excluded_pv == res.pv) ? "same_as_strict" : "nominal_search";
                            } else if (res.mudaai_excluded_pv != res.pv) {
                                res.mudaai_method = "nominal_search";
                            }
                        }
                        if (cfg.sakui_mode) {
                            res.sakui_candidates = std::move(nom.sakui_candidates);
                            res.sakui_truncated = nom.sakui_truncated;
                            res.sakui_probe_nodes += nom.sakui_probe_nodes;
                            if (!res.sakui_candidates.empty()) res.sakui_source = "nominal";
                        }
                        if (!nom.found && res.mudaai_excluded_pv.size() >= 3 &&
                            NominalExclusionSolver::minimize_nominal_pv(pos, res.mudaai_excluded_pv, this)) {
                            res.mudaai_removed_pairs = 0;
                            res.mudaai_cut_plies = 0;
                            res.mudaai_method = (res.mudaai_excluded_pv == res.pv) ? "same_as_strict" : "nominal_search";
                        }
                    }
                    res.mudaai_excluded_plies = static_cast<int>(res.mudaai_excluded_pv.size());
                    res.mudaai_excluded_surplus_count = compute_pv_surplus_count(pos, res.mudaai_excluded_pv);
                    res.mudaai_excluded_surplus = (res.mudaai_excluded_surplus_count > 0);
                    if (!nom_exact) {
                        // Never present an unfinished search as "same as strict" (D5-5).
                        res.mudaai_status = "UNKNOWN";
                        res.mudaai_claim = "operational_mudaai_upper_bound";
                        res.mudaai_method = "incomplete";
                    }
                    if (cfg.sakui_mode && res.sakui_candidates.empty()) {
                        if (btt_ && bdom_) {
                            // WP-5-1C v4: Extract proof certificate before bounded sakui probes write to btt_/bproof_
                            // so --sakui-mode ON/OFF produces identical proof certificates.
                            if (cfg.generate_proof_cert || cfg.generate_shortest_proof) {
                                if (abort_reason_ != AbortReason::NONE) res.abort_reason = abort_reason_;
                                extract_and_verify_proof_cert(pos, cfg, res);
                                proof_cert_extracted = true;
                            }
                            uint64_t bnd_probe_nodes = 0;
                            res.sakui_candidates = enumerate_sakui_from_bounded_tt(
                                pos, res.verified_max_plies, cfg.sakui_max_pvs, res.sakui_truncated, &bnd_probe_nodes);
                            res.sakui_probe_nodes += bnd_probe_nodes;
                            if (!res.sakui_candidates.empty()) res.sakui_source = "bounded";
                        }
                        if (res.sakui_candidates.empty() && !res.mudaai_excluded_pv.empty()) {
                            res.sakui_candidates.push_back({
                                res.mudaai_excluded_pv, res.mudaai_excluded_plies, res.mudaai_excluded_surplus_count});
                            res.sakui_source = "fallback";
                        }
                    }
                }
            }
            if (res.verdict == Verdict::MATE && abort_reason_ != AbortReason::NONE) {
                res.abort_reason = abort_reason_;
            }
        } else if (root.dn == 0 && !aborted_ && !root.depth_truncated) {
            res.verdict = Verdict::NO_MATE;
        } else {
            res.verdict = Verdict::UNKNOWN;
            if (abort_reason_ != AbortReason::NONE) {
                res.abort_reason = abort_reason_;
            } else if (root.depth_truncated) {
                res.abort_reason = AbortReason::DEPTH_LIMIT;
            }
        }

        if (!proof_cert_extracted && (cfg.generate_proof_cert || cfg.generate_shortest_proof)) {
            extract_and_verify_proof_cert(pos, cfg, res);
        }

        return finalize();
    }

    static proof::ExactBoardKey exact_key_from_pos(const Position& pos) {
        proof::ExactBoardKey k{};
        k.normalize_unused_slots();
        for (int sq = 0; sq < 81; ++sq) {
            k.board[static_cast<size_t>(sq)] = static_cast<proof::Piece>(pos.board[sq]);
        }
        for (int pt = PAWN; pt <= ROOK; ++pt) {
            k.black_hand[static_cast<size_t>(pt)] = static_cast<uint8_t>(hand_count(pos.hand[BLACK], static_cast<PieceType>(pt)));
            k.white_hand[static_cast<size_t>(pt)] = static_cast<uint8_t>(hand_count(pos.hand[WHITE], static_cast<PieceType>(pt)));
        }
        k.turn = (pos.side == BLACK) ? proof::Color::BLACK : proof::Color::WHITE;
        return k;
    }

    static void bhash_and_hand_from_exact_key(const proof::ExactBoardKey& k, uint64_t& bhash, Hand& bhand) {
        const auto& z = zobrist();
        uint64_t h = 0;
        for (int sq = 0; sq < 81; ++sq) {
            Piece p = static_cast<Piece>(k.board[static_cast<size_t>(sq)]);
            if (p != EMPTY) h ^= z.psq[p][sq];
        }
        if (k.turn == proof::Color::WHITE) h ^= z.side;
        bhash = h;
        Hand bh = HAND_EMPTY;
        for (int pt = PAWN; pt <= ROOK; ++pt) {
            int cnt = k.black_hand[static_cast<size_t>(pt)];
            if (cnt > 0) bh = hand_add(bh, static_cast<PieceType>(pt), cnt);
        }
        bhand = bh;
    }

    void extract_and_verify_proof_cert(const Position& root_pos, const SolverConfig& cfg, SolveResult& res) const {
        res.proof_cert.reset();
        res.proof_cert_json.clear();
        res.proof_saved = false;
        res.proof_dag_nodes = 0;
        res.proof_dag_edges = 0;

        res.lb_proof_status = proof::VerificationStatus::UNKNOWN;
        res.lb_proof_failure_kind = proof::VerificationFailureKind::NONE;
        res.lb_proof_message.clear();
        res.lb_proof_cert.reset();
        res.lb_proof_cert_json.clear();
        res.lb_cert_build_ms = 0.0;
        res.lb_cert_verify_ms = 0.0;
        res.lb_proof_saved = false;
        res.lb_proof_dag_nodes = 0;
        res.lb_proof_dag_edges = 0;
        res.shortest_proof_status = proof::ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED;
        res.shortest_certified_plies.reset();
        res.shortest_proof_message.clear();

        const std::string root_sfen = proof::MateDagExtractor::exact_key_to_sfen(exact_key_from_pos(root_pos));
        proof::Ruleset req_ruleset = proof::Ruleset::core_v1();
        if (root_pos.king_sq[BLACK] != SQ_NONE) {
            req_ruleset.king_mode = proof::KingMode::DUAL_KING;
        }
        const bool use_btt = (btt_ != nullptr && btt_valid_for_current_solve_);

        auto make_mate_hint_fn = [this, use_btt]() {
            return [this, use_btt](const proof::ExactBoardKey& k, int rem_plies) -> std::vector<std::string> {
                std::vector<std::string> hints;
                uint64_t bh = 0;
                Hand bhand = HAND_EMPTY;
                bhash_and_hand_from_exact_key(k, bh, bhand);
                if (use_btt && rem_plies > 0) {
                    BoundedOutcome bo;
                    uint16_t pl = static_cast<uint16_t>(std::min<int>(rem_plies, BTT_INF_PLIES));
                    if (bproof_probe(bh, BLACK, bhand, pl, bo) && !bo.best_move.is_none()) {
                        hints.push_back(bo.best_move.to_usi());
                    } else if (btt_probe(bh, bhand, pl, bo) && bo.pn == 0 && !bo.best_move.is_none()) {
                        hints.push_back(bo.best_move.to_usi());
                    }
                }
                auto lr = tt_.probe_proven(bh, bhand);
                if (lr.found && !lr.best_move.is_none()) {
                    std::string u = lr.best_move.to_usi();
                    if (std::find(hints.begin(), hints.end(), u) == hints.end()) {
                        hints.push_back(std::move(u));
                    }
                }
                return hints;
            };
        };

        auto make_lb_hint_fn = [this, use_btt]() {
            return [this, use_btt](const proof::ExactBoardKey& k, int rem_plies) -> std::vector<std::string> {
                std::vector<std::string> hints;
                if (use_btt && rem_plies > 0) {
                    uint64_t bh = 0;
                    Hand bhand = HAND_EMPTY;
                    bhash_and_hand_from_exact_key(k, bh, bhand);
                    BoundedOutcome bo;
                    uint16_t pl = static_cast<uint16_t>(std::min<int>(rem_plies, BTT_INF_PLIES));
                    if (btt_probe(bh, bhand, pl, bo) && bo.dn == 0 && !bo.best_move.is_none()) {
                        hints.push_back(bo.best_move.to_usi());
                    }
                }
                return hints;
            };
        };

        proof::ExtractionBudget ebudget = cfg.proof_extract_budget;
        if (!ebudget.external_stop) ebudget.external_stop = cfg.external_stop;
        if (cfg.force_deadline_expired) ebudget.force_deadline_expired = true;

        proof::VerifyBudget vbudget = cfg.proof_verify_budget;
        if (!vbudget.external_stop) vbudget.external_stop = cfg.external_stop;
        if (cfg.force_deadline_expired) vbudget.force_deadline_expired = true;

        auto run_mate_or_ub = [&](proof::CertificateKind kind, std::optional<uint32_t> bound_plies,
                                  const std::string& store_path,
                                  proof::VerificationStatus& out_status,
                                  proof::VerificationFailureKind& out_fk,
                                  std::string& out_msg,
                                  std::optional<proof::ProofCertificate>& out_cert,
                                  std::string& out_json,
                                  double& out_build_ms, double& out_verify_ms,
                                  bool& out_saved, size_t& out_nodes, size_t& out_edges) -> bool {
            if (res.verdict != Verdict::MATE) {
                out_status = proof::VerificationStatus::UNKNOWN;
                if (res.verdict == Verdict::NO_MATE) {
                    out_fk = proof::VerificationFailureKind::UNSUPPORTED_PROOF_RULE;
                    out_msg = "MATE/UPPER_BOUND certificate not applicable on NO_MATE position (use CertificateKind::NO_MATE)";
                } else if (res.abort_reason == AbortReason::EXTERNAL_STOP) {
                    out_fk = proof::VerificationFailureKind::VERIFY_EXTERNAL_STOP;
                    out_msg = "search aborted by external_stop";
                } else if (res.abort_reason == AbortReason::TIME_LIMIT) {
                    out_fk = proof::VerificationFailureKind::VERIFY_TIME_LIMIT;
                    out_msg = "search aborted by time_limit";
                } else {
                    out_fk = proof::VerificationFailureKind::VERIFY_NODE_LIMIT;
                    out_msg = "search did not prove mate";
                }
                return false;
            }
            if (!res.verified && cfg.verify_proof) {
                out_status = proof::VerificationStatus::UNKNOWN;
                out_fk = proof::VerificationFailureKind::VERIFY_NODE_LIMIT;
                out_msg = "internal proof verification did not succeed";
                return false;
            }
            if (kind == proof::CertificateKind::VALUE_UPPER_BOUND && !bound_plies.has_value()) {
                out_status = proof::VerificationStatus::UNKNOWN;
                out_fk = proof::VerificationFailureKind::VERIFY_NODE_LIMIT;
                out_msg = "verified upper bound unavailable (verify_proof=false or no verified plies)";
                return false;
            }
            proof::MateExtractionRequest req;
            req.kind = kind;
            req.ruleset = req_ruleset;
            req.initial_sfen = root_sfen;
            req.attacker = proof::Color::BLACK;
            req.bound_plies = bound_plies;
            req.budget = ebudget;
            req.strict_hint_only = cfg.strict_proof_hint_only;
            req.hint_fn = make_mate_hint_fn();

            auto tb0 = std::chrono::steady_clock::now();
            auto ext = proof::MateDagExtractor::extract(req);
            out_build_ms = elapsed_ms(tb0);
            if (ext.status != proof::ExtractionStatus::EXTRACTED || !ext.cert.has_value()) {
                out_status = proof::VerificationStatus::UNKNOWN;
                out_fk = ext.failure_kind;
                out_msg = ext.message;
                return false;
            }
            auto tv0 = std::chrono::steady_clock::now();
            auto vr = proof::IndependentVerifier::verify(*ext.cert, vbudget, proof::ProfileScope::KAGERO_INTERNAL);
            out_verify_ms = elapsed_ms(tv0);
            if (vr.status != proof::VerificationStatus::VALID) {
                out_status = vr.status;
                out_fk = vr.failure_kind;
                out_msg = vr.message;
                return false;
            }
            if (cfg.export_proof_json || !store_path.empty()) {
                auto json_opt = proof::ProofStore::certificate_to_json(*ext.cert);
                if (!json_opt.has_value()) {
                    out_status = proof::VerificationStatus::INVALID;
                    out_fk = proof::VerificationFailureKind::UNSUPPORTED_PROFILE;
                    out_msg = "certificate_to_json failed: unsupported ruleset or enum";
                    return false;
                }
                std::string json = std::move(*json_opt);
                if (!store_path.empty()) {
                    auto sr = proof::ProofStore::save_json_atomic(store_path, json, cfg.simulate_proof_save_failure);
                    if (!sr.ok) {
                        out_status = proof::VerificationStatus::UNKNOWN;
                        out_fk = proof::VerificationFailureKind::VERIFY_EXTERNAL_STOP;
                        out_msg = "proof_store_save_failed: " + sr.error;
                        return false;
                    }
                    out_saved = true;
                }
                out_json = std::move(json);
            }
            out_status = proof::VerificationStatus::VALID;
            out_fk = proof::VerificationFailureKind::NONE;
            out_nodes = ext.cert->dag.nodes.size();
            out_edges = static_cast<size_t>(ext.edges_built);
            out_cert = std::move(ext.cert);
            return true;
        };

        auto run_lb = [&](uint32_t bound_plies,
                          const std::string& store_path,
                          proof::VerificationStatus& out_status,
                          proof::VerificationFailureKind& out_fk,
                          std::string& out_msg,
                          std::optional<proof::ProofCertificate>& out_cert,
                          std::string& out_json,
                          double& out_build_ms, double& out_verify_ms,
                          bool& out_saved, size_t& out_nodes, size_t& out_edges) -> bool {
            if (res.verdict == Verdict::UNKNOWN && !cfg.proof_bound_plies.has_value() && !cfg.generate_shortest_proof) {
                out_status = proof::VerificationStatus::UNKNOWN;
                if (res.abort_reason == AbortReason::EXTERNAL_STOP) {
                    out_fk = proof::VerificationFailureKind::VERIFY_EXTERNAL_STOP;
                    out_msg = "search aborted by external_stop";
                } else if (res.abort_reason == AbortReason::TIME_LIMIT) {
                    out_fk = proof::VerificationFailureKind::VERIFY_TIME_LIMIT;
                    out_msg = "search aborted by time_limit";
                } else {
                    out_fk = proof::VerificationFailureKind::VERIFY_NODE_LIMIT;
                    out_msg = "search aborted before lower-bound extraction";
                }
                return false;
            }
            proof::LowerBoundExtractionRequest req;
            req.ruleset = req_ruleset;
            req.initial_sfen = root_sfen;
            req.attacker = proof::Color::BLACK;
            req.bound_plies = bound_plies;
            req.budget = ebudget;
            req.strict_hint_only = cfg.strict_proof_hint_only;
            req.hint_fn = make_lb_hint_fn();

            auto tb0 = std::chrono::steady_clock::now();
            auto ext = proof::LowerBoundDagExtractor::extract(req);
            out_build_ms = elapsed_ms(tb0);
            if (ext.status != proof::ExtractionStatus::EXTRACTED || !ext.cert.has_value()) {
                out_status = proof::VerificationStatus::UNKNOWN;
                out_fk = ext.failure_kind;
                out_msg = ext.message;
                return false;
            }
            auto tv0 = std::chrono::steady_clock::now();
            auto vr = proof::IndependentVerifier::verify(*ext.cert, vbudget, proof::ProfileScope::KAGERO_INTERNAL);
            out_verify_ms = elapsed_ms(tv0);
            if (vr.status != proof::VerificationStatus::VALID) {
                out_status = vr.status;
                out_fk = vr.failure_kind;
                out_msg = vr.message;
                return false;
            }
            if (cfg.export_proof_json || !store_path.empty()) {
                auto json_opt = proof::ProofStore::certificate_to_json(*ext.cert);
                if (!json_opt.has_value()) {
                    out_status = proof::VerificationStatus::INVALID;
                    out_fk = proof::VerificationFailureKind::UNSUPPORTED_PROFILE;
                    out_msg = "certificate_to_json failed: unsupported ruleset or enum";
                    return false;
                }
                std::string json = std::move(*json_opt);
                if (!store_path.empty()) {
                    auto sr = proof::ProofStore::save_json_atomic(store_path, json, cfg.simulate_proof_save_failure);
                    if (!sr.ok) {
                        out_status = proof::VerificationStatus::UNKNOWN;
                        out_fk = proof::VerificationFailureKind::VERIFY_EXTERNAL_STOP;
                        out_msg = "proof_store_save_failed: " + sr.error;
                        return false;
                    }
                    out_saved = true;
                }
                out_json = std::move(json);
            }
            out_status = proof::VerificationStatus::VALID;
            out_fk = proof::VerificationFailureKind::NONE;
            out_nodes = ext.cert->dag.nodes.size();
            out_edges = static_cast<size_t>(ext.edges_built);
            out_cert = std::move(ext.cert);
            return true;
        };

        if (cfg.generate_shortest_proof) {
            std::optional<uint32_t> ub_bound;
            if (res.verified_max_plies > 0) {
                ub_bound = static_cast<uint32_t>(res.verified_max_plies);
            }
            bool ub_ok = run_mate_or_ub(proof::CertificateKind::VALUE_UPPER_BOUND, ub_bound,
                                        cfg.proof_store_path,
                                        res.proof_status, res.proof_failure_kind, res.proof_message,
                                        res.proof_cert, res.proof_cert_json,
                                        res.cert_build_ms, res.cert_verify_ms,
                                        res.proof_saved, res.proof_dag_nodes, res.proof_dag_edges);

            uint32_t lb_bound = cfg.proof_bound_plies.value_or(
                (res.verified_max_plies > 0) ? static_cast<uint32_t>(res.verified_max_plies - 1) : 0u);
            bool lb_ok = run_lb(lb_bound, cfg.lb_proof_store_path,
                                res.lb_proof_status, res.lb_proof_failure_kind, res.lb_proof_message,
                                res.lb_proof_cert, res.lb_proof_cert_json,
                                res.lb_cert_build_ms, res.lb_cert_verify_ms,
                                res.lb_proof_saved, res.lb_proof_dag_nodes, res.lb_proof_dag_edges);

            if (ub_ok && lb_ok && res.proof_cert.has_value() && res.lb_proof_cert.has_value()) {
                auto sres = proof::ShortestProofIntegrator::integrate(
                    *res.proof_cert, *res.lb_proof_cert, vbudget, proof::ProfileScope::KAGERO_INTERNAL);
                res.shortest_proof_status = sres.status;
                res.shortest_certified_plies = sres.certified_shortest_plies;
                res.shortest_proof_message = sres.message;
            } else if (ub_ok) {
                res.shortest_proof_status = proof::ShortestProofStatus::UB_ONLY;
                res.shortest_proof_message = "upper bound valid; lower bound unavailable: " + res.lb_proof_message;
            } else if (lb_ok) {
                res.shortest_proof_status = proof::ShortestProofStatus::LB_ONLY;
                res.shortest_proof_message = "lower bound valid; upper bound unavailable: " + res.proof_message;
            } else {
                res.shortest_proof_status = proof::ShortestProofStatus::UNDETERMINED_VERIFICATION_FAILED;
                res.shortest_proof_message = "neither UB nor LB certificate succeeded";
            }
            return;
        }

        if (cfg.proof_cert_kind == proof::CertificateKind::VALUE_LOWER_BOUND) {
            uint32_t lb_bound = cfg.proof_bound_plies.value_or(
                (res.verified_max_plies > 0) ? static_cast<uint32_t>(res.verified_max_plies - 1) : 0u);
            bool ok = run_lb(lb_bound, cfg.proof_store_path,
                             res.proof_status, res.proof_failure_kind, res.proof_message,
                             res.proof_cert, res.proof_cert_json,
                             res.cert_build_ms, res.cert_verify_ms,
                             res.proof_saved, res.proof_dag_nodes, res.proof_dag_edges);
            if (ok) {
                res.lb_proof_status = res.proof_status;
                res.lb_proof_dag_nodes = res.proof_dag_nodes;
                res.lb_proof_dag_edges = res.proof_dag_edges;
                res.lb_cert_build_ms = res.cert_build_ms;
                res.lb_cert_verify_ms = res.cert_verify_ms;
                res.lb_proof_saved = res.proof_saved;
            }
            return;
        }

        if (cfg.proof_cert_kind == proof::CertificateKind::NO_MATE) {
            if (res.verdict != Verdict::NO_MATE) {
                res.proof_status = proof::VerificationStatus::UNKNOWN;
                if (res.abort_reason == AbortReason::EXTERNAL_STOP) {
                    res.proof_failure_kind = proof::VerificationFailureKind::VERIFY_EXTERNAL_STOP;
                    res.proof_message = "search aborted by external_stop";
                } else if (res.abort_reason == AbortReason::TIME_LIMIT) {
                    res.proof_failure_kind = proof::VerificationFailureKind::VERIFY_TIME_LIMIT;
                    res.proof_message = "search aborted by time_limit";
                } else if (res.verdict == Verdict::MATE) {
                    res.proof_failure_kind = proof::VerificationFailureKind::INVALID_TERMINAL;
                    res.proof_message = "search proved MATE; cannot certify NO_MATE";
                } else {
                    res.proof_failure_kind = proof::VerificationFailureKind::VERIFY_NODE_LIMIT;
                    res.proof_message = "search did not prove unbounded NO_MATE";
                }
                return;
            }
            proof::NoMateExtractionRequest req;
            req.ruleset = req_ruleset;
            req.initial_sfen = root_sfen;
            req.attacker = proof::Color::BLACK;
            req.budget = ebudget;
            req.strict_hint_only = cfg.strict_proof_hint_only;
            if (use_btt) {
                req.hint_fn = [this](const proof::ExactBoardKey& k) -> std::vector<std::string> {
                    std::vector<std::string> hints;
                    uint64_t bh = 0;
                    Hand bhand = HAND_EMPTY;
                    bhash_and_hand_from_exact_key(k, bh, bhand);
                    BoundedOutcome bo;
                    if (btt_probe(bh, bhand, BTT_INF_PLIES, bo) && bo.dn == 0 && !bo.best_move.is_none()) {
                        hints.push_back(bo.best_move.to_usi());
                    }
                    return hints;
                };
            }
            auto tb0 = std::chrono::steady_clock::now();
            auto ext = proof::NoMateDagExtractor::extract(req);
            res.cert_build_ms = elapsed_ms(tb0);
            if (ext.status != proof::ExtractionStatus::EXTRACTED || !ext.cert.has_value()) {
                res.proof_status = proof::VerificationStatus::UNKNOWN;
                res.proof_failure_kind = ext.failure_kind;
                res.proof_message = ext.message;
                return;
            }
            auto tv0 = std::chrono::steady_clock::now();
            auto vr = proof::IndependentVerifier::verify(*ext.cert, vbudget, proof::ProfileScope::KAGERO_INTERNAL);
            res.cert_verify_ms = elapsed_ms(tv0);
            if (vr.status != proof::VerificationStatus::VALID) {
                res.proof_status = vr.status;
                res.proof_failure_kind = vr.failure_kind;
                res.proof_message = vr.message;
                return;
            }
            if (cfg.export_proof_json || !cfg.proof_store_path.empty()) {
                auto json_opt = proof::ProofStore::certificate_to_json(*ext.cert);
                if (!json_opt.has_value()) {
                    res.proof_status = proof::VerificationStatus::INVALID;
                    res.proof_failure_kind = proof::VerificationFailureKind::UNSUPPORTED_PROFILE;
                    res.proof_message = "certificate_to_json failed: unsupported ruleset or enum";
                    return;
                }
                std::string json = std::move(*json_opt);
                if (!cfg.proof_store_path.empty()) {
                    auto sr = proof::ProofStore::save_json_atomic(cfg.proof_store_path, json, cfg.simulate_proof_save_failure);
                    if (!sr.ok) {
                        res.proof_status = proof::VerificationStatus::UNKNOWN;
                        res.proof_failure_kind = proof::VerificationFailureKind::VERIFY_EXTERNAL_STOP;
                        res.proof_message = "proof_store_save_failed: " + sr.error;
                        return;
                    }
                    res.proof_saved = true;
                }
                res.proof_cert_json = std::move(json);
            }
            res.proof_status = proof::VerificationStatus::VALID;
            res.proof_failure_kind = proof::VerificationFailureKind::NONE;
            res.proof_dag_nodes = ext.cert->dag.nodes.size();
            res.proof_dag_edges = static_cast<size_t>(ext.edges_built);
            res.proof_cert = std::move(ext.cert);
            return;
        }

        std::optional<uint32_t> mate_bound;
        if (cfg.proof_cert_kind == proof::CertificateKind::VALUE_UPPER_BOUND) {
            if (cfg.proof_bound_plies.has_value()) {
                mate_bound = cfg.proof_bound_plies;
            } else if (res.verified_max_plies > 0) {
                mate_bound = static_cast<uint32_t>(res.verified_max_plies);
            }
        }
        run_mate_or_ub(cfg.proof_cert_kind, mate_bound, cfg.proof_store_path,
                       res.proof_status, res.proof_failure_kind, res.proof_message,
                       res.proof_cert, res.proof_cert_json,
                       res.cert_build_ms, res.cert_verify_ms,
                       res.proof_saved, res.proof_dag_nodes, res.proof_dag_edges);
    }

    bool minimize_strict_pv(const Position& root, std::vector<Move>& pv) {
        if (pv.size() < 3) return false;
        if (aborted_) return false;
        {
            AbortReason r = AbortReason::NONE;
            if (check_time_or_stop(r)) { record_abort(r); return false; }
        }
        if (stats_.nodes >= max_nodes_) {
            record_abort(AbortReason::NODE_LIMIT);
            return false;
        }
        if (!btt_) init_bounded_tt();
        const uint64_t saved_max = max_nodes_;
        bool changed = false;
        int restarts = 0;
        int k = static_cast<int>(pv.size()) - 3;
        while (k >= 2 && restarts < 16) {
            if (aborted_) break;
            {
                AbortReason r = AbortReason::NONE;
                if (check_time_or_stop(r)) { record_abort(r); break; }
            }
            if (stats_.nodes >= saved_max) break;
            Position cur = root;
            for (int i = 0; i < k; ++i) cur.do_move(pv[static_cast<size_t>(i)]);
            int rem = static_cast<int>(pv.size()) - k;
            if (cur.side != BLACK || rem < 3) { k -= 2; continue; }
            bool updated_btt = false;
            while (rem >= 3) {
                int d = rem - 2;
                const uint64_t step_cap = std::min(saved_max, stats_.nodes + uint64_t{100000});
                if (stats_.nodes >= step_cap) break;
                aborted_ = false;
                AbortReason saved_step_reason = abort_reason_;
                max_nodes_ = step_cap;
                BoundedOutcome bo = mid_bounded(cur, INF_PN - 1, INF_PN - 1, d);
                bool hit_hard_stop = (abort_reason_ == AbortReason::TIME_LIMIT ||
                                      abort_reason_ == AbortReason::EXTERNAL_STOP ||
                                      abort_reason_ == AbortReason::MOVELIST_OVERFLOW ||
                                      stats_.nodes >= saved_max);
                if (hit_hard_stop) break;
                if (aborted_) {
                    // Only the local 100k per-step cap fired; global budget remains intact
                    aborted_ = false;
                    abort_reason_ = saved_step_reason;
                    break;
                }
                if (bo.pn != 0) break;
                auto vr = verify_from_bounded_tt(cur, d);
                if (!vr.ok || vr.pv.empty() || static_cast<int>(vr.pv.size()) >= rem) break;
                rem = static_cast<int>(vr.pv.size());
                updated_btt = true;
            }
            if (updated_btt && !aborted_) {
                auto root_vr = verify_from_bounded_tt(root, static_cast<int>(pv.size()));
                if (root_vr.ok && !root_vr.pv.empty() && root_vr.pv != pv) {
                    pv = std::move(root_vr.pv);
                    changed = true;
                    ++restarts;
                    k = static_cast<int>(pv.size()) - 3;
                    continue;
                }
            }
            k -= 2;
        }
        max_nodes_ = saved_max;
        return changed;
    }

    struct ExactVerifyKey {
        uint8_t board[81]{};
        Hand black_hand = HAND_EMPTY;
        uint8_t side = 0;
        uint64_t hash_val = 0;

        bool operator==(const ExactVerifyKey& o) const {
            return side == o.side && black_hand == o.black_hand &&
                   std::memcmp(board, o.board, sizeof(board)) == 0;
        }
    };

    struct ExactVerifyKeyHash {
        size_t operator()(const ExactVerifyKey& k) const {
            return static_cast<size_t>(k.hash_val);
        }
    };

    struct BoundedVerifyKey {
        ExactVerifyKey state;
        int plies_left = 0;

        bool operator==(const BoundedVerifyKey& o) const {
            return plies_left == o.plies_left && state == o.state;
        }
    };

    struct BoundedVerifyKeyHash {
        size_t operator()(const BoundedVerifyKey& k) const {
            uint64_t h = k.state.hash_val ^ (static_cast<uint64_t>(k.plies_left) * 0x94D049BB133111EBULL);
            return static_cast<size_t>(h);
        }
    };

    static inline ExactVerifyKey make_verify_key(const Position& pos) {
        ExactVerifyKey k{};
        for (size_t i = 0; i < 81; ++i) k.board[i] = static_cast<uint8_t>(pos.board[i]);
        k.black_hand = pos.hand[BLACK];
        k.side = static_cast<uint8_t>(pos.side);
        k.hash_val = full_state_key(pos) ^ (pos.side == WHITE ? 0xD6E8FEB86659FD93ULL : 0ULL);
        return k;
    }

    static inline void bloom_add(uint64_t& lo, uint64_t& hi, uint64_t h) {
        lo |= (1ULL << (h & 63u)) | (1ULL << ((h >> 6) & 63u));
        hi |= (1ULL << ((h >> 12) & 63u)) | (1ULL << ((h >> 18) & 63u));
    }

    static inline bool bloom_may_intersect(uint64_t lo, uint64_t hi, const std::vector<ExactVerifyKey>& active) {
        for (const auto& a : active) {
            uint64_t h = a.hash_val;
            if ((lo & (1ULL << (h & 63u))) &&
                (lo & (1ULL << ((h >> 6) & 63u))) &&
                (hi & (1ULL << ((h >> 12) & 63u))) &&
                (hi & (1ULL << ((h >> 18) & 63u)))) {
                return true;
            }
        }
        return false;
    }

    struct VerifyResult {
        bool ok = false;
        int plies = 0;
        std::vector<Move> pv;
        int surplus_count = 0;
    };

    struct VerifyMemoEntry {
        int plies = 0;
        Move best_move = Move::none();
        int surplus_count = 0;
        uint64_t bloom_lo = 0;
        uint64_t bloom_hi = 0;
        std::vector<Move> pv;
    };

    struct BoundedMemoEntry {
        VerifyResult res;
        uint64_t bloom_lo = 0;
        uint64_t bloom_hi = 0;
    };

    // `forbidden` (optional): a position the mate must not pass through (treated as a repetition).
    VerifyResult verify_from_tt(Position root_pos, const Position* forbidden = nullptr) const {
        std::unordered_map<ExactVerifyKey, VerifyMemoEntry, ExactVerifyKeyHash> memo;
        std::unordered_map<ExactVerifyKey, int, ExactVerifyKeyHash> fail_memo;
        std::vector<ExactVerifyKey> active;
        if (forbidden) active.push_back(make_verify_key(*forbidden));
        uint64_t root_blo = 0, root_bhi = 0;
        return verify_rec(root_pos, 0, 200, memo, fail_memo, active, root_blo, root_bhi);
    }

    // Check all root checking moves to detect alternative first moves (余詰 / Yozume)
    struct UniqueResult {
        std::vector<std::pair<Move, std::vector<Move>>> solutions; // (first_move, full_pv)
        int unknown_branches = 0;
        std::vector<std::pair<Move, AbortReason>> unknown_moves;  // unresolved first moves and why
        uint64_t nodes = 0;  // nodes spent over all branches; never exceeds cfg.max_nodes (+ thread slack)
        double elapsed_ms = 0.0;
    };

    // Root-move uniqueness: searches every legal first check independently.
    // cfg.max_nodes is a TOTAL budget shared by all branches: each branch run gets
    // remaining / (branches still pending). A branch that only hit its node cap stays pending
    // and is resumed in the next round (TT is kept, so work is not lost) with the budget freed
    // by branches that resolved cheaply. cfg.num_threads > 1 searches each branch in parallel.
    UniqueResult check_uniqueness(Position root_pos, const Config& cfg = Config{}) {
        auto t0 = std::chrono::steady_clock::now();
        UniqueResult ures;
        if (root_pos.side != BLACK || root_pos.king_sq[WHITE] == SQ_NONE) return ures;
        std::vector<Move> checks;
        root_pos.generate_checks(checks);

        // Proofs left by an earlier search on this solver may pass through this root position.
        if (tt_.proof_store_count() > 0) tt_.clear();
        const Position root_copy = root_pos;
        struct UqScope {
            DfPnSolver& s;
            UqScope(DfPnSolver& sv, const Position& r) : s(sv) {
                s.uq_proofs_.clear();
                s.uq_proof_count_.store(0);
                s.uq_root_hash_ = r.board_hash;
                s.uq_root_hand_ = r.hand[BLACK];
                s.uq_active_ = true;
            }
            ~UqScope() { s.uq_active_ = false; }
            UqScope(const UqScope&) = delete;
            UqScope& operator=(const UqScope&) = delete;
        } uq_scope(*this, root_copy);

        tt_.new_search();
        external_stop_ = cfg.external_stop;
        has_deadline_ = (cfg.force_deadline_expired || cfg.max_time_ms > 0.0);
        if (cfg.force_deadline_expired) {
            deadline_ = t0 - std::chrono::seconds(1);
        } else if (has_deadline_) {
            deadline_ = t0 + std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                std::chrono::duration<double, std::milli>(cfg.max_time_ms));
        }

        enum class BranchState : uint8_t { PENDING, WIN, NO_WIN, UNKNOWN };
        struct Branch {
            Move m;
            BranchState st = BranchState::PENDING;
            AbortReason reason = AbortReason::NONE;
            std::vector<Move> pv;
        };
        std::vector<Branch> branches;
        branches.reserve(checks.size());
        for (Move m : checks) branches.push_back(Branch{m, BranchState::PENDING, AbortReason::NONE, {}});

        const int threads = std::max(1, cfg.num_threads);
        uint64_t remaining = cfg.max_nodes;
        AbortReason stop_reason = AbortReason::NONE;  // TIME_LIMIT / EXTERNAL_STOP ends all branches

        auto count_pending = [&]() {
            size_t c = 0;
            for (const auto& b : branches) c += (b.st == BranchState::PENDING) ? 1 : 0;
            return c;
        };

        while (count_pending() > 0 && stop_reason == AbortReason::NONE) {
            bool progressed = false;
            for (auto& b : branches) {
                if (b.st != BranchState::PENDING) continue;
                AbortReason pre_r = AbortReason::NONE;
                if (check_time_or_stop(pre_r)) {
                    stop_reason = pre_r;
                    break;
                }
                const uint64_t cap = remaining / count_pending();
                if (cap == 0) break;

                stats_ = SolveStats{};
                max_nodes_ = cap;
                max_depth_ = cfg.max_depth;
                staged_interpositions_ = cfg.staged_interpositions;
                opt_tca_ = cfg.opt_tca;
                opt_mate1_ = cfg.opt_mate1;
                opt_hysteresis_ = cfg.opt_hysteresis;
                opt_portfolio_ = cfg.opt_portfolio;
                tt_.set_hand_dominance(cfg.opt_hand_dominance);
                opt_bhand_dominance_ = cfg.opt_bounded_hand_dominance;
                aborted_ = false;
                abort_reason_ = AbortReason::NONE;
                path_.clear();
                path_.push_back({root_pos.board_hash, root_pos.hand[BLACK], BLACK, true});

                root_pos.do_move(b.m);
                if (!root_pos.has_any_evasion(WHITE)) {
                    b.st = BranchState::WIN;
                    b.pv = {b.m};
                    root_pos.undo_move(b.m);
                    progressed = true;
                    continue;
                }
                NodeOutcome ch = (threads > 1)
                    ? solve_parallel(root_pos, threads, &path_, 1)
                    : mid(root_pos, INF_PN - 1, INF_PN - 1, 1);
                const uint64_t used = std::min(stats_.nodes, remaining);
                remaining -= used;
                ures.nodes += stats_.nodes;

                if (ch.pn == 0) {
                    auto vr = verify_from_tt(root_pos, &root_copy);
                    if (vr.ok) {
                        b.st = BranchState::WIN;
                        b.pv.push_back(b.m);
                        b.pv.insert(b.pv.end(), vr.pv.begin(), vr.pv.end());
                    } else {
                        b.st = BranchState::UNKNOWN;
                        b.reason = AbortReason::VERIFICATION_FAILED;
                    }
                } else if (ch.dn == 0 && !aborted_ && !ch.depth_truncated) {
                    b.st = BranchState::NO_WIN;
                } else if (ch.depth_truncated && !aborted_) {
                    b.st = BranchState::UNKNOWN;
                    b.reason = AbortReason::DEPTH_LIMIT;
                } else if (aborted_ && abort_reason_ == AbortReason::NODE_LIMIT) {
                    // stays PENDING: resumed next round with a fresh share of the remaining budget
                } else {
                    b.st = BranchState::UNKNOWN;
                    b.reason = abort_reason_;
                    if (abort_reason_ == AbortReason::TIME_LIMIT || abort_reason_ == AbortReason::EXTERNAL_STOP) {
                        stop_reason = abort_reason_;
                    }
                }
                if (b.st != BranchState::PENDING) progressed = true;
                root_pos.undo_move(b.m);
                if (stop_reason != AbortReason::NONE) break;
            }
            // No branch resolved and the budget can no longer be split: give up on the rest.
            if (!progressed && remaining < count_pending()) break;
            if (remaining == 0) break;
        }

        for (auto& b : branches) {
            if (b.st == BranchState::PENDING) {
                b.st = BranchState::UNKNOWN;
                b.reason = (stop_reason != AbortReason::NONE) ? stop_reason : AbortReason::NODE_LIMIT;
            }
            if (b.st == BranchState::WIN) {
                ures.solutions.push_back({b.m, std::move(b.pv)});
            } else if (b.st == BranchState::UNKNOWN) {
                ures.unknown_branches++;
                ures.unknown_moves.push_back({b.m, b.reason});
            }
        }
        ures.elapsed_ms = elapsed_ms(t0);
        return ures;
    }

    // ========================================================================
    // REQ-003 Composition Convention Evaluation Layer
    // (mid-line yozume, final-move non-uniqueness, same-length surplus, variable-length defences)
    // ========================================================================
    enum class SameLengthSurplusPolicy { Defect, AllowedNote };
    enum class VariableLengthPolicy { Undetermined };

    struct ConventionRuleset {
        SameLengthSurplusPolicy same_length_surplus_hand = SameLengthSurplusPolicy::Defect;
        VariableLengthPolicy variable_length_defence = VariableLengthPolicy::Undetermined;

        std::string describe() const {
            if (same_length_surplus_hand == SameLengthSurplusPolicy::AllowedNote) {
                return "tsume-convention-surplus-note@1.0 (same_length_surplus=allowed_note, variable_length=undetermined, author_intent=false)";
            }
            return "tsume-convention-default@1.0 (same_length_surplus=defect, variable_length=undetermined, author_intent=false)";
        }
    };

    struct AltFinding {
        int ply = 0;           // 1-indexed ply along evaluated line
        Color side = BLACK;
        Move move = Move::none();
        int alt_plies = 0;     // remaining plies of alternative line
        int main_rem = 0;      // remaining plies of main line at this ply
        bool alt_surplus = false;
        int alt_surplus_count = 0;
        std::string kind;
    };

    struct CompositionEvalResult {
        std::string claim = "composition_evaluated_candidate";
        std::string ruleset_desc;
        bool main_surplus = false;
        int main_surplus_count = 0;
        int shorter_yozume = 0;
        int same_len_yozume = 0;
        int final_non_unique = 0;
        int same_len_surplus = 0;
        int better_no_surplus = 0;
        int variable_len_defences = 0;
        int unknown_branches = 0;
        bool complete = false;
        std::vector<AltFinding> findings;
        double elapsed_ms = 0.0;
    };

    CompositionEvalResult evaluate_composition(Position root_pos,
                                               const std::vector<Move>& main_pv,
                                               const ConventionRuleset& rules,
                                               uint64_t branch_max_nodes = 200000) {
        auto t0 = std::chrono::steady_clock::now();
        CompositionEvalResult eres;
        eres.ruleset_desc = rules.describe();
        if (main_pv.empty() || root_pos.side != BLACK || root_pos.king_sq[WHITE] == SQ_NONE) {
            eres.elapsed_ms = elapsed_ms(t0);
            return eres;
        }
        eres.main_surplus_count = compute_pv_surplus_count(root_pos, main_pv);
        eres.main_surplus = (eres.main_surplus_count > 0);

        constexpr double BRANCH_MAX_MS = 2000.0;
        NominalExclusionSolver nom_eval(branch_max_nodes, BRANCH_MAX_MS, this, -1);
        std::vector<uint64_t> prefix_path;
        prefix_path.reserve(main_pv.size() + 4);

        Position cur = root_pos;
        MoveList legal;
        for (size_t k = 0; k < main_pv.size(); ++k) {
            int rem = static_cast<int>(main_pv.size() - k);
            int ply1 = static_cast<int>(k + 1);
            Move main_m = main_pv[k];
            prefix_path.push_back(NominalExclusionSolver::nominal_key_of(cur));

            if (cur.side == BLACK) {
                cur.generate_checks(legal);
                bool main_ok = false;
                for (Move m : legal) {
                    if (m == main_m) { main_ok = true; break; }
                }
                if (!main_ok) {
                    eres.unknown_branches++;
                    break;
                }

                if (rem == 1) {
                    cur.do_move(main_m);
                    Hand main_final_hand = cur.hand[BLACK];
                    cur.undo_move(main_m);
                    for (Move m : legal) {
                        if (m == main_m) continue;
                        cur.do_move(m);
                        bool mated = !cur.has_any_evasion(WHITE);
                        if (!mated) {
                            int mv = nom_eval.is_mate_modulo(cur, branch_max_nodes, BRANCH_MAX_MS);
                            if (mv == 1) mated = true;
                            else if (mv < 0) eres.unknown_branches++;
                        }
                        Hand alt_hand = cur.hand[BLACK];
                        int sur_r = hand_total(alt_hand);
                        cur.undo_move(m);
                        if (mated) {
                            // R_0 ~_x equivalence: final-move promo/non-promo with identical from/to and attacker hand
                            if (!m.is_drop() && !main_m.is_drop() &&
                                m.from() == main_m.from() && m.to() == main_m.to() &&
                                alt_hand == main_final_hand) {
                                continue;
                            }
                            if (sur_r < eres.main_surplus_count) {
                                eres.better_no_surplus++;
                                std::string kind = (sur_r == 0) ? "better_no_surplus" : "better_less_surplus";
                                eres.findings.push_back({ply1, BLACK, m, 1, 1, sur_r > 0, sur_r, std::move(kind)});
                            } else {
                                eres.final_non_unique++;
                                eres.findings.push_back({ply1, BLACK, m, 1, 1, sur_r > 0, sur_r, "final_move_non_unique"});
                            }
                        }
                    }
                } else {
                    for (Move m : legal) {
                        if (m == main_m) continue;
                        cur.do_move(m);
                        if (!cur.has_any_evasion(WHITE)) {
                            int sur_r = hand_total(cur.hand[BLACK]);
                            cur.undo_move(m);
                            eres.shorter_yozume++;
                            eres.findings.push_back({ply1, BLACK, m, 1, rem, sur_r > 0, sur_r, "shorter_yozume"});
                            continue;
                        }
                        auto out = nom_eval.eval_defender_bounded(cur, rem - 1, prefix_path, branch_max_nodes, BRANCH_MAX_MS);
                        if (out.status == NominalExclusionSolver::EvalStatus::MATED) {
                            int alt_plies = out.plies + 1;
                            int alt_sur_r = out.surplus_count;
                            if (alt_plies == rem && alt_sur_r > 0) {
                                alt_sur_r = nom_eval.refine_defender_surplus(
                                    cur, rem - 1, alt_sur_r, prefix_path, branch_max_nodes, BRANCH_MAX_MS);
                            }
                            if (alt_plies < rem) {
                                eres.shorter_yozume++;
                                eres.findings.push_back({ply1, BLACK, m, alt_plies, rem, alt_sur_r > 0, alt_sur_r, "shorter_yozume"});
                            } else if (alt_plies == rem) {
                                if (alt_sur_r > eres.main_surplus_count) {
                                    eres.same_len_surplus++;
                                    std::string kind = (rules.same_length_surplus_hand == SameLengthSurplusPolicy::Defect)
                                        ? "same_length_surplus_defect" : "same_length_surplus_note";
                                    eres.findings.push_back({ply1, BLACK, m, alt_plies, rem, alt_sur_r > 0, alt_sur_r, std::move(kind)});
                                } else if (alt_sur_r < eres.main_surplus_count) {
                                    eres.better_no_surplus++;
                                    std::string kind = (alt_sur_r == 0) ? "better_no_surplus" : "better_less_surplus";
                                    eres.findings.push_back({ply1, BLACK, m, alt_plies, rem, alt_sur_r > 0, alt_sur_r, std::move(kind)});
                                } else {
                                    eres.same_len_yozume++;
                                    eres.findings.push_back({ply1, BLACK, m, alt_plies, rem, alt_sur_r > 0, alt_sur_r, "same_length_yozume"});
                                }
                            }
                        } else if (out.status == NominalExclusionSolver::EvalStatus::UNKNOWN) {
                            eres.unknown_branches++;
                        }
                        cur.undo_move(m);
                    }
                }
            } else {
                cur.generate_evasions(legal);
                bool main_ok = false;
                MoveList real, inters;
                for (Move d : legal) {
                    if (d == main_m) main_ok = true;
                    if (is_interposition(cur, d)) inters.push_back(d);
                    else real.push_back(d);
                }
                if (!main_ok) {
                    eres.unknown_branches++;
                    break;
                }
                int l0 = 0;
                // Pass 1: real defences (king moves & captures) under D_nominal
                for (Move d : real) {
                    if (d == main_m) {
                        l0 = std::max(l0, rem);
                        continue;
                    }
                    cur.do_move(d);
                    auto out = nom_eval.eval_attacker_bounded(cur, 1, rem - 1, prefix_path, branch_max_nodes, BRANCH_MAX_MS);
                    if (out.status == NominalExclusionSolver::EvalStatus::MATED) {
                        l0 = std::max(l0, out.plies + 1);
                    } else if (out.status == NominalExclusionSolver::EvalStatus::NO_MATE_IN_BOUND) {
                        auto out2 = nom_eval.eval_attacker_bounded(cur, rem + 1, rem + 23, prefix_path, branch_max_nodes, BRANCH_MAX_MS);
                        if (out2.status == NominalExclusionSolver::EvalStatus::MATED) {
                            int alt_plies = out2.plies + 1;
                            l0 = std::max(l0, alt_plies);
                            eres.variable_len_defences++;
                            eres.findings.push_back({ply1, WHITE, d, alt_plies, rem, out2.surplus_count > 0, out2.surplus_count, "variable_length_defence"});
                        } else {
                            eres.unknown_branches++;
                        }
                    } else {
                        eres.unknown_branches++;
                    }
                    cur.undo_move(d);
                }
                // Pass 2: interpositions under D_nominal (exclude futile, check meaningful for variable-length).
                // An alternative is futile against the longest other defence, which includes the main line when
                // the main move is itself an interposition (not just the real defences behind l0).
                const int fut_thr = is_interposition(cur, main_m) ? std::max(l0, rem) : l0;
                for (Move d : inters) {
                    if (d == main_m) continue;
                    int fut = nom_eval.check_interposition_futile(cur, d, std::max(l0, rem), fut_thr, prefix_path, branch_max_nodes, BRANCH_MAX_MS);
                    if (fut == 1) continue;
                    if (fut < 0) {
                        eres.unknown_branches++;
                        continue;
                    }
                    cur.do_move(d);
                    auto out = nom_eval.eval_attacker_bounded(cur, 1, rem - 1, prefix_path, branch_max_nodes, BRANCH_MAX_MS);
                    if (out.status == NominalExclusionSolver::EvalStatus::MATED) {
                        // Mates within <= rem plies (not variable-length)
                    } else if (out.status == NominalExclusionSolver::EvalStatus::NO_MATE_IN_BOUND) {
                        auto out2 = nom_eval.eval_attacker_bounded(cur, rem + 1, rem + 23, prefix_path, branch_max_nodes, BRANCH_MAX_MS);
                        if (out2.status == NominalExclusionSolver::EvalStatus::MATED) {
                            int alt_plies = out2.plies + 1;
                            eres.variable_len_defences++;
                            eres.findings.push_back({ply1, WHITE, d, alt_plies, rem, out2.surplus_count > 0, out2.surplus_count, "variable_length_defence"});
                        } else {
                            eres.unknown_branches++;
                        }
                    } else {
                        eres.unknown_branches++;
                    }
                    cur.undo_move(d);
                }
            }

            cur.do_move(main_m);
        }

        eres.complete = (eres.unknown_branches == 0);
        eres.elapsed_ms = elapsed_ms(t0);
        return eres;
    }

private:
    TranspositionTable tt_;
    SolveStats stats_;
    uint64_t max_nodes_ = 5000000;
    int max_depth_ = 200;
    bool aborted_ = false;
    AbortReason abort_reason_ = AbortReason::NONE;
    bool has_deadline_ = false;
    std::chrono::steady_clock::time_point deadline_{};
    std::atomic<bool>* external_stop_ = nullptr;
    bool staged_interpositions_ = true;
    bool opt_tca_ = true;
    bool opt_mate1_ = true;
    bool opt_hysteresis_ = true;
    bool opt_portfolio_ = true;
    bool opt_bhand_dominance_ = true;
    int worker_id_ = 0;

    inline bool check_time_or_stop(AbortReason& out_reason) const {
        if (external_stop_ && external_stop_->load(std::memory_order_relaxed)) {
            out_reason = AbortReason::EXTERNAL_STOP;
            return true;
        }
        if (has_deadline_ && std::chrono::steady_clock::now() >= deadline_) {
            out_reason = AbortReason::TIME_LIMIT;
            return true;
        }
        return false;
    }

    inline void record_abort(AbortReason r) {
        aborted_ = true;
        if (abort_reason_ == AbortReason::NONE && r != AbortReason::NONE) {
            abort_reason_ = r;
        }
    }


    struct PathNode {
        uint64_t board_hash;
        Hand black_hand;
        Color side;
        // Set on every node of a check_uniqueness search: only a true repetition (identical hand) cuts.
        // Hand dominance ("a mate here is a mate there") breaks once the root position is off limits.
        bool exact_only = false;

        bool cuts(uint64_t bhash, Hand h, Color s) const {
            return board_hash == bhash && side == s && (exact_only ? black_hand == h : hand_ge(black_hand, h));
        }
    };
    std::vector<PathNode> path_;

    // check_uniqueness asks "does this root move mate WITHOUT returning to the root position (same hand)?".
    // A mate line may still cross the root board with a different hand, but such a proof is valid only for
    // the exact hands it was found with: replayed with more in hand it could hit the root itself. These
    // proofs ("root_dep") therefore bypass the hand-dominance TT and live here, keyed by exact position.
    bool uq_active_ = false;
    uint64_t uq_root_hash_ = 0;
    Hand uq_root_hand_ = HAND_EMPTY;
    std::map<std::pair<uint64_t, Hand>, Move> uq_proofs_;
    std::atomic<size_t> uq_proof_count_{0};
    mutable std::mutex uq_mtx_;

    bool uq_root_board(uint64_t bhash) const { return uq_active_ && bhash == uq_root_hash_; }
    bool uq_is_root(uint64_t bhash, Hand h) const { return uq_root_board(bhash) && h == uq_root_hand_; }
    void uq_store(uint64_t bhash, Hand h, Move best) {
        std::lock_guard<std::mutex> lk(uq_mtx_);
        uq_proofs_[{bhash, h}] = best;
        uq_proof_count_.store(uq_proofs_.size(), std::memory_order_release);
    }
    bool uq_probe(uint64_t bhash, Hand h, Move& best) const {
        if (!uq_active_ || uq_proof_count_.load(std::memory_order_acquire) == 0) return false;
        std::lock_guard<std::mutex> lk(uq_mtx_);
        auto it = uq_proofs_.find({bhash, h});
        if (it == uq_proofs_.end()) return false;
        best = it->second;
        return true;
    }
    TranspositionTable::LookupResult probe_proven_any(uint64_t bhash, Hand h) const {
        auto lr = tt_.probe_proven(bhash, h);
        Move best = Move::none();
        if (!(lr.found && lr.status == ST_PROVEN) && uq_probe(bhash, h, best)) {
            return {0, INF_PN, h, best, 0, true, ST_PROVEN};
        }
        return lr;
    }
    static constexpr uint16_t BTT_INF_PLIES = 8191;
    struct BoundedTTEntry {
        std::atomic<uint64_t> board_hash{0};
        // lo: hand(28) | status(2) | pn(27) | pad(7)
        // hi: dn(27) | best_move24(24) | plies_left(13)
        std::atomic<uint64_t> lo{0};
        std::atomic<uint64_t> hi{0};

        static inline uint64_t encode_lo(Hand h, EntryStatus st, uint32_t pn) {
            return (static_cast<uint64_t>(h) & 0x0FFFFFFFULL) |
                   ((static_cast<uint64_t>(st) & 0x3ULL) << 28) |
                   ((static_cast<uint64_t>(pn) & 0x07FFFFFFULL) << 30);
        }
        static inline uint64_t encode_hi(uint32_t dn, Move best_move, uint16_t plies_left) {
            uint16_t pl = (plies_left > BTT_INF_PLIES) ? BTT_INF_PLIES : plies_left;
            return (static_cast<uint64_t>(dn) & 0x07FFFFFFULL) |
                   ((static_cast<uint64_t>(best_move.pack24()) & 0xFFFFFFULL) << 27) |
                   ((static_cast<uint64_t>(pl) & 0x1FFFULL) << 51);
        }
        static inline Hand decode_hand(uint64_t lo_v) { return static_cast<Hand>(lo_v & 0x0FFFFFFFULL); }
        static inline EntryStatus decode_status(uint64_t lo_v) { return static_cast<EntryStatus>((lo_v >> 28) & 0x3ULL); }
        static inline uint32_t decode_pn(uint64_t lo_v) { return static_cast<uint32_t>((lo_v >> 30) & 0x07FFFFFFULL); }
        static inline uint32_t decode_dn(uint64_t hi_v) { return static_cast<uint32_t>(hi_v & 0x07FFFFFFULL); }
        static inline Move decode_best_move(uint64_t hi_v) { return Move::unpack24(static_cast<uint32_t>((hi_v >> 27) & 0xFFFFFFULL)); }
        static inline uint16_t decode_plies(uint64_t hi_v) { return static_cast<uint16_t>((hi_v >> 51) & 0x1FFFULL); }

        void clear_relaxed() {
            board_hash.store(0, std::memory_order_relaxed);
            lo.store(0, std::memory_order_relaxed);
            hi.store(0, std::memory_order_relaxed);
        }
    };
    static constexpr size_t BTT_WAYS = 4;
    static constexpr size_t BTT_CLUSTERS = (1u << 18);  // 1M exact ST_WORKING entries (32 MB, 128B-aligned)
    static constexpr size_t BTT_MASK = BTT_CLUSTERS - 1;
    static constexpr size_t BDOM_CLUSTERS = (1u << 17); // 512K board-hash dominance ST_PROVEN/ST_DISPROVEN entries (16 MB)
    static constexpr size_t BDOM_MASK = BDOM_CLUSTERS - 1;
    struct alignas(128) BTTCluster {
        BoundedTTEntry e[BTT_WAYS];
        std::atomic<uint64_t> seq{0};
    };
    static_assert(sizeof(BoundedTTEntry) == 24, "BoundedTTEntry must be 24B");
    static_assert(sizeof(BTTCluster) == 128, "BTTCluster must be 128B");
    std::unique_ptr<BTTCluster[]> btt_;  // exact (bhash, hand, plies_left) ST_WORKING table
    std::unique_ptr<BTTCluster[]> bdom_; // board_hash-indexed ST_PROVEN/ST_DISPROVEN hand-dominance table
    bool btt_valid_for_current_solve_ = false;

    struct alignas(128) BAlignedMutex {
        std::mutex mtx;
    };
    static constexpr size_t BTT_LOCKS = 256;
    std::array<BAlignedMutex, BTT_LOCKS> btt_locks_;
    bool btt_thread_safe_ = false;

    struct BoundedProofEntry {
        Hand hand = HAND_EMPTY;
        uint16_t plies_left = 0;
        Move best_move = Move::none();
    };
    static constexpr size_t BPROOF_SHARDS = 256;
    std::array<std::unordered_map<uint64_t, std::vector<BoundedProofEntry>>, BPROOF_SHARDS> bproof_shards_;
    mutable std::array<BAlignedMutex, BPROOF_SHARDS> bproof_locks_;

    void init_bounded_tt() {
        if (!btt_) {
            btt_ = std::make_unique<BTTCluster[]>(BTT_CLUSTERS);
        } else {
            for (size_t i = 0; i < BTT_CLUSTERS; ++i) {
                btt_[i].seq.store(0, std::memory_order_relaxed);
                for (auto& x : btt_[i].e) x.clear_relaxed();
            }
        }
        if (!bdom_) {
            bdom_ = std::make_unique<BTTCluster[]>(BDOM_CLUSTERS);
        } else {
            for (size_t i = 0; i < BDOM_CLUSTERS; ++i) {
                bdom_[i].seq.store(0, std::memory_order_relaxed);
                for (auto& x : bdom_[i].e) x.clear_relaxed();
            }
        }
        for (auto& sh : bproof_shards_) sh.clear();
        btt_valid_for_current_solve_ = true;
    }

    static inline size_t bwork_idx(uint64_t bhash, Hand h, uint16_t pl) {
        uint64_t k = bhash ^ (static_cast<uint64_t>(h) * 0x9E3779B97F4A7C15ULL)
                           ^ (static_cast<uint64_t>(pl) * 0xBF58476D1CE4E5B9ULL);
        return static_cast<size_t>(k) & BTT_MASK;
    }

    struct BoundedOutcome {
        uint32_t pn = 1;
        uint32_t dn = 1;
        Move best_move = Move::none();
        Hand dom_hand = HAND_EMPTY;
    };

    inline uint64_t bounded_key(const Position& pos) const {
        return full_state_key(pos) ^ (pos.side == WHITE ? 0xD6E8FEB86659FD93ULL : 0ULL);
    }

    static inline uint64_t bproof_key(uint64_t bhash, Color side) {
        return bhash ^ (side == WHITE ? 0xD6E8FEB86659FD93ULL : 0ULL);
    }

    void bproof_store(uint64_t bhash, Color side, Hand h, uint16_t plies_left, Move best_move) {
        const uint64_t bk = bproof_key(bhash, side);
        const size_t sh = bk & (BPROOF_SHARDS - 1);
        std::unique_lock<std::mutex> lk;
        if (btt_thread_safe_) lk = std::unique_lock<std::mutex>(bproof_locks_[sh].mtx);
        auto& vec = bproof_shards_[sh][bk];
        for (auto& pe : vec) {
            if (hand_ge(pe.hand, h) && pe.plies_left >= plies_left) {
                pe.hand = h;
                pe.plies_left = plies_left;
                if (!best_move.is_none()) pe.best_move = best_move;
                return;
            }
            if (hand_ge(h, pe.hand) && pe.plies_left <= plies_left) {
                if (pe.best_move.is_none() && !best_move.is_none()) pe.best_move = best_move;
                return;
            }
        }
        if (vec.size() < 64) {
            vec.push_back({h, plies_left, best_move});
        }
    }

    bool bproof_probe(uint64_t bhash, Color side, Hand h, uint16_t plies_left, BoundedOutcome& out) const {
        const uint64_t bk = bproof_key(bhash, side);
        const size_t sh_idx = bk & (BPROOF_SHARDS - 1);
        std::unique_lock<std::mutex> lk;
        if (btt_thread_safe_) lk = std::unique_lock<std::mutex>(bproof_locks_[sh_idx].mtx);
        const auto& sh = bproof_shards_[sh_idx];
        auto it = sh.find(bk);
        if (it == sh.end()) return false;
        for (const auto& pe : it->second) {
            if (hand_ge(h, pe.hand) && pe.plies_left <= plies_left) {
                out = {0, INF_PN, pe.best_move, pe.hand};
                return true;
            }
        }
        return false;
    }

    bool btt_probe(uint64_t bhash, Hand black_hand, uint16_t plies_left, BoundedOutcome& out) const {
        if (!btt_ || !bdom_) return false;
        const uint16_t pl = (plies_left > BTT_INF_PLIES) ? BTT_INF_PLIES : plies_left;
        // 1) Check board_hash-indexed dominance table (ST_PROVEN / ST_DISPROVEN only)
        const auto& dcl = bdom_[bhash & BDOM_MASK];
        if (!btt_thread_safe_) {
            for (size_t i = 0; i < BTT_WAYS; ++i) {
                const auto& e = dcl.e[i];
                const uint64_t lov = e.lo.load(std::memory_order_relaxed);
                const EntryStatus est = BoundedTTEntry::decode_status(lov);
                if (est == ST_EMPTY || e.board_hash.load(std::memory_order_relaxed) != bhash) continue;
                const uint64_t hiv = e.hi.load(std::memory_order_relaxed);
                const Hand eh = BoundedTTEntry::decode_hand(lov);
                const uint16_t epl = BoundedTTEntry::decode_plies(hiv);
                if (est == ST_PROVEN && epl <= pl && (opt_bhand_dominance_ ? hand_ge(black_hand, eh) : black_hand == eh)) {
                    out = {0, INF_PN, BoundedTTEntry::decode_best_move(hiv), eh};
                    return true;
                }
                if (est == ST_DISPROVEN && epl >= pl && (opt_bhand_dominance_ ? hand_ge(eh, black_hand) : black_hand == eh)) {
                    out = {INF_PN, 0, Move::none(), eh};
                    return true;
                }
            }
            // 2) Check exact (bhash, hand, plies_left) ST_WORKING table
            const auto& wcl = btt_[bwork_idx(bhash, black_hand, pl)];
            for (size_t i = 0; i < BTT_WAYS; ++i) {
                const auto& e = wcl.e[i];
                const uint64_t lov = e.lo.load(std::memory_order_relaxed);
                const EntryStatus est = BoundedTTEntry::decode_status(lov);
                if (est != ST_WORKING || e.board_hash.load(std::memory_order_relaxed) != bhash) continue;
                const Hand eh = BoundedTTEntry::decode_hand(lov);
                if (eh != black_hand) continue;
                const uint64_t hiv = e.hi.load(std::memory_order_relaxed);
                if (BoundedTTEntry::decode_plies(hiv) == pl) {
                    out = {BoundedTTEntry::decode_pn(lov), BoundedTTEntry::decode_dn(hiv),
                           BoundedTTEntry::decode_best_move(hiv), eh};
                    return true;
                }
            }
            return false;
        }

        // Lock-free 128B intra-cluster Seqlock reader: 1) dominance table
        for (;;) {
            const uint64_t s1 = dcl.seq.load(std::memory_order_acquire);
            if (s1 & 1ULL) {
#if defined(__aarch64__)
                asm volatile("yield" ::: "memory");
#endif
                continue;
            }
            uint64_t snap_bh[BTT_WAYS], snap_lo[BTT_WAYS], snap_hi[BTT_WAYS];
            for (size_t i = 0; i < BTT_WAYS; ++i) {
                snap_bh[i] = dcl.e[i].board_hash.load(std::memory_order_relaxed);
                snap_lo[i] = dcl.e[i].lo.load(std::memory_order_relaxed);
                snap_hi[i] = dcl.e[i].hi.load(std::memory_order_relaxed);
            }
            std::atomic_thread_fence(std::memory_order_acquire);
            if (s1 == dcl.seq.load(std::memory_order_relaxed)) {
                for (size_t i = 0; i < BTT_WAYS; ++i) {
                    const uint64_t lov = snap_lo[i];
                    const EntryStatus est = BoundedTTEntry::decode_status(lov);
                    if (est == ST_EMPTY || snap_bh[i] != bhash) continue;
                    const uint64_t hiv = snap_hi[i];
                    const Hand eh = BoundedTTEntry::decode_hand(lov);
                    const uint16_t epl = BoundedTTEntry::decode_plies(hiv);
                    if (est == ST_PROVEN && epl <= pl && (opt_bhand_dominance_ ? hand_ge(black_hand, eh) : black_hand == eh)) {
                        out = {0, INF_PN, BoundedTTEntry::decode_best_move(hiv), eh};
                        return true;
                    }
                    if (est == ST_DISPROVEN && epl >= pl && (opt_bhand_dominance_ ? hand_ge(eh, black_hand) : black_hand == eh)) {
                        out = {INF_PN, 0, Move::none(), eh};
                        return true;
                    }
                }
                break;
            }
        }
        // 2) exact ST_WORKING table
        const auto& wcl = btt_[bwork_idx(bhash, black_hand, pl)];
        for (;;) {
            const uint64_t s1 = wcl.seq.load(std::memory_order_acquire);
            if (s1 & 1ULL) {
#if defined(__aarch64__)
                asm volatile("yield" ::: "memory");
#endif
                continue;
            }
            uint64_t snap_bh[BTT_WAYS], snap_lo[BTT_WAYS], snap_hi[BTT_WAYS];
            for (size_t i = 0; i < BTT_WAYS; ++i) {
                snap_bh[i] = wcl.e[i].board_hash.load(std::memory_order_relaxed);
                snap_lo[i] = wcl.e[i].lo.load(std::memory_order_relaxed);
                snap_hi[i] = wcl.e[i].hi.load(std::memory_order_relaxed);
            }
            std::atomic_thread_fence(std::memory_order_acquire);
            if (s1 == wcl.seq.load(std::memory_order_relaxed)) {
                for (size_t i = 0; i < BTT_WAYS; ++i) {
                    const uint64_t lov = snap_lo[i];
                    const EntryStatus est = BoundedTTEntry::decode_status(lov);
                    if (est != ST_WORKING || snap_bh[i] != bhash) continue;
                    const Hand eh = BoundedTTEntry::decode_hand(lov);
                    if (eh != black_hand) continue;
                    const uint64_t hiv = snap_hi[i];
                    if (BoundedTTEntry::decode_plies(hiv) == pl) {
                        out = {BoundedTTEntry::decode_pn(lov), BoundedTTEntry::decode_dn(hiv),
                               BoundedTTEntry::decode_best_move(hiv), eh};
                        return true;
                    }
                }
                return false;
            }
        }
    }

    // Returns true iff a new/improved ST_PROVEN entry was stored (so caller should call bproof_store)
    bool btt_store(uint64_t bhash, Hand h, uint16_t plies_left, uint32_t pn, uint32_t dn,
                   Move best_move, EntryStatus st) {
        const uint16_t pl = (plies_left > BTT_INF_PLIES) ? BTT_INF_PLIES : plies_left;
        if (st == ST_WORKING) {
            const size_t idx = bwork_idx(bhash, h, pl);
            std::unique_lock<std::mutex> lk;
            if (btt_thread_safe_) lk = std::unique_lock<std::mutex>(btt_locks_[idx & (BTT_LOCKS - 1)].mtx);
            auto& cl = btt_[idx];
            auto write_with_seq = [&](auto&& fn) {
                if (!btt_thread_safe_) {
                    fn();
                } else {
                    const uint64_t s = cl.seq.load(std::memory_order_relaxed);
                    cl.seq.store(s + 1, std::memory_order_relaxed);
                    std::atomic_thread_fence(std::memory_order_release);
                    fn();
                    cl.seq.store(s + 2, std::memory_order_release);
                }
            };
            size_t victim = 0;
            int best_sc = std::numeric_limits<int>::max();
            for (size_t i = 0; i < BTT_WAYS; ++i) {
                auto& e = cl.e[i];
                const uint64_t lov = e.lo.load(std::memory_order_relaxed);
                const EntryStatus est = BoundedTTEntry::decode_status(lov);
                if (est == ST_EMPTY) { victim = i; break; }
                const uint64_t hiv = e.hi.load(std::memory_order_relaxed);
                if (e.board_hash.load(std::memory_order_relaxed) == bhash &&
                    BoundedTTEntry::decode_hand(lov) == h &&
                    BoundedTTEntry::decode_plies(hiv) == pl) {
                    Move nm = best_move.is_none() ? BoundedTTEntry::decode_best_move(hiv) : best_move;
                    write_with_seq([&] {
                        e.lo.store(BoundedTTEntry::encode_lo(h, ST_WORKING, pn), std::memory_order_relaxed);
                        e.hi.store(BoundedTTEntry::encode_hi(dn, nm, pl), std::memory_order_relaxed);
                    });
                    return false;
                }
                int sc = static_cast<int>(BoundedTTEntry::decode_plies(hiv));
                if (sc < best_sc) { best_sc = sc; victim = i; }
            }
            auto& dst = cl.e[victim];
            write_with_seq([&] {
                dst.board_hash.store(bhash, std::memory_order_relaxed);
                dst.lo.store(BoundedTTEntry::encode_lo(h, ST_WORKING, pn), std::memory_order_relaxed);
                dst.hi.store(BoundedTTEntry::encode_hi(dn, best_move, pl), std::memory_order_relaxed);
            });
            return false;
        }

        // ST_PROVEN / ST_DISPROVEN -> board_hash-indexed dominance table
        const size_t idx = bhash & BDOM_MASK;
        std::unique_lock<std::mutex> lk;
        if (btt_thread_safe_) lk = std::unique_lock<std::mutex>(btt_locks_[idx & (BTT_LOCKS - 1)].mtx);
        auto& cl = bdom_[idx];
        auto write_with_seq = [&](auto&& fn) {
            if (!btt_thread_safe_) {
                fn();
            } else {
                const uint64_t s = cl.seq.load(std::memory_order_relaxed);
                cl.seq.store(s + 1, std::memory_order_relaxed);
                std::atomic_thread_fence(std::memory_order_release);
                fn();
                cl.seq.store(s + 2, std::memory_order_release);
            }
        };
        for (size_t i = 0; i < BTT_WAYS; ++i) {
            auto& e = cl.e[i];
            const uint64_t lov = e.lo.load(std::memory_order_relaxed);
            const EntryStatus est = BoundedTTEntry::decode_status(lov);
            if (est == ST_EMPTY || e.board_hash.load(std::memory_order_relaxed) != bhash) continue;
            const uint64_t hiv = e.hi.load(std::memory_order_relaxed);
            const Hand eh = BoundedTTEntry::decode_hand(lov);
            const uint16_t epl = BoundedTTEntry::decode_plies(hiv);
            const Move ebm = BoundedTTEntry::decode_best_move(hiv);
            if (st == ST_PROVEN && est == ST_PROVEN) {
                if (hand_ge(h, eh) && epl <= pl) {
                    if (h == eh && epl == pl && ebm.is_none() && !best_move.is_none()) {
                        write_with_seq([&] {
                            e.hi.store(BoundedTTEntry::encode_hi(INF_PN, best_move, epl), std::memory_order_relaxed);
                        });
                        return true;
                    }
                    return false;
                }
                if (hand_ge(eh, h) && pl <= epl) {
                    Move nm = best_move.is_none() ? ebm : best_move;
                    write_with_seq([&] {
                        e.lo.store(BoundedTTEntry::encode_lo(h, ST_PROVEN, 0), std::memory_order_relaxed);
                        e.hi.store(BoundedTTEntry::encode_hi(INF_PN, nm, pl), std::memory_order_relaxed);
                    });
                    return true;
                }
                continue;
            }
            if (st == ST_DISPROVEN && est == ST_DISPROVEN) {
                if (hand_ge(eh, h) && epl >= pl) return false;
                if (hand_ge(h, eh) && pl >= epl) {
                    write_with_seq([&] {
                        e.lo.store(BoundedTTEntry::encode_lo(h, ST_DISPROVEN, INF_PN), std::memory_order_relaxed);
                        e.hi.store(BoundedTTEntry::encode_hi(0, Move::none(), pl), std::memory_order_relaxed);
                    });
                    return false;
                }
                continue;
            }
        }
        size_t victim = 0;
        int best_sc = std::numeric_limits<int>::max();
        for (size_t i = 0; i < BTT_WAYS; ++i) {
            const uint64_t lov = cl.e[i].lo.load(std::memory_order_relaxed);
            const EntryStatus est = BoundedTTEntry::decode_status(lov);
            if (est == ST_EMPTY) { victim = i; break; }
            const uint64_t hiv = cl.e[i].hi.load(std::memory_order_relaxed);
            int sc = (est == ST_PROVEN ? 2000 : 1000) + static_cast<int>(BoundedTTEntry::decode_plies(hiv));
            if (sc < best_sc) { best_sc = sc; victim = i; }
        }
        auto& dst = cl.e[victim];
        write_with_seq([&] {
            dst.board_hash.store(bhash, std::memory_order_relaxed);
            dst.lo.store(BoundedTTEntry::encode_lo(h, st, pn), std::memory_order_relaxed);
            dst.hi.store(BoundedTTEntry::encode_hi(dn, best_move, pl), std::memory_order_relaxed);
        });
        return (st == ST_PROVEN);
    }

    struct NodeOutcome {
        uint32_t pn = 1;
        uint32_t dn = 1;
        Hand dom_hand = HAND_EMPTY;
        Move winning_move = Move::none();
        bool path_dependent = false;
        bool depth_truncated = false;
        bool root_dep = false;  // proof valid for this exact hand only (see uq_proofs_)
    };

    // `path_prefix` / `start_depth` let a caller search a non-root node (e.g. one root-move branch
    // in check_uniqueness) with its ancestors on every worker's path stack, so repetition cuts and
    // TT min_depth match the single-threaded mid() call made from the same position.
    NodeOutcome solve_parallel(const Position& root_pos, int num_threads,
                               const std::vector<PathNode>* path_prefix = nullptr, int start_depth = 0) {
        tt_.set_thread_safe(true);
        struct SharedControl {
            alignas(128) std::atomic<bool> stop_flag{false};
            alignas(128) std::atomic<uint64_t> total_nodes{0};
            alignas(128) std::atomic<uint8_t> abort_reason{0};
        } ctrl;
        struct alignas(128) AlignedStats {
            SolveStats s{};
        };
        std::mutex res_mtx;
        NodeOutcome final_out{1, 1, HAND_EMPTY, Move::none(), false, false};
        bool solved = false;
        bool any_depth_truncated = false;

        struct WorkerArg {
            DfPnSolver* self;
            const Position* root_pos;
            int tid;
            SolveStats* out_stats;
            std::mutex* res_mtx;
            NodeOutcome* final_out;
            bool* solved;
            bool* any_depth_truncated;
            std::atomic<bool>* stop_flag;
            std::atomic<uint64_t>* total_nodes;
            std::atomic<uint8_t>* abort_reason;
            const std::vector<PathNode>* path_prefix;
            int start_depth;
        };

        auto worker_entry = [](void* raw) -> void* {
#if defined(__APPLE__)
            pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
            auto* a = static_cast<WorkerArg*>(raw);
            Position lpos = *(a->root_pos);
            std::vector<PathNode> lpath;
            lpath.reserve(256);
            if (a->path_prefix) lpath = *(a->path_prefix);
            SolveStats lst{};
            bool labort = false;
            NodeOutcome out = a->self->mid_worker(
                lpos, INF_PN - 1, INF_PN - 1, a->start_depth,
                a->tid, lpath, lst, labort, *(a->stop_flag), *(a->total_nodes), *(a->abort_reason));
            *(a->out_stats) = lst;
            if (out.pn == 0 || (out.dn == 0 && !labort && !out.depth_truncated)) {
                std::lock_guard<std::mutex> lk(*(a->res_mtx));
                if (!*(a->solved)) {
                    *(a->solved) = true;
                    *(a->final_out) = out;
                    a->stop_flag->store(true, std::memory_order_relaxed);
                }
            } else if (out.dn == 0 && !labort && out.depth_truncated) {
                std::lock_guard<std::mutex> lk(*(a->res_mtx));
                *(a->any_depth_truncated) = true;
            }
            return nullptr;
        };

        std::vector<AlignedStats> worker_stats(static_cast<size_t>(num_threads));
        std::vector<WorkerArg> args(static_cast<size_t>(num_threads));
        std::vector<pthread_t> pthreads(static_cast<size_t>(num_threads));
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 16u * 1024u * 1024u); // 16 MiB stack per worker on macOS
#if defined(__APPLE__)
        pthread_attr_set_qos_class_np(&attr, QOS_CLASS_USER_INTERACTIVE, 0);
#endif

        for (int t = 0; t < num_threads; ++t) {
            args[static_cast<size_t>(t)] = WorkerArg{
                this, &root_pos, t, &worker_stats[static_cast<size_t>(t)].s,
                &res_mtx, &final_out, &solved, &any_depth_truncated,
                &ctrl.stop_flag, &ctrl.total_nodes, &ctrl.abort_reason,
                path_prefix, start_depth
            };
            pthread_create(&pthreads[static_cast<size_t>(t)], &attr, worker_entry, &args[static_cast<size_t>(t)]);
        }
        pthread_attr_destroy(&attr);
        for (int t = 0; t < num_threads; ++t) {
            pthread_join(pthreads[static_cast<size_t>(t)], nullptr);
        }
        tt_.set_thread_safe(false);

        for (const auto& ws : worker_stats) {
            stats_.nodes += ws.s.nodes;
            stats_.tt_hits += ws.s.tt_hits;
            stats_.mate1_hits += ws.s.mate1_hits;
            stats_.loop_cuts += ws.s.loop_cuts;
            stats_.mudaai_skips += ws.s.mudaai_skips;
            stats_.tca_bumps += ws.s.tca_bumps;
            stats_.staged_inter_nodes += ws.s.staged_inter_nodes;
            stats_.staged_inter_opened += ws.s.staged_inter_opened;
            stats_.staged_inter_total += ws.s.staged_inter_total;
        }
        if (!solved) {
            AbortReason sr = static_cast<AbortReason>(ctrl.abort_reason.load(std::memory_order_relaxed));
            if (sr != AbortReason::NONE) {
                record_abort(sr);
            } else if (any_depth_truncated) {
                final_out = {INF_PN, 0, HAND_EMPTY, Move::none(), true, true};
            } else if (ctrl.total_nodes.load(std::memory_order_relaxed) >= max_nodes_) {
                record_abort(AbortReason::NODE_LIMIT);
            } else {
                aborted_ = true;
            }
        }
        return final_out;
    }

    // Partition AND-node evasions into eager moves (king/capture + moving interpositions +
    // one cheapest drop per blocking square) and deferred redundant drops.
    // Returns `awake` (number of initially active children in `moves[0..awake)`).
    static size_t partition_staged_evasions(const Position& pos, MoveList& moves,
                                            bool enable_staged, SolveStats& st) {
        const size_t n = moves.size();
        Move real_buf[MoveList::CAP];
        Move inter_buf[MoveList::CAP];
        size_t real_cnt = 0, inter_cnt = 0;
        for (size_t i = 0; i < n; ++i) {
            if (is_interposition(pos, moves[i])) inter_buf[inter_cnt++] = moves[i];
            else real_buf[real_cnt++] = moves[i];
        }
        if (inter_cnt == 0) return n;
        st.staged_inter_nodes++;
        st.staged_inter_total += inter_cnt;
        if (!enable_staged || inter_cnt <= 1) {
            st.staged_inter_opened += inter_cnt;
            return n;
        }
        Square ksq = pos.king_sq[WHITE];
        int kx = sq_x(ksq), ky = sq_y(ksq);
        auto inter_key = [&](Move m) -> uint32_t {
            uint32_t is_dr = m.is_drop() ? 1u : 0u;
            Square to = m.to();
            uint32_t dist = static_cast<uint32_t>(std::max(std::abs(sq_x(to) - kx), std::abs(sq_y(to) - ky)));
            uint32_t pr = m.is_drop() ? static_cast<uint32_t>(m.drop_pt()) : 7u;
            uint32_t np = m.is_promo() ? 0u : 1u;
            return (is_dr << 20) | (dist << 16) | (static_cast<uint32_t>(to) << 8) | (pr << 1) | np;
        };
        std::sort(inter_buf, inter_buf + inter_cnt, [&](Move a, Move b) {
            return inter_key(a) < inter_key(b);
        });
        Move rep_buf[MoveList::CAP];
        Move def_buf[MoveList::CAP];
        size_t rep_cnt = 0, def_cnt = 0;
        bool seen_drop_sq[81] = {};
        for (size_t i = 0; i < inter_cnt; ++i) {
            Move m = inter_buf[i];
            if (!m.is_drop()) {
                bool dup = false;
                for (size_t r = 0; r < rep_cnt; ++r) {
                    if (!rep_buf[r].is_drop() && rep_buf[r].from() == m.from() && rep_buf[r].to() == m.to()) {
                        dup = true; break;
                    }
                }
                if (dup) def_buf[def_cnt++] = m;
                else rep_buf[rep_cnt++] = m;
            } else if (!seen_drop_sq[m.to()]) {
                seen_drop_sq[m.to()] = true;
                rep_buf[rep_cnt++] = m;
            } else {
                def_buf[def_cnt++] = m;
            }
        }
        for (size_t i = 0; i < real_cnt; ++i) moves[i] = real_buf[i];
        for (size_t i = 0; i < rep_cnt; ++i) moves[real_cnt + i] = rep_buf[i];
        for (size_t i = 0; i < def_cnt; ++i) moves[real_cnt + rep_cnt + i] = def_buf[i];
        st.staged_inter_opened += rep_cnt;
        return real_cnt + rep_cnt;
    }

    // Thread-local df-pn+ worker sharing `tt_` with staggered hysteresis + light branch diversification
    // Search context for mid_impl / mid_bounded_impl. 1T: members; workers: per-thread state.
    struct MidCtx {
        int tid;
        std::vector<PathNode>& path;
        SolveStats& st;
        bool& abort;
        std::atomic<bool>* stop_flag;
        std::atomic<uint64_t>* total_nodes;
        std::atomic<uint8_t>* shared_abort_reason;
    };
    struct BoundedCtx {
        int tid;
        SolveStats& st;
        bool& abort;
        std::atomic<bool>* stop_flag;
        std::atomic<uint64_t>* total_nodes;
        std::atomic<uint8_t>* shared_abort_reason;
    };
    template <class Ctx>
    static void par_abort(Ctx& cx, AbortReason r) {
        uint8_t expected = 0;
        cx.shared_abort_reason->compare_exchange_strong(expected, static_cast<uint8_t>(r), std::memory_order_relaxed);
        cx.abort = true;
        cx.stop_flag->store(true, std::memory_order_relaxed);
    }
    // Shared body of mid() (PAR=false: 1 thread, members stats_/path_/aborted_) and
    // mid_worker() (PAR=true: per-thread stats/path, shared stop flag and node counter).
    // Keep the two modes in one place so search changes cannot diverge between 1T and 4T.
    template <bool PAR>
    NodeOutcome mid_impl(Position& pos, uint32_t th_pn, uint32_t th_dn, int depth, MidCtx& cx) {
        const int tid = cx.tid;
        std::vector<PathNode>& lpath = cx.path;
        SolveStats& lst = cx.st;
        bool& labort = cx.abort;
        // Root callers pass INF_PN - 1 as "unbounded"; treat it as INF_PN so a clamped (saturated
        // but unproven) pn/dn of INF_PN - 1 does not trip the threshold exit at the root.
        if (th_pn >= INF_PN - 1) th_pn = INF_PN;
        if (th_dn >= INF_PN - 1) th_dn = INF_PN;
        if constexpr (PAR) {
            if (labort || cx.stop_flag->load(std::memory_order_relaxed)) {
                labort = true;
                return {1, 1, HAND_EMPTY, Move::none(), false, false};
            }
        } else {
            if (labort) return {1, 1, HAND_EMPTY, Move::none(), true, false};
        }
        lst.nodes++;
        if constexpr (!PAR) {
            if (lst.nodes >= max_nodes_) {
                record_abort(AbortReason::NODE_LIMIT);
                return {1, 1, HAND_EMPTY, Move::none(), true, false};
            }
            if ((lst.nodes & 4095u) == 0 || (external_stop_ && external_stop_->load(std::memory_order_relaxed))) {
                AbortReason r = AbortReason::NONE;
                if (check_time_or_stop(r)) {
                    record_abort(r);
                    return {1, 1, HAND_EMPTY, Move::none(), true, false};
                }
            }
        } else if ((lst.nodes & 1023u) == 0) {
            if (cx.total_nodes->fetch_add(1024, std::memory_order_relaxed) + 1024 >= max_nodes_) {
                par_abort(cx, AbortReason::NODE_LIMIT);
                return {1, 1, HAND_EMPTY, Move::none(), false, false};
            }
            if ((lst.nodes & 4095u) == 0 || (external_stop_ && external_stop_->load(std::memory_order_relaxed))) {
                AbortReason r = AbortReason::NONE;
                if (check_time_or_stop(r)) {
                    par_abort(cx, r);
                    return {1, 1, HAND_EMPTY, Move::none(), false, false};
                }
            }
        }
        if (depth >= max_depth_) {
            return {INF_PN, 0, safe_disproof_hand(pos), Move::none(), true, true};
        }

        const bool is_or = (pos.side == BLACK);
        const uint16_t udepth = static_cast<uint16_t>(depth);

        auto probe_self = tt_.probe(pos.board_hash, pos.hand[BLACK]);
        if (probe_self.found) {
            if (probe_self.status == ST_PROVEN) {
                lst.tt_hits++;
                return {0, INF_PN, probe_self.dom_hand, probe_self.best_move, false};
            }
            if (probe_self.status == ST_DISPROVEN) {
                lst.tt_hits++;
                return {INF_PN, 0, probe_self.dom_hand, Move::none(), false};
            }
            if (probe_self.pn >= th_pn || probe_self.dn >= th_dn) {
                lst.tt_hits++;
                return {probe_self.pn, probe_self.dn, pos.hand[BLACK], probe_self.best_move, false};
            }
        }
        if (uq_active_) {
            Move best = Move::none();
            if (uq_probe(pos.board_hash, pos.hand[BLACK], best)) {
                lst.tt_hits++;
                return {0, INF_PN, pos.hand[BLACK], best, false, false, true};
            }
        }
        for (const auto& anc : lpath) {
            if (anc.cuts(pos.board_hash, pos.hand[BLACK], pos.side)) {
                lst.loop_cuts++;
                return {INF_PN, 0, safe_disproof_hand(pos), Move::none(), true};
            }
        }

        MoveList moves;
        bool has_interpose_sq = false;
        if (is_or) {
            pos.generate_checks(moves);
            for (Move m : moves) {
                if (!opt_mate1_) break;
                pos.do_move(m);
                bool mated = !pos.has_any_evasion(WHITE);
                Hand child_ph = HAND_EMPTY;
                if (mated) {
                    child_ph = backprop_proof_and(pos, HAND_EMPTY, has_interpose_square(pos));
                }
                pos.undo_move(m);
                if (mated) {
                    lst.mate1_hits++;
                    Hand ph = backprop_proof_or(pos, m, child_ph);
                    tt_.store(pos.board_hash, ph, 0, INF_PN, m, ST_PROVEN, udepth);
                    return {0, INF_PN, ph, m, false};
                }
            }
        } else {
            pos.generate_evasions(moves);
            has_interpose_sq = has_interpose_square(pos);
        }

        if (moves.empty()) {
            if (is_or) {
                Hand dh = backprop_disproof_leaf_or(pos);
                tt_.store(pos.board_hash, dh, INF_PN, 0, Move::none(), ST_DISPROVEN, udepth);
                return {INF_PN, 0, dh, Move::none(), false};
            } else {
                Hand ph = backprop_proof_and(pos, HAND_EMPTY, has_interpose_sq);
                tt_.store(pos.board_hash, ph, 0, INF_PN, Move::none(), ST_PROVEN, udepth);
                return {0, INF_PN, ph, Move::none(), false};
            }
        }

        if (moves.overflowed) {
            if constexpr (PAR) par_abort(cx, AbortReason::MOVELIST_OVERFLOW);
            else record_abort(AbortReason::MOVELIST_OVERFLOW);
            return {1, 1, HAND_EMPTY, Move::none(), true, false};
        }
        lpath.push_back({pos.board_hash, pos.hand[BLACK], pos.side, uq_active_});

        const size_t n = moves.inline_size();
        size_t awake = (!is_or && has_interpose_sq)
            ? partition_staged_evasions(pos, moves, staged_interpositions_, lst)
            : n;
        if (awake > n) __builtin_unreachable();  // partition never grows the list
        size_t rem_unproven = n - awake;

        uint32_t c_pn[MoveList::CAP];
        uint32_t c_dn[MoveList::CAP];
        Hand c_ph[MoveList::CAP];
        Hand c_dh[MoveList::CAP];
        uint8_t c_path_dep[MoveList::CAP] = {};
        uint8_t c_trunc[MoveList::CAP] = {};
        uint8_t c_skipped[MoveList::CAP] = {};
        uint8_t c_rdep[MoveList::CAP] = {};  // proven child whose proof is root_dep
        bool has_old_child = false;
        bool any_path_dep = false;
        bool any_trunc = false;

        uint64_t c_hash[MoveList::CAP];
        Hand c_hand[MoveList::CAP];
        const Color child_side = opp(pos.side);
        auto init_child = [&](size_t i, bool prehashed) {
            if (!prehashed) {
                c_hash[i] = pos.child_board_hash(moves[i]);
                c_hand[i] = pos.child_black_hand(moves[i]);
            }
            c_pn[i] = 1;
            c_dn[i] = 1;
            c_ph[i] = HAND_EMPTY;
            c_dh[i] = c_hand[i];
            c_path_dep[i] = 0;
            c_trunc[i] = 0;
            bool looped = false;
            for (const auto& anc : lpath) {
                if (anc.cuts(c_hash[i], c_hand[i], child_side)) {
                    looped = true;
                    break;
                }
            }
            if (looped) {
                c_pn[i] = INF_PN;
                c_dn[i] = 0;
                c_path_dep[i] = 1;
                any_path_dep = true;
                lst.loop_cuts++;
            } else {
                auto lr = tt_.probe(c_hash[i], c_hand[i]);
                if (lr.found) {
                    lst.tt_hits++;
                    c_pn[i] = lr.pn;
                    c_dn[i] = lr.dn;
                    if (lr.status == ST_PROVEN) c_ph[i] = lr.dom_hand;
                    if (lr.status == ST_DISPROVEN) c_dh[i] = lr.dom_hand;
                    if (lr.status == ST_WORKING && lr.min_depth <= udepth) has_old_child = true;
                } else {
                    auto init = initial_pndn(pos, moves[i]);
                    c_pn[i] = init.first;
                    c_dn[i] = init.second;
                }
                if (c_pn[i] == 0) c_rdep[i] = uq_root_board(c_hash[i]) ? 1 : 0;
            }
        };
        for (size_t i = 0; i < awake; ++i) {
            c_hash[i] = pos.child_board_hash(moves[i]);
            c_hand[i] = pos.child_black_hand(moves[i]);
            tt_.prefetch(c_hash[i], c_hand[i]);
        }
        for (size_t i = 0; i < awake; ++i) {
            init_child(i, true);
        }

        Move best_move = moves[0];
        const bool single_king = (pos.king_sq[BLACK] == SQ_NONE);
        if (!is_or && has_interpose_sq && single_king) {
            const Square wksq = pos.king_sq[WHITE];
            const int wkx = sq_x(wksq), wky = sq_y(wksq);
            for (size_t i = 0; i < awake; ++i) {
                if (c_pn[i] == 0 || !moves[i].is_drop()) continue;
                Square sq = moves[i].to();
                if (std::max(std::abs(sq_x(sq) - wkx), std::abs(sq_y(sq) - wky)) != 1) continue;
                Move win = find_instant_mudaai_cap(pos, moves[i]);
                if (!win.is_none()) {
                    for (size_t j = 0; j < n; ++j) {
                        if (j < awake) {
                            if (c_pn[j] == 0) continue;
                        } else {
                            if (c_skipped[j]) continue;
                        }
                        if (!moves[j].is_drop() || moves[j].to() != sq) continue;
                        uint64_t j_hash = (j < awake) ? c_hash[j] : pos.child_board_hash(moves[j]);
                        if (uq_is_root(j_hash, pos.hand[BLACK])) continue;
                        c_rdep[j] = uq_root_board(j_hash) ? 1 : 0;
                        c_pn[j] = 0;
                        c_dn[j] = INF_PN;
                        c_ph[j] = HAND_EMPTY;
                        if (j >= awake) {
                            c_hash[j] = j_hash;
                            c_skipped[j] = 1;
                            --rem_unproven;
                        }
                        lst.mudaai_skips++;
                        Move adapted_cap = Move::make_move(
                            win.from(), win.to(), win.moved_pt(), moves[j].drop_pt(), win.is_promo());
                        tt_.store(j_hash, HAND_EMPTY, 0, INF_PN,
                                  adapted_cap, ST_PROVEN, static_cast<uint16_t>(depth + 1));
                    }
                }
                break;
            }
        }
        bool tca_applied = false;
        static constexpr uint32_t HYST_SHIFT[4] = {3, 2, 1, 4};
        const uint32_t hshift = opt_hysteresis_ ? HYST_SHIFT[tid & 3] : 31u;
        uint32_t iter = 0;

        while (!labort && !(PAR && cx.stop_flag->load(std::memory_order_relaxed))) {
            // Periodic cooperative TT refresh (lock-free seqlock probe); workers only
            if (PAR && (++iter & 7u) == 0) {
                auto self_lr = tt_.probe_dom(pos.board_hash, pos.hand[BLACK]);
                if (self_lr.found) {
                    if (self_lr.status == ST_PROVEN) {
                        lst.tt_hits++;
                        lpath.pop_back();
                        return {0, INF_PN, self_lr.dom_hand, self_lr.best_move, false};
                    }
                    if (self_lr.status == ST_DISPROVEN) {
                        lst.tt_hits++;
                        lpath.pop_back();
                        return {INF_PN, 0, self_lr.dom_hand, Move::none(), false};
                    }
                }
                for (size_t i = 0; i < awake; ++i) {
                    if (c_path_dep[i] || c_pn[i] == 0 || c_dn[i] == 0) continue;
                    auto lr = tt_.probe(c_hash[i], c_hand[i]);
                    if (!lr.found) continue;
                    if (lr.status == ST_PROVEN) {
                        c_pn[i] = 0;
                        c_dn[i] = INF_PN;
                        c_ph[i] = lr.dom_hand;
                        c_rdep[i] = uq_root_board(c_hash[i]) ? 1 : 0;
                        lst.tt_hits++;
                    } else if (lr.status == ST_DISPROVEN) {
                        c_pn[i] = INF_PN;
                        c_dn[i] = 0;
                        c_dh[i] = lr.dom_hand;
                        lst.tt_hits++;
                    } else if (lr.status == ST_WORKING) {
                        c_pn[i] = lr.pn;
                        c_dn[i] = lr.dn;
                        if (lr.min_depth <= udepth) has_old_child = true;
                    }
                }
            }

            uint32_t cur_pn = 0, cur_dn = 0;
            size_t best_idx = 0;
            [[maybe_unused]] size_t second_idx = 0;
            uint32_t min1 = INF_PN, min2 = INF_PN;

            if (is_or) {
                auto sc = scan_min2_and_sum(c_pn, c_dn, n);
                min1 = sc.min1; min2 = sc.min2; best_idx = sc.best_idx; second_idx = sc.second_idx;
                cur_pn = min1; cur_dn = sc.sum;
            } else {
                auto sc = scan_min2_and_sum(c_dn, c_pn, awake);
                uint32_t defer_pen = (rem_unproven > 0) ? static_cast<uint32_t>((rem_unproven + 7) / 8) : 0;
                min1 = sc.min1; min2 = sc.min2; best_idx = sc.best_idx; second_idx = sc.second_idx;
                cur_dn = (rem_unproven > 0 && min1 >= INF_PN) ? 1u : min1;
                cur_pn = sat_add(sc.sum, defer_pen);
            }
            // A sum that saturates at INF_PN is still a finite, unproven number: INF_PN is reserved for
            // a real (dis)proof (the other number is 0). Without this clamp a root whose pn/dn sum
            // overflows (seen with 4 threads sharing the TT) exits the loop as "unsolved, no abort
            // reason" and callers report UNKNOWN/reason=none although the budget is not spent.
            if (cur_pn >= INF_PN && cur_dn != 0) cur_pn = INF_PN - 1;
            if (cur_dn >= INF_PN && cur_pn != 0) cur_dn = INF_PN - 1;

            best_move = moves[best_idx];

            if (cur_pn == 0) {
                if (uq_active_) {
                    bool rdep = false;
                    if (is_or) {
                        for (size_t i = 0; i < n && c_rdep[best_idx]; ++i) {
                            if (c_pn[i] == 0 && !c_rdep[i]) best_idx = i;
                        }
                        best_move = moves[best_idx];
                        rdep = c_rdep[best_idx] != 0;
                    } else {
                        for (size_t i = 0; i < n; ++i) rdep = rdep || c_rdep[i] != 0;
                    }
                    if (rdep) {
                        lpath.pop_back();
                        const Move bm = is_or ? best_move : Move::none();
                        uq_store(pos.board_hash, pos.hand[BLACK], bm);
                        return {0, INF_PN, pos.hand[BLACK], bm, false, false, true};
                    }
                }
                Hand ph = HAND_EMPTY;
                if (is_or) {
                    ph = backprop_proof_or(pos, moves[best_idx], c_ph[best_idx]);
                } else {
                    Hand merged = HAND_EMPTY;
                    for (size_t i = 0; i < n; ++i) merged = hand_max(merged, c_ph[i]);
                    ph = backprop_proof_and(pos, merged, has_interpose_sq);
                }
                lpath.pop_back();
                tt_.store(pos.board_hash, ph, 0, INF_PN, is_or ? best_move : Move::none(), ST_PROVEN, udepth);
                return {0, INF_PN, ph, is_or ? best_move : Move::none(), false};
            }
            if (cur_dn == 0) {
                bool disproof_pdep = false;
                bool disproof_trunc = false;
                if (is_or) {
                    for (size_t i = 0; i < n; ++i) {
                        if (c_path_dep[i]) disproof_pdep = true;
                        if (c_trunc[i]) disproof_trunc = true;
                    }
                } else {
                    // Any one disproven child disproves this AND node. Prefer a pure one (neither
                    // depth-truncated nor path-dependent) so the node can be stored in the TT;
                    // otherwise fall back to a non-truncated one, as before.
                    size_t pick_dn = best_idx;
                    if (c_trunc[pick_dn] || c_path_dep[pick_dn]) {
                        size_t non_trunc = awake;
                        for (size_t i = 0; i < awake; ++i) {
                            if (c_dn[i] != 0 || c_trunc[i]) continue;
                            if (!c_path_dep[i]) { non_trunc = i; break; }
                            if (non_trunc == awake) non_trunc = i;
                        }
                        if (non_trunc < awake && (c_trunc[pick_dn] || !c_path_dep[non_trunc])) pick_dn = non_trunc;
                    }
                    best_idx = pick_dn;
                    disproof_pdep = (c_path_dep[pick_dn] != 0);
                    disproof_trunc = (c_trunc[pick_dn] != 0);
                }
                const bool impure = disproof_pdep || disproof_trunc;
                Hand dh = impure
                    ? pos.hand[BLACK]
                    : (is_or ? backprop_disproof_or(pos, moves, c_dh, n)
                             : backprop_disproof_and(pos, moves[best_idx], c_dh[best_idx]));
                lpath.pop_back();
                if (!impure) {
                    tt_.store(pos.board_hash, dh, INF_PN, 0, Move::none(), ST_DISPROVEN, udepth);
                }
                return {INF_PN, 0, dh, Move::none(), impure, disproof_trunc};
            }
            if (cur_pn >= th_pn || cur_dn >= th_dn) {
                if (opt_tca_ && has_old_child && !tca_applied && th_pn < INF_PN - 1 && th_dn < INF_PN - 1) {
                    tca_applied = true;
                    lst.tca_bumps++;
                    if (cur_pn >= th_pn) th_pn = sat_add(cur_pn, 1);
                    if (cur_dn >= th_dn) th_dn = sat_add(cur_dn, 1);
                } else {
                    lpath.pop_back();
                    // ST_WORKING stores only finite (pn>=1, dn>=1) heuristic priority estimates
                    // and never proves/disproves a node; keeping it across loop-cut (path_dep)
                    // siblings prevents df-pn thrashing while still excluding depth-truncated work.
                    if (!any_trunc && !labort) {
                        tt_.store(pos.board_hash, pos.hand[BLACK], cur_pn, cur_dn, best_move, ST_WORKING, udepth);
                    }
                    return {cur_pn, cur_dn, pos.hand[BLACK], best_move, any_path_dep, any_trunc};
                }
            }

            if (!is_or && rem_unproven > 0 && (c_pn[best_idx] == 0 || c_dn[best_idx] >= INF_PN)) {
                while (awake < n && c_skipped[awake]) ++awake;
                if (awake < n) {
                    init_child(awake, false);
                    ++awake;
                    --rem_unproven;
                    lst.staged_inter_opened++;
                    continue;
                }
            }

            // Bounded shallow-depth portfolio diversification for non-zero workers
            size_t pick = best_idx;
            if (PAR && opt_portfolio_ && tid > 0 && depth <= 6 && awake > 1 && min2 < INF_PN) {
                const uint32_t bound = sat_add(min1, std::max<uint32_t>(4u, min1));
                if (tid >= 2 && awake > 2 && ((iter + static_cast<uint32_t>(depth * 5 + tid)) % 7u == 0)) {
                    const uint32_t* arr = is_or ? c_pn : c_dn;
                    uint32_t min3 = INF_PN;
                    size_t third_idx = best_idx;
                    for (size_t i = 0; i < awake; ++i) {
                        if (i == best_idx || i == second_idx) continue;
                        if (arr[i] < min3) { min3 = arr[i]; third_idx = i; }
                    }
                    if (min3 < INF_PN && min3 <= bound) pick = third_idx;
                } else if (min2 <= bound &&
                           ((iter + static_cast<uint32_t>(depth * 3 + tid)) % static_cast<uint32_t>(3 + (tid & 3)) == 0)) {
                    pick = second_idx;
                }
            }

            uint32_t next_th = (min2 >= INF_PN) ? INF_PN : sat_add(min2, std::max<uint32_t>(1u, min2 >> hshift));
            uint32_t child_th_pn, child_th_dn;
            if (is_or) {
                child_th_pn = std::min(th_pn, (pick == best_idx) ? next_th : sat_add(c_pn[pick], std::max<uint32_t>(1u, c_pn[pick] >> 2)));
                child_th_dn = (th_dn >= INF_PN) ? INF_PN : sat_add(th_dn - cur_dn, c_dn[pick]);
            } else {
                child_th_pn = (th_pn >= INF_PN) ? INF_PN : sat_add(th_pn - cur_pn, c_pn[pick]);
                child_th_dn = std::min(th_dn, (pick == best_idx) ? next_th : sat_add(c_dn[pick], std::max<uint32_t>(1u, c_dn[pick] >> 2)));
            }

            pos.do_move(moves[pick]);
            NodeOutcome ch = mid_impl<PAR>(pos, child_th_pn, child_th_dn, depth + 1, cx);
            pos.undo_move(moves[pick]);

            c_pn[pick] = ch.pn;
            c_dn[pick] = ch.dn;
            if (ch.pn == 0) {
                c_ph[pick] = ch.dom_hand;
                c_rdep[pick] = (ch.root_dep || uq_root_board(c_hash[pick])) ? 1 : 0;
            }
            if (ch.dn == 0) c_dh[pick] = ch.dom_hand;
            c_path_dep[pick] = ch.path_dependent ? 1 : 0;
            c_trunc[pick] = ch.depth_truncated ? 1 : 0;
            if (ch.path_dependent) any_path_dep = true;
            if (ch.depth_truncated) any_trunc = true;

            if (!is_or && single_king && ch.pn == 0 && moves[pick].is_drop() &&
                !ch.winning_move.is_none() && !ch.winning_move.is_drop() &&
                ch.winning_move.to() == moves[pick].to()) {
                Square drop_sq = moves[pick].to();
                // Verify that the post-capture proof hand doesn't depend on the dropped piece type:
                // Since `ch.winning_move` captures `moves[pick].drop_pt()`, if the winning child's
                // proof hand `ch.dom_hand` is already <= `pos.hand[BLACK]` AND after capture the
                // sub-proof did not need the extra captured piece, check via child TT:
                const Hand pre_hand = pos.hand[BLACK];
                pos.do_move(moves[pick]);
                pos.do_move(ch.winning_move);
                auto after_cap = tt_.probe_dom(pos.board_hash, pos.hand[BLACK]);
                bool dom_ok = (after_cap.found && after_cap.status == ST_PROVEN &&
                               hand_ge(pre_hand, after_cap.dom_hand));
                Hand skip_ph = dom_ok ? after_cap.dom_hand : HAND_EMPTY;
                if (!dom_ok && !pos.has_any_evasion(WHITE) && !has_interpose_square(pos)) {
                    dom_ok = true;
                    skip_ph = HAND_EMPTY;
                }
                pos.undo_move(ch.winning_move);
                pos.undo_move(moves[pick]);

                if (dom_ok) {
                    // The proof after capturing at `drop_sq` did NOT use the dropped piece at all!
                    // Therefore every other drop on `drop_sq` is strictly dominated (futile interposition).
                    for (size_t j = 0; j < n; ++j) {
                        if (j < awake) {
                            if (j == pick || c_pn[j] == 0) continue;
                        } else {
                            if (c_skipped[j]) continue;
                        }
                        if (moves[j].is_drop() && moves[j].to() == drop_sq) {
                            uint64_t j_hash = (j < awake) ? c_hash[j] : pos.child_board_hash(moves[j]);
                            if (uq_is_root(j_hash, pos.hand[BLACK])) continue;
                            c_rdep[j] = uq_root_board(j_hash) ? 1 : 0;
                            c_pn[j] = 0;
                            c_dn[j] = INF_PN;
                            c_ph[j] = skip_ph;
                            if (j >= awake) {
                                c_hash[j] = j_hash;
                                c_skipped[j] = 1;
                                --rem_unproven;
                            }
                            lst.mudaai_skips++;
                            Move adapted_cap = Move::make_move(
                                ch.winning_move.from(), ch.winning_move.to(),
                                ch.winning_move.moved_pt(), moves[j].drop_pt(),
                                ch.winning_move.is_promo());
                            tt_.store(j_hash, skip_ph, 0, INF_PN,
                                      adapted_cap, ST_PROVEN, static_cast<uint16_t>(depth + 1));
                        }
                    }
                }
            }
        }
        lpath.pop_back();
        return {1, 1, HAND_EMPTY, Move::none(), PAR ? any_path_dep : true};
    }

    NodeOutcome mid_worker(Position& pos, uint32_t th_pn, uint32_t th_dn, int depth,
                           int tid, std::vector<PathNode>& lpath, SolveStats& lst, bool& labort,
                           std::atomic<bool>& stop_flag, std::atomic<uint64_t>& total_nodes,
                           std::atomic<uint8_t>& shared_abort_reason) {
        MidCtx cx{tid, lpath, lst, labort, &stop_flag, &total_nodes, &shared_abort_reason};
        return mid_impl<true>(pos, th_pn, th_dn, depth, cx);
    }


    static double elapsed_ms(std::chrono::steady_clock::time_point t0) {
        auto t1 = std::chrono::steady_clock::now();
        return std::chrono::duration<double, std::milli>(t1 - t0).count();
    }

    static inline uint32_t sat_add(uint32_t a, uint32_t b) {
        if (a >= INF_PN || b >= INF_PN) return INF_PN;
        uint64_t s = static_cast<uint64_t>(a) + b;
        return s >= INF_PN ? INF_PN : static_cast<uint32_t>(s);
    }

    struct Min2SumScan {
        uint32_t min1 = INF_PN;
        uint32_t min2 = INF_PN;
        size_t best_idx = 0;
        size_t second_idx = 0;
        uint32_t sum = 0;
    };

    static inline Min2SumScan scan_min2_and_sum(const uint32_t* min_arr, const uint32_t* sum_arr, size_t n) {
        Min2SumScan r;
        size_t i = 0;
#if defined(__ARM_NEON)
        const uint32x4_t vinf = vdupq_n_u32(INF_PN);
        uint32x4_t vsum = vdupq_n_u32(0u);
        for (; i + 4 <= n; i += 4) {
            uint32x4_t vs = vld1q_u32(sum_arr + i);
            vsum = vminq_u32(vqaddq_u32(vsum, vs), vinf);
            uint32x4_t vm = vld1q_u32(min_arr + i);
            if (vminvq_u32(vm) < r.min2) {
                for (size_t k = 0; k < 4; ++k) {
                    uint32_t val = min_arr[i + k];
                    if (val < r.min1) {
                        r.min2 = r.min1; r.second_idx = r.best_idx;
                        r.min1 = val; r.best_idx = i + k;
                    } else if (val < r.min2) {
                        r.min2 = val; r.second_idx = i + k;
                    }
                }
            }
        }
        uint32_t lanes[4];
        vst1q_u32(lanes, vsum);
        r.sum = sat_add(sat_add(lanes[0], lanes[1]), sat_add(lanes[2], lanes[3]));
#endif
        for (; i < n; ++i) {
            uint32_t val = min_arr[i];
            if (val < r.min1) {
                r.min2 = r.min1; r.second_idx = r.best_idx;
                r.min1 = val; r.best_idx = i;
            } else if (val < r.min2) {
                r.min2 = val; r.second_idx = i;
            }
            r.sum = sat_add(r.sum, sum_arr[i]);
        }
        return r;
    }

    std::pair<uint32_t, uint32_t> initial_pndn(const Position& pos, Move m) const {
        if (pos.side == BLACK) {
            int dx = std::abs(sq_x(m.to()) - sq_x(pos.king_sq[WHITE]));
            int dy = std::abs(sq_y(m.to()) - sq_y(pos.king_sq[WHITE]));
            int dist = std::max(dx, dy);
            uint32_t pn = 1;
            if (dist <= 1 || m.captured_pt() != PT_NONE || m.is_promo()) {
                pn = 1;
            } else if (m.is_drop()) {
                pn = (dist <= 2) ? 1u : 2u;
            } else {
                pn = 1;
            }
            return {pn, 1};
        } else {
            uint32_t dn = 2;
            if (m.moved_pt() == KING || m.captured_pt() != PT_NONE) {
                dn = 1;
            } else if (m.is_drop()) {
                dn = pos.is_attacked(m.to(), WHITE) ? 2 : 4;
            }
            return {1, dn};
        }
    }

    Move find_instant_mudaai_cap(Position& pos, Move drop_m) const {
        const Square drop_sq = drop_m.to();
        pos.do_move(drop_m);
        MoveList cap_checks;
        pos.generate_checks(cap_checks);
        Move win = Move::none();
        for (Move m : cap_checks) {
            if (m.is_drop() || m.to() != drop_sq) continue;
            pos.do_move(m);
            bool mated = !pos.has_any_evasion(WHITE) && !has_interpose_square(pos);
            pos.undo_move(m);
            if (mated) {
                win = m;
                break;
            }
        }
        pos.undo_move(drop_m);
        return win;
    }

    Hand backprop_proof_or(const Position& pos, Move m, Hand ch_ph) const {
        Hand ph = ch_ph;
        if (m.is_drop()) {
            ph = hand_add(ph, m.drop_pt());
        } else if (m.captured_pt() != PT_NONE && m.captured_pt() != KING) {
            ph = hand_sub_clamped(ph, unpromote_pt(m.captured_pt()));
        }
        return hand_min(ph, pos.hand[BLACK]);
    }

    static bool has_interpose_square(const Position& pos) {
        Square checkers[2];
        int nchk = pos.find_checkers(WHITE, checkers);
        if (nchk != 1) return false;
        int d = geom().dir_between[pos.king_sq[WHITE]][checkers[0]];
        if (d < 0) return false;
        int dist = std::max(std::abs(sq_x(pos.king_sq[WHITE]) - sq_x(checkers[0])),
                            std::abs(sq_y(pos.king_sq[WHITE]) - sq_y(checkers[0])));
        return dist >= 2;
    }

    Hand backprop_proof_and(const Position& pos, Hand merged_child_ph, bool has_interpose_sq) const {
        Hand ph = merged_child_ph;
        if (has_interpose_sq) {
            for (int pt = PAWN; pt <= ROOK; ++pt) {
                PieceType ptype = static_cast<PieceType>(pt);
                if (hand_count(pos.hand[WHITE], ptype) == 0) {
                    int bc = hand_count(pos.hand[BLACK], ptype);
                    if (bc > hand_count(ph, ptype)) {
                        ph = hand_set(ph, ptype, bc);
                    }
                }
            }
        }
        return hand_min(ph, pos.hand[BLACK]);
    }

    Hand safe_disproof_hand(const Position& pos) const {
        return pos.hand[BLACK];
    }

    // Maximal disproof hand at an OR leaf (no legal checks): any piece type Black already
    // holds (>0) failed to produce any check, so holding more of it cannot create a check.
    Hand backprop_disproof_leaf_or(const Position& pos) const {
        const Hand off_board = pos.hand[BLACK] + pos.hand[WHITE];
        Hand dh = pos.hand[BLACK];
        for (int pt = PAWN; pt <= ROOK; ++pt) {
            PieceType ptype = static_cast<PieceType>(pt);
            if (hand_count(pos.hand[BLACK], ptype) > 0) {
                dh = hand_set(dh, ptype, hand_count(off_board, ptype));
            }
        }
        return dh;
    }

    // Maximal disproof hand at an AND node disproven by a single evasion m:
    // m remains legal as long as White still holds m.drop_pt() (if drop) and dh <= off_board.
    Hand backprop_disproof_and(const Position& pos, Move m, Hand ch_dh) const {
        const Hand off_board = pos.hand[BLACK] + pos.hand[WHITE];
        Hand dh = hand_min(ch_dh, off_board);
        if (m.is_drop()) {
            PieceType pt = m.drop_pt();
            int cap = hand_count(off_board, pt) - 1;
            if (cap < 0) cap = 0;
            if (hand_count(dh, pt) > cap) dh = hand_set(dh, pt, cap);
        }
        return hand_max(dh, pos.hand[BLACK]);
    }

    // Maximal disproof hand at an OR node where all legal checks are disproven:
    // Piece types with count == 0 in hand[BLACK] are capped at 0 (no drops were generated).
    Hand backprop_disproof_or(const Position& pos, const MoveList& moves, const Hand* c_dh, size_t n) const {
        const Hand off_board = pos.hand[BLACK] + pos.hand[WHITE];
        Hand dh = HAND_EMPTY;
        for (int pt = PAWN; pt <= ROOK; ++pt) {
            PieceType ptype = static_cast<PieceType>(pt);
            if (hand_count(pos.hand[BLACK], ptype) > 0) {
                dh = hand_set(dh, ptype, hand_count(off_board, ptype));
            }
        }
        for (size_t i = 0; i < n; ++i) {
            Hand pre = c_dh[i];
            if (moves[i].is_drop()) {
                PieceType pt = moves[i].drop_pt();
                int c = hand_count(pre, pt) + 1;
                int lim = hand_count(off_board, pt);
                pre = hand_set(pre, pt, c < lim ? c : lim);
            } else if (moves[i].captured_pt() != PT_NONE && moves[i].captured_pt() != KING) {
                pre = hand_sub_clamped(pre, unpromote_pt(moves[i].captured_pt()));
            }
            dh = hand_min(dh, pre);
        }
        return hand_max(dh, pos.hand[BLACK]);
    }

    NodeOutcome mid(Position& pos, uint32_t th_pn, uint32_t th_dn, int depth) {
        MidCtx cx{0, path_, stats_, aborted_, nullptr, nullptr, nullptr};
        return mid_impl<false>(pos, th_pn, th_dn, depth, cx);
    }

    // ------------------------------------------------------------------------
    // Independent Proof Verifier & PV Extractor (Never skips any legal evasion)
    // ------------------------------------------------------------------------
    static inline uint64_t full_state_key(uint64_t bhash, Hand bhand) {
        return bhash ^ (static_cast<uint64_t>(bhand) * 0x9E3779B97F4A7C15ULL);
    }
    static inline uint64_t full_state_key(const Position& pos) {
        return full_state_key(pos.board_hash, pos.hand[BLACK]);
    }

    VerifyResult verify_rec(Position& pos, int depth, int max_plies,
                            std::unordered_map<ExactVerifyKey, VerifyMemoEntry, ExactVerifyKeyHash>& memo,
                            std::unordered_map<ExactVerifyKey, int, ExactVerifyKeyHash>& fail_memo,
                            std::vector<ExactVerifyKey>& active,
                            uint64_t& out_blo, uint64_t& out_bhi) const {
        bool unstable = false;
        return verify_rec_impl(pos, depth, max_plies, memo, fail_memo, active, out_blo, out_bhi, unstable);
    }

    VerifyResult verify_rec_impl(Position& pos, int depth, int max_plies,
                                 std::unordered_map<ExactVerifyKey, VerifyMemoEntry, ExactVerifyKeyHash>& memo,
                                 std::unordered_map<ExactVerifyKey, int, ExactVerifyKeyHash>& fail_memo,
                                 std::vector<ExactVerifyKey>& active,
                                 uint64_t& out_blo, uint64_t& out_bhi,
                                 bool& out_unstable) const {
        out_unstable = false;
        if (depth > max_plies) return {false, 0, {}, 0};
        {
            AbortReason r = AbortReason::NONE;
            if (check_time_or_stop(r)) {
                out_unstable = true;
                return {false, 0, {}, 0};
            }
        }
        ExactVerifyKey ekey = make_verify_key(pos);
        for (const auto& a : active) {
            if (a == ekey) {
                out_unstable = true;
                return {false, 0, {}, 0};
            }
        }
        auto it = memo.find(ekey);
        if (it != memo.end()) {
            if (depth + it->second.plies > max_plies) return {false, 0, {}, 0};
            if (!bloom_may_intersect(it->second.bloom_lo, it->second.bloom_hi, active)) {
                out_blo = it->second.bloom_lo;
                out_bhi = it->second.bloom_hi;
                return {true, it->second.plies, it->second.pv, it->second.surplus_count};
            }
        }
        int rem = max_plies - depth;
        auto fit = fail_memo.find(ekey);
        if (fit != fail_memo.end() && fit->second >= rem) {
            return {false, 0, {}, 0};
        }

        active.push_back(ekey);

        if (pos.side == BLACK) {
            MoveList checks;
            pos.generate_checks(checks);
            if (checks.empty()) {
                active.pop_back();
                fail_memo[ekey] = std::max(fail_memo[ekey], rem);
                return {false, 0, {}, 0};
            }

            const int cur_hand_n = hand_total(pos.hand[BLACK]);
            bool best_ok = false;
            int best_plies = 0;
            int best_surplus = 999;
            Move best_move = Move::none();
            std::vector<Move> best_pv;
            uint64_t best_blo = 0, best_bhi = 0;
            bool any_unstable = false;

            auto lr = probe_proven_any(pos.board_hash, pos.hand[BLACK]);
            Move hinted = Move::none();
            if (lr.found && !lr.best_move.is_none()) {
                for (Move m : checks) {
                    if (m == lr.best_move) {
                        hinted = m;
                        pos.do_move(m);
                        uint64_t ch_blo = 0, ch_bhi = 0;
                        bool ch_unstable = false;
                        VerifyResult ch = verify_rec_impl(pos, depth + 1, max_plies, memo, fail_memo, active,
                                                          ch_blo, ch_bhi, ch_unstable);
                        pos.undo_move(m);
                        if (ch_unstable) any_unstable = true;
                        if (ch.ok) {
                            int plies = ch.plies + 1;
                            bloom_add(ch_blo, ch_bhi, ekey.hash_val);
                            std::vector<Move> cand_pv;
                            cand_pv.reserve(ch.pv.size() + 1);
                            cand_pv.push_back(m);
                            cand_pv.insert(cand_pv.end(), ch.pv.begin(), ch.pv.end());
                            best_ok = true;
                            best_plies = plies;
                            best_surplus = ch.surplus_count;
                            best_move = m;
                            best_pv = std::move(cand_pv);
                            best_blo = ch_blo;
                            best_bhi = ch_bhi;
                        }
                        break;
                    }
                }
            }
            for (Move m : checks) {
                if (m == hinted) continue;
                int child_max = max_plies;
                if (best_ok) {
                    int min_possible_r = std::max(0, cur_hand_n - (best_plies + 1) / 2);
                    if (best_surplus <= min_possible_r) {
                        child_max = std::min(max_plies, depth + best_plies - 2);
                    } else {
                        child_max = std::min(max_plies, depth + best_plies);
                    }
                    if (child_max < depth + 1) break;
                }
                uint64_t chash = pos.child_board_hash(m);
                Hand chand = pos.child_black_hand(m);
                auto clr = probe_proven_any(chash, chand);
                bool try_m = (clr.found && clr.status == ST_PROVEN);
                pos.do_move(m);
                if (!try_m) try_m = !pos.has_any_evasion(WHITE);
                if (try_m) {
                    uint64_t ch_blo = 0, ch_bhi = 0;
                    bool ch_unstable = false;
                    VerifyResult ch = verify_rec_impl(pos, depth + 1, child_max, memo, fail_memo, active,
                                                      ch_blo, ch_bhi, ch_unstable);
                    if (ch_unstable) any_unstable = true;
                    if (ch.ok) {
                        pos.undo_move(m);
                        int plies = ch.plies + 1;
                        if (!best_ok || plies < best_plies || (plies == best_plies && ch.surplus_count < best_surplus)) {
                            best_ok = true;
                            best_plies = plies;
                            best_surplus = ch.surplus_count;
                            best_move = m;
                            best_pv.clear();
                            best_pv.reserve(ch.pv.size() + 1);
                            best_pv.push_back(m);
                            best_pv.insert(best_pv.end(), ch.pv.begin(), ch.pv.end());
                            best_blo = ch_blo;
                            best_bhi = ch_bhi;
                            bloom_add(best_blo, best_bhi, ekey.hash_val);
                        }
                        int min_possible_r = std::max(0, cur_hand_n - (best_plies + 1) / 2);
                        if (!any_unstable && best_surplus <= min_possible_r) break;
                        continue;
                    }
                }
                pos.undo_move(m);
            }
            active.pop_back();
            if (best_ok) {
                if (!any_unstable) {
                    memo[ekey] = {best_plies, best_move, best_surplus, best_blo, best_bhi, best_pv};
                } else {
                    out_unstable = true;
                }
                out_blo = best_blo;
                out_bhi = best_bhi;
                return {true, best_plies, std::move(best_pv), best_surplus};
            }
            if (any_unstable) {
                out_unstable = true;
            } else {
                auto& fm = fail_memo[ekey];
                if (rem > fm) fm = rem;
            }
            return {false, 0, {}, 0};
        } else {
            if (!pos.in_check(WHITE)) {
                active.pop_back();
                return {false, 0, {}, 0};
            }
            MoveList evasions;
            pos.generate_evasions(evasions);
            if (evasions.empty()) {
                int leaf_surplus = hand_total(pos.hand[BLACK]);
                active.pop_back();
                uint64_t blo = 0, bhi = 0;
                bloom_add(blo, bhi, ekey.hash_val);
                memo[ekey] = {0, Move::none(), leaf_surplus, blo, bhi, {}};
                out_blo = blo;
                out_bhi = bhi;
                return {true, 0, {}, leaf_surplus};
            }

            int worst_plies = -1;
            int worst_surplus = -1;
            Move worst_move = Move::none();
            std::vector<Move> worst_pv;
            uint64_t acc_blo = 0, acc_bhi = 0;
            bloom_add(acc_blo, acc_bhi, ekey.hash_val);
            bool any_unstable = false;
            for (Move m : evasions) {
                pos.do_move(m);
                uint64_t ch_blo = 0, ch_bhi = 0;
                bool ch_unstable = false;
                VerifyResult ch = verify_rec_impl(pos, depth + 1, max_plies, memo, fail_memo, active,
                                                  ch_blo, ch_bhi, ch_unstable);
                pos.undo_move(m);
                if (ch_unstable) any_unstable = true;
                if (!ch.ok) {
                    active.pop_back();
                    if (any_unstable) {
                        out_unstable = true;
                    } else {
                        auto& fm = fail_memo[ekey];
                        if (rem > fm) fm = rem;
                    }
                    return {false, 0, {}, 0};
                }
                acc_blo |= ch_blo;
                acc_bhi |= ch_bhi;
                int cand_plies = ch.plies + 1;
                if (better_defence(cand_plies, ch.surplus_count, worst_plies, worst_surplus)) {
                    worst_plies = cand_plies;
                    worst_surplus = ch.surplus_count;
                    worst_move = m;
                    worst_pv.clear();
                    worst_pv.reserve(ch.pv.size() + 1);
                    worst_pv.push_back(m);
                    worst_pv.insert(worst_pv.end(), ch.pv.begin(), ch.pv.end());
                }
            }
            active.pop_back();
            if (!any_unstable) {
                memo[ekey] = {worst_plies, worst_move, worst_surplus, acc_blo, acc_bhi, worst_pv};
            } else {
                out_unstable = true;
            }
            out_blo = acc_blo;
            out_bhi = acc_bhi;
            return {true, worst_plies, std::move(worst_pv), worst_surplus};
        }
    }

    VerifyResult verify_mate_pv_or_tt(Position pos, const std::vector<Move>& pv, bool single_ply) const {
        if (single_ply && pv.size() == 1) {
            std::vector<Move> checks;
            pos.generate_checks(checks);
            bool legal = std::find(checks.begin(), checks.end(), pv[0]) != checks.end();
            if (!legal) return {false, 0, {}, 0};
            pos.do_move(pv[0]);
            bool mated = !pos.has_any_evasion(WHITE);
            int sur_r = hand_total(pos.hand[BLACK]);
            pos.undo_move(pv[0]);
            return {mated, 1, pv, sur_r};
        }
        return verify_from_tt(pos);
    }

    BoundedOutcome mid_bounded(Position& pos, uint32_t th_pn, uint32_t th_dn, int plies_left) {
        BoundedCtx cx{0, stats_, aborted_, nullptr, nullptr, nullptr};
        return mid_bounded_impl<false>(pos, th_pn, th_dn, plies_left, 0, cx);
    }

    BoundedOutcome solve_bounded_parallel(const Position& root_pos, int target_plies, int num_threads) {
        btt_thread_safe_ = true;
        struct SharedControl {
            alignas(128) std::atomic<bool> stop_flag{false};
            alignas(128) std::atomic<uint64_t> total_nodes{0};
            alignas(128) std::atomic<uint8_t> abort_reason{0};
        } ctrl;
        ctrl.total_nodes.store(stats_.nodes, std::memory_order_relaxed);
        struct alignas(128) AlignedStats {
            SolveStats s{};
        };
        std::mutex res_mtx;
        BoundedOutcome final_out{1, 1, Move::none()};
        bool solved = false;

        struct WorkerArg {
            DfPnSolver* self;
            const Position* root_pos;
            int target_plies;
            int tid;
            SolveStats* out_stats;
            std::mutex* res_mtx;
            BoundedOutcome* final_out;
            bool* solved;
            std::atomic<bool>* stop_flag;
            std::atomic<uint64_t>* total_nodes;
            std::atomic<uint8_t>* abort_reason;
        };

        auto worker_entry = [](void* raw) -> void* {
#if defined(__APPLE__)
            pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
            auto* a = static_cast<WorkerArg*>(raw);
            Position lpos = *(a->root_pos);
            SolveStats lst{};
            bool labort = false;
            BoundedOutcome out = a->self->mid_bounded_worker(
                lpos, INF_PN - 1, INF_PN - 1, a->target_plies, 0,
                a->tid, lst, labort, *(a->stop_flag), *(a->total_nodes), *(a->abort_reason));
            *(a->out_stats) = lst;
            if (out.pn == 0 || (out.dn == 0 && !labort)) {
                std::lock_guard<std::mutex> lk(*(a->res_mtx));
                if (!*(a->solved)) {
                    *(a->solved) = true;
                    *(a->final_out) = out;
                    a->stop_flag->store(true, std::memory_order_relaxed);
                }
            }
            return nullptr;
        };

        std::vector<AlignedStats> worker_stats(static_cast<size_t>(num_threads));
        std::vector<WorkerArg> args(static_cast<size_t>(num_threads));
        std::vector<pthread_t> pthreads(static_cast<size_t>(num_threads));
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 16u * 1024u * 1024u);
#if defined(__APPLE__)
        pthread_attr_set_qos_class_np(&attr, QOS_CLASS_USER_INTERACTIVE, 0);
#endif

        for (int t = 0; t < num_threads; ++t) {
            args[static_cast<size_t>(t)] = WorkerArg{
                this, &root_pos, target_plies, t, &worker_stats[static_cast<size_t>(t)].s,
                &res_mtx, &final_out, &solved, &ctrl.stop_flag, &ctrl.total_nodes, &ctrl.abort_reason
            };
            pthread_create(&pthreads[static_cast<size_t>(t)], &attr, worker_entry, &args[static_cast<size_t>(t)]);
        }
        pthread_attr_destroy(&attr);
        for (int t = 0; t < num_threads; ++t) {
            pthread_join(pthreads[static_cast<size_t>(t)], nullptr);
        }
        btt_thread_safe_ = false;

        for (const auto& ws : worker_stats) {
            stats_.nodes += ws.s.nodes;
            stats_.tt_hits += ws.s.tt_hits;
            stats_.mate1_hits += ws.s.mate1_hits;
            stats_.mudaai_skips += ws.s.mudaai_skips;
            stats_.staged_inter_nodes += ws.s.staged_inter_nodes;
            stats_.staged_inter_opened += ws.s.staged_inter_opened;
            stats_.staged_inter_total += ws.s.staged_inter_total;
        }
        if (!solved) {
            AbortReason sr = static_cast<AbortReason>(ctrl.abort_reason.load(std::memory_order_relaxed));
            if (sr != AbortReason::NONE) {
                record_abort(sr);
            } else if (ctrl.total_nodes.load(std::memory_order_relaxed) >= max_nodes_) {
                record_abort(AbortReason::NODE_LIMIT);
            } else {
                aborted_ = true;
            }
        }
        return final_out;
    }

    // Shared body of mid_bounded() (PAR=false) and mid_bounded_worker() (PAR=true); see mid_impl.
    template <bool PAR>
    BoundedOutcome mid_bounded_impl(Position& pos, uint32_t th_pn, uint32_t th_dn, int plies_left, int depth,
                                    BoundedCtx& cx) {
        const int tid = cx.tid;
        SolveStats& lst = cx.st;
        bool& labort = cx.abort;
        if (th_pn >= INF_PN - 1) th_pn = INF_PN;  // see mid_impl: INF_PN - 1 means "unbounded"
        if (th_dn >= INF_PN - 1) th_dn = INF_PN;
        if (labort || (PAR && cx.stop_flag->load(std::memory_order_relaxed))) {
            labort = true;
            return {1, 1, Move::none(), HAND_EMPTY};
        }
        lst.nodes++;
        if constexpr (!PAR) {
            if (lst.nodes >= max_nodes_) {
                record_abort(AbortReason::NODE_LIMIT);
                return {1, 1, Move::none(), HAND_EMPTY};
            }
            if ((lst.nodes & 4095u) == 0 || (external_stop_ && external_stop_->load(std::memory_order_relaxed))) {
                AbortReason r = AbortReason::NONE;
                if (check_time_or_stop(r)) {
                    record_abort(r);
                    return {1, 1, Move::none(), HAND_EMPTY};
                }
            }
        } else if ((lst.nodes & 1023u) == 0) {
            if (cx.total_nodes->fetch_add(1024, std::memory_order_relaxed) + 1024 >= max_nodes_) {
                par_abort(cx, AbortReason::NODE_LIMIT);
                return {1, 1, Move::none(), HAND_EMPTY};
            }
            if ((lst.nodes & 4095u) == 0 || (external_stop_ && external_stop_->load(std::memory_order_relaxed))) {
                AbortReason r = AbortReason::NONE;
                if (check_time_or_stop(r)) {
                    par_abort(cx, r);
                    return {1, 1, Move::none(), HAND_EMPTY};
                }
            }
        }

        const bool is_or = (pos.side == BLACK);
        if (plies_left <= 0) {
            if (is_or) return {INF_PN, 0, Move::none(), pos.hand[BLACK]};
            if (pos.has_any_evasion(WHITE)) return {INF_PN, 0, Move::none(), pos.hand[BLACK]};
            Hand ph = backprop_proof_and(pos, HAND_EMPTY, has_interpose_square(pos));
            return {0, INF_PN, Move::none(), ph};
        }

        const uint64_t bhash = pos.board_hash;
        const Hand bhand = pos.hand[BLACK];
        const uint16_t upl = static_cast<uint16_t>(plies_left);
        BoundedOutcome cached;
        if (btt_probe(bhash, bhand, upl, cached)) {
            if (cached.pn == 0 || cached.dn == 0 || cached.pn >= th_pn || cached.dn >= th_dn) {
                lst.tt_hits++;
                return cached;
            }
        }

        // Cross-layer pruning from read-only main df-pn TT: globally disproven => disproven for any bound
        auto main_lr = tt_.probe_dom(bhash, bhand);
        if (main_lr.found && main_lr.status == ST_DISPROVEN) {
            btt_store(bhash, main_lr.dom_hand, BTT_INF_PLIES, INF_PN, 0, Move::none(), ST_DISPROVEN);
            return {INF_PN, 0, Move::none(), main_lr.dom_hand};
        }

        MoveList moves;
        bool has_interpose_sq = false;
        if (is_or) {
            pos.generate_checks(moves);
            for (Move m : moves) {
                pos.do_move(m);
                bool mated = !pos.has_any_evasion(WHITE);
                Hand child_ph = HAND_EMPTY;
                if (mated) {
                    child_ph = backprop_proof_and(pos, HAND_EMPTY, has_interpose_square(pos));
                }
                pos.undo_move(m);
                if (mated) {
                    lst.mate1_hits++;
                    Hand ph = backprop_proof_or(pos, m, child_ph);
                    if (btt_store(bhash, ph, 1, 0, INF_PN, m, ST_PROVEN))
                        bproof_store(bhash, BLACK, ph, 1, m);
                    return {0, INF_PN, m, ph};
                }
            }
            if (plies_left <= 1) {
                Hand dh = moves.empty() ? backprop_disproof_leaf_or(pos) : bhand;
                btt_store(bhash, dh, moves.empty() ? BTT_INF_PLIES : 1, INF_PN, 0, Move::none(), ST_DISPROVEN);
                return {INF_PN, 0, Move::none(), dh};
            }
        } else {
            pos.generate_evasions(moves);
            has_interpose_sq = has_interpose_square(pos);
            if (moves.empty()) {
                Hand ph = backprop_proof_and(pos, HAND_EMPTY, has_interpose_sq);
                if (btt_store(bhash, ph, 0, 0, INF_PN, Move::none(), ST_PROVEN))
                    bproof_store(bhash, WHITE, ph, 0, Move::none());
                return {0, INF_PN, Move::none(), ph};
            }
        }

        if (moves.empty()) {
            Hand dh = backprop_disproof_leaf_or(pos);
            btt_store(bhash, dh, BTT_INF_PLIES, INF_PN, 0, Move::none(), ST_DISPROVEN);
            return {INF_PN, 0, Move::none(), dh};
        }

        if (moves.overflowed) {
            if constexpr (PAR) par_abort(cx, AbortReason::MOVELIST_OVERFLOW);
            else record_abort(AbortReason::MOVELIST_OVERFLOW);
            return {1, 1, Move::none(), HAND_EMPTY};
        }
        const size_t n = moves.inline_size();
        size_t awake = (!is_or && has_interpose_sq)
            ? partition_staged_evasions(pos, moves, staged_interpositions_, lst)
            : n;
        if (awake > n) __builtin_unreachable();  // partition never grows the list
        size_t rem_unproven = n - awake;

        uint32_t c_pn[MoveList::CAP];
        uint32_t c_dn[MoveList::CAP];
        Hand c_ph[MoveList::CAP];
        Hand c_dh[MoveList::CAP];
        uint8_t c_skipped[MoveList::CAP] = {};
        const uint16_t child_pl = static_cast<uint16_t>(plies_left - 1);

        uint64_t c_hash[MoveList::CAP];
        Hand c_hand[MoveList::CAP];
        auto init_child = [&](size_t i, bool prehashed) {
            if (!prehashed) {
                c_hash[i] = pos.child_board_hash(moves[i]);
                c_hand[i] = pos.child_black_hand(moves[i]);
            }
            c_ph[i] = HAND_EMPTY;
            c_dh[i] = c_hand[i];
            BoundedOutcome co;
            if (btt_probe(c_hash[i], c_hand[i], child_pl, co)) {
                c_pn[i] = co.pn;
                c_dn[i] = co.dn;
                if (co.pn == 0) c_ph[i] = co.dom_hand;
                if (co.dn == 0) c_dh[i] = co.dom_hand;
            } else {
                auto lr = tt_.probe_dom(c_hash[i], c_hand[i]);
                if (lr.found && lr.status == ST_DISPROVEN) {
                    c_pn[i] = INF_PN;
                    c_dn[i] = 0;
                    c_dh[i] = lr.dom_hand;
                } else {
                    auto init = initial_pndn(pos, moves[i]);
                    if (is_or && main_lr.found && main_lr.best_move == moves[i]) {
                        c_pn[i] = 1;
                        c_dn[i] = init.second;
                    } else {
                        c_pn[i] = init.first;
                        c_dn[i] = init.second;
                    }
                }
            }
        };
        for (size_t i = 0; i < awake; ++i) {
            c_hash[i] = pos.child_board_hash(moves[i]);
            c_hand[i] = pos.child_black_hand(moves[i]);
            __builtin_prefetch(&bdom_[c_hash[i] & BDOM_MASK], 0, 1);
            __builtin_prefetch(&btt_[bwork_idx(c_hash[i], c_hand[i], child_pl)], 0, 1);
            tt_.prefetch(c_hash[i]);
        }
        for (size_t i = 0; i < awake; ++i) {
            init_child(i, true);
        }

        const bool single_king = (pos.king_sq[BLACK] == SQ_NONE);
        if (!is_or && has_interpose_sq && single_king && child_pl >= 1) {
            const Square wksq = pos.king_sq[WHITE];
            const int wkx = sq_x(wksq), wky = sq_y(wksq);
            for (size_t i = 0; i < awake; ++i) {
                if (c_pn[i] == 0 || !moves[i].is_drop()) continue;
                Square sq = moves[i].to();
                if (std::max(std::abs(sq_x(sq) - wkx), std::abs(sq_y(sq) - wky)) != 1) continue;
                Move win = find_instant_mudaai_cap(pos, moves[i]);
                if (!win.is_none()) {
                    for (size_t j = 0; j < n; ++j) {
                        if (j < awake) {
                            if (c_pn[j] == 0) continue;
                        } else {
                            if (c_skipped[j]) continue;
                        }
                        if (!moves[j].is_drop() || moves[j].to() != sq) continue;
                        uint64_t j_hash = (j < awake) ? c_hash[j] : pos.child_board_hash(moves[j]);
                        c_pn[j] = 0;
                        c_dn[j] = INF_PN;
                        c_ph[j] = HAND_EMPTY;
                        if (j >= awake) {
                            c_hash[j] = j_hash;
                            c_skipped[j] = 1;
                            --rem_unproven;
                        }
                        lst.mudaai_skips++;
                        Move adapted_cap = Move::make_move(
                            win.from(), win.to(), win.moved_pt(), moves[j].drop_pt(), win.is_promo());
                        if (btt_store(j_hash, HAND_EMPTY, 1, 0, INF_PN, adapted_cap, ST_PROVEN))
                            bproof_store(j_hash, BLACK, HAND_EMPTY, 1, adapted_cap);
                    }
                }
                break;
            }
        }
        Move best_move = moves[0];
        static constexpr uint32_t HYST_SHIFT[4] = {3, 2, 1, 4};
        const uint32_t hshift = opt_hysteresis_ ? HYST_SHIFT[tid & 3] : 31u;
        uint32_t iter = 0;

        while (!labort && !(PAR && cx.stop_flag->load(std::memory_order_relaxed))) {
            // Periodic cooperative BTT refresh (lock-free seqlock probe); workers only
            if (PAR && (++iter & 7u) == 0) {
                BoundedOutcome self_co;
                if (btt_probe(bhash, bhand, upl, self_co)) {
                    if (self_co.pn == 0 || self_co.dn == 0) {
                        lst.tt_hits++;
                        return self_co;
                    }
                }
                for (size_t i = 0; i < awake; ++i) {
                    if (c_pn[i] == 0 || c_dn[i] == 0) continue;
                    BoundedOutcome co;
                    if (btt_probe(c_hash[i], c_hand[i], child_pl, co)) {
                        c_pn[i] = co.pn;
                        c_dn[i] = co.dn;
                        if (co.pn == 0) { c_ph[i] = co.dom_hand; lst.tt_hits++; }
                        else if (co.dn == 0) { c_dh[i] = co.dom_hand; lst.tt_hits++; }
                    }
                }
            }

            uint32_t cur_pn = 0, cur_dn = 0;
            size_t best_idx = 0;
            [[maybe_unused]] size_t second_idx = 0;
            uint32_t min1 = INF_PN, min2 = INF_PN;

            if (is_or) {
                auto sc = scan_min2_and_sum(c_pn, c_dn, n);
                min1 = sc.min1; min2 = sc.min2; best_idx = sc.best_idx; second_idx = sc.second_idx;
                cur_pn = min1; cur_dn = sc.sum;
            } else {
                auto sc = scan_min2_and_sum(c_dn, c_pn, awake);
                uint32_t defer_pen = (rem_unproven > 0) ? static_cast<uint32_t>((rem_unproven + 7) / 8) : 0;
                min1 = sc.min1; min2 = sc.min2; best_idx = sc.best_idx; second_idx = sc.second_idx;
                cur_dn = (rem_unproven > 0 && min1 >= INF_PN) ? 1u : min1;
                cur_pn = sat_add(sc.sum, defer_pen);
            }
            // A sum that saturates at INF_PN is still a finite, unproven number: INF_PN is reserved for
            // a real (dis)proof (the other number is 0). Without this clamp a root whose pn/dn sum
            // overflows (seen with 4 threads sharing the TT) exits the loop as "unsolved, no abort
            // reason" and callers report UNKNOWN/reason=none although the budget is not spent.
            if (cur_pn >= INF_PN && cur_dn != 0) cur_pn = INF_PN - 1;
            if (cur_dn >= INF_PN && cur_pn != 0) cur_dn = INF_PN - 1;

            best_move = moves[best_idx];

            if (cur_pn == 0) {
                Move wm = is_or ? best_move : Move::none();
                Hand ph = HAND_EMPTY;
                if (is_or) {
                    ph = backprop_proof_or(pos, moves[best_idx], c_ph[best_idx]);
                } else {
                    Hand merged = HAND_EMPTY;
                    for (size_t i = 0; i < n; ++i) merged = hand_max(merged, c_ph[i]);
                    ph = backprop_proof_and(pos, merged, has_interpose_sq);
                }
                if (btt_store(bhash, ph, upl, 0, INF_PN, wm, ST_PROVEN))
                    bproof_store(bhash, pos.side, ph, upl, wm);
                return {0, INF_PN, wm, ph};
            }
            if (cur_dn == 0) {
                Hand dh = is_or ? backprop_disproof_or(pos, moves, c_dh, n)
                                : backprop_disproof_and(pos, moves[best_idx], c_dh[best_idx]);
                btt_store(bhash, dh, upl, INF_PN, 0, Move::none(), ST_DISPROVEN);
                return {INF_PN, 0, Move::none(), dh};
            }
            if (cur_pn >= th_pn || cur_dn >= th_dn) {
                btt_store(bhash, bhand, upl, cur_pn, cur_dn, best_move, ST_WORKING);
                return {cur_pn, cur_dn, best_move, bhand};
            }

            if (!is_or && rem_unproven > 0 && (c_pn[best_idx] == 0 || c_dn[best_idx] >= INF_PN)) {
                while (awake < n && c_skipped[awake]) ++awake;
                if (awake < n) {
                    init_child(awake, false);
                    ++awake;
                    --rem_unproven;
                    lst.staged_inter_opened++;
                    continue;
                }
            }

            // Bounded shallow-depth portfolio diversification for non-zero workers
            size_t pick = best_idx;
            if (PAR && opt_portfolio_ && tid > 0 && depth <= 6 && awake > 1 && min2 < INF_PN) {
                const uint32_t bound = sat_add(min1, std::max<uint32_t>(4u, min1));
                if (tid >= 2 && awake > 2 && ((iter + static_cast<uint32_t>(depth * 5 + tid)) % 7u == 0)) {
                    const uint32_t* arr = is_or ? c_pn : c_dn;
                    uint32_t min3 = INF_PN;
                    size_t third_idx = best_idx;
                    for (size_t i = 0; i < awake; ++i) {
                        if (i == best_idx || i == second_idx) continue;
                        if (arr[i] < min3) { min3 = arr[i]; third_idx = i; }
                    }
                    if (min3 < INF_PN && min3 <= bound) pick = third_idx;
                } else if (min2 <= bound &&
                           ((iter + static_cast<uint32_t>(depth * 3 + tid)) % static_cast<uint32_t>(3 + (tid & 3)) == 0)) {
                    pick = second_idx;
                }
            }

            uint32_t next_th = (min2 >= INF_PN) ? INF_PN : sat_add(min2, std::max<uint32_t>(1u, min2 >> hshift));
            uint32_t child_th_pn, child_th_dn;
            if (is_or) {
                child_th_pn = std::min(th_pn, (pick == best_idx) ? next_th : sat_add(c_pn[pick], std::max<uint32_t>(1u, c_pn[pick] >> 2)));
                child_th_dn = (th_dn >= INF_PN) ? INF_PN : sat_add(th_dn - cur_dn, c_dn[pick]);
            } else {
                child_th_pn = (th_pn >= INF_PN) ? INF_PN : sat_add(th_pn - cur_pn, c_pn[pick]);
                child_th_dn = std::min(th_dn, (pick == best_idx) ? next_th : sat_add(c_dn[pick], std::max<uint32_t>(1u, c_dn[pick] >> 2)));
            }

            pos.do_move(moves[pick]);
            BoundedOutcome ch = mid_bounded_impl<PAR>(pos, child_th_pn, child_th_dn, plies_left - 1, depth + 1, cx);
            pos.undo_move(moves[pick]);

            c_pn[pick] = ch.pn;
            c_dn[pick] = ch.dn;
            if (ch.pn == 0) c_ph[pick] = ch.dom_hand;
            if (ch.dn == 0) c_dh[pick] = ch.dom_hand;

            // Sound 2-ply Muda-ai dominance skipping at WHITE drop-interposition nodes
            if (!is_or && single_king && ch.pn == 0 && moves[pick].is_drop() &&
                !ch.best_move.is_none() && !ch.best_move.is_drop() &&
                ch.best_move.to() == moves[pick].to() && plies_left >= 2) {
                Square drop_sq = moves[pick].to();
                pos.do_move(moves[pick]);
                pos.do_move(ch.best_move);
                bool immediate_mate = !pos.has_any_evasion(WHITE) && !has_interpose_square(pos);
                bool dom_proven = immediate_mate;
                Hand dom_ph = HAND_EMPTY;
                if (!dom_proven && plies_left >= 3) {
                    BoundedOutcome after_co;
                    if (btt_probe(pos.board_hash, bhand, static_cast<uint16_t>(plies_left - 2), after_co) &&
                        after_co.pn == 0) {
                        dom_proven = true;
                        dom_ph = after_co.dom_hand;
                    }
                }
                pos.undo_move(ch.best_move);
                pos.undo_move(moves[pick]);
                if (dom_proven) {
                    for (size_t j = 0; j < n; ++j) {
                        if (j < awake) {
                            if (j == pick || c_pn[j] == 0) continue;
                        } else {
                            if (c_skipped[j]) continue;
                        }
                        if (moves[j].is_drop() && moves[j].to() == drop_sq) {
                            uint64_t j_hash = (j < awake) ? c_hash[j] : pos.child_board_hash(moves[j]);
                            c_pn[j] = 0;
                            c_dn[j] = INF_PN;
                            c_ph[j] = dom_ph;
                            if (j >= awake) {
                                c_hash[j] = j_hash;
                                c_skipped[j] = 1;
                                --rem_unproven;
                            }
                            lst.mudaai_skips++;
                            Move adapted_cap = Move::make_move(
                                ch.best_move.from(), ch.best_move.to(),
                                ch.best_move.moved_pt(), moves[j].drop_pt(),
                                ch.best_move.is_promo());
                            if (btt_store(j_hash, dom_ph, child_pl, 0, INF_PN, adapted_cap, ST_PROVEN))
                                bproof_store(j_hash, BLACK, dom_ph, child_pl, adapted_cap);
                        }
                    }
                }
            }
        }
        return {1, 1, Move::none(), HAND_EMPTY};
    }

    BoundedOutcome mid_bounded_worker(Position& pos, uint32_t th_pn, uint32_t th_dn, int plies_left, int depth,
                                      int tid, SolveStats& lst, bool& labort,
                                      std::atomic<bool>& stop_flag, std::atomic<uint64_t>& total_nodes,
                                      std::atomic<uint8_t>& shared_abort_reason) {
        BoundedCtx cx{tid, lst, labort, &stop_flag, &total_nodes, &shared_abort_reason};
        return mid_bounded_impl<true>(pos, th_pn, th_dn, plies_left, depth, cx);
    }

    VerifyResult verify_from_bounded_tt(Position pos, int max_plies,
                                        size_t deep_tiebreak_nodes = 1500,
                                        bool allow_surplus_tiebreak = true) {
        std::unordered_map<BoundedVerifyKey, BoundedMemoEntry, BoundedVerifyKeyHash> memo;
        std::vector<ExactVerifyKey> active;
        uint64_t root_blo = 0, root_bhi = 0;
        return verify_bounded_rec(pos, max_plies, memo, active, root_blo, root_bhi,
                                  deep_tiebreak_nodes, false, allow_surplus_tiebreak);
    }

    VerifyResult verify_bounded_rec(Position& pos, int plies_left,
                                    std::unordered_map<BoundedVerifyKey, BoundedMemoEntry, BoundedVerifyKeyHash>& memo,
                                    std::vector<ExactVerifyKey>& active,
                                    uint64_t& out_blo, uint64_t& out_bhi,
                                    size_t& deep_tiebreak_nodes,
                                    bool in_deep_tiebreak,
                                    bool allow_surplus_tiebreak) {
        bool unstable = false;
        return verify_bounded_rec_impl(pos, plies_left, memo, active, out_blo, out_bhi,
                                       deep_tiebreak_nodes, in_deep_tiebreak, allow_surplus_tiebreak,
                                       unstable);
    }

    VerifyResult verify_bounded_rec_impl(Position& pos, int plies_left,
                                         std::unordered_map<BoundedVerifyKey, BoundedMemoEntry, BoundedVerifyKeyHash>& memo,
                                         std::vector<ExactVerifyKey>& active,
                                         uint64_t& out_blo, uint64_t& out_bhi,
                                         size_t& deep_tiebreak_nodes,
                                         bool in_deep_tiebreak,
                                         bool allow_surplus_tiebreak,
                                         bool& out_unstable) {
        out_unstable = false;
        if (plies_left < 0) return {false, 0, {}, 0};
        {
            AbortReason r = AbortReason::NONE;
            if (check_time_or_stop(r)) {
                record_abort(r);
                out_unstable = true;
                return {false, 0, {}, 0};
            }
        }
        if (in_deep_tiebreak) {
            if (deep_tiebreak_nodes == 0) {
                out_unstable = true;
                return {false, 0, {}, 0};
            }
            --deep_tiebreak_nodes;
        }
        ExactVerifyKey ekey = make_verify_key(pos);
        for (const auto& a : active) {
            if (a == ekey) {
                out_unstable = true;
                return {false, 0, {}, 0};
            }
        }
        BoundedVerifyKey mkey{ekey, plies_left};
        auto it = memo.find(mkey);
        if (it != memo.end()) {
            if (!it->second.res.ok) return it->second.res;
            if (!bloom_may_intersect(it->second.bloom_lo, it->second.bloom_hi, active)) {
                out_blo = it->second.bloom_lo;
                out_bhi = it->second.bloom_hi;
                return it->second.res;
            }
        }

        active.push_back(ekey);

        if (pos.side == BLACK) {
            if (plies_left <= 0) { active.pop_back(); return {false, 0, {}, 0}; }
            MoveList checks;
            pos.generate_checks(checks);
            // Check all mate-in-1 moves first, minimizing remaining hand piece count r
            Move best_m1 = Move::none();
            int best_m1_r = 999;
            for (Move m : checks) {
                pos.do_move(m);
                bool mated = !pos.has_any_evasion(WHITE);
                int sur_r = hand_total(pos.hand[BLACK]);
                pos.undo_move(m);
                if (mated && sur_r < best_m1_r) {
                    best_m1 = m;
                    best_m1_r = sur_r;
                    if (best_m1_r == 0) break;
                }
            }
            if (!best_m1.is_none()) {
                VerifyResult r{true, 1, {best_m1}, best_m1_r};
                uint64_t blo = 0, bhi = 0;
                bloom_add(blo, bhi, ekey.hash_val);
                memo[mkey] = {r, blo, bhi};
                out_blo = blo;
                out_bhi = bhi;
                active.pop_back();
                return r;
            }
            if (plies_left == 1) { active.pop_back(); return {false, 0, {}, 0}; }

            BoundedOutcome co;
            bool has_co = bproof_probe(pos.board_hash, BLACK, pos.hand[BLACK], static_cast<uint16_t>(plies_left), co);
            if (!has_co || co.best_move.is_none()) {
                has_co = btt_probe(pos.board_hash, pos.hand[BLACK], static_cast<uint16_t>(plies_left), co) && co.pn == 0;
            }
            bool has_best = has_co && !co.best_move.is_none();
            if (has_best) {
                for (size_t i = 1; i < checks.size(); ++i) {
                    if (checks[i] == co.best_move) {
                        std::swap(checks[0], checks[i]);
                        break;
                    }
                }
            }
            const int cur_hand_n = hand_total(pos.hand[BLACK]);
            VerifyResult best{false, 0, {}, 999};
            uint64_t best_blo = 0, best_bhi = 0;
            bool any_unstable = false;
            for (size_t idx = 0; idx < checks.size(); ++idx) {
                if (best.ok && !allow_surplus_tiebreak) break;
                int child_limit = plies_left - 1;
                int min_possible_r = 0;
                if (best.ok) {
                    min_possible_r = std::max(0, cur_hand_n - (best.plies + 1) / 2);
                    if (best.surplus_count <= min_possible_r) {
                        child_limit = std::min(child_limit, best.plies - 3);
                    } else {
                        child_limit = std::min(child_limit, best.plies - 1);
                    }
                    if (child_limit < 0) break;
                }
                Move m = checks[idx];
                bool is_best = (idx == 0 && has_best && m == co.best_move);
                pos.do_move(m);
                BoundedOutcome cco;
                bool hinted = is_best ||
                              bproof_probe(pos.board_hash, WHITE, pos.hand[BLACK], static_cast<uint16_t>(child_limit), cco) ||
                              (btt_probe(pos.board_hash, pos.hand[BLACK], static_cast<uint16_t>(child_limit), cco) && cco.pn == 0);
                bool try_surplus_tiebreak = false;
                bool child_deep_tb = in_deep_tiebreak;
                bool allow_hinted = hinted;
                if (best.ok && hinted && child_limit > 8) {
                    if (deep_tiebreak_nodes > 0) {
                        child_deep_tb = true;
                    } else {
                        allow_hinted = false;
                        any_unstable = true;
                    }
                }
                if (allow_surplus_tiebreak && best.ok && best.surplus_count > min_possible_r) {
                    if (child_limit <= 8) {
                        if (deep_tiebreak_nodes > 0) {
                            try_surplus_tiebreak = true;
                            child_deep_tb = true;
                        } else {
                            any_unstable = true;
                        }
                    } else if (!hinted && child_limit <= 12) {
                        if (deep_tiebreak_nodes > 0) {
                            try_surplus_tiebreak = true;
                            child_deep_tb = true;
                        } else {
                            any_unstable = true;
                        }
                    }
                }
                if (allow_hinted || (!best.ok && (checks.size() <= 4 || child_limit <= 10)) || try_surplus_tiebreak) {
                    uint64_t ch_blo = 0, ch_bhi = 0;
                    bool ch_unstable = false;
                    auto sub = verify_bounded_rec_impl(pos, child_limit, memo, active, ch_blo, ch_bhi,
                                                       deep_tiebreak_nodes, child_deep_tb,
                                                       allow_surplus_tiebreak, ch_unstable);
                    if (ch_unstable) any_unstable = true;
                    if (sub.ok && sub.plies + 1 <= plies_left) {
                        int cp = sub.plies + 1;
                        if (!best.ok || cp < best.plies || (cp == best.plies && sub.surplus_count < best.surplus_count)) {
                            best.ok = true;
                            best.plies = cp;
                            best.surplus_count = sub.surplus_count;
                            best.pv.clear();
                            best.pv.push_back(m);
                            best.pv.insert(best.pv.end(), sub.pv.begin(), sub.pv.end());
                            best_blo = ch_blo;
                            best_bhi = ch_bhi;
                            bloom_add(best_blo, best_bhi, ekey.hash_val);
                            int new_min_r = std::max(0, cur_hand_n - (best.plies + 1) / 2);
                            if (!any_unstable && best.plies <= 3 && best.surplus_count <= new_min_r) {
                                pos.undo_move(m);
                                break;
                            }
                        }
                    }
                }
                pos.undo_move(m);
            }
            active.pop_back();
            if (best.ok) {
                if (any_unstable) {
                    out_unstable = true;
                } else {
                    memo[mkey] = {best, best_blo, best_bhi};
                }
                out_blo = best_blo;
                out_bhi = best_bhi;
                return best;
            }
            VerifyResult fail{false, 0, {}, 0};
            if (any_unstable) {
                out_unstable = true;
            } else {
                memo[mkey] = {fail, 0, 0};
            }
            return fail;
        } else {
            MoveList evasions;
            pos.generate_evasions(evasions);
            if (evasions.empty()) {
                int leaf_surplus = hand_total(pos.hand[BLACK]);
                VerifyResult r{true, 0, {}, leaf_surplus};
                uint64_t blo = 0, bhi = 0;
                bloom_add(blo, bhi, ekey.hash_val);
                memo[mkey] = {r, blo, bhi};
                out_blo = blo;
                out_bhi = bhi;
                active.pop_back();
                return r;
            }
            if (plies_left <= 0) { active.pop_back(); return {false, 0, {}, 0}; }
            int worst = -1;
            int worst_surplus = -1;
            std::vector<Move> worst_pv;
            uint64_t acc_blo = 0, acc_bhi = 0;
            bloom_add(acc_blo, acc_bhi, ekey.hash_val);
            bool any_unstable = false;
            for (Move m : evasions) {
                pos.do_move(m);
                uint64_t ch_blo = 0, ch_bhi = 0;
                bool ch_unstable = false;
                auto sub = verify_bounded_rec_impl(pos, plies_left - 1, memo, active, ch_blo, ch_bhi,
                                                   deep_tiebreak_nodes, in_deep_tiebreak,
                                                   allow_surplus_tiebreak, ch_unstable);
                pos.undo_move(m);
                if (ch_unstable) any_unstable = true;
                if (!sub.ok || sub.plies + 1 > plies_left) {
                    active.pop_back();
                    VerifyResult fail{false, 0, {}, 0};
                    if (any_unstable) {
                        out_unstable = true;
                    } else {
                        memo[mkey] = {fail, 0, 0};
                    }
                    return fail;
                }
                acc_blo |= ch_blo;
                acc_bhi |= ch_bhi;
                int cand = sub.plies + 1;
                if (better_defence(cand, sub.surplus_count, worst, worst_surplus)) {
                    worst = cand;
                    worst_surplus = sub.surplus_count;
                    worst_pv.clear();
                    worst_pv.push_back(m);
                    worst_pv.insert(worst_pv.end(), sub.pv.begin(), sub.pv.end());
                }
            }
            active.pop_back();
            VerifyResult r{true, worst, std::move(worst_pv), worst_surplus};
            if (any_unstable) {
                out_unstable = true;
            } else {
                memo[mkey] = {r, acc_blo, acc_bhi};
            }
            out_blo = acc_blo;
            out_bhi = acc_bhi;
            return r;
        }
    }

    struct BoundedSakuiNode {
        bool ok = false;
        int plies = 0;
        int min_surplus = 999;
        bool budget_exhausted = false;
        std::vector<SakuiCandidate> cands;
    };

    enum class PartnerProbeStatus { PROVED, DISPROVED, ABORTED };

    // WP-5-1C: Strict 3-way classification of df-pn probe outcomes.
    // Undecided returns (pn != 0 && dn != 0) MUST be treated as ABORTED, never DISPROVED.
    static inline PartnerProbeStatus classify_probe_outcome(bool aborted, uint32_t pn, uint32_t dn) {
        if (aborted) return PartnerProbeStatus::ABORTED;
        if (pn == 0) return PartnerProbeStatus::PROVED;
        if (dn == 0) return PartnerProbeStatus::DISPROVED;
        return PartnerProbeStatus::ABORTED;
    }

    // WP-5-1B/1C: Independently verify an alternative OR-node position within
    // `plies_left` using a local stats counter and tight node budget so main search stats
    // and abort state are never mutated. Never reuses another move's proof.
    // Explicitly distinguishes PROVED (pn==0), DISPROVED (dn==0), and ABORTED (budget/undecided).
    PartnerProbeStatus probe_bounded_partner(Position& pos, int plies_left, uint64_t per_probe_cap,
                                             uint64_t& probe_budget, uint64_t& probe_nodes_used) {
        BoundedOutcome cco;
        if (bproof_probe(pos.board_hash, WHITE, pos.hand[BLACK], static_cast<uint16_t>(plies_left), cco) ||
            (btt_probe(pos.board_hash, pos.hand[BLACK], static_cast<uint16_t>(plies_left), cco) && cco.pn == 0) ||
            tt_.probe_proven(pos.board_hash, pos.hand[BLACK]).found) {
            return PartnerProbeStatus::PROVED;
        }
        if (probe_budget == 0) {
            return PartnerProbeStatus::ABORTED;
        }
        const uint64_t cap = std::min(probe_budget, per_probe_cap);
        const uint64_t saved_max_nodes = max_nodes_;
        const bool saved_aborted = aborted_;
        const AbortReason saved_abort_reason = abort_reason_;
        SolveStats local_st{};
        max_nodes_ = cap;
        aborted_ = false;
        abort_reason_ = AbortReason::NONE;
        BoundedCtx cx{0, local_st, aborted_, nullptr, nullptr, nullptr};
        BoundedOutcome bo = mid_bounded_impl<false>(pos, INF_PN - 1, INF_PN - 1, plies_left, 0, cx);
        const bool was_aborted = aborted_;
        probe_nodes_used += local_st.nodes;
        if (local_st.nodes >= probe_budget) probe_budget = 0;
        else probe_budget -= local_st.nodes;
        max_nodes_ = saved_max_nodes;
        aborted_ = saved_aborted;
        abort_reason_ = saved_abort_reason;
        return classify_probe_outcome(was_aborted, bo.pn, bo.dn);
    }

    BoundedSakuiNode enumerate_sakui_bounded_rec(Position& pos, int plies_left, size_t max_cands,
                                                 bool& truncated, size_t& budget,
                                                 uint64_t& probe_budget,
                                                 uint64_t& same_to_probe_budget,
                                                 uint64_t& probe_nodes_used,
                                                 std::unordered_map<uint64_t, BoundedSakuiNode>& memo,
                                                 size_t* same_to_rec_budget = nullptr,
                                                 bool enable_1c = true) {
        if (plies_left < 0) return {};
        if (budget == 0) {
            truncated = true;
            BoundedSakuiNode exhausted;
            exhausted.budget_exhausted = true;
            return exhausted;
        }
        --budget;
        uint64_t mkey = bounded_key(pos) ^ (static_cast<uint64_t>(plies_left) * 0x94D049BB133111EBULL);
        auto mit = memo.find(mkey);
        if (mit != memo.end()) return mit->second;

        if (pos.side == BLACK) {
            if (plies_left <= 0) return {};
            MoveList checks;
            pos.generate_checks(checks);
            // WP-5-1A: Enumerate all immediate mate-in-1 checks at the final OR ply,
            // preserving move order within equal surplus_count so top-1 matches prior best_m1.
            std::vector<SakuiCandidate> m1_cands;
            for (Move m : checks) {
                pos.do_move(m);
                bool mated = !pos.has_any_evasion(WHITE);
                int sur_r = hand_total(pos.hand[BLACK]);
                pos.undo_move(m);
                if (mated) {
                    m1_cands.push_back({{m}, 1, sur_r});
                }
            }
            if (!m1_cands.empty()) {
                std::stable_sort(m1_cands.begin(), m1_cands.end(),
                                 [](const SakuiCandidate& a, const SakuiCandidate& b) {
                                     return a.surplus_count < b.surplus_count;
                                 });
                bool local_trunc = false;
                if (m1_cands.size() > max_cands) {
                    m1_cands.resize(max_cands);
                    local_trunc = true;
                    truncated = true;
                }
                int min_r = m1_cands.front().surplus_count;
                BoundedSakuiNode r{true, 1, min_r, false, std::move(m1_cands)};
                if (!local_trunc && memo.size() < 65536) memo[mkey] = r;
                return r;
            }
            if (plies_left == 1) return {};

            Move hinted = Move::none();
            BoundedOutcome co;
            if (bproof_probe(pos.board_hash, BLACK, pos.hand[BLACK], static_cast<uint16_t>(plies_left), co) && !co.best_move.is_none()) {
                hinted = co.best_move;
            } else if (btt_probe(pos.board_hash, pos.hand[BLACK], static_cast<uint16_t>(plies_left), co) && co.pn == 0 && !co.best_move.is_none()) {
                hinted = co.best_move;
            } else {
                auto lr = tt_.probe_proven(pos.board_hash, pos.hand[BLACK]);
                if (lr.found && !lr.best_move.is_none()) hinted = lr.best_move;
            }
            if (!hinted.is_none()) {
                for (size_t i = 1; i < checks.size(); ++i) {
                    if (checks[i] == hinted) { std::swap(checks[0], checks[i]); break; }
                }
            }
            bool any_budget_exhausted = false;
            for (Move m : checks) {
                if (budget == 0) {
                    any_budget_exhausted = true;
                    truncated = true;
                    break;
                }
                pos.do_move(m);
                BoundedOutcome cco;
                bool proved = (m == hinted) ||
                              bproof_probe(pos.board_hash, WHITE, pos.hand[BLACK], static_cast<uint16_t>(plies_left - 1), cco) ||
                              (btt_probe(pos.board_hash, pos.hand[BLACK], static_cast<uint16_t>(plies_left - 1), cco) && cco.pn == 0) ||
                              tt_.probe_proven(pos.board_hash, pos.hand[BLACK]).found;
                if (!proved) { pos.undo_move(m); continue; }
                bool sub_trunc = false;
                auto sub = enumerate_sakui_bounded_rec(
                    pos, plies_left - 1, max_cands, sub_trunc, budget, probe_budget,
                    same_to_probe_budget, probe_nodes_used, memo, same_to_rec_budget, enable_1c);
                pos.undo_move(m);
                if (sub.budget_exhausted) {
                    any_budget_exhausted = true;
                    truncated = true;
                }
                if (sub.ok && sub.plies + 1 <= plies_left) {
                    bool local_trunc = sub_trunc || any_budget_exhausted;
                    if (local_trunc) truncated = true;
                    BoundedSakuiNode r;
                    r.ok = true;
                    r.plies = sub.plies + 1;
                    r.min_surplus = sub.min_surplus;
                    r.budget_exhausted = any_budget_exhausted;
                    r.cands.reserve(sub.cands.size());
                    for (const auto& sc : sub.cands) {
                        SakuiCandidate nc;
                        nc.plies = sc.plies + 1;
                        nc.surplus_count = sc.surplus_count;
                        nc.enum_tier = sc.enum_tier;
                        nc.pv.reserve(sc.pv.size() + 1);
                        nc.pv.push_back(m);
                        nc.pv.insert(nc.pv.end(), sc.pv.begin(), sc.pv.end());
                        r.cands.push_back(std::move(nc));
                    }
                    // Priority order: (1) primary m (done), (2) WP-5-1B promo partner, (3) WP-5-1C same-to checks.
                    struct AltSpec { Move mv; bool is_promo; };
                    std::vector<AltSpec> alts;
                    Move promo_partner = Move::none();
                    if (!m.is_drop()) {
                        for (Move cm : checks) {
                            if (m.is_promo_partner(cm)) {
                                promo_partner = cm;
                                alts.push_back({cm, true});
                                break;
                            }
                        }
                    }
                    if (enable_1c) {
                        for (Move cm : checks) {
                            if (cm == m || cm == promo_partner) continue;
                            if (cm.to() == m.to()) alts.push_back({cm, false});
                        }
                    }
                    for (const AltSpec& as : alts) {
                        if (!as.is_promo && r.cands.size() >= max_cands &&
                            r.cands.back().surplus_count == 0 && r.cands.back().enum_tier == 0) {
                            local_trunc = true;
                            truncated = true;
                            continue;
                        }
                        size_t& active_rec_budget = (!as.is_promo && same_to_rec_budget) ? *same_to_rec_budget : budget;
                        if (active_rec_budget == 0) {
                            local_trunc = true;
                            truncated = true;
                            continue;
                        }
                        pos.do_move(as.mv);
                        if (pos.has_any_evasion(WHITE)) {
                            uint64_t& active_budget = as.is_promo ? probe_budget : same_to_probe_budget;
                            const uint64_t per_cap = as.is_promo ? 20000ULL : 4000ULL;
                            PartnerProbeStatus pst = probe_bounded_partner(
                                pos, sub.plies, per_cap, active_budget, probe_nodes_used);
                            if (pst == PartnerProbeStatus::ABORTED) {
                                local_trunc = true;
                                truncated = true;
                            } else if (pst == PartnerProbeStatus::PROVED) {
                                bool p_trunc = false;
                                auto sub_p = enumerate_sakui_bounded_rec(
                                    pos, sub.plies, max_cands, p_trunc, active_rec_budget, probe_budget,
                                    same_to_probe_budget, probe_nodes_used, memo, same_to_rec_budget, enable_1c);
                                if (p_trunc || !sub_p.ok || sub_p.budget_exhausted) {
                                    local_trunc = true;
                                    truncated = true;
                                }
                                if (sub_p.ok && sub_p.plies == sub.plies) {
                                    if (sub_p.min_surplus < r.min_surplus) r.min_surplus = sub_p.min_surplus;
                                    r.cands.reserve(r.cands.size() + sub_p.cands.size());
                                    for (const auto& sc : sub_p.cands) {
                                        SakuiCandidate nc;
                                        nc.plies = sc.plies + 1;
                                        nc.surplus_count = sc.surplus_count;
                                        nc.enum_tier = as.is_promo ? sc.enum_tier : static_cast<uint8_t>(1);
                                        nc.pv.reserve(sc.pv.size() + 1);
                                        nc.pv.push_back(as.mv);
                                        nc.pv.insert(nc.pv.end(), sc.pv.begin(), sc.pv.end());
                                        r.cands.push_back(std::move(nc));
                                    }
                                    std::stable_sort(r.cands.begin(), r.cands.end(),
                                                     [](const SakuiCandidate& a, const SakuiCandidate& b) {
                                                         if (a.surplus_count != b.surplus_count) return a.surplus_count < b.surplus_count;
                                                         return a.enum_tier < b.enum_tier;
                                                     });
                                    if (r.cands.size() > max_cands) {
                                        r.cands.resize(max_cands);
                                        local_trunc = true;
                                        truncated = true;
                                    }
                                }
                            }
                        }
                        pos.undo_move(as.mv);
                    }
                    if (!local_trunc && memo.size() < 65536) memo[mkey] = r;
                    return r;
                }
            }
            BoundedSakuiNode fail;
            fail.budget_exhausted = any_budget_exhausted;
            return fail;
        } else {
            MoveList evasions;
            pos.generate_evasions(evasions);
            if (evasions.empty()) {
                int sur_r = hand_total(pos.hand[BLACK]);
                BoundedSakuiNode r{true, 0, sur_r, false, {{{}, 0, sur_r}}};
                memo[mkey] = r;
                return r;
            }
            if (plies_left <= 0) return {};
            struct DefBr { Move d; int plies; int min_surplus; bool trunc; bool budget_exhausted; std::vector<SakuiCandidate> cands; };
            std::vector<DefBr> brs;
            brs.reserve(evasions.size());
            int max_pl = -1;
            for (Move m : evasions) {
                pos.do_move(m);
                bool child_trunc = false;
                auto sub = enumerate_sakui_bounded_rec(
                    pos, plies_left - 1, max_cands, child_trunc, budget, probe_budget,
                    same_to_probe_budget, probe_nodes_used, memo, same_to_rec_budget, enable_1c);
                pos.undo_move(m);
                if (!sub.ok || sub.plies + 1 > plies_left) {
                    if (sub.budget_exhausted || budget == 0) {
                        truncated = true;
                        BoundedSakuiNode fail;
                        fail.budget_exhausted = true;
                        return fail;
                    }
                    return {};
                }
                int cand_pl = sub.plies + 1;
                if (cand_pl > max_pl) max_pl = cand_pl;
                brs.push_back({m, cand_pl, sub.min_surplus, child_trunc, sub.budget_exhausted, std::move(sub.cands)});
            }
            std::vector<DefBr> tied;
            for (auto& b : brs) if (b.plies == max_pl) tied.push_back(std::move(b));
            if (tied.empty()) return {};
            std::stable_sort(tied.begin(), tied.end(), [](const DefBr& a, const DefBr& b) {
                return a.min_surplus < b.min_surplus;
            });
            BoundedSakuiNode r;
            r.ok = true;
            r.plies = max_pl;
            r.min_surplus = tied.front().min_surplus;
            bool local_trunc = false;
            bool cap_hit = false;
            bool tied_budget_exhausted = false;
            for (const auto& b : tied) {
                if (b.trunc || b.budget_exhausted) { local_trunc = true; truncated = true; }
                if (b.budget_exhausted) tied_budget_exhausted = true;
                for (const auto& sc : b.cands) {
                    if (!enable_1c && r.cands.size() >= max_cands) {
                        cap_hit = true;
                        local_trunc = true;
                        truncated = true;
                        break;
                    }
                    SakuiCandidate nc;
                    nc.plies = sc.plies + 1;
                    nc.surplus_count = sc.surplus_count;
                    nc.enum_tier = sc.enum_tier;
                    nc.pv.reserve(sc.pv.size() + 1);
                    nc.pv.push_back(b.d);
                    nc.pv.insert(nc.pv.end(), sc.pv.begin(), sc.pv.end());
                    r.cands.push_back(std::move(nc));
                }
                if (cap_hit) break;
            }
            r.budget_exhausted = tied_budget_exhausted;
            std::stable_sort(r.cands.begin(), r.cands.end(), [](const SakuiCandidate& a, const SakuiCandidate& b) {
                if (a.surplus_count != b.surplus_count) return a.surplus_count < b.surplus_count;
                return a.enum_tier < b.enum_tier;
            });
            if (r.cands.size() > max_cands) {
                r.cands.resize(max_cands);
                local_trunc = true;
                truncated = true;
            }
            if (!local_trunc && memo.size() < 65536) memo[mkey] = r;
            return r;
        }
    }

    std::vector<SakuiCandidate> enumerate_sakui_from_bounded_tt(Position pos, int max_plies,
                                                                size_t max_cands, bool& truncated,
                                                                uint64_t* out_probe_nodes = nullptr) {
        if (out_probe_nodes) *out_probe_nodes = 0;
        if (!btt_ || !bdom_) {
            truncated = true;
            return {};
        }
        size_t cap = std::max<size_t>(1, std::min<size_t>(256, max_cands));
        uint64_t probe_nodes_used = 0;
        truncated = false;

        // Phase 1: Secure existing primary / WP-5-1A / WP-5-1B candidates with 1C disabled
        // so WP-5-1C can never starve or evict baseline candidates.
        size_t budget1 = 50000;
        uint64_t probe_budget1 = 100000;
        uint64_t zero_same_to_probe = 0;
        size_t zero_same_to_rec = 0;
        std::unordered_map<uint64_t, BoundedSakuiNode> memo1;
        bool trunc1 = false;
        Position p1 = pos;
        auto r1 = enumerate_sakui_bounded_rec(
            p1, max_plies, cap, trunc1, budget1, probe_budget1,
            zero_same_to_probe, probe_nodes_used, memo1, &zero_same_to_rec, /*enable_1c=*/false);
        if (!r1.ok || r1.cands.empty()) {
            if (out_probe_nodes) *out_probe_nodes = probe_nodes_used;
            truncated = trunc1 || r1.budget_exhausted || (budget1 == 0);
            return {};
        }

        // Phase 2: Run WP-5-1C same-to alternative enumeration with independent budgets.
        // Even if Phase 2 hits its budget or aborts, all Phase 1 candidates are preserved.
        size_t budget2 = 50000;
        uint64_t probe_budget2 = 100000;
        uint64_t same_to_probe_budget2 = 100000;
        size_t same_to_rec_budget2 = 50000;
        std::unordered_map<uint64_t, BoundedSakuiNode> memo2;
        bool trunc2 = false;
        Position p2 = pos;
        auto r2 = enumerate_sakui_bounded_rec(
            p2, max_plies, cap, trunc2, budget2, probe_budget2,
            same_to_probe_budget2, probe_nodes_used, memo2, &same_to_rec_budget2, /*enable_1c=*/true);
        if (out_probe_nodes) *out_probe_nodes = probe_nodes_used;

        const bool phase2_ok = r2.ok && !r2.cands.empty();
        truncated = trunc1 || (phase2_ok ? (trunc2 || r2.budget_exhausted) : true);
        return merge_sakui_phase1_phase2(r1.cands, r2.cands, phase2_ok, cap, truncated);
    }

    // ------------------------------------------------------------------------
    // Post-Verification MudaaiExcluded (rust-tsume #222) PV Filter & Truncation
    // ------------------------------------------------------------------------
    struct StateKey {
        uint64_t bhash;
        Hand hand;
        bool operator==(const StateKey& o) const {
            return bhash == o.bhash && hand == o.hand;
        }
    };
    struct StateKeyHash {
        size_t operator()(const StateKey& k) const {
            return static_cast<size_t>(k.bhash ^ (static_cast<uint64_t>(k.hand) * 0x9E3779B97F4A7C15ULL));
        }
    };

    static bool is_interposition(const Position& pos, Move m) {
        if (pos.side != WHITE || !pos.in_check(WHITE)) return false;
        if (m.is_drop()) return true;
        if (m.moved_pt() == KING) return false;
        if (m.captured_pt() != PT_NONE) return false;
        return true;
    }

    static int is_mate_modulo_rec(Position& pos, int depth,
                                  std::unordered_map<StateKey, bool, StateKeyHash>& memo,
                                  uint64_t& nodes, uint64_t budget) {
        if (nodes++ >= budget || depth > 40) return -1;
        if (!pos.in_check(WHITE)) return 0;
        MoveList evasions;
        pos.generate_evasions(evasions);
        if (evasions.empty()) return 1;

        StateKey sk{pos.board_hash, pos.hand[BLACK]};
        auto it = memo.find(sk);
        if (it != memo.end()) return it->second ? 1 : 0;

        bool result = true;
        for (Move m : evasions) {
            if (!is_interposition(pos, m)) {
                result = false;
                break;
            }
            pos.do_move(m);
            MoveList checks;
            pos.generate_checks(checks);
            bool futile = false;
            for (Move cap : checks) {
                if (!cap.is_drop() && cap.to() == m.to()) {
                    pos.do_move(cap);
                    int sub = is_mate_modulo_rec(pos, depth + 1, memo, nodes, budget);
                    pos.undo_move(cap);
                    if (sub < 0) {
                        pos.undo_move(m);
                        return -1;
                    }
                    if (sub == 1) {
                        futile = true;
                        break;
                    }
                }
            }
            pos.undo_move(m);
            if (!futile) {
                result = false;
                break;
            }
        }
        memo[sk] = result;
        return result ? 1 : 0;
    }

    static bool verify_line_modulo(Position cur, const std::vector<Move>& pv, uint64_t budget = 50000) {
        if (pv.empty()) return false;
        MoveList legal;
        for (Move m : pv) {
            if (cur.side == BLACK) cur.generate_checks(legal);
            else cur.generate_evasions(legal);
            bool ok = false;
            for (Move lm : legal) {
                if (lm == m) { ok = true; break; }
            }
            if (!ok) return false;
            cur.do_move(m);
        }
        if (cur.side != WHITE) return false;
        if (!cur.has_any_evasion(WHITE)) return true;
        if (!cur.in_check(WHITE)) return false;
        std::unordered_map<StateKey, bool, StateKeyHash> memo;
        uint64_t nodes = 0;
        return is_mate_modulo_rec(cur, 0, memo, nodes, budget) == 1;
    }

    static std::pair<std::vector<Move>, int> truncate_pv(const Position& root, const std::vector<Move>& pv) {
        Position cur = root;
        MoveList legal;
        for (size_t k = 1; k < pv.size(); ++k) {
            if (cur.side == BLACK) cur.generate_checks(legal);
            else cur.generate_evasions(legal);
            bool ok = false;
            for (Move lm : legal) {
                if (lm == pv[k - 1]) { ok = true; break; }
            }
            if (!ok) return {pv, 0};
            cur.do_move(pv[k - 1]);
            if (cur.side == BLACK) continue;
            if (!is_interposition(cur, pv[k])) continue;
            std::vector<Move> prefix(pv.begin(), pv.begin() + static_cast<ptrdiff_t>(k));
            if (verify_line_modulo(root, prefix)) {
                return {std::move(prefix), static_cast<int>(pv.size() - k)};
            }
        }
        return {pv, 0};
    }

    static std::pair<std::vector<Move>, int> filter_pv(const Position& root, std::vector<Move> pv) {
        int removed = 0;
        while (true) {
            std::vector<size_t> starts;
            Position cur = root;
            MoveList legal;
            for (size_t i = 0; i < pv.size(); ++i) {
                if (cur.side == WHITE && i + 1 < pv.size() &&
                    is_interposition(cur, pv[i]) &&
                    !pv[i + 1].is_drop() && pv[i + 1].to() == pv[i].to()) {
                    starts.push_back(i);
                }
                if (cur.side == BLACK) cur.generate_checks(legal);
                else cur.generate_evasions(legal);
                bool ok = false;
                for (Move lm : legal) {
                    if (lm == pv[i]) { ok = true; break; }
                }
                if (!ok) return {pv, removed};
                cur.do_move(pv[i]);
            }
            if (starts.empty()) break;

            std::vector<std::vector<size_t>> chains;
            for (size_t s : starts) {
                if (!chains.empty() && s == chains.back().back() + 2) {
                    chains.back().push_back(s);
                } else {
                    chains.push_back({s});
                }
            }

            bool accepted = false;
            for (const auto& chain : chains) {
                std::vector<std::vector<size_t>> groups;
                if (chain.size() > 1) groups.push_back(chain);
                for (size_t s : chain) groups.push_back({s});
                for (const auto& group : groups) {
                    std::vector<bool> drop(pv.size(), false);
                    for (size_t s : group) {
                        drop[s] = true;
                        drop[s + 1] = true;
                    }
                    std::vector<Move> candidate;
                    candidate.reserve(pv.size());
                    for (size_t i = 0; i < pv.size(); ++i) {
                        if (!drop[i]) candidate.push_back(pv[i]);
                    }
                    if (!candidate.empty() && verify_line_modulo(root, candidate)) {
                        removed += static_cast<int>(group.size());
                        pv = std::move(candidate);
                        accepted = true;
                        break;
                    }
                }
                if (accepted) break;
            }
            if (!accepted) break;
        }
        return {pv, removed};
    }

    struct MudaaiFilterResult {
        std::vector<Move> pv;
        int removed_pairs = 0;
        int cut_plies = 0;
    };

    static MudaaiFilterResult filter_and_truncate_pv(const Position& root, const std::vector<Move>& pv) {
        auto [p1, cut1] = truncate_pv(root, pv);
        auto [p2, rem] = filter_pv(root, std::move(p1));
        auto [p3, cut2] = truncate_pv(root, p2);
        return {std::move(p3), rem, cut1 + cut2};
    }

    // RULING-08 defence of the representative line: the longest one, then the one that leaves the
    // attacker the fewest pieces in hand.
    static bool better_defence(int plies, int surplus, int best_plies, int best_surplus) {
        return plies > best_plies || (plies == best_plies && surplus < best_surplus);
    }

    static int compute_pv_surplus_count(Position cur, const std::vector<Move>& pv) {
        MoveList legal;
        for (Move m : pv) {
            if (cur.side == BLACK) cur.generate_checks(legal);
            else cur.generate_evasions(legal);
            bool ok = false;
            for (Move lm : legal) {
                if (lm == m) { ok = true; break; }
            }
            if (!ok) return hand_total(cur.hand[BLACK]);
            cur.do_move(m);
        }
        return hand_total(cur.hand[BLACK]);
    }

    static bool compute_pv_surplus(Position cur, const std::vector<Move>& pv) {
        return compute_pv_surplus_count(cur, pv) > 0;
    }

    // rust-tsume #222 D_nominal (exclude_mudaai) search with S5 path-subset futile_cache,
    // defender/attacker memoization, ProofStore move-ordering hints, and two-phase (plies, surplus_r) selection.
    class NominalExclusionSolver {
        friend class DfPnSolver;
    public:
        static constexpr int SELECT_NOMINAL_EXTRA_PLIES = 24;
        // Minimum strict length at which select_nominal_pv probes max_depth with a capped budget before
        // committing the full budget to it (shorter problems are cheap enough to solve directly).
        static constexpr int ASCEND_MIN_DEPTH = 9;

        struct Result {
            std::vector<Move> pv;
            bool found = false;
            uint64_t nodes = 0;
            std::vector<SakuiCandidate> sakui_candidates;
            bool sakui_truncated = false;
            // True only when the length search proved no shorter nominal mate exists
            // (descent ended by a disproof, not by budget exhaustion).
            bool length_exact = false;
            uint64_t sakui_probe_nodes = 0;
        };

        enum class EvalStatus { MATED, NO_MATE_IN_BOUND, UNKNOWN };

        struct EvalOutcome {
            EvalStatus status = EvalStatus::UNKNOWN;
            int plies = 0;
            int surplus_count = 0;
            std::vector<Move> pv;
            uint64_t nodes = 0;
        };

        NominalExclusionSolver(uint64_t max_nodes, double max_ms,
                               const DfPnSolver* hint_solver, int max_surplus,
                               NominalExclusionSolver* futility_oracle = nullptr,
                               int target_len = 0)
            : max_nodes_(max_nodes), max_ms_(max_ms),
              hint_solver_(hint_solver), tie_nodes_left_(max_nodes / 64), max_surplus_(max_surplus),
              futility_oracle_(futility_oracle), target_len_(target_len),
              t0_(std::chrono::steady_clock::now()),
              ntt_mask_(ntt_clusters_for_budget(max_nodes) - 1) {}

        static inline uint64_t nominal_key_of(const Position& pos) {
            return nominal_key(pos);
        }

        static size_t nominal_tt_clusters_for_budget(uint64_t max_nodes) {
            return ntt_clusters_for_budget(max_nodes);
        }

        int is_mate_modulo(Position& pos, uint64_t max_nodes, double max_ms) {
            reset_budget(max_nodes, max_ms);
            return mate_modulo_verdict(pos);
        }

        EvalOutcome eval_defender_bounded(Position pos, int max_plies,
                                          const std::vector<uint64_t>& prefix_path,
                                          uint64_t max_nodes, double max_ms) {
            reset_budget(max_nodes, max_ms);
            uint64_t und0 = undecided_events_;
            if (path_contains(prefix_path, nominal_key(pos))) {
                return {EvalStatus::NO_MATE_IN_BOUND, 0, 0, {}, 0};
            }
            for (int depth = 0; depth <= max_plies; depth += 2) {
                if (check_abort()) return {EvalStatus::UNKNOWN, 0, 0, {}, nodes_};
                Position cur = pos;
                std::vector<uint64_t> path = prefix_path;
                path.reserve(prefix_path.size() + static_cast<size_t>(depth + 4));
                Eval ev = search_excl_defender(cur, depth, path);
                if (aborted_) return {EvalStatus::UNKNOWN, 0, 0, {}, nodes_};
                if (ev.mated) {
                    return {EvalStatus::MATED, ev.plies, ev.surplus_count, std::move(ev.pv), nodes_};
                }
            }
            if (undecided_events_ != und0) return {EvalStatus::UNKNOWN, 0, 0, {}, nodes_};
            return {EvalStatus::NO_MATE_IN_BOUND, 0, 0, {}, nodes_};
        }

        int refine_defender_surplus(Position pos, int target_plies, int cur_surplus,
                                    const std::vector<uint64_t>& prefix_path,
                                    uint64_t max_nodes, double max_ms) {
            int best = cur_surplus;
            for (int target_r = 0; target_r < cur_surplus; ++target_r) {
                NominalExclusionSolver s2(max_nodes, max_ms, hint_solver_, target_r, this,
                                          static_cast<int>(prefix_path.size()) + target_plies);
                Position cur2 = pos;
                std::vector<uint64_t> path2 = prefix_path;
                path2.reserve(prefix_path.size() + static_cast<size_t>(target_plies + 4));
                Eval ev2 = s2.search_excl_defender(cur2, target_plies, path2);
                if (!s2.aborted_ && ev2.mated && ev2.surplus_count <= target_r) {
                    best = ev2.surplus_count;
                    break;
                }
                if (s2.aborted_) break;
            }
            reset_budget(max_nodes, max_ms);
            std::vector<Move> pv;
            lower_line_surplus(pos, target_plies, prefix_path, best, pv);
            return best;
        }

        EvalOutcome eval_attacker_bounded(Position pos, int start_plies, int max_plies,
                                          const std::vector<uint64_t>& prefix_path,
                                          uint64_t max_nodes, double max_ms) {
            reset_budget(max_nodes, max_ms);
            uint64_t und0 = undecided_events_;
            if (path_contains(prefix_path, nominal_key(pos))) {
                return {EvalStatus::NO_MATE_IN_BOUND, 0, 0, {}, 0};
            }
            int s = std::max(1, start_plies);
            if ((s & 1) == 0) ++s;
            for (int depth = s; depth <= max_plies; depth += 2) {
                if (check_abort()) return {EvalStatus::UNKNOWN, 0, 0, {}, nodes_};
                Position cur = pos;
                std::vector<uint64_t> path = prefix_path;
                path.reserve(prefix_path.size() + static_cast<size_t>(depth + 4));
                Eval ev = search_excl_attacker(cur, depth, path);
                if (aborted_) return {EvalStatus::UNKNOWN, 0, 0, {}, nodes_};
                if (ev.mated) {
                    return {EvalStatus::MATED, ev.plies, ev.surplus_count, std::move(ev.pv), nodes_};
                }
            }
            if (undecided_events_ != und0) return {EvalStatus::UNKNOWN, 0, 0, {}, nodes_};
            return {EvalStatus::NO_MATE_IN_BOUND, 0, 0, {}, nodes_};
        }

        int check_interposition_futile(Position& pos, Move d, int plies_left, int l0,
                                       const std::vector<uint64_t>& prefix_path,
                                       uint64_t max_nodes, double max_ms) {
            reset_budget(max_nodes, max_ms);
            std::vector<uint64_t> path = prefix_path;
            path.reserve(prefix_path.size() + static_cast<size_t>(std::max(plies_left, 0) + 4));
            bool fut = check_futile_only(pos, nominal_key(pos), d, plies_left, l0, path);
            if (aborted_) return -1;
            return fut ? 1 : 0;
        }

        static Result select_nominal_pv(const Position& root,
                                        const std::vector<Move>& incumbent,
                                        int strict_plies,
                                        uint64_t max_nodes,
                                        double max_ms,
                                        const DfPnSolver* hint_solver = nullptr,
                                        bool sakui_mode = false,
                                        size_t sakui_max_pvs = 32) {
            int max_depth = (strict_plies > 0)
                ? strict_plies
                : std::max(1, static_cast<int>(incumbent.size()) + SELECT_NOMINAL_EXTRA_PLIES);
            if ((max_depth & 1) == 0) ++max_depth;

            int inc_len = static_cast<int>(incumbent.size());
            int start_depth = (inc_len >= 1 && (inc_len & 1) == 1 && inc_len <= max_depth)
                ? inc_len
                : max_depth;

            // Phase 1: incumbent-anchored bidirectional df-pn+ search for minimum D_nominal length L
            NominalExclusionSolver s1(max_nodes, max_ms, hint_solver, -1);
            auto try_depth = [&](int d, Eval& out_ev) -> int {
                if (s1.check_abort()) return -1;
                Position cur = root;
                std::vector<uint64_t> path;
                path.reserve(static_cast<size_t>(d + 4));
                NominalOutcome no = s1.mid_nominal_or(cur, INF_PN - 1, INF_PN - 1, d, path);
                if (s1.aborted_) return -1;
                if (no.pn == 0) {
                    Position ep = root;
                    std::vector<uint64_t> epath;
                    epath.reserve(static_cast<size_t>(d + 4));
                    Eval ev = s1.extract_dfpn_pv_or(ep, d, epath);
                    if (!s1.aborted_ && ev.mated && !ev.pv.empty() && verify_line_modulo(root, ev.pv)) {
                        out_ev = std::move(ev);
                        return 1;
                    }
                    return -1;
                }
                if (no.dn == 0) return 0;
                return -1;
            };

            Eval best_ev;
            bool have_best = false;
            bool exhausted = false;
            auto descend_from_best = [&](int init_lb) {
                int best_len = static_cast<int>(best_ev.pv.size());
                int cur_sur = compute_pv_surplus_count(root, best_ev.pv);
                if (cur_sur > 0) {
                    s1.max_nodes_ = std::max(s1.nodes_ + 1000, (max_nodes * 3) / 4);
                    s1.max_ms_ = max_ms * 0.75;
                }
                int lb = init_lb;
                while (best_len > 1 && best_len - 2 > lb) {
                    int d = best_len - 2;
                    Eval cand;
                    int r = try_depth(d, cand);
                    if (r == 1) {
                        best_ev = std::move(cand);
                        best_len = static_cast<int>(best_ev.pv.size());
                        cur_sur = compute_pv_surplus_count(root, best_ev.pv);
                        if (cur_sur == 0) {
                            s1.max_nodes_ = max_nodes;
                            s1.max_ms_ = max_ms;
                        }
                    } else if (r == 0) {
                        lb = std::max(lb, d);
                    } else {
                        exhausted = true;
                        break; // budget exhausted; keep verified best_ev
                    }
                }
            };

            int r0 = -1;
            if (start_depth < max_depth) {
                // Probe incumbent length with a capped budget so artificially short post_filter cuts
                // (e.g. cut_plies > 0) don't burn the entire budget trying to disprove an unreachable depth.
                s1.max_nodes_ = std::min<uint64_t>({200000, std::max<uint64_t>(20000, max_nodes / 10), max_nodes});
                s1.max_ms_ = std::min(max_ms * 0.15, 600.0);
                r0 = try_depth(start_depth, best_ev);
                s1.clear_abort();
                s1.max_nodes_ = max_nodes;
                s1.max_ms_ = max_ms;
            } else if (max_depth >= ASCEND_MIN_DEPTH) {
                // No shorter incumbent: probe max_depth with the same capped budget first. A long strict mate
                // whose nominal length is much shorter makes the full-depth proof very expensive (the bounded
                // df-pn+ keeps expanding long lines it is allowed to take), so when the probe is inconclusive
                // we deepen from below, as for an inconclusive incumbent probe, before spending the rest on
                // max_depth.
                s1.max_nodes_ = std::min<uint64_t>({200000, std::max<uint64_t>(20000, max_nodes / 10), max_nodes});
                s1.max_ms_ = std::min(max_ms * 0.15, 600.0);
                r0 = try_depth(start_depth, best_ev);
                s1.clear_abort();
                s1.max_nodes_ = max_nodes;
                s1.max_ms_ = max_ms;
                if (r0 < 0) {
                    // Ascending scan with a capped share of the budget; the rest is kept for max_depth so a
                    // budget-limited scan never loses the strict-length nominal mate.
                    uint64_t used = s1.nodes_;
                    uint64_t rem = (max_nodes > used) ? (max_nodes - used) : 0;
                    double used_ms = std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - s1.t0_).count();
                    s1.max_nodes_ = used + (rem / 4) * 3;
                    s1.max_ms_ = used_ms + std::max(0.0, max_ms - used_ms) * 0.75;
                    int asc_lb = -1;
                    for (int d = 1; d < max_depth && !have_best; d += 2) {
                        Eval cand;
                        int r = try_depth(d, cand);
                        if (r == 1) {
                            best_ev = std::move(cand);
                            have_best = true;
                        } else if (r == 0) {
                            asc_lb = d;
                        } else {
                            break;
                        }
                    }
                    s1.clear_abort();
                    s1.max_nodes_ = max_nodes;
                    s1.max_ms_ = max_ms;
                    if (!have_best) {
                        Eval cand;
                        int r = try_depth(max_depth, cand);
                        if (r == 1) {
                            best_ev = std::move(cand);
                            have_best = true;
                            descend_from_best(asc_lb);
                        } else if (r == 0) {
                            return {{}, false, s1.nodes_, {}, false};
                        } else {
                            exhausted = true;
                        }
                    }
                    r0 = 2; // handled
                }
            } else {
                r0 = try_depth(start_depth, best_ev);
            }

            if (r0 == 1) {
                have_best = true;
                descend_from_best(-1);
            } else if (r0 == 0) {
                int lb = start_depth;
                bool first_step = true;
                while (lb + 2 <= max_depth) {
                    int d = lb + 2;
                    if (!first_step && max_depth - lb >= 6) {
                        d = lb + ((max_depth - lb) / 2);
                        if ((d & 1) == 0) --d;
                        if (d < lb + 2) d = lb + 2;
                        if (d > max_depth) d = max_depth;
                    }
                    first_step = false;
                    Eval cand;
                    int r = try_depth(d, cand);
                    if (r == 1) {
                        best_ev = std::move(cand);
                        have_best = true;
                        if (d > lb + 2) descend_from_best(lb);
                        break;
                    } else if (r == 0) {
                        lb = d;
                    } else {
                        exhausted = true;
                        break;
                    }
                }
            } else if (start_depth < max_depth) {
                // The probe at the incumbent length was inconclusive (typically: the strict mate is long
                // because futile interpositions count as real defences, while the nominal mate is much
                // shorter). Deepen from below instead of jumping to max_depth: refuting a short depth is
                // cheap, and the first depth that succeeds is the minimal one.
                for (int d = 1; d < start_depth && !have_best; d += 2) {
                    Eval cand;
                    int r = try_depth(d, cand);
                    if (r == 1) {
                        best_ev = std::move(cand);
                        have_best = true;
                    } else if (r != 0) {
                        exhausted = true;
                        break;
                    }
                }
            }
            if (!have_best && !exhausted && start_depth < max_depth && r0 < 0) {
                Eval cand;
                if (try_depth(max_depth, cand) == 1) {
                    best_ev = std::move(cand);
                    have_best = true;
                    descend_from_best(-1);
                }
            }

            if (!have_best) {
                return {{}, false, s1.nodes_, {}, false};
            }

            auto build_sakui_cands = [&](NominalExclusionSolver& src, int target_len, Result& out_res) {
                if (!sakui_mode) return;
                size_t cap = std::max<size_t>(1, std::min<size_t>(256, sakui_max_pvs));
                // Phase 1: Secure existing primary / WP-5-1A / WP-5-1B candidates with 1C disabled.
                double used_ms1 = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - src.t0_).count();
                src.clear_abort();
                src.enable_1c_ = false;
                src.max_nodes_ = src.nodes_ + 200000;
                src.max_ms_ = used_ms1 + 500.0;
                src.same_to_probe_budget_ = 0;
                src.sakui_1c_abs_max_nodes_ = 0;
                src.sakui_1c_ceiling_active_ = false;
                Position ep1 = root;
                std::vector<uint64_t> epath1;
                epath1.reserve(static_cast<size_t>(target_len + 4));
                std::unordered_map<uint64_t, SakuiEnumRes> memo1;
                bool trunc1 = false;
                auto er1 = src.enumerate_sakui_or(ep1, target_len, epath1, cap, trunc1, memo1);
                const bool aborted1 = src.aborted_;
                if (!er1.mated || er1.cands.empty()) {
                    if (aborted1 || trunc1) out_res.sakui_truncated = true;
                    out_res.sakui_probe_nodes = src.sakui_probe_nodes_;
                    src.enable_1c_ = true;
                    return;
                }

                // Phase 2: Enrich with WP-5-1C under an independent remaining budget.
                // Phase 1 candidates are preserved even if Phase 2 aborts.
                double used_ms2 = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - src.t0_).count();
                src.clear_abort();
                src.enable_1c_ = true;
                src.max_nodes_ = src.nodes_ + 200000;
                src.max_ms_ = used_ms2 + 500.0;
                src.same_to_probe_budget_ = 100000;
                src.sakui_1c_abs_max_nodes_ = (src.max_nodes_ > NominalExclusionSolver::SAKUI_PROMO_RESERVE)
                                                  ? (src.max_nodes_ - NominalExclusionSolver::SAKUI_PROMO_RESERVE)
                                                  : 0ULL;
                src.sakui_1c_ceiling_active_ = true;
                Position ep2 = root;
                std::vector<uint64_t> epath2;
                epath2.reserve(static_cast<size_t>(target_len + 4));
                std::unordered_map<uint64_t, SakuiEnumRes> memo2;
                bool trunc2 = false;
                auto er2 = src.enumerate_sakui_or(ep2, target_len, epath2, cap, trunc2, memo2);
                src.sakui_1c_ceiling_active_ = false;
                const bool aborted2 = src.aborted_;

                const bool phase2_ok = er2.mated && !er2.cands.empty();
                bool trunc = trunc1 || aborted1 || (phase2_ok ? (trunc2 || aborted2) : true);
                out_res.sakui_candidates = merge_sakui_phase1_phase2(er1.cands, er2.cands, phase2_ok, cap, trunc);
                out_res.sakui_truncated = trunc;
                out_res.sakui_probe_nodes = src.sakui_probe_nodes_;
            };

            s1.minimize_proven_pv(root, best_ev.pv);
            int sur1 = compute_pv_surplus_count(root, best_ev.pv);
            int target_len = static_cast<int>(best_ev.pv.size());
            if (sur1 == 0) {
                Result res{std::move(best_ev.pv), true, s1.nodes_, {}, false, !exhausted};
                build_sakui_cands(s1, target_len, res);
                return res;
            }

            // Phase 2: targeted lexicographic surplus minimization (r = 0, 1, ..., sur1 - 1) at fixed depth = L.
            // It asks whether the attacker can hold *every* longest defence to <= r. The defender picks the
            // defence with the fewest pieces left, so success yields a main line with <= r, but failure does not
            // rule one out: whenever pieces are still left, lower_line_surplus settles the exact minimum.
            uint64_t total_nodes = s1.nodes_;
            auto lower_surplus = [&](std::vector<Move>& pv) {
                int cur_sur = compute_pv_surplus_count(root, pv);
                if (cur_sur == 0 || total_nodes >= max_nodes) return false;
                const uint64_t before = s1.nodes_;
                s1.clear_abort();
                s1.max_nodes_ = before + (max_nodes - total_nodes);
                s1.max_ms_ = max_ms;
                std::vector<Move> cand;
                bool improved = s1.lower_line_surplus(root, target_len, {}, cur_sur, cand) &&
                                verify_line_modulo(root, cand);
                total_nodes += s1.nodes_ - before;
                if (improved) {
                    pv = std::move(cand);
                    Position cur = root;  // the sakui enumeration must follow, and so list, this line
                    for (Move m : pv) {
                        if (cur.side == BLACK) s1.main_line_[nominal_key(cur)] = m;
                        cur.do_move(m);
                    }
                }
                return improved;
            };
            for (int target_r = 0; target_r < sur1; ++target_r) {
                double used_ms = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - s1.t0_).count();
                double rem_ms = max_ms - used_ms;
                uint64_t rem_nodes = (max_nodes > total_nodes) ? (max_nodes - total_nodes) : 0;
                if (rem_nodes < 1000 || rem_ms <= 5.0) break;
                NominalExclusionSolver s2(rem_nodes, rem_ms, hint_solver, target_r, &s1, target_len);
                Position cur2 = root;
                std::vector<uint64_t> path2;
                path2.reserve(static_cast<size_t>(target_len + 4));
                NominalOutcome no2 = s2.mid_nominal_or(cur2, INF_PN - 1, INF_PN - 1, target_len, path2);
                if (!s2.aborted_ && no2.pn == 0) {
                    Position ep2 = root;
                    std::vector<uint64_t> epath2;
                    epath2.reserve(static_cast<size_t>(target_len + 4));
                    Eval ev2 = s2.extract_dfpn_pv_or(ep2, target_len, epath2);
                    if (!s2.aborted_ && ev2.mated && !ev2.pv.empty() &&
                        verify_line_modulo(root, ev2.pv) &&
                        compute_pv_surplus_count(root, ev2.pv) <= target_r) {
                        s2.minimize_proven_pv(root, ev2.pv);
                        total_nodes += s2.nodes_;
                        int len2 = static_cast<int>(ev2.pv.size());
                        const bool improved = lower_surplus(ev2.pv);
                        Result res{std::move(ev2.pv), true, total_nodes, {}, false, !exhausted};
                        build_sakui_cands(improved ? s1 : s2, len2, res);
                        return res;
                    }
                    total_nodes += s2.nodes_;
                } else {
                    total_nodes += s2.nodes_;
                }
                if (s2.aborted_) break;
            }
            lower_surplus(best_ev.pv);
            Result res{std::move(best_ev.pv), true, total_nodes, {}, false, !exhausted};
            build_sakui_cands(s1, target_len, res);
            return res;
        }

        // Minimax-sound bottom-up PV minimizer on an already-proven NominalExclusionSolver:
        // probes intermediate OR-nodes for shorter mates to tighten ntt_/nproof_, then ALWAYS
        // re-extracts from root so every ancestor AND-node switches to its longest defense.
        bool minimize_proven_pv(const Position& root, std::vector<Move>& pv,
                                uint64_t step_nodes = 150000,
                                double step_ms = 300.0,
                                double total_budget_ms = 1500.0) {
            if (pv.size() < 3) return false;
            const uint64_t saved_max_nodes = max_nodes_;
            const double saved_max_ms = max_ms_;
            const bool saved_aborted = aborted_;
            const NomAbortReason saved_abort_reason = abort_reason_;
            auto t_start = std::chrono::steady_clock::now();
            bool changed = false;
            int restarts = 0;
            int k = static_cast<int>(pv.size()) - 3;
            while (k >= 2 && restarts < 16) {
                double used_total = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - t_start).count();
                if (used_total >= total_budget_ms) break;
                Position cur = root;
                std::vector<uint64_t> prefix_path;
                prefix_path.reserve(static_cast<size_t>(k) + 32);
                for (int i = 0; i < k; ++i) {
                    prefix_path.push_back(nominal_key(cur));
                    cur.do_move(pv[static_cast<size_t>(i)]);
                }
                int rem = static_cast<int>(pv.size()) - k;
                if (cur.side != BLACK || rem < 3) { k -= 2; continue; }
                bool updated_ntt = false;
                while (rem >= 3) {
                    double rem_total = total_budget_ms - std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - t_start).count();
                    if (rem_total <= 5.0) break;
                    int d = rem - 2;
                    double elapsed_s = std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - t0_).count();
                    clear_abort();
                    max_nodes_ = nodes_ + step_nodes;
                    max_ms_ = elapsed_s + std::min(step_ms, rem_total);
                    Position cpos = cur;
                    std::vector<uint64_t> cpath = prefix_path;
                    NominalOutcome no = mid_nominal_or(cpos, INF_PN - 1, INF_PN - 1, d, cpath);
                    if (aborted_ || no.pn != 0) break;
                    updated_ntt = true;
                    rem = d;
                }
                if (updated_ntt) {
                    double elapsed_s = std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - t0_).count();
                    clear_abort();
                    max_nodes_ = nodes_ + 200000;
                    max_ms_ = elapsed_s + 500.0;
                    Position ep = root;
                    std::vector<uint64_t> epath;
                    epath.reserve(pv.size() + 4);
                    Eval ev = extract_dfpn_pv_or(ep, static_cast<int>(pv.size()), epath);
                    if (!aborted_ && ev.mated && !ev.pv.empty() && ev.pv != pv &&
                        verify_line_modulo(root, ev.pv) &&
                        (max_surplus_ < 0 || compute_pv_surplus_count(root, ev.pv) <= max_surplus_)) {
                        pv = std::move(ev.pv);
                        changed = true;
                        ++restarts;
                        k = static_cast<int>(pv.size()) - 3;
                        continue;
                    }
                }
                k -= 2;
            }
            max_nodes_ = saved_max_nodes;
            max_ms_ = saved_max_ms;
            aborted_ = saved_aborted;
            abort_reason_ = saved_abort_reason;
            return changed;
        }

        static bool minimize_nominal_pv(const Position& root, std::vector<Move>& pv,
                                        const DfPnSolver* hint_solver = nullptr,
                                        uint64_t step_nodes = 150000,
                                        double step_ms = 300.0,
                                        double total_budget_ms = 1500.0) {
            if (pv.size() < 3) return false;
            auto t_start = std::chrono::steady_clock::now();
            bool changed = false;
            int k = static_cast<int>(pv.size()) - 3;
            while (k >= 0) {
                double used_ms = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - t_start).count();
                if (used_ms >= total_budget_ms) break;
                Position cur = root;
                std::vector<uint64_t> prefix_path;
                prefix_path.reserve(static_cast<size_t>(k) + 32);
                for (int i = 0; i < k; ++i) {
                    prefix_path.push_back(nominal_key(cur));
                    cur.do_move(pv[static_cast<size_t>(i)]);
                }
                int rem = static_cast<int>(pv.size()) - k;
                if (cur.side != BLACK || rem < 3) { k -= 2; continue; }
                bool shortened_here = false;
                while (rem >= 3) {
                    double rem_total = total_budget_ms - std::chrono::duration<double, std::milli>(
                        std::chrono::steady_clock::now() - t_start).count();
                    if (rem_total <= 5.0) break;
                    int d = rem - 2;
                    NominalExclusionSolver ns(step_nodes, std::min(step_ms, rem_total), hint_solver, -1);
                    Position cpos = cur;
                    std::vector<uint64_t> cpath = prefix_path;
                    NominalOutcome no = ns.mid_nominal_or(cpos, INF_PN - 1, INF_PN - 1, d, cpath);
                    if (ns.aborted_ || no.pn != 0) break;
                    Position epos = cur;
                    std::vector<uint64_t> epath = prefix_path;
                    Eval ev = ns.extract_dfpn_pv_or(epos, d, epath);
                    if (ns.aborted_ || !ev.mated || ev.pv.empty() || static_cast<int>(ev.pv.size()) >= rem) break;
                    // Ensure EVERY ancestor AND-node (k - 1, k - 3, ..., 1) has no longer-resisting defense
                    bool all_ancestors_ok = true;
                    for (int j = k - 1; j >= 1; j -= 2) {
                        Position ppos = root;
                        std::vector<uint64_t> ppath;
                        ppath.reserve(static_cast<size_t>(j) + 32);
                        for (int i = 0; i < j; ++i) {
                            ppath.push_back(nominal_key(ppos));
                            ppos.do_move(pv[static_cast<size_t>(i)]);
                        }
                        int anc_limit = (k - j) + static_cast<int>(ev.pv.size());
                        NominalOutcome pno = ns.mid_nominal_and(ppos, INF_PN - 1, INF_PN - 1, anc_limit, ppath);
                        if (ns.aborted_ || pno.pn != 0) {
                            all_ancestors_ok = false;
                            break;
                        }
                    }
                    if (!all_ancestors_ok) break;
                    std::vector<Move> cand;
                    cand.reserve(static_cast<size_t>(k) + ev.pv.size());
                    cand.insert(cand.end(), pv.begin(), pv.begin() + k);
                    cand.insert(cand.end(), ev.pv.begin(), ev.pv.end());
                    if (!verify_line_modulo(root, cand)) break;
                    pv = std::move(cand);
                    rem = static_cast<int>(ev.pv.size());
                    shortened_here = true;
                    changed = true;
                }
                if (shortened_here) {
                    k = static_cast<int>(pv.size()) - 3;
                } else {
                    k -= 2;
                }
            }
            return changed;
        }

    private:
        struct Eval {
            bool mated = false;
            int plies = 0;
            int surplus_count = 0;
            std::vector<Move> pv;
        };

        struct MateEntry {
            int plies = 0;
            int surplus_count = 0;
            std::vector<Move> pv;
        };

        struct FutileKey {
            uint64_t pos_key = 0;
            uint32_t move_v = 0;
            bool operator==(const FutileKey& o) const {
                return pos_key == o.pos_key && move_v == o.move_v;
            }
        };

        struct FutileKeyHash {
            size_t operator()(const FutileKey& k) const {
                return static_cast<size_t>(k.pos_key ^ (static_cast<uint64_t>(k.move_v) * 0x9E3779B97F4A7C15ULL));
            }
        };

        struct FutileEntry {
            int bound = 0;
            bool any_path = false;
            std::vector<uint64_t> sorted_path;
        };

        enum class InterKind { FUTILE, MEANINGFUL, ESCAPE };

        struct InterResult {
            InterKind kind = InterKind::ESCAPE;
            Eval eval;
        };

        static constexpr size_t MAX_MEMO_ENTRIES = 250000;

        uint64_t max_nodes_;
        uint64_t sakui_probe_nodes_ = 0;
        uint64_t sakui_promo_probe_nodes_ = 0;
        uint64_t sakui_1c_probe_nodes_ = 0;
        double max_ms_;
        const DfPnSolver* hint_solver_ = nullptr;
        static constexpr uint64_t TIE_BREAK_NODES = 2000; // cap of one same-length interposition tie-break
        uint64_t tie_nodes_left_;                         // allowance for all of them, outside max_nodes_
        int max_surplus_ = -1; // -1: unrestricted (Phase 1), >= 0: require terminal surplus_count <= max_surplus_
        NominalExclusionSolver* futility_oracle_ = nullptr;
        int target_len_ = 0;
        std::chrono::steady_clock::time_point t0_;
        uint64_t nodes_ = 0;
        static constexpr uint64_t SAKUI_PROMO_RESERVE = 60000ULL;
        enum class NomAbortReason : uint8_t {
            NONE = 0,
            NODE_LIMIT,
            TIME_LIMIT,
            EXTERNAL_STOP,
            OTHER
        };
        uint64_t same_to_probe_budget_ = 100000;
        uint64_t sakui_1c_abs_max_nodes_ = 0;
        bool sakui_1c_ceiling_active_ = false;
        bool enable_1c_ = true;
        uint64_t rep_events_ = 0;
        uint64_t undecided_events_ = 0;
        bool aborted_ = false;
        NomAbortReason abort_reason_ = NomAbortReason::NONE;

        void clear_abort() {
            aborted_ = false;
            abort_reason_ = NomAbortReason::NONE;
        }

        void set_abort(NomAbortReason reason) {
            if (!aborted_) {
                aborted_ = true;
                abort_reason_ = reason;
            } else if (abort_reason_ == NomAbortReason::NONE || abort_reason_ == NomAbortReason::NODE_LIMIT) {
                if (reason != NomAbortReason::NONE) abort_reason_ = reason;
            }
        }

        NomAbortReason check_global_stop_now() {
            if (hint_solver_) {
                if (hint_solver_->external_stop_ &&
                    hint_solver_->external_stop_->load(std::memory_order_relaxed)) {
                    set_abort(NomAbortReason::EXTERNAL_STOP);
                    return NomAbortReason::EXTERNAL_STOP;
                }
                if (hint_solver_->has_deadline_ &&
                    std::chrono::steady_clock::now() >= hint_solver_->deadline_) {
                    set_abort(NomAbortReason::TIME_LIMIT);
                    return NomAbortReason::TIME_LIMIT;
                }
            }
            auto dt = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - t0_).count();
            if (dt >= max_ms_) {
                set_abort(NomAbortReason::TIME_LIMIT);
                return NomAbortReason::TIME_LIMIT;
            }
            return NomAbortReason::NONE;
        }
        struct alignas(64) FailCluster {
            uint64_t key[4] = {0, 0, 0, 0};
            int16_t plies[4] = {0, 0, 0, 0};
        };
        static constexpr size_t FAIL_CLUSTERS = (1u << 15); // 131072 entries (2 MB), lazy-allocated
        static constexpr size_t FAIL_MASK = FAIL_CLUSTERS - 1;
        std::unique_ptr<FailCluster[]> fail_table_;
        Move killer_def_[128][2] = {};
        std::unordered_map<uint64_t, MateEntry> mate_memo_;
        std::unordered_map<FutileKey, FutileEntry, FutileKeyHash> futile_cache_;
        std::unordered_map<StateKey, bool, StateKeyHash> modulo_memo_;
        std::unordered_map<uint64_t, Move> main_line_;  // attacker's moves on the line lower_line_surplus chose
        std::unordered_map<uint64_t, int> line_fail_;  // (position, n) -> r with no main line leaving <= r pieces

        // --- Bounded df-pn+ state for D_nominal search ---
        struct NominalOutcome {
            uint32_t pn = 1;
            uint32_t dn = 1;
            uint16_t plies = 0;
            Move best_move = Move::none();
            bool path_dep = false;
        };
        struct NominalTTEntry {
            uint64_t key = 0;
            uint32_t pn = 1;
            uint32_t dn = 1;
            Move best_move = Move::none();
            uint16_t plies_left = 0;
            uint8_t status = ST_EMPTY;
            uint8_t pad = 0;
        };
        static constexpr size_t NTT_WAYS = 4;
        // Table size scales with the node budget given at construction (lazy-allocated on first store):
        // the default budget keeps the historical 2^17 clusters (16 MB); long nominal searches (tens of
        // millions of nodes, many distinct (position, plies_left) pairs) thrash a 16 MB table and re-expand
        // evicted subtrees, so they get up to 2^20 clusters (128 MB).
        static constexpr size_t NTT_MIN_CLUSTERS = (1u << 17);
        static constexpr size_t NTT_MAX_CLUSTERS = (1u << 20);
        static constexpr uint64_t NTT_NODES_PER_CLUSTER = 32;
        static size_t ntt_clusters_for_budget(uint64_t max_nodes) {
            size_t c = NTT_MIN_CLUSTERS;
            while (c < NTT_MAX_CLUSTERS && static_cast<uint64_t>(c) * NTT_NODES_PER_CLUSTER < max_nodes) c <<= 1;
            return c;
        }
        size_t ntt_mask_ = NTT_MIN_CLUSTERS - 1;
        struct alignas(128) NTTCluster {
            NominalTTEntry e[NTT_WAYS];
        };
        std::unique_ptr<NTTCluster[]> ntt_;
        struct NominalProofVal {
            uint16_t plies = 0;
            Move best_move = Move::none();
        };
        std::unordered_map<uint64_t, NominalProofVal> nproof_;

        bool ntt_probe_disproven_only(uint64_t key, uint16_t plies_left) const {
            if (!ntt_ || key == 0) return false;
            const auto& cl = ntt_[key & ntt_mask_];
            for (size_t i = 0; i < NTT_WAYS; ++i) {
                const auto& e = cl.e[i];
                if (e.status == ST_DISPROVEN && e.key == key && e.plies_left >= plies_left) {
                    return true;
                }
            }
            return false;
        }

        bool ntt_probe(uint64_t key, uint16_t plies_left, NominalOutcome& out) const {
            if (key == 0) return false;
            if (futility_oracle_ != nullptr && futility_oracle_->ntt_probe_disproven_only(key, plies_left)) {
                out = {INF_PN, 0, plies_left, Move::none(), false};
                return true;
            }
            if (!ntt_) return false;
            const auto& cl = ntt_[key & ntt_mask_];
            bool has_working = false;
            for (size_t i = 0; i < NTT_WAYS; ++i) {
                const auto& e = cl.e[i];
                if (e.status == ST_EMPTY || e.key != key) continue;
                if (e.status == ST_PROVEN && e.plies_left <= plies_left) {
                    out = {0, INF_PN, e.plies_left, e.best_move, false};
                    return true;
                }
                if (e.status == ST_DISPROVEN && e.plies_left >= plies_left) {
                    out = {INF_PN, 0, e.plies_left, Move::none(), false};
                    return true;
                }
                if (e.status == ST_WORKING && e.plies_left == plies_left) {
                    out = {e.pn, e.dn, e.plies_left, e.best_move, false};
                    has_working = true;
                }
            }
            return has_working;
        }

        bool nproof_probe(uint64_t key, uint16_t plies_left, NominalOutcome& out) const {
            if (ntt_probe(key, plies_left, out) && out.pn == 0) return true;
            auto it = nproof_.find(key);
            if (it != nproof_.end() && it->second.plies <= plies_left) {
                out = {0, INF_PN, it->second.plies, it->second.best_move, false};
                return true;
            }
            return false;
        }

        void ntt_store(uint64_t key, uint16_t plies_left, uint32_t pn, uint32_t dn,
                       Move best_move, EntryStatus st) {
            if (key == 0) return;
            if (st == ST_PROVEN) {
                auto it = nproof_.find(key);
                if (it == nproof_.end()) {
                    if (nproof_.size() < MAX_MEMO_ENTRIES) {
                        nproof_.emplace(key, NominalProofVal{plies_left, best_move});
                    }
                } else if (plies_left < it->second.plies ||
                           (plies_left == it->second.plies && it->second.best_move.is_none() && !best_move.is_none())) {
                    it->second.plies = plies_left;
                    if (!best_move.is_none()) it->second.best_move = best_move;
                }
            }
            if (!ntt_) ntt_ = std::make_unique<NTTCluster[]>(ntt_mask_ + 1);
            auto& cl = ntt_[key & ntt_mask_];
            for (size_t i = 0; i < NTT_WAYS; ++i) {
                auto& e = cl.e[i];
                if (e.status == ST_EMPTY || e.key != key) continue;
                if (st == ST_PROVEN && e.status == ST_PROVEN) {
                    if (plies_left < e.plies_left ||
                        (plies_left == e.plies_left && e.best_move.is_none() && !best_move.is_none())) {
                        e.plies_left = plies_left;
                        if (!best_move.is_none()) e.best_move = best_move;
                    }
                    return;
                }
                if (st == ST_DISPROVEN && e.status == ST_DISPROVEN) {
                    if (plies_left > e.plies_left) e.plies_left = plies_left;
                    return;
                }
                if (e.plies_left == plies_left) {
                    if (st == ST_WORKING && (e.status == ST_PROVEN || e.status == ST_DISPROVEN)) return;
                    e.pn = pn; e.dn = dn;
                    if (!best_move.is_none()) e.best_move = best_move;
                    e.status = st;
                    return;
                }
            }
            size_t victim = 0;
            int best_sc = std::numeric_limits<int>::max();
            for (size_t i = 0; i < NTT_WAYS; ++i) {
                if (cl.e[i].status == ST_EMPTY) { victim = i; break; }
                int sc = (cl.e[i].status == ST_PROVEN || cl.e[i].status == ST_DISPROVEN) ? 10000 : 0;
                sc += static_cast<int>(cl.e[i].plies_left) * 10;
                if (sc < best_sc) { best_sc = sc; victim = i; }
            }
            auto& dst = cl.e[victim];
            dst.key = key; dst.pn = pn; dst.dn = dn;
            dst.best_move = best_move; dst.plies_left = plies_left; dst.status = st;
        }

        // Collapsed-capture futility test (the first half of check_futile_dfpn): some checking capture on
        // d.to() mates at once, or mates within `thr` plies once the captured piece is handed back to the
        // defender (i.e. without using it). Returns 1 = futile, 0 = not shown futile, -1 = the position
        // after d repeats the path or the search aborted (the caller must not probe d further).
        // futile_cache_ also records interpositions that merely do not last longer than the real defences; with
        // use_cache == false only the capture test itself counts.
        int check_strip_futile_dfpn(Position& pos, uint64_t key0, Move d, int thr, std::vector<uint64_t>& path,
                                    bool use_cache = true) {
            if (check_abort()) return -1;
            if (use_cache) {
                auto it = futile_cache_.find(FutileKey{key0, d.v});
                if (it != futile_cache_.end() && it->second.bound <= thr &&
                    (it->second.any_path || path_is_subset(path, it->second.sorted_path))) {
                    return 1;
                }
            }
            uint64_t rep0 = rep_events_;
            uint64_t und0 = undecided_events_;
            pos.do_move(d);
            uint64_t dk = nominal_key(pos);
            if (path_contains(path, dk)) {
                rep_events_++;
                pos.undo_move(d);
                return -1;
            }
            path.push_back(dk);
            MoveList checks;
            pos.generate_checks(checks);
            for (Move cap : checks) {
                if (cap.is_drop() || cap.to() != d.to()) continue;
                pos.do_move(cap);
                if (!pos.has_any_evasion(WHITE)) {
                    pos.undo_move(cap);
                    path.pop_back();
                    pos.undo_move(d);
                    note_futile(key0, d, 0, path, rep0, und0);
                    return 1;
                }
                if (thr >= 2) {
                    PieceType cap_pt = unpromote_pt(cap.captured_pt());
                    Hand saved_bh = pos.hand[BLACK];
                    Hand saved_wh = pos.hand[WHITE];
                    if (cap_pt != PT_NONE && hand_count(saved_bh, cap_pt) > 0) {
                        pos.hand[BLACK] = hand_sub(saved_bh, cap_pt);
                        pos.hand[WHITE] = hand_add(saved_wh, cap_pt);
                    }
                    uint64_t ck = nominal_key(pos);
                    if (!path_contains(path, ck)) {
                        NominalOutcome sub = mid_nominal_and(pos, INF_PN - 1, INF_PN - 1, thr, path);
                        pos.hand[BLACK] = saved_bh;
                        pos.hand[WHITE] = saved_wh;
                        pos.undo_move(cap);
                        if (aborted_) { path.pop_back(); pos.undo_move(d); return -1; }
                        if (sub.pn == 0) {
                            path.pop_back();
                            pos.undo_move(d);
                            note_futile(key0, d, sub.plies, path, rep0, und0);
                            return 1;
                        }
                    } else {
                        rep_events_++;
                        pos.hand[BLACK] = saved_bh;
                        pos.hand[WHITE] = saved_wh;
                        pos.undo_move(cap);
                    }
                } else {
                    pos.undo_move(cap);
                }
            }
            path.pop_back();
            pos.undo_move(d);
            return 0;
        }

        bool check_futile_dfpn(Position& pos, uint64_t key0, Move d, int l0, std::vector<uint64_t>& path) {
            // 1. Collapsed capture on d.to(): futile only if attacker still mates in <= l0 WITHOUT using the captured piece
            int sf = check_strip_futile_dfpn(pos, key0, d, l0, path);
            if (sf != 0) return sf > 0;
            // 2. General futility probe (any check mating in <= l0 - 1 plies => total <= l0)
            if (l0 >= 2) {
                uint64_t rep0 = rep_events_;
                uint64_t und0 = undecided_events_;
                pos.do_move(d);
                NominalOutcome sub = mid_nominal_or(pos, INF_PN - 1, INF_PN - 1, l0 - 1, path);
                pos.undo_move(d);
                if (aborted_) return false;
                if (sub.pn == 0) {
                    note_futile(key0, d, sub.plies + 1, path, rep0, und0);
                    return true;
                }
            }
            return false;
        }

        // Futility of interposition d against threshold `thr` for the ascending-length scan below. Phase 2
        // solvers (surplus-constrained) delegate to their Phase 1 oracle, as for the l0 test.
        // Returns 1 = futile, 0 = not futile, -1 = aborted.
        int strip_futile_at(Position& pos, uint64_t key0, Move d, int thr, std::vector<uint64_t>& path) {
            NominalExclusionSolver* fo = (futility_oracle_ != nullptr) ? futility_oracle_ : this;
            int r = fo->check_strip_futile_dfpn(pos, key0, d, thr, path);
            if (fo->aborted_) { set_abort(fo->abort_reason_ != NomAbortReason::NONE ? fo->abort_reason_ : NomAbortReason::OTHER); return -1; }
            return (r > 0) ? 1 : 0;
        }

        NominalOutcome mid_nominal_or(Position& pos, uint32_t th_pn, uint32_t th_dn, int plies_left,
                                      std::vector<uint64_t>& path) {
            if (check_abort()) return {1, 1, 0, Move::none(), true};
            if (plies_left <= 0) return {INF_PN, 0, 0, Move::none(), false};
            if (max_surplus_ >= 0 && hand_total(pos.hand[BLACK]) - (plies_left + 1) / 2 > max_surplus_) {
                return {INF_PN, 0, static_cast<uint16_t>(plies_left), Move::none(), false};
            }
            const uint64_t key0 = nominal_key(pos);
            const uint16_t upl = static_cast<uint16_t>(plies_left);
            NominalOutcome cached;
            if (ntt_probe(key0, upl, cached)) {
                if (cached.pn == 0 || cached.dn == 0 || cached.pn >= th_pn || cached.dn >= th_dn) {
                    return cached;
                }
            }
            if (plies_left >= 3 && is_strictly_disproven(pos)) {
                ntt_store(key0, 10000, INF_PN, 0, Move::none(), ST_DISPROVEN);
                return {INF_PN, 0, 10000, Move::none(), false};
            }

            MoveList checks;
            pos.generate_checks(checks);
            if (checks.overflowed) { set_abort(NomAbortReason::OTHER); return {1, 1, 0, Move::none(), true}; }  // per-child arrays are MoveList::CAP-sized
            if (checks.empty()) {
                ntt_store(key0, 10000, INF_PN, 0, Move::none(), ST_DISPROVEN);
                return {INF_PN, 0, 10000, Move::none(), false};
            }

            // Instant 1-ply mate check (also handles plies_left == 1 completely)
            for (Move m : checks) {
                pos.do_move(m);
                bool mated = !pos.has_any_evasion(WHITE);
                int sur_r = mated ? hand_total(pos.hand[BLACK]) : 0;
                pos.undo_move(m);
                if (mated) {
                    if (max_surplus_ >= 0 && static_cast<int>(path.size()) + 1 >= target_len_ && sur_r > max_surplus_) {
                        continue;
                    }
                    ntt_store(key0, 1, 0, INF_PN, m, ST_PROVEN);
                    return {0, INF_PN, 1, m, false};
                }
            }
            if (plies_left == 1) {
                bool any_undecided = false;
                for (Move m : checks) {
                    pos.do_move(m);
                    if (has_distant_slider_check(pos)) {
                        MoveList evas;
                        pos.generate_evasions(evas);
                        bool has_real = false;
                        for (Move e : evas) { if (!is_interposition(pos, e)) { has_real = true; break; } }
                        if (!has_real) {
                            int mv = mate_modulo_verdict(pos);
                            if (mv == 1) {
                                int sur_r = hand_total(pos.hand[BLACK]);
                                pos.undo_move(m);
                                if (max_surplus_ >= 0 && static_cast<int>(path.size()) + 1 >= target_len_ && sur_r > max_surplus_) {
                                    continue;
                                }
                                ntt_store(key0, 1, 0, INF_PN, m, ST_PROVEN);
                                return {0, INF_PN, 1, m, false};
                            }
                            if (mv < 0) any_undecided = true;
                        }
                    }
                    pos.undo_move(m);
                }
                if (!any_undecided && !aborted_) {
                    ntt_store(key0, 1, INF_PN, 0, Move::none(), ST_DISPROVEN);
                }
                return {INF_PN, 0, 1, Move::none(), any_undecided};
            }

            path.push_back(key0);
            const size_t n = checks.inline_size();
            uint32_t c_pn[MoveList::CAP];
            uint32_t c_dn[MoveList::CAP];
            uint16_t c_pl[MoveList::CAP];
            uint8_t c_pdep[MoveList::CAP];
            const uint16_t child_pl = static_cast<uint16_t>(plies_left - 1);
            Move hint = (plies_left >= 3) ? lookup_hint_move(pos, plies_left) : Move::none();
            bool has_hint = false;
            if (!hint.is_none()) {
                for (size_t i = 0; i < n; ++i) {
                    if (checks[i] == hint) {
                        if (i != 0) std::swap(checks[0], checks[i]);
                        has_hint = true;
                        break;
                    }
                }
            }

            for (size_t i = 0; i < n; ++i) {
                c_pdep[i] = 0;
                c_pl[i] = child_pl;
                uint64_t chash = pos.child_board_hash(checks[i]);
                Hand chand = pos.child_black_hand(checks[i]);
                uint64_t ck = nominal_key(chash, chand, WHITE);
                if (path_contains(path, ck)) {
                    rep_events_++;
                    c_pn[i] = INF_PN; c_dn[i] = 0; c_pdep[i] = 1;
                    continue;
                }
                NominalOutcome co;
                if (ntt_probe(ck, child_pl, co)) {
                    c_pn[i] = co.pn; c_dn[i] = co.dn; c_pl[i] = co.plies;
                } else if (plies_left >= 5 && is_strictly_disproven(chash, chand)) {
                    c_pn[i] = INF_PN; c_dn[i] = 0;
                } else {
                    auto init = hint_solver_ ? hint_solver_->initial_pndn(pos, checks[i]) : std::pair<uint32_t, uint32_t>{1u, 1u};
                    c_pn[i] = (has_hint && i == 0) ? 1u : (has_hint ? init.first + 1u : init.first);
                    c_dn[i] = init.second;
                }
            }

            while (!aborted_) {
                auto sc = scan_min2_and_sum(c_pn, c_dn, n);
                uint32_t cur_pn = sc.min1, cur_dn = sc.sum;
                size_t best_idx = sc.best_idx;
                if (best_idx >= MoveList::CAP) __builtin_unreachable();

                if (cur_pn == 0) {
                    uint16_t proven_pl = static_cast<uint16_t>(c_pl[best_idx] + 1);
                    path.pop_back();
                    ntt_store(key0, proven_pl, 0, INF_PN, checks[best_idx], ST_PROVEN);
                    return {0, INF_PN, proven_pl, checks[best_idx], false};
                }
                if (cur_dn == 0) {
                    bool any_pdep = false;
                    for (size_t i = 0; i < n; ++i) if (c_pdep[i]) { any_pdep = true; break; }
                    path.pop_back();
                    if (!any_pdep) ntt_store(key0, upl, INF_PN, 0, Move::none(), ST_DISPROVEN);
                    return {INF_PN, 0, upl, Move::none(), any_pdep};
                }
                if (cur_pn >= th_pn || cur_dn >= th_dn) {
                    path.pop_back();
                    ntt_store(key0, upl, cur_pn, cur_dn, checks[best_idx], ST_WORKING);
                    return {cur_pn, cur_dn, upl, checks[best_idx], false};
                }

                uint32_t next_th = (sc.min2 >= INF_PN) ? INF_PN : sat_add(sc.min2, std::max<uint32_t>(1u, sc.min2 >> 3));
                uint32_t child_th_pn = std::min(th_pn, next_th);
                uint32_t child_th_dn = (th_dn >= INF_PN) ? INF_PN : sat_add(th_dn - cur_dn, c_dn[best_idx]);

                pos.do_move(checks[best_idx]);
                NominalOutcome ch = mid_nominal_and(pos, child_th_pn, child_th_dn, plies_left - 1, path);
                pos.undo_move(checks[best_idx]);

                c_pn[best_idx] = ch.pn;
                c_dn[best_idx] = ch.dn;
                c_pl[best_idx] = ch.plies;
                c_pdep[best_idx] = ch.path_dep ? 1 : 0;
            }
            path.pop_back();
            return {1, 1, upl, Move::none(), true};
        }

        // OR-node after an interposition d (Phase 1): unifies normal checks (budget plies_left - 1)
        // and collapsed-capture futility checks (budget max(plies_left - 1, l0)) in a single df-pn+ node.
        NominalOutcome mid_nominal_inter_or(Position& pos, uint32_t th_pn, uint32_t th_dn,
                                            int plies_left, Move d, int l0,
                                            uint64_t parent_key0, std::vector<uint64_t>& path,
                                            bool& out_futile, bool& out_strip_futile) {
            out_futile = false;
            out_strip_futile = false;
            if (check_abort()) return {1, 1, 0, Move::none(), true};
            const uint64_t key0 = nominal_key(pos);
            const uint16_t upl = static_cast<uint16_t>(plies_left);
            const int norm_child_pl = plies_left - 1;
            const int cap_budget = std::min(l0, plies_left + 1);
            const bool extra_cap_budget = (cap_budget > norm_child_pl);
            const uint64_t rep0 = rep_events_;
            const uint64_t und0 = undecided_events_;

            MoveList checks;
            pos.generate_checks(checks);
            if (checks.empty()) {
                ntt_store(key0, 10000, INF_PN, 0, Move::none(), ST_DISPROVEN);
                return {INF_PN, 0, 10000, Move::none(), false};
            }

            // Instant mate-in-1 / immediate collapsed-capture check
            for (Move m : checks) {
                pos.do_move(m);
                bool no_ev = !pos.has_any_evasion(WHITE);
                bool is_cap = (!m.is_drop() && m.to() == d.to());
                bool strip_mate1 = false;
                if (no_ev && is_cap && pos.king_sq[BLACK] == SQ_NONE) {
                    strip_mate1 = !has_interpose_square(pos);
                    if (!strip_mate1 && d.is_drop()) {
                        PieceType dpt = d.drop_pt();
                        Hand saved_bh = pos.hand[BLACK];
                        Hand saved_wh = pos.hand[WHITE];
                        if (hand_count(saved_bh, dpt) > 0) {
                            pos.hand[BLACK] = hand_sub(saved_bh, dpt);
                            pos.hand[WHITE] = hand_add(saved_wh, dpt);
                        }
                        strip_mate1 = !pos.has_any_evasion(WHITE);
                        pos.hand[BLACK] = saved_bh;
                        pos.hand[WHITE] = saved_wh;
                    }
                }
                pos.undo_move(m);
                if (no_ev) {
                    ntt_store(key0, 1, 0, INF_PN, m, ST_PROVEN);
                    if (strip_mate1 || 2 <= l0) {
                        out_futile = true;
                        if (strip_mate1) out_strip_futile = true;
                        note_futile(parent_key0, d, 0, path, rep0, und0);
                        return {0, INF_PN, 0, m, false};
                    }
                    return {0, INF_PN, 1, m, false};
                }
            }
            if (plies_left == 1 && cap_budget == 0) {
                bool any_undecided = false;
                for (Move m : checks) {
                    pos.do_move(m);
                    bool slider = has_distant_slider_check(pos);
                    int mv = slider ? mate_modulo_verdict(pos) : 0;
                    pos.undo_move(m);
                    if (mv == 1) {
                        ntt_store(key0, 1, 0, INF_PN, m, ST_PROVEN);
                        if (!m.is_drop() && m.to() == d.to()) {
                            out_futile = true;
                            note_futile(parent_key0, d, 0, path, rep0, und0);
                            return {0, INF_PN, 0, m, false};
                        }
                        return {0, INF_PN, 1, m, false};
                    }
                    if (mv < 0) any_undecided = true;
                }
                if (!any_undecided && !aborted_) {
                    ntt_store(key0, 1, INF_PN, 0, Move::none(), ST_DISPROVEN);
                }
                return {INF_PN, 0, 1, Move::none(), any_undecided};
            }

            path.push_back(key0);
            constexpr size_t INTER_CAP = MoveList::CAP + 16;
            Move c_move[INTER_CAP];
            uint32_t c_pn[INTER_CAP];
            uint32_t c_dn[INTER_CAP];
            uint16_t c_pl[INTER_CAP];
            uint16_t c_budget[INTER_CAP];
            uint8_t c_strip[INTER_CAP];
            uint8_t c_pdep[INTER_CAP];

            const size_t nchecks = checks.size();
            Move hint = (norm_child_pl >= 2) ? lookup_hint_move(pos, std::max(norm_child_pl, cap_budget) + 1) : Move::none();
            bool has_prio = false;
            for (size_t i = 0; i < nchecks; ++i) {
                if ((!checks[i].is_drop() && checks[i].to() == d.to()) || (!hint.is_none() && checks[i] == hint)) {
                    has_prio = true;
                    break;
                }
            }

            size_t n = 0;
            auto add_child = [&](Move m, uint16_t cb, bool strip_cap, bool prio) {
                if (n >= INTER_CAP) return;
                size_t idx = n++;
                c_move[idx] = m;
                c_budget[idx] = cb;
                c_pl[idx] = cb;
                c_strip[idx] = strip_cap ? 1 : 0;
                c_pdep[idx] = 0;
                uint64_t chash = pos.child_board_hash(m);
                Hand chand = pos.child_black_hand(m);
                if (strip_cap) {
                    PieceType cap_pt = unpromote_pt(m.captured_pt());
                    if (cap_pt != PT_NONE && hand_count(chand, cap_pt) > 0) {
                        chand = hand_sub(chand, cap_pt);
                    }
                }
                uint64_t ck = nominal_key(chash, chand, WHITE);
                if (path_contains(path, ck)) {
                    rep_events_++;
                    c_pn[idx] = INF_PN; c_dn[idx] = 0; c_pdep[idx] = 1;
                    return;
                }
                NominalOutcome co;
                if (ntt_probe(ck, cb, co)) {
                    c_pn[idx] = co.pn; c_dn[idx] = co.dn; c_pl[idx] = co.plies;
                } else if (cb >= 4 && is_strictly_disproven(chash, chand)) {
                    c_pn[idx] = INF_PN; c_dn[idx] = 0;
                } else {
                    auto init = hint_solver_ ? hint_solver_->initial_pndn(pos, m) : std::pair<uint32_t, uint32_t>{1u, 1u};
                    c_pn[idx] = prio ? 1u : (has_prio ? init.first + 1u : init.first);
                    c_dn[idx] = init.second;
                }
            };

            const bool need_extra_strip = (cap_budget > norm_child_pl && cap_budget >= 2);
            for (size_t i = 0; i < nchecks; ++i) {
                bool is_cap = (!checks[i].is_drop() && checks[i].to() == d.to());
                if (is_cap && need_extra_strip) {
                    // Only add a separate stripped-hand futility child when l0 > norm_child_pl;
                    // when l0 <= norm_child_pl, disproving the normal child dominates the stripped child.
                    add_child(checks[i], static_cast<uint16_t>(cap_budget), true, true);
                }
                if (norm_child_pl >= 2) {
                    bool prio = is_cap || (!hint.is_none() && checks[i] == hint);
                    add_child(checks[i], static_cast<uint16_t>(norm_child_pl), false, prio);
                }
            }

            if (n == 0) {
                path.pop_back();
                ntt_store(key0, upl, INF_PN, 0, Move::none(), ST_DISPROVEN);
                return {INF_PN, 0, upl, Move::none(), false};
            }

            while (!aborted_) {
                auto sc = scan_min2_and_sum(c_pn, c_dn, n);
                uint32_t cur_pn = sc.min1, cur_dn = sc.sum;
                size_t best_idx = sc.best_idx;

                if (cur_pn == 0) {
                    uint16_t ch_pl = c_pl[best_idx];
                    Move best_m = c_move[best_idx];
                    if (c_strip[best_idx]) {
                        path.pop_back();
                        out_futile = true;
                        out_strip_futile = true;
                        note_futile(parent_key0, d, static_cast<int>(ch_pl), path, rep0, und0);
                        if (static_cast<int>(ch_pl) <= norm_child_pl) {
                            ntt_store(key0, static_cast<uint16_t>(ch_pl + 1), 0, INF_PN, best_m, ST_PROVEN);
                        }
                        return {0, INF_PN, 0, best_m, false};
                    }
                    uint16_t proven_pl = static_cast<uint16_t>(ch_pl + 1);
                    if (static_cast<int>(proven_pl) + 1 <= l0) {
                        ntt_store(key0, proven_pl, 0, INF_PN, best_m, ST_PROVEN);
                        path.pop_back();
                        out_futile = true;
                        note_futile(parent_key0, d, static_cast<int>(proven_pl) + 1, path, rep0, und0);
                        return {0, INF_PN, 0, best_m, false};
                    }
                    // Borderline collapsed capture when l0 <= norm_child_pl (ch_pl == l0 or l0 - 1):
                    // test stripped-hand futility within parent thresholds.
                    if (!best_m.is_drop() && best_m.to() == d.to() && static_cast<int>(ch_pl) <= l0 && l0 >= 2) {
                        pos.do_move(best_m);
                        PieceType cap_pt = unpromote_pt(best_m.captured_pt());
                        Hand saved_bh = pos.hand[BLACK];
                        Hand saved_wh = pos.hand[WHITE];
                        if (cap_pt != PT_NONE && hand_count(saved_bh, cap_pt) > 0) {
                            pos.hand[BLACK] = hand_sub(saved_bh, cap_pt);
                            pos.hand[WHITE] = hand_add(saved_wh, cap_pt);
                        }
                        uint64_t ck_wo = nominal_key(pos);
                        bool is_stripped_futile = false;
                        bool strip_suspended = false;
                        NominalOutcome sub_wo{INF_PN, 0, static_cast<uint16_t>(l0), Move::none(), false};
                        int stripped_bound = static_cast<int>(ch_pl);
                        if (!path_contains(path, ck_wo)) {
                            sub_wo = mid_nominal_and(pos, th_pn, th_dn, l0, path);
                            if (!aborted_) {
                                if (sub_wo.pn == 0) {
                                    is_stripped_futile = true;
                                    stripped_bound = static_cast<int>(sub_wo.plies);
                                } else if (sub_wo.dn > 0) {
                                    strip_suspended = true;
                                }
                            }
                        } else {
                            rep_events_++;
                        }
                        pos.hand[BLACK] = saved_bh;
                        pos.hand[WHITE] = saved_wh;
                        pos.undo_move(best_m);
                        if (aborted_) { path.pop_back(); return {1, 1, upl, Move::none(), true}; }
                        if (is_stripped_futile) {
                            path.pop_back();
                            out_futile = true;
                            out_strip_futile = true;
                            note_futile(parent_key0, d, stripped_bound, path, rep0, und0);
                            return {0, INF_PN, 0, best_m, false};
                        }
                        if (strip_suspended) {
                            path.pop_back();
                            return {sub_wo.pn, sub_wo.dn, upl, best_m, false};
                        }
                    }
                    ntt_store(key0, proven_pl, 0, INF_PN, best_m, ST_PROVEN);
                    path.pop_back();
                    return {0, INF_PN, proven_pl, best_m, false};
                }
                if (cur_dn == 0) {
                    bool any_pdep = false;
                    for (size_t i = 0; i < n; ++i) if (c_pdep[i]) { any_pdep = true; break; }
                    path.pop_back();
                    if (!any_pdep) ntt_store(key0, upl, INF_PN, 0, Move::none(), ST_DISPROVEN);
                    return {INF_PN, 0, upl, Move::none(), any_pdep};
                }
                if (cur_pn >= th_pn || cur_dn >= th_dn) {
                    path.pop_back();
                    if (!extra_cap_budget && !c_strip[best_idx]) {
                        ntt_store(key0, upl, cur_pn, cur_dn, c_move[best_idx], ST_WORKING);
                    }
                    return {cur_pn, cur_dn, upl, c_move[best_idx], false};
                }

                uint32_t next_th = (sc.min2 >= INF_PN) ? INF_PN : sat_add(sc.min2, std::max<uint32_t>(1u, sc.min2 >> 3));
                uint32_t child_th_pn = std::min(th_pn, next_th);
                uint32_t child_th_dn = (th_dn >= INF_PN) ? INF_PN : sat_add(th_dn - cur_dn, c_dn[best_idx]);

                Move bm = c_move[best_idx];
                pos.do_move(bm);
                Hand saved_bh = pos.hand[BLACK];
                Hand saved_wh = pos.hand[WHITE];
                if (c_strip[best_idx]) {
                    PieceType cap_pt = unpromote_pt(bm.captured_pt());
                    if (cap_pt != PT_NONE && hand_count(saved_bh, cap_pt) > 0) {
                        pos.hand[BLACK] = hand_sub(saved_bh, cap_pt);
                        pos.hand[WHITE] = hand_add(saved_wh, cap_pt);
                    }
                }
                NominalOutcome ch = mid_nominal_and(pos, child_th_pn, child_th_dn, static_cast<int>(c_budget[best_idx]), path);
                if (c_strip[best_idx]) {
                    pos.hand[BLACK] = saved_bh;
                    pos.hand[WHITE] = saved_wh;
                }
                pos.undo_move(bm);

                c_pn[best_idx] = ch.pn;
                c_dn[best_idx] = ch.dn;
                c_pl[best_idx] = ch.plies;
                c_pdep[best_idx] = ch.path_dep ? 1 : 0;
            }
            path.pop_back();
            return {1, 1, upl, Move::none(), true};
        }

        NominalOutcome mid_nominal_and(Position& pos, uint32_t th_pn, uint32_t th_dn, int plies_left,
                                       std::vector<uint64_t>& path) {
            if (check_abort()) return {1, 1, 0, Move::none(), true};
            if (!pos.in_check(WHITE)) return {INF_PN, 0, 0, Move::none(), false};

            const uint64_t key0 = nominal_key(pos);
            const uint16_t upl = static_cast<uint16_t>(plies_left);
            NominalOutcome cached;
            if (ntt_probe(key0, upl, cached)) {
                if (cached.pn == 0 || cached.dn == 0 || cached.pn >= th_pn || cached.dn >= th_dn) {
                    return cached;
                }
            }
            if (plies_left >= 4 && is_strictly_disproven(pos)) {
                ntt_store(key0, 10000, INF_PN, 0, Move::none(), ST_DISPROVEN);
                return {INF_PN, 0, 10000, Move::none(), false};
            }

            MoveList evasions;
            pos.generate_evasions(evasions);
            if (evasions.overflowed) { set_abort(NomAbortReason::OTHER); return {1, 1, 0, Move::none(), true}; }  // per-child arrays are MoveList::CAP-sized
            if (evasions.empty()) {
                int sur_r = hand_total(pos.hand[BLACK]);
                if (max_surplus_ >= 0 && static_cast<int>(path.size()) >= target_len_ && sur_r > max_surplus_) {
                    return {INF_PN, 0, 0, Move::none(), true};
                }
                ntt_store(key0, 0, 0, INF_PN, Move::none(), ST_PROVEN);
                return {0, INF_PN, 0, Move::none(), false};
            }

            MoveList real, inters;
            for (Move m : evasions) {
                if (is_interposition(pos, m)) inters.push_back(m);
                else real.push_back(m);
            }

            if (real.empty()) {
                int mv = mate_modulo_verdict(pos);
                if (mv == 1) {
                    int sur_r = hand_total(pos.hand[BLACK]);
                    if (max_surplus_ >= 0 && static_cast<int>(path.size()) >= target_len_ && sur_r > max_surplus_) {
                        return {INF_PN, 0, 0, Move::none(), true};
                    }
                    ntt_store(key0, 0, 0, INF_PN, Move::none(), ST_PROVEN);
                    return {0, INF_PN, 0, Move::none(), false};
                }
                if (mv < 0) {
                    undecided_events_++;
                    return {INF_PN, 0, upl, Move::none(), true};
                }
            }

            if (plies_left < 2) {
                ntt_store(key0, upl, INF_PN, 0, Move::none(), ST_DISPROVEN);
                return {INF_PN, 0, upl, Move::none(), false};
            }

            path.push_back(key0);
            const uint16_t child_pl = static_cast<uint16_t>(plies_left - 1);
            int l0 = 0;

            // Stage A: df-pn over real defences (king moves & captures of checking piece)
            if (!real.empty()) {
                const size_t nr = real.inline_size();
                uint32_t c_pn[MoveList::CAP];
                uint32_t c_dn[MoveList::CAP];
                uint16_t c_pl[MoveList::CAP];
                uint8_t c_pdep[MoveList::CAP];

                for (size_t i = 0; i < nr; ++i) {
                    c_pdep[i] = 0;
                    c_pl[i] = child_pl;
                    uint64_t dhash = pos.child_board_hash(real[i]);
                    Hand dhand = pos.child_black_hand(real[i]);
                    uint64_t dk = nominal_key(dhash, dhand, BLACK);
                    if (path_contains(path, dk)) {
                        rep_events_++;
                        path.pop_back();
                        return {INF_PN, 0, upl, Move::none(), true};
                    }
                    NominalOutcome co;
                    if (ntt_probe(dk, child_pl, co)) {
                        c_pn[i] = co.pn; c_dn[i] = co.dn; c_pl[i] = co.plies;
                    } else if (plies_left >= 4 && is_strictly_disproven(dhash, dhand)) {
                        path.pop_back();
                        ntt_store(key0, upl, INF_PN, 0, Move::none(), ST_DISPROVEN);
                        return {INF_PN, 0, upl, Move::none(), false};
                    } else {
                        auto init = hint_solver_ ? hint_solver_->initial_pndn(pos, real[i]) : std::pair<uint32_t, uint32_t>{1u, 1u};
                        c_pn[i] = init.first; c_dn[i] = init.second;
                    }
                }

                while (!aborted_) {
                    auto sc = scan_min2_and_sum(c_dn, c_pn, nr);
                    uint32_t cur_dn = sc.min1, cur_pn = sc.sum;
                    size_t best_idx = sc.best_idx;

                    if (cur_pn == 0) break; // All real defences proven!
                    if (cur_dn == 0) {
                        bool pdep = (c_pdep[best_idx] != 0);
                        path.pop_back();
                        if (!pdep) ntt_store(key0, upl, INF_PN, 0, Move::none(), ST_DISPROVEN);
                        return {INF_PN, 0, upl, Move::none(), pdep};
                    }
                    if (cur_pn >= th_pn || cur_dn >= th_dn) {
                        path.pop_back();
                        ntt_store(key0, upl, cur_pn, cur_dn, Move::none(), ST_WORKING);
                        return {cur_pn, cur_dn, upl, Move::none(), false};
                    }

                    uint32_t next_th = (sc.min2 >= INF_PN) ? INF_PN : sat_add(sc.min2, std::max<uint32_t>(1u, sc.min2 >> 3));
                    uint32_t child_th_pn = (th_pn >= INF_PN) ? INF_PN : sat_add(th_pn - cur_pn, c_pn[best_idx]);
                    uint32_t child_th_dn = std::min(th_dn, next_th);

                    pos.do_move(real[best_idx]);
                    NominalOutcome ch = mid_nominal_or(pos, child_th_pn, child_th_dn, plies_left - 1, path);
                    pos.undo_move(real[best_idx]);

                    c_pn[best_idx] = ch.pn;
                    c_dn[best_idx] = ch.dn;
                    c_pl[best_idx] = ch.plies;
                    c_pdep[best_idx] = ch.path_dep ? 1 : 0;
                }
                if (aborted_) { path.pop_back(); return {1, 1, upl, Move::none(), true}; }
                for (size_t i = 0; i < nr; ++i) {
                    l0 = std::max(l0, static_cast<int>(c_pl[i]) + 1);
                }
            }

            if (inters.empty()) {
                path.pop_back();
                ntt_store(key0, static_cast<uint16_t>(l0), 0, INF_PN, Move::none(), ST_PROVEN);
                return {0, INF_PN, static_cast<uint16_t>(l0), Move::none(), false};
            }

            // Stage B: interpositions with exact l0 known (lazy df-pn+ via mid_nominal_inter_or)
            MoveList active_inters;
            uint32_t i_pn[MoveList::CAP];
            uint32_t i_dn[MoveList::CAP];
            uint16_t i_pl[MoveList::CAP];
            uint8_t i_pdep[MoveList::CAP];
            uint8_t i_futile[MoveList::CAP];
            uint8_t i_def[MoveList::CAP];
            // Interpositions not mated within the budget that are futile against the full budget: their fate
            // is decided only after the ascending-length scan, against the longest counted defence (which may be
            // another interposition, not just the real defences behind l0).
            MoveList deferred;
            bool deferred_pdep = false;
            // A futility threshold above l0 is reachable only when some other defence can reach plies_left.
            const bool can_defer = (l0 < plies_left);
            // Returns true when d (disproven within the budget) is futile at the full budget and so must be
            // deferred; false when the AND node is disproven by d. Sets `pdep_out` for the disproof.
            auto try_defer = [&](Move d, bool child_pdep, bool& pdep_out) -> bool {
                pdep_out = child_pdep;
                if (!can_defer) return false;
                uint64_t rep_t = rep_events_, und_t = undecided_events_;
                int f = strip_futile_at(pos, key0, d, plies_left, path);
                if (f > 0) {
                    deferred.push_back(d);
                    deferred_pdep = deferred_pdep || child_pdep;
                    return true;
                }
                if (rep_events_ != rep_t || undecided_events_ != und_t) pdep_out = true;
                return false;
            };

            const bool single_king = (pos.king_sq[BLACK] == SQ_NONE);
            const Square wksq = pos.king_sq[WHITE];
            const int wkx = sq_x(wksq), wky = sq_y(wksq);
            int8_t instant_sq[81];
            std::memset(instant_sq, -1, sizeof(instant_sq));
            for (Move d : inters) {
                if (aborted_) { path.pop_back(); return {1, 1, upl, Move::none(), true}; }
                if (hint_solver_ && single_king && d.is_drop()) {
                    Square sq = d.to();
                    if (std::max(std::abs(sq_x(sq) - wkx), std::abs(sq_y(sq) - wky)) == 1) {
                        if (instant_sq[sq] < 0) {
                            instant_sq[sq] = !hint_solver_->find_instant_mudaai_cap(pos, d).is_none() ? 1 : 0;
                        }
                        if (instant_sq[sq] == 1) {
                            if (futility_oracle_ == nullptr) {
                                note_futile(key0, d, 0, path, rep_events_, undecided_events_);
                            }
                            continue;
                        }
                    }
                }
                if (futility_oracle_ != nullptr) {
                    bool fut = futility_oracle_->check_futile_dfpn(pos, key0, d, l0, path);
                    if (futility_oracle_->aborted_) { set_abort(futility_oracle_->abort_reason_ != NomAbortReason::NONE ? futility_oracle_->abort_reason_ : NomAbortReason::OTHER); path.pop_back(); return {1, 1, upl, Move::none(), true}; }
                    if (fut) continue;
                } else {
                    auto it = futile_cache_.find(FutileKey{key0, d.v});
                    if (it != futile_cache_.end() && it->second.bound <= l0 &&
                        (it->second.any_path || path_is_subset(path, it->second.sorted_path))) {
                        continue;
                    }
                }

                uint64_t rep0 = rep_events_;
                uint64_t und0 = undecided_events_;
                uint64_t dhash = pos.child_board_hash(d);
                Hand dhand = pos.child_black_hand(d);
                uint64_t dk = nominal_key(dhash, dhand, BLACK);
                if (path_contains(path, dk)) {
                    rep_events_++;
                    path.pop_back();
                    return {INF_PN, 0, upl, Move::none(), true};
                }

                NominalOutcome co;
                bool has_co = ntt_probe(dk, child_pl, co);
                if (has_co && co.pn == 0) {
                    int dpl = static_cast<int>(co.plies) + 1;
                    if (dpl <= l0) {
                        if (futility_oracle_ == nullptr) {
                            note_futile(key0, d, dpl, path, rep0, und0);
                        }
                        continue;
                    }
                    size_t k = active_inters.size();
                    active_inters.push_back(d);
                    i_pn[k] = 0; i_dn[k] = INF_PN; i_pl[k] = co.plies;
                    i_pdep[k] = 0; i_futile[k] = 0; i_def[k] = 0;
                    continue;
                }
                if (has_co && co.dn == 0 && (futility_oracle_ != nullptr || l0 < plies_left)) {
                    bool pdep = false;
                    if (try_defer(d, false, pdep)) continue;
                    if (aborted_) { path.pop_back(); return {1, 1, upl, Move::none(), true}; }
                    path.pop_back();
                    if (!pdep) ntt_store(key0, upl, INF_PN, 0, Move::none(), ST_DISPROVEN);
                    return {INF_PN, 0, upl, Move::none(), pdep};
                }

                size_t k = active_inters.size();
                active_inters.push_back(d);
                i_pdep[k] = 0;
                i_futile[k] = 0;
                i_def[k] = 0;
                i_pl[k] = child_pl;
                if (has_co && co.dn > 0) {
                    i_pn[k] = co.pn; i_dn[k] = co.dn; i_pl[k] = co.plies;
                } else {
                    i_pn[k] = 1; i_dn[k] = 1;
                }
            }

            const size_t ni = active_inters.size();
            int max_meaningful_pl = l0;
            if (ni > 0) {
                while (!aborted_) {
                    auto sc = scan_min2_and_sum(i_dn, i_pn, ni);
                    uint32_t cur_dn = sc.min1, cur_pn = sc.sum;
                    size_t best_idx = sc.best_idx;

                    if (cur_pn == 0) break;
                    if (cur_dn == 0) {
                        bool pdep = (i_pdep[best_idx] != 0);
                        path.pop_back();
                        if (!pdep) ntt_store(key0, upl, INF_PN, 0, Move::none(), ST_DISPROVEN);
                        return {INF_PN, 0, upl, Move::none(), pdep};
                    }
                    if (cur_pn >= th_pn || cur_dn >= th_dn) {
                        path.pop_back();
                        ntt_store(key0, upl, cur_pn, cur_dn, Move::none(), ST_WORKING);
                        return {cur_pn, cur_dn, upl, Move::none(), false};
                    }

                    uint32_t next_th = (sc.min2 >= INF_PN) ? INF_PN : sat_add(sc.min2, std::max<uint32_t>(1u, sc.min2 >> 3));
                    uint32_t child_th_pn = (th_pn >= INF_PN) ? INF_PN : sat_add(th_pn - cur_pn, i_pn[best_idx]);
                    uint32_t child_th_dn = std::min(th_dn, next_th);

                    bool is_fut = false;
                    bool is_strip_fut = false;
                    uint64_t iter_rep0 = rep_events_;
                    uint64_t iter_und0 = undecided_events_;
                    Move cur_d = active_inters[best_idx];
                    pos.do_move(cur_d);
                    NominalOutcome ch = (futility_oracle_ == nullptr)
                        ? mid_nominal_inter_or(pos, child_th_pn, child_th_dn, plies_left - 1, cur_d, l0, key0, path, is_fut, is_strip_fut)
                        : mid_nominal_or(pos, child_th_pn, child_th_dn, plies_left - 1, path);
                    pos.undo_move(cur_d);

                    i_pn[best_idx] = ch.pn;
                    i_dn[best_idx] = ch.dn;
                    i_pl[best_idx] = ch.plies;
                    i_pdep[best_idx] = ch.path_dep ? 1 : 0;
                    i_futile[best_idx] = is_fut ? 1 : 0;
                    if (ch.dn == 0 && ch.pn != 0) {
                        bool pdep = false;
                        if (try_defer(cur_d, ch.path_dep, pdep)) {
                            i_pn[best_idx] = 0;
                            i_dn[best_idx] = INF_PN;
                            i_def[best_idx] = 1;
                            continue;
                        }
                        if (aborted_) break;
                        path.pop_back();
                        if (!pdep) ntt_store(key0, upl, INF_PN, 0, Move::none(), ST_DISPROVEN);
                        return {INF_PN, 0, upl, Move::none(), pdep};
                    }
                    // Same-square drop futility propagation: if cur_d was proven futile via a stripped-hand
                    // capture (independent of the dropped piece type), every other drop on cur_d.to() is futile.
                    if (is_strip_fut && ch.pn == 0 && cur_d.is_drop() && single_king && futility_oracle_ == nullptr) {
                        Square dsq = cur_d.to();
                        for (size_t j = 0; j < ni; ++j) {
                            if (j == best_idx || i_pn[j] == 0) continue;
                            if (active_inters[j].is_drop() && active_inters[j].to() == dsq) {
                                i_pn[j] = 0;
                                i_dn[j] = INF_PN;
                                i_pl[j] = 0;
                                i_pdep[j] = 0;
                                i_futile[j] = 1;
                                note_futile(key0, active_inters[j], l0, path, iter_rep0, iter_und0);
                            }
                        }
                    }
                }
                if (aborted_) { path.pop_back(); return {1, 1, upl, Move::none(), true}; }
            }

            // Ascending-length scan: an interposition counts only if it outlasts every shorter counted defence v
            // and is not futile against v. Judging it against l0 (real defences) alone let a futile interposition
            // count whenever the defender had a longer meaningful interposition elsewhere (a near interposition
            // captured by the checker, after which the same meaningful 中合 follows), adding two plies and leaving
            // the captured piece unused in the attacker's hand. Interpositions not mated within the budget are
            // decided last, against the final v.
            {
                uint16_t order[MoveList::CAP];
                size_t nc = 0;
                for (size_t k = 0; k < ni; ++k) {
                    if (i_futile[k] || i_def[k]) continue;
                    int dpl = static_cast<int>(i_pl[k]) + 1;
                    if (dpl <= l0) {
                        if (futility_oracle_ == nullptr) {
                            note_futile(key0, active_inters[k], dpl, path, rep_events_, undecided_events_);
                        }
                        continue;
                    }
                    order[nc++] = static_cast<uint16_t>(k);
                }
                std::stable_sort(order, order + nc, [&](uint16_t a, uint16_t b) { return i_pl[a] < i_pl[b]; });
                const uint64_t rep_s = rep_events_;
                const uint64_t und_s = undecided_events_;
                int v = l0;
                for (size_t j = 0; j < nc; ++j) {
                    const size_t k = order[j];
                    int dpl = static_cast<int>(i_pl[k]) + 1;
                    if (dpl <= v) {
                        if (futility_oracle_ == nullptr) {
                            note_futile(key0, active_inters[k], dpl, path, rep_events_, undecided_events_);
                        }
                        continue;
                    }
                    if (v > l0) {
                        int f = strip_futile_at(pos, key0, active_inters[k], v, path);
                        if (f < 0) { path.pop_back(); return {1, 1, upl, Move::none(), true}; }
                        if (f > 0) continue;
                    }
                    v = dpl;
                }
                for (Move d : deferred) {
                    int f = (v > l0) ? strip_futile_at(pos, key0, d, v, path) : 0;
                    if (f < 0) { path.pop_back(); return {1, 1, upl, Move::none(), true}; }
                    if (f == 0) {
                        bool pdep = deferred_pdep || rep_events_ != rep_s || undecided_events_ != und_s;
                        path.pop_back();
                        if (!pdep) ntt_store(key0, upl, INF_PN, 0, Move::none(), ST_DISPROVEN);
                        return {INF_PN, 0, upl, Move::none(), pdep};
                    }
                }
                max_meaningful_pl = v;
            }

            path.pop_back();
            ntt_store(key0, static_cast<uint16_t>(max_meaningful_pl), 0, INF_PN, Move::none(), ST_PROVEN);
            return {0, INF_PN, static_cast<uint16_t>(max_meaningful_pl), Move::none(), false};
        }

        Eval extract_dfpn_pv_or(Position& pos, int plies_left, std::vector<uint64_t>& path) {
            if (check_abort() || plies_left <= 0) return {};
            uint64_t key0 = nominal_key(pos);
            path.push_back(key0);

            MoveList checks;
            pos.generate_checks(checks);
            // Prioritize proven winning move from nproof_ / ntt_
            NominalOutcome no;
            Move pmove = Move::none();
            if (nproof_probe(key0, static_cast<uint16_t>(plies_left), no) && !no.best_move.is_none()) {
                pmove = no.best_move;
            }
            if (!pmove.is_none()) {
                for (size_t i = 0; i < checks.size(); ++i) {
                    if (checks[i] == pmove) { if (i != 0) std::swap(checks[0], checks[i]); break; }
                }
            }

            bool has_best = false;
            Eval best;
            for (Move m : checks) {
                pos.do_move(m);
                if (!pos.has_any_evasion(WHITE)) {
                    int sur_r = hand_total(pos.hand[BLACK]);
                    pos.undo_move(m);
                    if (max_surplus_ >= 0 && static_cast<int>(path.size()) >= target_len_ && sur_r > max_surplus_) {
                        continue;
                    }
                    if (!has_best || 1 < best.plies || (1 == best.plies && sur_r < best.surplus_count)) {
                        has_best = true;
                        best = {true, 1, sur_r, {m}};
                        if (best.surplus_count == 0) {
                            path.pop_back();
                            return best;
                        }
                    }
                    continue;
                }
                int sub_limit = plies_left - 1;
                if (has_best) {
                    sub_limit = (best.surplus_count > 0) ? (best.plies - 1) : (best.plies - 3);
                    if (sub_limit < 0) {
                        pos.undo_move(m);
                        continue;
                    }
                }
                uint64_t ck = nominal_key(pos);
                if (path_contains(path, ck)) {
                    pos.undo_move(m);
                    continue;
                }
                // Only recurse into children proven in ntt_/nproof_ (or pmove)
                NominalOutcome co;
                bool child_ok = (!has_best && m == pmove) ||
                                nproof_probe(ck, static_cast<uint16_t>(sub_limit), co) ||
                                (sub_limit == 0 && has_distant_slider_check(pos));
                if (!child_ok) {
                    pos.undo_move(m);
                    continue;
                }
                Eval sub = extract_dfpn_pv_and(pos, sub_limit, path);
                pos.undo_move(m);
                if (aborted_) { path.pop_back(); return {}; }
                if (sub.mated) {
                    int cand_plies = sub.plies + 1;
                    if (!has_best || cand_plies < best.plies ||
                        (cand_plies == best.plies && sub.surplus_count < best.surplus_count)) {
                        has_best = true;
                        best.mated = true;
                        best.plies = cand_plies;
                        best.surplus_count = sub.surplus_count;
                        best.pv.clear();
                        best.pv.reserve(sub.pv.size() + 1);
                        best.pv.push_back(m);
                        best.pv.insert(best.pv.end(), sub.pv.begin(), sub.pv.end());
                        if (best.plies <= 1 && best.surplus_count == 0) {
                            path.pop_back();
                            return best;
                        }
                    }
                }
            }
            path.pop_back();
            if (has_best) return best;
            return {};
        }

        Eval extract_dfpn_pv_and(Position& pos, int plies_left, std::vector<uint64_t>& path) {
            if (check_abort()) return {};
            if (!pos.in_check(WHITE)) return {};
            MoveList evasions;
            pos.generate_evasions(evasions);
            if (evasions.empty()) {
                int sur_r = hand_total(pos.hand[BLACK]);
                if (max_surplus_ >= 0 && static_cast<int>(path.size()) >= target_len_ && sur_r > max_surplus_) {
                    return {};
                }
                return {true, 0, sur_r, {}};
            }
            MoveList real, inters;
            for (Move m : evasions) {
                if (is_interposition(pos, m)) inters.push_back(m);
                else real.push_back(m);
            }
            if (real.empty() && mate_modulo_verdict(pos) == 1) {
                int sur_r = hand_total(pos.hand[BLACK]);
                if (max_surplus_ >= 0 && static_cast<int>(path.size()) >= target_len_ && sur_r > max_surplus_) {
                    return {};
                }
                return {true, 0, sur_r, {}};
            }
            if (plies_left < 2) return {};
            uint64_t key0 = nominal_key(pos);
            path.push_back(key0);
            bool has_best = false;
            Eval best;
            for (Move d : real) {
                pos.do_move(d);
                uint64_t dk = nominal_key(pos);
                if (path_contains(path, dk)) { pos.undo_move(d); path.pop_back(); return {}; }
                Eval sub = extract_dfpn_pv_or(pos, plies_left - 1, path);
                pos.undo_move(d);
                if (aborted_ || !sub.mated) { path.pop_back(); return {}; }
                int cand_plies = sub.plies + 1;
                if (!has_best || better_defence(cand_plies, sub.surplus_count, best.plies, best.surplus_count)) {
                    has_best = true;
                    best.mated = true;
                    best.plies = cand_plies;
                    best.surplus_count = sub.surplus_count;
                    best.pv.clear();
                    best.pv.reserve(sub.pv.size() + 1);
                    best.pv.push_back(d);
                    best.pv.insert(best.pv.end(), sub.pv.begin(), sub.pv.end());
                }
            }
            int l0 = has_best ? best.plies : 0;
            // Interpositions: same ascending-length scan as mid_nominal_and (see there).
            struct InterCand { Move d; Eval sub; int plies; };
            std::vector<InterCand> cands;
            MoveList deferred;
            for (Move d : inters) {
                NominalExclusionSolver* fo = (futility_oracle_ != nullptr) ? futility_oracle_ : this;
                if (fo->check_futile_dfpn(pos, key0, d, l0, path)) {
                    // It does not lengthen the line, but one that ties l0 and leaves fewer pieces is still the
                    // representative defence (same rule as enumerate_sakui_and). Only a tie-break, so it uses
                    // mates already proven and an allowance of its own: what it spends is not charged to the
                    // caller's budget, and running out keeps the line already found. It works on copies, so an
                    // abort leaves nothing to unwind.
                    if (l0 < 2 || best.surplus_count == 0 || tie_nodes_left_ == 0) continue;
                    Position tie_pos = pos;
                    tie_pos.do_move(d);
                    const uint64_t tk = nominal_key(tie_pos);
                    NominalOutcome co;
                    if (path_contains(path, tk) || !nproof_probe(tk, static_cast<uint16_t>(l0 - 1), co)) continue;
                    std::vector<uint64_t> tie_path = path;
                    const uint64_t saved_max_nodes = max_nodes_;
                    const uint64_t start_nodes = nodes_;
                    max_nodes_ = start_nodes + std::min(TIE_BREAK_NODES, tie_nodes_left_);
                    Eval sub = extract_dfpn_pv_or(tie_pos, l0 - 1, tie_path);
                    const uint64_t used = nodes_ - start_nodes;
                    tie_nodes_left_ -= std::min(used, tie_nodes_left_);
                    max_nodes_ = saved_max_nodes + used;
                    if (aborted_) {
                        if (abort_reason_ != NomAbortReason::NODE_LIMIT) { path.pop_back(); return {}; }
                        clear_abort();
                        continue;
                    }
                    if (sub.mated && better_defence(sub.plies + 1, sub.surplus_count, best.plies, best.surplus_count)) {
                        best.plies = sub.plies + 1;
                        best.surplus_count = sub.surplus_count;
                        best.pv.assign(1, d);
                        best.pv.insert(best.pv.end(), sub.pv.begin(), sub.pv.end());
                    }
                    continue;
                }
                if (fo->aborted_) { set_abort(fo->abort_reason_ != NomAbortReason::NONE ? fo->abort_reason_ : NomAbortReason::OTHER); path.pop_back(); return {}; }
                pos.do_move(d);
                uint64_t dk = nominal_key(pos);
                if (path_contains(path, dk)) { pos.undo_move(d); path.pop_back(); return {}; }
                Eval sub = extract_dfpn_pv_or(pos, plies_left - 1, path);
                pos.undo_move(d);
                if (aborted_) { path.pop_back(); return {}; }
                if (!sub.mated) {
                    if (l0 >= plies_left) { path.pop_back(); return {}; }
                    deferred.push_back(d);
                    continue;
                }
                int cand_plies = sub.plies + 1;
                if (cand_plies <= l0) continue;
                cands.push_back({d, std::move(sub), cand_plies});
            }
            std::stable_sort(cands.begin(), cands.end(),
                             [](const InterCand& a, const InterCand& b) { return a.plies < b.plies; });
            int v = l0;
            for (auto& c : cands) {
                if (c.plies < v) continue;
                // A tie cannot change the length; it is futile only if capturing it and mating without the
                // piece is itself a best line (threshold v - 2), so a 変同 defence keeps its surplus tie-break.
                const int thr = (c.plies > v) ? v : v - 2;
                if (thr > l0) {
                    int f = strip_futile_at(pos, key0, c.d, thr, path);
                    if (f < 0) { path.pop_back(); return {}; }
                    if (f > 0) continue;
                }
                if (has_best && !better_defence(c.plies, c.sub.surplus_count, best.plies, best.surplus_count)) continue;
                v = c.plies;
                has_best = true;
                best.mated = true;
                best.plies = c.plies;
                best.surplus_count = c.sub.surplus_count;
                best.pv.clear();
                best.pv.reserve(c.sub.pv.size() + 1);
                best.pv.push_back(c.d);
                best.pv.insert(best.pv.end(), c.sub.pv.begin(), c.sub.pv.end());
            }
            for (Move d : deferred) {
                int f = (v > l0) ? strip_futile_at(pos, key0, d, v, path) : 0;
                if (f <= 0) { path.pop_back(); return {}; }
            }
            path.pop_back();
            if (!has_best) return {};
            return best;
        }

        // --- Main line with the fewest pieces left (Phase 1 solver only) ---
        // Both sides prefer the smaller surplus among equally good moves (the attacker's preference is the
        // engine's existing rule), so the exact value is the minimum over all lines on which the attacker mates
        // as fast as possible and the defender resists as long as possible. find_line_or / find_line_and walk
        // exactly those lines and look for one that leaves at most r pieces.

        bool mated_within(Position& pos, int plies_left, std::vector<uint64_t>& path) {
            if (plies_left < 1) return false;
            NominalOutcome no = mid_nominal_or(pos, INF_PN - 1, INF_PN - 1, plies_left, path);
            return !aborted_ && no.pn == 0;
        }

        // Nominal length of the defence d (d itself included) if it is mated within `limit` plies, else 0.
        int defence_len(Position& pos, Move d, int limit, std::vector<uint64_t>& path) {
            pos.do_move(d);
            int n = limit - 1;
            const bool ok = mated_within(pos, n, path);
            while (ok && mated_within(pos, n - 2, path)) n -= 2;
            pos.undo_move(d);
            return (ok && !aborted_) ? n + 1 : 0;
        }

        // `pos` (attacker to move) is mated in exactly n plies.
        bool find_line_or(Position& pos, int n, int r, std::vector<uint64_t>& path, std::vector<Move>& pv) {
            if (check_abort()) return false;
            if (hand_total(pos.hand[BLACK]) - (n + 1) / 2 > r) return false;  // at most one drop per check
            const uint64_t key0 = nominal_key(pos);
            const uint64_t fkey = key0 ^ (static_cast<uint64_t>(n) * 0x94D049BB133111EBULL);
            if (auto it = line_fail_.find(fkey); it != line_fail_.end() && it->second >= r) return false;
            const uint64_t rep0 = rep_events_, und0 = undecided_events_;
            path.push_back(key0);
            MoveList checks;
            pos.generate_checks(checks);
            bool found = false;
            // Checks already proven by the length search first, then the rest.
            for (int pass = (n == 1) ? 1 : 0; pass < 2 && !found && !aborted_; ++pass) {
                for (Move m : checks) {
                    pos.do_move(m);
                    const uint64_t ck = nominal_key(pos);
                    NominalOutcome co;
                    if (path_contains(path, ck)) {
                        rep_events_++;
                    } else if (n == 1) {
                        bool mated = !pos.has_any_evasion(WHITE);
                        if (!mated && has_distant_slider_check(pos)) {
                            const int mv = mate_modulo_verdict(pos);
                            if (mv < 0) undecided_events_++;
                            mated = (mv == 1);
                        }
                        if (mated && hand_total(pos.hand[BLACK]) <= r) { pv.clear(); found = true; }
                    } else if (hand_total(pos.hand[BLACK]) - (n - 1) / 2 <= r &&
                               nproof_probe(ck, static_cast<uint16_t>(n - 1), co) == (pass == 0)) {
                        const bool mated = pass == 0 ||
                            mid_nominal_and(pos, INF_PN - 1, INF_PN - 1, n - 1, path).pn == 0;
                        found = mated && !aborted_ && find_line_and(pos, n - 1, r, path, pv);
                    }
                    pos.undo_move(m);
                    if (found) pv.insert(pv.begin(), m);
                    if (found || aborted_) break;
                }
            }
            path.pop_back();
            if (!found && !aborted_ && rep_events_ == rep0 && undecided_events_ == und0) {
                if (line_fail_.size() >= MAX_MEMO_ENTRIES) line_fail_.clear();
                line_fail_[fkey] = r;
            }
            return found;
        }

        // `pos` (defender to move) is mated in exactly n >= 2 plies: try every defence of that length.
        bool find_line_and(Position& pos, int n, int r, std::vector<uint64_t>& path, std::vector<Move>& pv) {
            if (check_abort()) return false;
            MoveList evasions, inters;
            pos.generate_evasions(evasions);
            const uint64_t key0 = nominal_key(pos);
            path.push_back(key0);
            auto try_defence = [&](Move d) {
                pos.do_move(d);
                bool ok = false;
                if (path_contains(path, nominal_key(pos))) rep_events_++;
                else ok = find_line_or(pos, n - 1, r, path, pv);
                pos.undo_move(d);
                if (ok) pv.insert(pv.begin(), d);
                return ok;
            };
            auto finish = [&](bool ok) { path.pop_back(); return ok; };

            int l0 = 0;  // longest real defence, as in mid_nominal_and
            for (Move d : evasions) {
                if (is_interposition(pos, d)) { inters.push_back(d); continue; }
                const int len = defence_len(pos, d, n, path);
                if (aborted_) return finish(false);
                l0 = std::max(l0, len);
                if (len == n && try_defence(d)) return finish(true);
            }

            if (l0 == n) {
                // Interpositions that last as long as the best real defence. The length search drops them, since
                // they cannot change the length, but the defender may prefer one that leaves fewer pieces.
                for (Move d : inters) {
                    if (check_strip_futile_dfpn(pos, key0, d, n, path, /*use_cache=*/false) != 0) continue;
                    if (!aborted_ && defence_len(pos, d, n, path) == n && try_defence(d)) return finish(true);
                    if (aborted_) return finish(false);
                }
                return finish(false);
            }

            // Same ascending-length scan as mid_nominal_and; defences not mated within n are futile there.
            struct Cand { Move d; int len; };
            std::vector<Cand> cands;
            for (Move d : inters) {
                if (strip_futile_at(pos, key0, d, l0, path) != 0) continue;
                const int len = defence_len(pos, d, n, path);
                if (aborted_) return finish(false);
                if (len > l0) cands.push_back({d, len});
            }
            std::stable_sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.len < b.len; });
            int v = l0;
            std::vector<Move> longest, ties;
            for (const Cand& c : cands) {
                if (c.len <= v) continue;
                if (v > l0 && strip_futile_at(pos, key0, c.d, v, path) != 0) continue;
                if (c.len < n) { v = c.len; continue; }
                longest.push_back(c.d);
                if (strip_futile_at(pos, key0, c.d, n - 2, path) == 0) ties.push_back(c.d);  // see extract_dfpn_pv_and
            }
            if (aborted_) return finish(false);
            for (Move d : ties.empty() ? longest : ties) {
                if (try_defence(d)) return finish(true);
                if (aborted_) break;
            }
            return finish(false);
        }

        // Lowers `surplus` (pieces left on the main line of length n from pos) to the exact minimum and stores
        // the line in pv. Returns false, leaving both untouched, if no better line was found within the budget.
        bool lower_line_surplus(Position pos, int n, std::vector<uint64_t> path, int& surplus, std::vector<Move>& pv) {
            bool improved = false;
            std::vector<Move> line;
            while (surplus > 0 && (pos.side == BLACK ? find_line_or(pos, n, surplus - 1, path, line)
                                                     : n >= 2 && find_line_and(pos, n, surplus - 1, path, line))) {
                surplus = compute_pv_surplus_count(pos, line);
                pv = line;
                improved = true;
            }
            return improved;
        }

        struct SakuiEnumRes {
            bool mated = false;
            bool path_dep = false;
            int plies = 0;
            int min_surplus = 999;
            std::vector<SakuiCandidate> cands;
        };

        SakuiEnumRes enumerate_sakui_or(Position& pos, int plies_left, std::vector<uint64_t>& path,
                                        size_t max_cands, bool& truncated,
                                        std::unordered_map<uint64_t, SakuiEnumRes>& memo) {
            if (check_abort()) { truncated = true; return {}; }
            struct CeilingGuard {
                bool& active;
                bool entered;
                ~CeilingGuard() { if (entered) active = false; }
            };
            bool entered_ceiling = false;
            if (enable_1c_ && !sakui_1c_ceiling_active_) {
                sakui_1c_abs_max_nodes_ = (max_nodes_ > SAKUI_PROMO_RESERVE)
                                              ? (max_nodes_ - SAKUI_PROMO_RESERVE)
                                              : 0ULL;
                sakui_1c_ceiling_active_ = true;
                entered_ceiling = true;
            }
            CeilingGuard ceiling_guard{sakui_1c_ceiling_active_, entered_ceiling};
            if (plies_left <= 0) return {};
            uint64_t key0 = nominal_key(pos);
            uint64_t mkey = key0 ^ (static_cast<uint64_t>(plies_left) * 0x9e3779b97f4a7c15ULL);
            auto mit = memo.find(mkey);
            if (mit != memo.end()) return mit->second;
            path.push_back(key0);

            MoveList checks;
            pos.generate_checks(checks);
            NominalOutcome no;
            Move pmove = Move::none();
            if (auto it = main_line_.find(key0); it != main_line_.end()) {
                pmove = it->second;
            } else if (nproof_probe(key0, static_cast<uint16_t>(plies_left), no) && !no.best_move.is_none()) {
                pmove = no.best_move;
            }
            if (!pmove.is_none()) {
                for (size_t i = 0; i < checks.size(); ++i) {
                    if (checks[i] == pmove) { if (i != 0) std::swap(checks[0], checks[i]); break; }
                }
            }

            // WP-5-1A: Enumerate all immediate mate-in-1 checks at the final OR ply.
            std::vector<SakuiCandidate> m1_cands;
            for (Move m : checks) {
                pos.do_move(m);
                bool mated = !pos.has_any_evasion(WHITE);
                int sur_r = hand_total(pos.hand[BLACK]);
                pos.undo_move(m);
                if (mated) {
                    if (max_surplus_ >= 0 && static_cast<int>(path.size()) >= target_len_ && sur_r > max_surplus_) {
                        continue;
                    }
                    m1_cands.push_back({{m}, 1, sur_r});
                }
            }
            if (!m1_cands.empty()) {
                std::stable_sort(m1_cands.begin(), m1_cands.end(),
                                 [](const SakuiCandidate& a, const SakuiCandidate& b) {
                                     return a.surplus_count < b.surplus_count;
                                 });
                bool local_trunc = false;
                if (m1_cands.size() > max_cands) {
                    m1_cands.resize(max_cands);
                    local_trunc = true;
                    truncated = true;
                }
                path.pop_back();
                SakuiEnumRes res;
                res.mated = true;
                res.plies = 1;
                res.min_surplus = m1_cands.front().surplus_count;
                res.cands = std::move(m1_cands);
                if (!local_trunc && memo.size() < 65536) memo[mkey] = res;
                return res;
            }

            bool local_path_dep = false;
            bool prior_sub_trunc = false;
            for (Move m : checks) {
                pos.do_move(m);
                if (!pos.has_any_evasion(WHITE)) {
                    pos.undo_move(m);
                    continue;
                }
                uint64_t ck = nominal_key(pos);
                if (path_contains(path, ck)) {
                    local_path_dep = true;
                    pos.undo_move(m);
                    continue;
                }
                NominalOutcome co;
                bool child_ok = (m == pmove) ||
                                nproof_probe(ck, static_cast<uint16_t>(plies_left - 1), co) ||
                                (plies_left == 1 && has_distant_slider_check(pos));
                if (!child_ok) {
                    pos.undo_move(m);
                    continue;
                }
                bool sub_trunc = false;
                SakuiEnumRes sub = enumerate_sakui_and(pos, plies_left - 1, path, max_cands, sub_trunc, memo);
                pos.undo_move(m);
                if (aborted_) { truncated = true; path.pop_back(); return {}; }
                if (sub.path_dep) local_path_dep = true;
                if (!sub.mated && sub_trunc) prior_sub_trunc = true;
                if (sub.mated) {
                    bool local_trunc = sub_trunc || prior_sub_trunc;
                    if (local_trunc) truncated = true;
                    SakuiEnumRes res;
                    res.mated = true;
                    res.plies = sub.plies + 1;
                    res.min_surplus = sub.min_surplus;
                    res.cands.reserve(sub.cands.size());
                    for (const auto& sc : sub.cands) {
                        SakuiCandidate nc;
                        nc.plies = sc.plies + 1;
                        nc.surplus_count = sc.surplus_count;
                        nc.enum_tier = sc.enum_tier;
                        nc.pv.reserve(sc.pv.size() + 1);
                        nc.pv.push_back(m);
                        nc.pv.insert(nc.pv.end(), sc.pv.begin(), sc.pv.end());
                        res.cands.push_back(std::move(nc));
                    }
                    // Priority order: (1) primary m (done), (2) WP-5-1B promo partner, (3) WP-5-1C same-to checks.
                    struct AltSpec { Move mv; bool is_promo; };
                    std::vector<AltSpec> alts;
                    Move promo_partner = Move::none();
                    if (!m.is_drop()) {
                        for (Move cm : checks) {
                            if (m.is_promo_partner(cm)) {
                                promo_partner = cm;
                                alts.push_back({cm, true});
                                break;
                            }
                        }
                    }
                    if (enable_1c_) {
                        for (Move cm : checks) {
                            if (cm == m || cm == promo_partner) continue;
                            if (cm.to() == m.to()) alts.push_back({cm, false});
                        }
                    }
                    for (const AltSpec& as : alts) {
                        if (!as.is_promo && res.cands.size() >= max_cands &&
                            res.cands.back().surplus_count == 0 && res.cands.back().enum_tier == 0) {
                            local_trunc = true;
                            truncated = true;
                            continue;
                        }
                        if (aborted_) {
                            local_trunc = true;
                            truncated = true;
                            break;
                        }
                        pos.do_move(as.mv);
                        if (pos.has_any_evasion(WHITE)) {
                            uint64_t pk = nominal_key(pos);
                            if (path_contains(path, pk)) {
                                // WP-5-1C v4 Fix 3: Path-dependent skip cannot be cached in memo as complete,
                                // kept distinct from budget truncation.
                                local_path_dep = true;
                            } else {
                                NominalOutcome pco;
                                PartnerProbeStatus pst = PartnerProbeStatus::ABORTED;
                                if (nproof_probe(pk, static_cast<uint16_t>(sub.plies), pco)) {
                                    pst = PartnerProbeStatus::PROVED;
                                } else {
                                    const uint64_t saved_max_nodes = max_nodes_;
                                    const bool saved_aborted = aborted_;
                                    const NomAbortReason saved_abort_reason = abort_reason_;
                                    uint64_t allowed = 0;
                                    if (as.is_promo) {
                                        if (nodes_ < saved_max_nodes) {
                                            allowed = std::min<uint64_t>(20000ULL, saved_max_nodes - nodes_);
                                        }
                                    } else {
                                        // WP-5-1C v4 Fix 1: Apply Phase-2 absolute 1C ceiling once (never re-subtract reserve).
                                        const uint64_t eff_1c_cap = std::min(saved_max_nodes, sakui_1c_abs_max_nodes_);
                                        if (same_to_probe_budget_ > 0 && nodes_ < eff_1c_cap) {
                                            allowed = std::min<uint64_t>({4000ULL, same_to_probe_budget_, eff_1c_cap - nodes_});
                                        }
                                    }
                                    if (allowed > 0) {
                                        const uint64_t before_nodes = nodes_;
                                        max_nodes_ = nodes_ + allowed;
                                        NominalOutcome pno = mid_nominal_and(pos, INF_PN - 1, INF_PN - 1, sub.plies, path);
                                        const uint64_t used = nodes_ - before_nodes;
                                        sakui_probe_nodes_ += used;
                                        if (!as.is_promo) {
                                            sakui_1c_probe_nodes_ += used;
                                            if (used >= same_to_probe_budget_) same_to_probe_budget_ = 0;
                                            else same_to_probe_budget_ -= used;
                                        } else {
                                            sakui_promo_probe_nodes_ += used;
                                        }
                                        // WP-5-1C v4 Fix 2: Recover from local cap ONLY if abort was strictly NODE_LIMIT
                                        // and an unmasked global stop check confirms no time/external stop fired.
                                        const bool hit_local_cap = aborted_ &&
                                                                   abort_reason_ == NomAbortReason::NODE_LIMIT &&
                                                                   nodes_ >= max_nodes_ &&
                                                                   nodes_ < saved_max_nodes;
                                        pst = classify_probe_outcome(aborted_, pno.pn, pno.dn);
                                        max_nodes_ = saved_max_nodes;
                                        if (hit_local_cap) {
                                            NomAbortReason gstop = check_global_stop_now();
                                            if (gstop == NomAbortReason::NONE) {
                                                aborted_ = saved_aborted;
                                                abort_reason_ = saved_abort_reason;
                                            } else {
                                                abort_reason_ = gstop;
                                            }
                                        }
                                    } else {
                                        pst = PartnerProbeStatus::ABORTED;
                                    }
                                }
                                if (pst == PartnerProbeStatus::ABORTED) {
                                    local_trunc = true;
                                    truncated = true;
                                } else if (pst == PartnerProbeStatus::PROVED) {
                                    const uint64_t saved_max_nodes2 = max_nodes_;
                                    const bool saved_aborted2 = aborted_;
                                    const NomAbortReason saved_abort_reason2 = abort_reason_;
                                    bool can_rec = true;
                                    if (!as.is_promo) {
                                        // WP-5-1C v4 Fix 1: Respect parent cap and Phase-2 absolute ceiling without re-subtracting reserve.
                                        const uint64_t eff_1c_cap = std::min(saved_max_nodes2, sakui_1c_abs_max_nodes_);
                                        if (same_to_probe_budget_ == 0 || nodes_ >= eff_1c_cap) {
                                            can_rec = false;
                                        } else {
                                            uint64_t rec_allowed = std::min<uint64_t>(
                                                same_to_probe_budget_, eff_1c_cap - nodes_);
                                            max_nodes_ = nodes_ + rec_allowed;
                                        }
                                    }
                                    if (!can_rec) {
                                        local_trunc = true;
                                        truncated = true;
                                    } else {
                                        // WP-5-1C Fix D: Subtract nodes already accounted by nested inner probes/recursions
                                        // so each explored node is counted once and promo vs 1C budget attribution stays exact.
                                        const uint64_t before_rec_nodes = nodes_;
                                        const uint64_t before_rec_probe = sakui_probe_nodes_;
                                        bool p_trunc = false;
                                        SakuiEnumRes sub_p = enumerate_sakui_and(pos, sub.plies, path, max_cands, p_trunc, memo);
                                        const uint64_t total_rec_nodes = nodes_ - before_rec_nodes;
                                        const uint64_t inner_probe_nodes = sakui_probe_nodes_ - before_rec_probe;
                                        const uint64_t net_rec_nodes = (total_rec_nodes > inner_probe_nodes)
                                                                           ? (total_rec_nodes - inner_probe_nodes)
                                                                           : 0ULL;
                                        if (!as.is_promo) {
                                            sakui_probe_nodes_ += net_rec_nodes;
                                            sakui_1c_probe_nodes_ += net_rec_nodes;
                                            if (net_rec_nodes >= same_to_probe_budget_) same_to_probe_budget_ = 0;
                                            else same_to_probe_budget_ -= net_rec_nodes;
                                        }
                                        const bool rec_aborted = aborted_;
                                        const bool hit_local_rec_cap = !as.is_promo &&
                                                                       aborted_ &&
                                                                       abort_reason_ == NomAbortReason::NODE_LIMIT &&
                                                                       nodes_ >= max_nodes_ &&
                                                                       nodes_ < saved_max_nodes2;
                                        max_nodes_ = saved_max_nodes2;
                                        if (hit_local_rec_cap) {
                                            NomAbortReason gstop = check_global_stop_now();
                                            if (gstop == NomAbortReason::NONE) {
                                                aborted_ = saved_aborted2;
                                                abort_reason_ = saved_abort_reason2;
                                            } else {
                                                abort_reason_ = gstop;
                                            }
                                        }
                                        if (sub_p.path_dep) local_path_dep = true;
                                        if (rec_aborted || p_trunc || (!sub_p.mated && !sub_p.path_dep)) {
                                            local_trunc = true;
                                            truncated = true;
                                        }
                                        if (!rec_aborted && sub_p.mated && sub_p.plies == sub.plies) {
                                            if (sub_p.min_surplus < res.min_surplus) res.min_surplus = sub_p.min_surplus;
                                            res.cands.reserve(res.cands.size() + sub_p.cands.size());
                                            for (const auto& sc : sub_p.cands) {
                                                SakuiCandidate nc;
                                                nc.plies = sc.plies + 1;
                                                nc.surplus_count = sc.surplus_count;
                                                nc.enum_tier = as.is_promo ? sc.enum_tier : static_cast<uint8_t>(1);
                                                nc.pv.reserve(sc.pv.size() + 1);
                                                nc.pv.push_back(as.mv);
                                                nc.pv.insert(nc.pv.end(), sc.pv.begin(), sc.pv.end());
                                                res.cands.push_back(std::move(nc));
                                            }
                                            std::stable_sort(res.cands.begin(), res.cands.end(),
                                                             [](const SakuiCandidate& a, const SakuiCandidate& b) {
                                                                 if (a.surplus_count != b.surplus_count) return a.surplus_count < b.surplus_count;
                                                                 return a.enum_tier < b.enum_tier;
                                                             });
                                            if (res.cands.size() > max_cands) {
                                                res.cands.resize(max_cands);
                                                local_trunc = true;
                                                truncated = true;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        pos.undo_move(as.mv);
                    }
                    res.path_dep = local_path_dep;
                    path.pop_back();
                    if (!aborted_ && !local_trunc && !local_path_dep && memo.size() < 65536) memo[mkey] = res;
                    return res;
                }
            }
            if (aborted_) truncated = true;
            path.pop_back();
            SakuiEnumRes empty_res;
            empty_res.path_dep = local_path_dep;
            return empty_res;
        }

        SakuiEnumRes enumerate_sakui_and(Position& pos, int plies_left, std::vector<uint64_t>& path,
                                         size_t max_cands, bool& truncated,
                                         std::unordered_map<uint64_t, SakuiEnumRes>& memo) {
            if (check_abort()) { truncated = true; return {}; }
            if (!pos.in_check(WHITE)) return {};
            MoveList evasions;
            pos.generate_evasions(evasions);
            if (evasions.empty()) {
                int sur_r = hand_total(pos.hand[BLACK]);
                if (max_surplus_ >= 0 && static_cast<int>(path.size()) >= target_len_ && sur_r > max_surplus_) {
                    return {};
                }
                SakuiEnumRes res;
                res.mated = true; res.plies = 0; res.min_surplus = sur_r;
                res.cands.push_back({{}, 0, sur_r});
                return res;
            }
            MoveList real, inters;
            for (Move m : evasions) {
                if (is_interposition(pos, m)) inters.push_back(m);
                else real.push_back(m);
            }
            if (real.empty() && mate_modulo_verdict(pos) == 1) {
                int sur_r = hand_total(pos.hand[BLACK]);
                if (max_surplus_ >= 0 && static_cast<int>(path.size()) >= target_len_ && sur_r > max_surplus_) {
                    return {};
                }
                SakuiEnumRes res;
                res.mated = true; res.plies = 0; res.min_surplus = sur_r;
                res.cands.push_back({{}, 0, sur_r});
                return res;
            }
            if (plies_left < 2) return {};
            uint64_t key0 = nominal_key(pos);
            path.push_back(key0);

            struct DefBranch {
                Move d;
                int plies;
                int min_surplus;
                bool trunc;
                std::vector<SakuiCandidate> cands;
            };
            std::vector<DefBranch> branches;
            branches.reserve(real.size() + inters.size());
            int max_plies = -1;
            bool local_path_dep = false;

            for (Move d : real) {
                pos.do_move(d);
                uint64_t dk = nominal_key(pos);
                if (path_contains(path, dk)) {
                    pos.undo_move(d); path.pop_back();
                    SakuiEnumRes r; r.path_dep = true; return r;
                }
                bool child_trunc = false;
                SakuiEnumRes sub = enumerate_sakui_or(pos, plies_left - 1, path, max_cands, child_trunc, memo);
                pos.undo_move(d);
                if (sub.path_dep) local_path_dep = true;
                if (aborted_ || !sub.mated) {
                    if (aborted_) truncated = true;
                    path.pop_back();
                    SakuiEnumRes r; r.path_dep = local_path_dep; return r;
                }
                int cand_plies = sub.plies + 1;
                if (cand_plies > max_plies) max_plies = cand_plies;
                branches.push_back({d, cand_plies, sub.min_surplus, child_trunc, std::move(sub.cands)});
            }
            int l0 = (max_plies >= 0) ? max_plies : 0;
            std::vector<DefBranch> inter_branches;
            MoveList deferred;
            int best_real_min_surplus = 999;
            for (const auto& b : branches) {
                if (b.plies == l0 && b.min_surplus < best_real_min_surplus) {
                    best_real_min_surplus = b.min_surplus;
                }
            }
            for (Move d : inters) {
                NominalExclusionSolver* fo = (futility_oracle_ != nullptr) ? futility_oracle_ : this;
                bool is_fut = fo->check_futile_dfpn(pos, key0, d, l0, path);
                if (fo->aborted_) { set_abort(fo->abort_reason_ != NomAbortReason::NONE ? fo->abort_reason_ : NomAbortReason::OTHER); truncated = true; path.pop_back(); return {}; }
                if (is_fut) {
                    // Same-length (== l0) interposition with strictly fewer surplus pieces (e.g. surplus=NO
                    // vs real's surplus=YES) can be a genuine 変同合駒 even though its length <= l0.
                    if (l0 < 2 || best_real_min_surplus <= 0) continue;
                    pos.do_move(d);
                    uint64_t dk = nominal_key(pos);
                    if (path_contains(path, dk)) {
                        local_path_dep = true;
                    } else {
                        NominalOutcome co;
                        bool ok_p = nproof_probe(dk, static_cast<uint16_t>(l0 - 1), co);
                        if (!ok_p) {
                            NominalOutcome no = mid_nominal_or(pos, INF_PN - 1, INF_PN - 1, l0 - 1, path);
                            ok_p = (!aborted_ && no.pn == 0);
                            if (!aborted_ && no.pn != 0 && no.dn != 0) {
                                // WP-5-1C v4 Fix 3: Undecided hendo check makes branch completeness unknown.
                                truncated = true;
                            }
                        }
                        if (ok_p) {
                            bool child_trunc = false;
                            SakuiEnumRes sub = enumerate_sakui_or(pos, l0 - 1, path, max_cands, child_trunc, memo);
                            if (sub.path_dep) local_path_dep = true;
                            if (!aborted_ && sub.mated && sub.plies + 1 == l0 &&
                                sub.min_surplus < best_real_min_surplus) {
                                branches.push_back({d, l0, sub.min_surplus, child_trunc, std::move(sub.cands)});
                            } else if (child_trunc) {
                                truncated = true;
                            }
                        }
                    }
                    pos.undo_move(d);
                    if (aborted_) { truncated = true; path.pop_back(); return {}; }
                    continue;
                }
                pos.do_move(d);
                uint64_t dk = nominal_key(pos);
                if (path_contains(path, dk)) {
                    pos.undo_move(d); path.pop_back();
                    SakuiEnumRes r; r.path_dep = true; return r;
                }
                bool child_trunc = false;
                SakuiEnumRes sub = enumerate_sakui_or(pos, plies_left - 1, path, max_cands, child_trunc, memo);
                pos.undo_move(d);
                if (aborted_) { truncated = true; path.pop_back(); return {}; }
                if (sub.path_dep) local_path_dep = true;
                if (!sub.mated) {
                    if (l0 >= plies_left) { path.pop_back(); SakuiEnumRes r; r.path_dep = local_path_dep; return r; }
                    deferred.push_back(d);
                    continue;
                }
                int cand_plies = sub.plies + 1;
                if (cand_plies < l0) continue;
                inter_branches.push_back({d, cand_plies, sub.min_surplus, child_trunc, std::move(sub.cands)});
            }
            // Same ascending-length scan as mid_nominal_and; same-length (変同) interpositions are kept when
            // they are not futile against the length they tie.
            std::stable_sort(inter_branches.begin(), inter_branches.end(),
                             [](const DefBranch& a, const DefBranch& b) { return a.plies < b.plies; });
            {
                int v = l0;
                for (auto& b : inter_branches) {
                    if (b.plies < v) continue;
                    const int thr = (b.plies > v) ? v : v - 2;  // ties: see extract_dfpn_pv_and
                    if (thr > l0) {
                        int f = strip_futile_at(pos, key0, b.d, thr, path);
                        if (f < 0) { truncated = true; path.pop_back(); return {}; }
                        if (f > 0) continue;
                    }
                    v = b.plies;
                    if (b.plies > max_plies) max_plies = b.plies;
                    branches.push_back(std::move(b));
                }
                for (Move d : deferred) {
                    int f = (v > l0) ? strip_futile_at(pos, key0, d, v, path) : 0;
                    if (f <= 0) { if (f < 0 || aborted_) truncated = true; path.pop_back(); return {}; }
                }
            }
            path.pop_back();
            if (max_plies < 0) return {};

            // Keep all same-length (変同) defender branches, ordered by minimum surplus first
            std::vector<DefBranch> tied;
            for (auto& b : branches) {
                if (b.plies == max_plies) tied.push_back(std::move(b));
            }
            if (tied.empty()) return {};
            std::stable_sort(tied.begin(), tied.end(), [](const DefBranch& a, const DefBranch& b) {
                return a.min_surplus < b.min_surplus;
            });

            SakuiEnumRes res;
            res.mated = true;
            res.path_dep = local_path_dep;
            res.plies = max_plies;
            res.min_surplus = tied.front().min_surplus;
            bool cap_hit = false;
            for (const auto& b : tied) {
                if (b.trunc) truncated = true;
                for (const auto& sc : b.cands) {
                    if (!enable_1c_ && res.cands.size() >= max_cands) {
                        cap_hit = true;
                        truncated = true;
                        break;
                    }
                    SakuiCandidate nc;
                    nc.plies = sc.plies + 1;
                    nc.surplus_count = sc.surplus_count;
                    nc.enum_tier = sc.enum_tier;
                    nc.pv.reserve(sc.pv.size() + 1);
                    nc.pv.push_back(b.d);
                    nc.pv.insert(nc.pv.end(), sc.pv.begin(), sc.pv.end());
                    res.cands.push_back(std::move(nc));
                }
                if (cap_hit) break;
            }
            std::stable_sort(res.cands.begin(), res.cands.end(), [](const SakuiCandidate& a, const SakuiCandidate& b) {
                if (a.surplus_count != b.surplus_count) return a.surplus_count < b.surplus_count;
                return a.enum_tier < b.enum_tier;
            });
            if (res.cands.size() > max_cands) {
                res.cands.resize(max_cands);
                truncated = true;
            }
            return res;
        }

        bool fail_probe(uint64_t key, int plies_left) const {
            if (key == 0) return false;
            if (futility_oracle_ != nullptr && futility_oracle_->fail_probe(key, plies_left)) return true;
            if (!fail_table_) return false;
            const auto& cl = fail_table_[key & FAIL_MASK];
            for (int i = 0; i < 4; ++i) {
                if (cl.key[i] == key) return cl.plies[i] >= plies_left;
            }
            return false;
        }

        void fail_store(uint64_t key, int plies_left) {
            if (key == 0 || plies_left <= 0) return;
            if (!fail_table_) fail_table_ = std::make_unique<FailCluster[]>(FAIL_CLUSTERS);
            const int16_t pl = static_cast<int16_t>(std::min(plies_left, 30000));
            auto& cl = fail_table_[key & FAIL_MASK];
            int victim = 0;
            int16_t min_pl = 32767;
            for (int i = 0; i < 4; ++i) {
                if (cl.key[i] == key) {
                    if (cl.plies[i] < pl) cl.plies[i] = pl;
                    return;
                }
                if (cl.key[i] == 0) { victim = i; break; }
                if (cl.plies[i] < min_pl) { min_pl = cl.plies[i]; victim = i; }
            }
            cl.key[victim] = key;
            cl.plies[victim] = pl;
        }

        void reset_budget(uint64_t max_nodes, double max_ms) {
            max_nodes_ = max_nodes;
            max_ms_ = max_ms;
            nodes_ = 0;
            aborted_ = false;
            t0_ = std::chrono::steady_clock::now();
        }

        // TT only stores globally path-independent ST_DISPROVEN (!any_path_dep or moves.empty())
        bool is_strictly_disproven(uint64_t bhash, Hand bhand) const {
            if (!hint_solver_) return false;
            auto lr = hint_solver_->tt_.probe_dom(bhash, bhand);
            return lr.found && lr.status == ST_DISPROVEN;
        }

        bool is_strictly_disproven(const Position& pos) const {
            return is_strictly_disproven(pos.board_hash, pos.hand[BLACK]);
        }

        static inline uint64_t nominal_key(uint64_t bhash, Hand bhand, Color side) {
            return bhash ^
                   (static_cast<uint64_t>(bhand) * 0x9E3779B97F4A7C15ULL) ^
                   (side == WHITE ? 0xD6E8FEB86659FD93ULL : 0ULL);
        }

        static inline uint64_t nominal_key(const Position& pos) {
            return nominal_key(pos.board_hash, pos.hand[BLACK], pos.side);
        }

        static inline bool has_distant_slider_check(const Position& pos) {
            Square checkers[2];
            int nchk = pos.find_checkers(WHITE, checkers);
            if (nchk != 1) return false;
            Square wk = pos.king_sq[WHITE];
            if (geom().dir_between[wk][checkers[0]] < 0) return false;
            int dist = std::max(std::abs(sq_x(wk) - sq_x(checkers[0])),
                                std::abs(sq_y(wk) - sq_y(checkers[0])));
            return dist >= 2;
        }

        static bool path_contains(const std::vector<uint64_t>& path, uint64_t k) {
            for (uint64_t x : path) {
                if (x == k) return true;
            }
            return false;
        }

        static bool path_is_subset(const std::vector<uint64_t>& cur, const std::vector<uint64_t>& sorted_sup) {
            for (uint64_t x : cur) {
                if (!std::binary_search(sorted_sup.begin(), sorted_sup.end(), x)) return false;
            }
            return true;
        }

        static bool pv_path_safe(Position cur, const std::vector<Move>& pv, const std::vector<uint64_t>& path) {
            for (Move m : pv) {
                cur.do_move(m);
                if (path_contains(path, nominal_key(cur))) return false;
            }
            return true;
        }

        Move lookup_hint_move(const Position& pos, int plies_left) const {
            if (!hint_solver_) return Move::none();
            if (plies_left > 0) {
                BoundedOutcome co;
                if (hint_solver_->bproof_probe(pos.board_hash, BLACK, pos.hand[BLACK],
                                               static_cast<uint16_t>(plies_left), co) &&
                    !co.best_move.is_none()) {
                    return co.best_move;
                }
            }
            auto lr = hint_solver_->tt_.probe_proven(pos.board_hash, pos.hand[BLACK]);
            if (lr.found && lr.status == ST_PROVEN && !lr.best_move.is_none()) {
                return lr.best_move;
            }
            return Move::none();
        }

        void prioritize_hint(MoveList& checks, const Position& pos, int plies_left) const {
            if (checks.size() <= 1) return;
            size_t start = 0;
            Move h = lookup_hint_move(pos, plies_left);
            if (!h.is_none()) {
                for (size_t i = 0; i < checks.size(); ++i) {
                    if (checks[i] == h) {
                        if (i != 0) std::swap(checks[0], checks[i]);
                        start = 1;
                        break;
                    }
                }
            }
            // Order captures / promotions ahead of quiet drops
            size_t wr = start;
            for (size_t i = start; i < checks.size(); ++i) {
                Move m = checks[i];
                if (!m.is_drop() && (m.captured_pt() != PT_NONE || m.is_promo())) {
                    if (i != wr) std::swap(checks[wr], checks[i]);
                    ++wr;
                }
            }
        }

        bool check_abort() {
            if (aborted_) return true;
            if (hint_solver_) {
                if (hint_solver_->external_stop_ &&
                    hint_solver_->external_stop_->load(std::memory_order_relaxed)) {
                    set_abort(NomAbortReason::EXTERNAL_STOP);
                    return true;
                }
                if (hint_solver_->has_deadline_ &&
                    std::chrono::steady_clock::now() >= hint_solver_->deadline_) {
                    set_abort(NomAbortReason::TIME_LIMIT);
                    return true;
                }
            }
            ++nodes_;
            if ((nodes_ & 2047u) == 0u) {
                auto dt = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - t0_).count();
                if (dt >= max_ms_) {
                    set_abort(NomAbortReason::TIME_LIMIT);
                    return true;
                }
            }
            if (nodes_ >= max_nodes_) {
                set_abort(NomAbortReason::NODE_LIMIT);
                return true;
            }
            return false;
        }

        int mate_modulo_verdict(Position& pos) {
            if (check_abort()) return -1;
            uint64_t remaining = (nodes_ < max_nodes_) ? (max_nodes_ - nodes_) : 0;
            uint64_t budget = std::min<uint64_t>(50000ULL, remaining);
            if (budget == 0) {
                set_abort(NomAbortReason::NODE_LIMIT);
                return -1;
            }
            uint64_t used = 0;
            int r = is_mate_modulo_rec(pos, 0, modulo_memo_, used, budget);
            nodes_ += used;
            if (nodes_ >= max_nodes_) set_abort(NomAbortReason::NODE_LIMIT);
            return r;
        }

        void note_fail(uint64_t key, int plies_left, uint64_t rep0, uint64_t und0) {
            if (!aborted_ && plies_left > 0 && rep_events_ == rep0 && undecided_events_ == und0) {
                fail_store(key, plies_left);
            }
        }

        void note_mate(uint64_t key, int plies, int surplus_count, const std::vector<Move>& pv,
                       uint64_t rep0, uint64_t und0) {
            if (!aborted_ && rep_events_ == rep0 && undecided_events_ == und0) {
                auto it = mate_memo_.find(key);
                if (it != mate_memo_.end()) {
                    if (plies < it->second.plies ||
                        (plies == it->second.plies && surplus_count < it->second.surplus_count)) {
                        it->second = {plies, surplus_count, pv};
                    }
                } else {
                    if (mate_memo_.size() >= MAX_MEMO_ENTRIES) mate_memo_.clear();
                    mate_memo_[key] = {plies, surplus_count, pv};
                }
            }
        }

        void note_futile(uint64_t key0, Move d, int bound, const std::vector<uint64_t>& path,
                         uint64_t rep0, uint64_t und0) {
            if (aborted_ || undecided_events_ != und0) return;
            FutileKey fk{key0, d.v};
            FutileEntry fe;
            fe.bound = bound;
            if (rep_events_ == rep0) {
                fe.any_path = true;
            } else {
                fe.any_path = false;
                fe.sorted_path = path;
                std::sort(fe.sorted_path.begin(), fe.sorted_path.end());
                fe.sorted_path.erase(std::unique(fe.sorted_path.begin(), fe.sorted_path.end()),
                                     fe.sorted_path.end());
            }
            auto it = futile_cache_.find(fk);
            if (it == futile_cache_.end() || bound < it->second.bound ||
                (bound == it->second.bound && fe.any_path && !it->second.any_path)) {
                futile_cache_[fk] = std::move(fe);
            }
        }

        Eval search_excl_attacker(Position& pos, int plies_left, std::vector<uint64_t>& path) {
            if (check_abort() || plies_left <= 0) return {};
            if (max_surplus_ >= 0 && hand_total(pos.hand[BLACK]) - (plies_left + 1) / 2 > max_surplus_) {
                return {};
            }
            uint64_t key0 = nominal_key(pos);
            if (fail_probe(key0, plies_left)) return {};
            if (plies_left >= 3 && is_strictly_disproven(pos)) {
                fail_store(key0, 30000);
                return {};
            }
            {
                auto it = mate_memo_.find(key0);
                if (it != mate_memo_.end() && it->second.plies <= plies_left &&
                    (it->second.plies & 1) == 1 &&
                    (max_surplus_ < 0 || it->second.plies < plies_left || it->second.surplus_count <= max_surplus_) &&
                    pv_path_safe(pos, it->second.pv, path)) {
                    return {true, it->second.plies, it->second.surplus_count, it->second.pv};
                }
            }

            uint64_t rep0 = rep_events_;
            uint64_t und0 = undecided_events_;
            path.push_back(key0);

            MoveList checks;
            pos.generate_checks(checks);

            // Fast-path for plies_left == 1: avoid recursive defender/memo overhead on non-sliding leaves
            if (plies_left == 1) {
                for (Move m : checks) {
                    pos.do_move(m);
                    if (!pos.has_any_evasion(WHITE)) {
                        int sur_r = hand_total(pos.hand[BLACK]);
                        pos.undo_move(m);
                        if (max_surplus_ >= 0 && static_cast<int>(path.size()) >= target_len_ && sur_r > max_surplus_) {
                            continue;
                        }
                        Eval best;
                        best.mated = true;
                        best.plies = 1;
                        best.surplus_count = sur_r;
                        best.pv.push_back(m);
                        path.pop_back();
                        note_mate(key0, 1, sur_r, best.pv, rep0, und0);
                        return best;
                    }
                    if (has_distant_slider_check(pos)) {
                        uint64_t ck = nominal_key(pos);
                        if (path_contains(path, ck)) {
                            rep_events_++;
                            pos.undo_move(m);
                            continue;
                        }
                        Eval sub = search_excl_defender(pos, 0, path);
                        pos.undo_move(m);
                        if (aborted_) {
                            path.pop_back();
                            return {};
                        }
                        if (sub.mated) {
                            Eval best;
                            best.mated = true;
                            best.plies = 1;
                            best.surplus_count = sub.surplus_count;
                            best.pv.push_back(m);
                            path.pop_back();
                            note_mate(key0, 1, best.surplus_count, best.pv, rep0, und0);
                            return best;
                        }
                    } else {
                        pos.undo_move(m);
                    }
                }
                path.pop_back();
                note_fail(key0, 1, rep0, und0);
                return {};
            }

            prioritize_hint(checks, pos, plies_left);

            for (Move m : checks) {
                uint64_t chash = pos.child_board_hash(m);
                Hand chand = pos.child_black_hand(m);
                uint64_t ck = nominal_key(chash, chand, WHITE);
                if (fail_probe(ck, plies_left - 1)) continue;
                if (path_contains(path, ck)) {
                    rep_events_++;
                    continue;
                }
                pos.do_move(m);
                Eval sub = search_excl_defender(pos, plies_left - 1, path);
                pos.undo_move(m);
                if (aborted_) {
                    path.pop_back();
                    return {};
                }
                if (sub.mated) {
                    Eval best;
                    best.mated = true;
                    best.plies = sub.plies + 1;
                    best.surplus_count = sub.surplus_count;
                    best.pv.reserve(sub.pv.size() + 1);
                    best.pv.push_back(m);
                    best.pv.insert(best.pv.end(), sub.pv.begin(), sub.pv.end());
                    path.pop_back();
                    note_mate(key0, best.plies, best.surplus_count, best.pv, rep0, und0);
                    return best;
                }
            }

            path.pop_back();
            note_fail(key0, plies_left, rep0, und0);
            return {};
        }

        // Collapsed-capture futility for the iterative exclusion search (the first half of check_futile_only):
        // a checking capture on d.to() mates within min(thr, plies_left) plies without using the captured piece.
        // Returns 1 = futile, 0 = not shown futile, -1 = repetition after d or abort.
        int check_strip_futile_excl(Position& pos, uint64_t key0, Move d,
                                    int plies_left, int thr, std::vector<uint64_t>& path) {
            if (check_abort()) return -1;
            {
                auto it = futile_cache_.find(FutileKey{key0, d.v});
                if (it != futile_cache_.end() && it->second.bound <= thr &&
                    (it->second.any_path || path_is_subset(path, it->second.sorted_path))) {
                    return 1;
                }
            }
            uint64_t rep0 = rep_events_;
            uint64_t und0 = undecided_events_;
            pos.do_move(d);
            uint64_t dk = nominal_key(pos);
            if (path_contains(path, dk)) {
                rep_events_++;
                pos.undo_move(d);
                return -1;
            }
            path.push_back(dk);
            MoveList checks;
            pos.generate_checks(checks);
            int cap_budget = std::min(thr, plies_left);
            for (Move cap : checks) {
                if (cap.is_drop() || cap.to() != d.to()) continue;
                pos.do_move(cap);
                PieceType cap_pt = unpromote_pt(cap.captured_pt());
                Hand saved_bh = pos.hand[BLACK];
                Hand saved_wh = pos.hand[WHITE];
                if (cap_pt != PT_NONE && hand_count(saved_bh, cap_pt) > 0) {
                    pos.hand[BLACK] = hand_sub(saved_bh, cap_pt);
                    pos.hand[WHITE] = hand_add(saved_wh, cap_pt);
                }
                uint64_t ck = nominal_key(pos);
                if (path_contains(path, ck)) {
                    rep_events_++;
                    pos.hand[BLACK] = saved_bh;
                    pos.hand[WHITE] = saved_wh;
                    pos.undo_move(cap);
                    continue;
                }
                Eval sub = search_excl_defender(pos, cap_budget, path);
                pos.hand[BLACK] = saved_bh;
                pos.hand[WHITE] = saved_wh;
                pos.undo_move(cap);
                if (aborted_) {
                    path.pop_back();
                    pos.undo_move(d);
                    return -1;
                }
                if (sub.mated) {
                    path.pop_back();
                    pos.undo_move(d);
                    note_futile(key0, d, sub.plies, path, rep0, und0);
                    return 1;
                }
            }
            path.pop_back();
            pos.undo_move(d);
            return 0;
        }

        bool check_futile_only(Position& pos, uint64_t key0, Move d,
                               int plies_left, int l0, std::vector<uint64_t>& path) {
            int sf = check_strip_futile_excl(pos, key0, d, plies_left, l0, path);
            if (sf != 0) return sf > 0;
            if (l0 >= 2 && plies_left >= 2) {
                uint64_t rep0 = rep_events_;
                uint64_t und0 = undecided_events_;
                pos.do_move(d);
                uint64_t dk = nominal_key(pos);
                path.push_back(dk);
                MoveList checks;
                pos.generate_checks(checks);
                prioritize_hint(checks, pos, plies_left - 1);
                int probe_budget = std::min(l0 - 2, plies_left - 2);
                for (Move r : checks) {
                    pos.do_move(r);
                    uint64_t ck = nominal_key(pos);
                    if (path_contains(path, ck)) {
                        rep_events_++;
                        pos.undo_move(r);
                        continue;
                    }
                    Eval sub = search_excl_defender(pos, probe_budget, path);
                    pos.undo_move(r);
                    if (aborted_) {
                        path.pop_back();
                        pos.undo_move(d);
                        return false;
                    }
                    if (sub.mated) {
                        path.pop_back();
                        pos.undo_move(d);
                        note_futile(key0, d, sub.plies + 2, path, rep0, und0);
                        return true;
                    }
                }
                path.pop_back();
                pos.undo_move(d);
            }
            return false;
        }

        // Futility of interposition d against threshold `thr` for the ascending-length scan of
        // search_excl_defender (Phase 2 delegates to the Phase 1 oracle). 1 = futile, 0 = not, -1 = aborted.
        int strip_futile_excl_at(Position& pos, uint64_t key0, Move d, int plies_left, int thr,
                                 std::vector<uint64_t>& path) {
            NominalExclusionSolver* fo = (futility_oracle_ != nullptr) ? futility_oracle_ : this;
            int r = fo->check_strip_futile_excl(pos, key0, d, plies_left, thr, path);
            if (fo->aborted_) { set_abort(fo->abort_reason_ != NomAbortReason::NONE ? fo->abort_reason_ : NomAbortReason::OTHER); return -1; }
            return (r > 0) ? 1 : 0;
        }

        InterResult eval_interposition(Position& pos, uint64_t key0, Move d,
                                       int plies_left, int l0, std::vector<uint64_t>& path) {
            if (check_abort()) return {InterKind::ESCAPE, {}};

            // When in Phase 2 (require_no_surplus_), delegate futility checks to Phase 1 oracle
            // because capturing a futile interposition legitimately adds a piece to attacker's hand.
            if (futility_oracle_ != nullptr) {
                bool fut = futility_oracle_->check_futile_only(pos, key0, d, plies_left, l0, path);
                if (futility_oracle_->aborted_) {
                    aborted_ = true;
                    return {InterKind::ESCAPE, {}};
                }
                if (fut) return {InterKind::FUTILE, {}};
            } else {
                // 1. S5 path-subset futile_cache lookup
                auto it = futile_cache_.find(FutileKey{key0, d.v});
                if (it != futile_cache_.end() && it->second.bound <= l0 &&
                    (it->second.any_path || path_is_subset(path, it->second.sorted_path))) {
                    return {InterKind::FUTILE, {}};
                }
            }

            uint64_t rep0 = rep_events_;
            uint64_t und0 = undecided_events_;

            pos.do_move(d);
            uint64_t dk = nominal_key(pos);
            if (path_contains(path, dk)) {
                rep_events_++;
                pos.undo_move(d);
                return {InterKind::ESCAPE, {}};
            }
            path.push_back(dk);

            MoveList checks;
            pos.generate_checks(checks);

            if (futility_oracle_ == nullptr) {
                // 2. Collapsed test: checking capture on d.to() mating in <= cap_budget WITHOUT using the captured piece
                int cap_budget = std::min(l0, plies_left);
                for (Move cap : checks) {
                    if (cap.is_drop() || cap.to() != d.to()) continue;
                    pos.do_move(cap);
                    if (!pos.has_any_evasion(WHITE)) {
                        pos.undo_move(cap);
                        path.pop_back();
                        pos.undo_move(d);
                        note_futile(key0, d, 0, path, rep0, und0);
                        return {InterKind::FUTILE, {}};
                    }
                    PieceType cap_pt = unpromote_pt(cap.captured_pt());
                    Hand saved_bh = pos.hand[BLACK];
                    Hand saved_wh = pos.hand[WHITE];
                    if (cap_pt != PT_NONE && hand_count(saved_bh, cap_pt) > 0) {
                        pos.hand[BLACK] = hand_sub(saved_bh, cap_pt);
                        pos.hand[WHITE] = hand_add(saved_wh, cap_pt);
                    }
                    uint64_t ck = nominal_key(pos);
                    if (path_contains(path, ck)) {
                        rep_events_++;
                        pos.hand[BLACK] = saved_bh;
                        pos.hand[WHITE] = saved_wh;
                        pos.undo_move(cap);
                        continue;
                    }
                    Eval sub = search_excl_defender(pos, cap_budget, path);
                    pos.hand[BLACK] = saved_bh;
                    pos.hand[WHITE] = saved_wh;
                    pos.undo_move(cap);
                    if (aborted_) {
                        path.pop_back();
                        pos.undo_move(d);
                        return {InterKind::ESCAPE, {}};
                    }
                    if (sub.mated) {
                        path.pop_back();
                        pos.undo_move(d);
                        note_futile(key0, d, sub.plies, path, rep0, und0);
                        return {InterKind::FUTILE, {}};
                    }
                }

                prioritize_hint(checks, pos, plies_left - 1);

                // 3. Futility probe (l0 >= 2): any checking response mating within min(l0 - 2, plies_left - 2)
                if (l0 >= 2 && plies_left >= 2) {
                    int probe_budget = std::min(l0 - 2, plies_left - 2);
                    for (Move r : checks) {
                        pos.do_move(r);
                        uint64_t ck = nominal_key(pos);
                        if (path_contains(path, ck)) {
                            rep_events_++;
                            pos.undo_move(r);
                            continue;
                        }
                        Eval sub = search_excl_defender(pos, probe_budget, path);
                        pos.undo_move(r);
                        if (aborted_) {
                            path.pop_back();
                            pos.undo_move(d);
                            return {InterKind::ESCAPE, {}};
                        }
                        if (sub.mated) {
                            path.pop_back();
                            pos.undo_move(d);
                            note_futile(key0, d, sub.plies + 2, path, rep0, und0);
                            return {InterKind::FUTILE, {}};
                        }
                    }
                }
            } else {
                prioritize_hint(checks, pos, plies_left - 1);
            }

            // 4. Full branch (plies_left >= 2): fastest mating checking response
            if (plies_left < 2) {
                path.pop_back();
                pos.undo_move(d);
                return {InterKind::ESCAPE, {}};
            }

            Eval best;
            for (Move r : checks) {
                int r_budget = plies_left - 2;
                if (best.mated) {
                    int max_better = best.plies - 4;
                    if (max_better < 0) break;
                    r_budget = std::min(r_budget, max_better);
                }
                pos.do_move(r);
                uint64_t ck = nominal_key(pos);
                if (path_contains(path, ck)) {
                    rep_events_++;
                    pos.undo_move(r);
                    continue;
                }
                Eval sub = search_excl_defender(pos, r_budget, path);
                pos.undo_move(r);
                if (aborted_) {
                    path.pop_back();
                    pos.undo_move(d);
                    return {InterKind::ESCAPE, {}};
                }
                if (sub.mated) {
                    int total_plies = sub.plies + 2;
                    if (!best.mated || total_plies < best.plies ||
                        (total_plies == best.plies && sub.surplus_count < best.surplus_count)) {
                        best.mated = true;
                        best.plies = total_plies;
                        best.surplus_count = sub.surplus_count;
                        best.pv.clear();
                        best.pv.reserve(sub.pv.size() + 2);
                        best.pv.push_back(d);
                        best.pv.push_back(r);
                        best.pv.insert(best.pv.end(), sub.pv.begin(), sub.pv.end());
                        if (best.plies <= l0 || (best.plies <= 2 && best.surplus_count == 0)) break;
                    }
                }
            }
            path.pop_back();
            pos.undo_move(d);

            if (!best.mated) return {InterKind::ESCAPE, {}};
            if (best.plies <= l0) {
                note_futile(key0, d, best.plies, path, rep0, und0);
                return {InterKind::FUTILE, {}};
            }
            return {InterKind::MEANINGFUL, std::move(best)};
        }

        Eval search_excl_defender(Position& pos, int plies_left, std::vector<uint64_t>& path) {
            if (check_abort()) return {};
            if (!pos.in_check(WHITE)) return {};

            uint64_t key0 = nominal_key(pos);
            uint64_t rep0 = rep_events_;
            uint64_t und0 = undecided_events_;

            if (fail_probe(key0, plies_left)) return {};
            if (plies_left >= 4 && is_strictly_disproven(pos)) {
                fail_store(key0, 30000);
                return {};
            }
            {
                auto it = mate_memo_.find(key0);
                if (it != mate_memo_.end() && it->second.plies <= plies_left &&
                    (it->second.plies & 1) == 0 &&
                    (max_surplus_ < 0 || it->second.plies < plies_left || it->second.surplus_count <= max_surplus_) &&
                    pv_path_safe(pos, it->second.pv, path)) {
                    return {true, it->second.plies, it->second.surplus_count, it->second.pv};
                }
            }

            MoveList evasions;
            pos.generate_evasions(evasions);
            if (evasions.overflowed) { aborted_ = true; return {}; }  // per-child arrays are MoveList::CAP-sized
            if (evasions.empty()) {
                int sur_r = hand_total(pos.hand[BLACK]);
                if (max_surplus_ >= 0 && static_cast<int>(path.size()) >= target_len_ && sur_r > max_surplus_) {
                    return {};
                }
                note_mate(key0, 0, sur_r, {}, rep0, und0);
                return {true, 0, sur_r, {}};
            }

            MoveList real, inters;
            for (Move m : evasions) {
                if (is_interposition(pos, m)) inters.push_back(m);
                else real.push_back(m);
            }

            if (real.empty()) {
                int mv = mate_modulo_verdict(pos);
                if (mv == 1) {
                    int sur_r = hand_total(pos.hand[BLACK]);
                    if (max_surplus_ >= 0 && static_cast<int>(path.size()) >= target_len_ && sur_r > max_surplus_) {
                        return {};
                    }
                    note_mate(key0, 0, sur_r, {}, rep0, und0);
                    return {true, 0, sur_r, {}};
                }
                if (mv < 0) {
                    undecided_events_++;
                    return {};
                }
            }

            if (plies_left < 2) {
                note_fail(key0, plies_left, rep0, und0);
                return {};
            }

            path.push_back(key0);

            bool has_best = false;
            Eval best;

            // Pass 1: single-pass fail-fast pre-scan + btt/killer ordering over real defences
            const size_t nreal = real.inline_size();
            size_t order[MoveList::CAP];
            int score[MoveList::CAP];
            const size_t ply_slot = path.size() & 127u;
            const Move k0 = killer_def_[ply_slot][0];
            const Move k1 = killer_def_[ply_slot][1];
            const bool has_btt = (hint_solver_ != nullptr && hint_solver_->btt_ != nullptr);
            const uint16_t child_pl = static_cast<uint16_t>(plies_left - 1);

            for (size_t i = 0; i < nreal; ++i) {
                Move d = real[i];
                uint64_t dhash = pos.child_board_hash(d);
                Hand dhand = pos.child_black_hand(d);
                uint64_t dk = nominal_key(dhash, dhand, BLACK);
                if (fail_probe(dk, plies_left - 1)) {
                    path.pop_back();
                    note_fail(key0, plies_left, rep0, und0);
                    return {};
                }
                if (path_contains(path, dk)) {
                    rep_events_++;
                    path.pop_back();
                    return {};
                }
                if (plies_left >= 4 && is_strictly_disproven(dhash, dhand)) {
                    fail_store(dk, 30000);
                    path.pop_back();
                    note_fail(key0, plies_left, rep0, und0);
                    return {};
                }
                order[i] = i;
                int sc = 0;
                if (d == k0) sc += 5000;
                else if (d == k1) sc += 4000;
                if (!d.is_drop() && d.moved_pt() == KING) sc += 500;
                if (plies_left >= 4 && has_btt) {
                    BoundedOutcome co;
                    if (hint_solver_->btt_probe(dhash, dhand, child_pl, co)) {
                        if (co.dn == 0) sc += 10000;
                        else if (co.pn == 0) sc -= 2000;
                        else if (co.pn > co.dn) sc += 200;
                    }
                }
                score[i] = sc;
            }
            for (size_t i = 1; i < nreal; ++i) {
                size_t oi = order[i];
                int si = score[oi];
                size_t j = i;
                while (j > 0 && score[order[j - 1]] < si) {
                    order[j] = order[j - 1];
                    --j;
                }
                order[j] = oi;
            }

            for (size_t idx = 0; idx < nreal; ++idx) {
                Move d = real[order[idx]];
                pos.do_move(d);
                Eval sub = search_excl_attacker(pos, plies_left - 1, path);
                pos.undo_move(d);
                if (aborted_ || !sub.mated) {
                    if (!aborted_) {
                        if (killer_def_[ply_slot][0] != d) {
                            killer_def_[ply_slot][1] = killer_def_[ply_slot][0];
                            killer_def_[ply_slot][0] = d;
                        }
                        note_fail(key0, plies_left, rep0, und0);
                    }
                    path.pop_back();
                    return {};
                }
                int cand_plies = sub.plies + 1;
                if (!has_best || better_defence(cand_plies, sub.surplus_count, best.plies, best.surplus_count)) {
                    has_best = true;
                    best.mated = true;
                    best.plies = cand_plies;
                    best.surplus_count = sub.surplus_count;
                    best.pv.clear();
                    best.pv.reserve(sub.pv.size() + 1);
                    best.pv.push_back(d);
                    best.pv.insert(best.pv.end(), sub.pv.begin(), sub.pv.end());
                }
            }

            int l0 = has_best ? best.plies : 0;

            // Pass 2: interpositions, then the same ascending-length scan as mid_nominal_and (see there).
            std::vector<Eval> cands;
            MoveList deferred;
            for (Move d : inters) {
                InterResult ir = eval_interposition(pos, key0, d, plies_left, l0, path);
                if (!aborted_ && ir.kind == InterKind::ESCAPE && l0 < plies_left &&
                    strip_futile_excl_at(pos, key0, d, plies_left, plies_left, path) > 0) {
                    deferred.push_back(d);
                    continue;
                }
                if (aborted_ || ir.kind == InterKind::ESCAPE) {
                    path.pop_back();
                    if (!aborted_) note_fail(key0, plies_left, rep0, und0);
                    return {};
                }
                if (ir.kind == InterKind::FUTILE) continue;
                cands.push_back(std::move(ir.eval));
            }
            std::stable_sort(cands.begin(), cands.end(),
                             [](const Eval& a, const Eval& b) { return a.plies < b.plies; });
            int v = l0;
            for (auto& c : cands) {
                if (c.plies < v) continue;
                const int thr = (c.plies > v) ? v : v - 2;  // ties: see extract_dfpn_pv_and
                if (thr > l0) {
                    int f = strip_futile_excl_at(pos, key0, c.pv.front(), plies_left, thr, path);
                    if (f < 0) { path.pop_back(); return {}; }
                    if (f > 0) continue;
                }
                if (has_best && !better_defence(c.plies, c.surplus_count, best.plies, best.surplus_count)) continue;
                v = c.plies;
                has_best = true;
                best = std::move(c);
            }
            for (Move d : deferred) {
                int f = (v > l0) ? strip_futile_excl_at(pos, key0, d, plies_left, v, path) : 0;
                if (f < 0) { path.pop_back(); return {}; }
                if (f == 0) {
                    path.pop_back();
                    note_fail(key0, plies_left, rep0, und0);
                    return {};
                }
            }

            path.pop_back();

            if (!has_best) {
                int mv = mate_modulo_verdict(pos);
                if (mv == 1) {
                    int sur_r = hand_total(pos.hand[BLACK]);
                    if (max_surplus_ >= 0 && static_cast<int>(path.size()) >= target_len_ && sur_r > max_surplus_) {
                        return {};
                    }
                    note_mate(key0, 0, sur_r, {}, rep0, und0);
                    return {true, 0, sur_r, {}};
                }
                if (mv < 0) undecided_events_++;
                else note_fail(key0, plies_left, rep0, und0);
                return {};
            }
            note_mate(key0, best.plies, best.surplus_count, best.pv, rep0, und0);
            return best;
        }
    };

public:
    // WP-5-1B Fix A counterexample test: bounded enumeration budget exhaustion & probe_budget exhaustion
    bool test_wp5_1b_bounded_budget_trunc(std::string& detail) {
        Position p;
        if (!p.parse_sfen("3lkl3/3gpp3/3GS4/9/9/9/9/9/9 b G 1")) { detail = " [sfen]"; return false; }
        Config cfg;
        cfg.max_nodes = 200000; cfg.find_shortest = true; cfg.verify_proof = true;
        cfg.find_nominal = false; cfg.sakui_mode = false;
        auto sr = solve(p, cfg);
        if (!(sr.verdict == Verdict::MATE && sr.verified && sr.verified_max_plies == 7)) {
            detail = " [solve_fail]"; return false;
        }
        const uint64_t nodes_before = stats_.nodes;
        const uint64_t root_mkey = bounded_key(p) ^ (static_cast<uint64_t>(7) * 0x94D049BB133111EBULL);
        // Sub-case A2: probe_budget == 0 (partner probe aborted before partner is cached in bproof_)
        {
            Position ep = p;
            bool trunc = false;
            size_t budget = 10000;
            uint64_t probe_budget = 0;
            uint64_t same_to_budget = 100000;
            uint64_t probe_nodes = 0;
            std::unordered_map<uint64_t, BoundedSakuiNode> memo;
            auto r = enumerate_sakui_bounded_rec(ep, 7, 32, trunc, budget, probe_budget, same_to_budget, probe_nodes, memo);
            if (!(r.ok && !r.cands.empty() && r.cands.size() < 4 && trunc && memo.find(root_mkey) == memo.end())) {
                detail += " [a2_probe_abort_fail]"; return false;
            }
        }
        // Sub-case A1: recursive enumeration budget exhausted right before/during partner check
        bool hit_a1 = false;
        for (size_t b = 1; b <= 60; ++b) {
            Position ep = p;
            bool trunc = false;
            size_t budget = b;
            uint64_t probe_budget = 100000;
            uint64_t same_to_budget = 100000;
            uint64_t probe_nodes = 0;
            std::unordered_map<uint64_t, BoundedSakuiNode> memo;
            auto r = enumerate_sakui_bounded_rec(ep, 7, 32, trunc, budget, probe_budget, same_to_budget, probe_nodes, memo);
            if (r.ok && !r.cands.empty() && r.cands.size() < 4) {
                if (!(trunc && memo.find(root_mkey) == memo.end())) {
                    detail += " [a1_budget_trunc_fail]"; return false;
                }
                hit_a1 = true;
                break;
            }
        }
        if (!hit_a1) { detail += " [a1_not_reproduced]"; return false; }
        // Full enumeration: succeeds with >=4 cands, !trunc, probe_nodes > 0, main stats_.nodes untouched
        {
            Position ep = p;
            bool trunc = false;
            size_t budget = 10000;
            uint64_t probe_budget = 100000;
            uint64_t same_to_budget = 100000;
            uint64_t probe_nodes = 0;
            std::unordered_map<uint64_t, BoundedSakuiNode> memo;
            auto r = enumerate_sakui_bounded_rec(ep, 7, 32, trunc, budget, probe_budget, same_to_budget, probe_nodes, memo);
            if (!(r.ok && r.cands.size() >= 4 && !trunc && memo.find(root_mkey) != memo.end() &&
                  stats_.nodes == nodes_before)) {
                detail += " [a_full_fail]"; return false;
            }
        }
        return true;
    }

    // WP-5-1C: verify 1C budget exhaustion never starves 1B promo partner & forbids memo caching
    bool test_wp5_1c_budget_protect(std::string& detail) {
        Position p;
        if (!p.parse_sfen("3lkl3/3gpp3/3GS4/9/9/9/9/9/9 b G 1")) { detail = " [sfen]"; return false; }
        Config cfg;
        cfg.max_nodes = 200000; cfg.find_shortest = true; cfg.verify_proof = true;
        cfg.find_nominal = false; cfg.sakui_mode = false;
        auto sr = solve(p, cfg);
        if (!(sr.verdict == Verdict::MATE && sr.verified && sr.verified_max_plies == 7)) {
            detail = " [solve_fail]"; return false;
        }
        Position ep = p;
        bool trunc = false;
        size_t budget = 10000;
        uint64_t probe_budget = 100000;
        uint64_t same_to_budget = 0; // 1C budget exhausted; 1B must still find both 5c6b+ and 5c6b
        uint64_t probe_nodes = 0;
        std::unordered_map<uint64_t, BoundedSakuiNode> memo;
        auto r = enumerate_sakui_bounded_rec(ep, 7, 32, trunc, budget, probe_budget, same_to_budget, probe_nodes, memo);
        bool has_promo = false, has_nonpromo = false;
        for (const auto& c : r.cands) {
            if (!c.pv.empty()) {
                std::string u = c.pv[0].to_usi();
                if (u == "5c6b+") has_promo = true;
                if (u == "5c6b") has_nonpromo = true;
            }
        }
        if (!(r.ok && has_promo && has_nonpromo)) {
            detail = " [1b_starved]"; return false;
        }
        // Verify strict 3-way probe classification (Requirement 3)
        if (classify_probe_outcome(false, 0, INF_PN) != PartnerProbeStatus::PROVED ||
            classify_probe_outcome(false, INF_PN, 0) != PartnerProbeStatus::DISPROVED ||
            classify_probe_outcome(false, 5, 7) != PartnerProbeStatus::ABORTED ||
            classify_probe_outcome(true, 0, INF_PN) != PartnerProbeStatus::ABORTED) {
            detail = " [classify_fail]"; return false;
        }
        return true;
    }

    // WP-5-1C Fix A/B counterexample test (bounded): budget exhaustion failing a child MUST
    // propagate truncated=true & budget_exhausted=true, and 1C recursive budget exhaustion MUST
    // preserve primary candidates without starving primary budget.
    bool test_wp5_1c_bounded_fail_budget_trunc(std::string& detail) {
        // Sub-case A1: budget exhaustion causing !r.ok in OR/AND recursion propagates truncated=true
        {
            Position p;
            if (!p.parse_sfen("3lkl3/3gpp3/3GS4/9/9/9/9/9/9 b G 1")) { detail = " [sfen1]"; return false; }
            Config cfg;
            cfg.max_nodes = 200000; cfg.find_shortest = true; cfg.verify_proof = true;
            cfg.find_nominal = false; cfg.sakui_mode = false;
            auto sr = solve(p, cfg);
            if (!(sr.verdict == Verdict::MATE && sr.verified && sr.verified_max_plies == 7)) {
                detail = " [solve1]"; return false;
            }
            bool hit_fail_exhaust = false;
            for (size_t b = 1; b <= 25; ++b) {
                Position ep = p;
                bool trunc = false;
                size_t budget = b;
                uint64_t pb = 100000, stb = 100000, pnodes = 0;
                size_t strec = 10000;
                std::unordered_map<uint64_t, BoundedSakuiNode> memo;
                auto r = enumerate_sakui_bounded_rec(ep, 7, 32, trunc, budget, pb, stb, pnodes, memo, &strec, true);
                if (!r.ok && budget == 0) {
                    if (!(trunc && r.budget_exhausted)) {
                        detail = " [fail_trunc_lost]"; return false;
                    }
                    hit_fail_exhaust = true;
                    break;
                }
            }
            if (!hit_fail_exhaust) { detail = " [a1_not_hit]"; return false; }
        }
        // Sub-case A2: 1C independent recursive budget=0 preserves primary candidates & marks truncated
        {
            Position p;
            if (!p.parse_sfen("2l1k1l2/2pg1pp2/4S4/1B7/9/9/9/9/9 b - 1")) { detail = " [sfen2]"; return false; }
            Config cfg;
            cfg.max_nodes = 200000; cfg.find_shortest = true; cfg.verify_proof = true;
            cfg.find_nominal = false; cfg.sakui_mode = false;
            auto sr = solve(p, cfg);
            if (!(sr.verdict == Verdict::MATE && sr.verified && sr.verified_max_plies == 3)) {
                detail = " [solve2]"; return false;
            }
            Position ep = p;
            bool trunc = false;
            size_t budget = 10000;
            uint64_t pb = 100000, stb = 100000, pnodes = 0;
            size_t strec = 0; // 1C recursive budget exhausted
            std::unordered_map<uint64_t, BoundedSakuiNode> memo;
            auto r = enumerate_sakui_bounded_rec(ep, 3, 32, trunc, budget, pb, stb, pnodes, memo, &strec, true);
            bool has_primary = false;
            for (const auto& c : r.cands) {
                if (!c.pv.empty() && c.pv[0].to_usi() == "5c6b+") has_primary = true;
            }
            if (!(r.ok && has_primary && trunc && budget > 0)) {
                detail = " [a2_primary_lost]"; return false;
            }
        }
        return true;
    }

    // WP-5-1C Fix A/B counterexample test (nominal): post-PROVED 1C recursive enumeration respects
    // independent 1C budget without aborting primary, and OR-node abort propagates truncated=true.
    bool test_wp5_1c_nominal_rec_budget_prot(std::string& detail) {
        Position p;
        if (!p.parse_sfen("2l1k1l2/2pg1pp2/4S4/1B7/9/9/9/9/9 b - 1")) { detail = " [sfen]"; return false; }
        NominalExclusionSolver s1(200000, 5000.0, this, -1, nullptr, 3);
        std::vector<uint64_t> path;
        path.reserve(8);
        auto no = s1.mid_nominal_or(p, INF_PN - 1, INF_PN - 1, 3, path);
        if (s1.aborted_ || no.pn != 0) { detail = " [prove_fail]"; return false; }
        // Warm up so 1C alternatives (8d6b+, 8d6b) are PROVED in nproof_
        {
            Position ep = p;
            std::vector<uint64_t> epath;
            std::unordered_map<uint64_t, NominalExclusionSolver::SakuiEnumRes> memo;
            bool trunc = false;
            s1.aborted_ = false;
            s1.enable_1c_ = true;
            s1.same_to_probe_budget_ = 100000;
            s1.max_nodes_ = s1.nodes_ + 200000;
            auto er = s1.enumerate_sakui_or(ep, 3, epath, 32, trunc, memo);
            if (!(er.mated && er.cands.size() >= 3 && !trunc)) {
                detail = " [warmup_fail]"; return false;
            }
        }
        // Sub-case N1: 1C alternatives are PROVED in nproof_, but same_to_probe_budget_ == 0 blocks
        // post-PROVED recursive enumerate_sakui_and -> primary preserved, trunc=true, !aborted_
        {
            Position ep = p;
            std::vector<uint64_t> epath;
            std::unordered_map<uint64_t, NominalExclusionSolver::SakuiEnumRes> memo;
            bool trunc = false;
            s1.aborted_ = false;
            s1.enable_1c_ = true;
            s1.same_to_probe_budget_ = 0;
            s1.max_nodes_ = s1.nodes_ + 200000;
            const uint64_t root_mkey = s1.nominal_key(p) ^ (static_cast<uint64_t>(3) * 0x9e3779b97f4a7c15ULL);
            auto er = s1.enumerate_sakui_or(ep, 3, epath, 32, trunc, memo);
            bool has_primary = false;
            for (const auto& c : er.cands) {
                if (!c.pv.empty() && c.pv[0].to_usi() == "5c6b+") has_primary = true;
            }
            if (!(er.mated && has_primary && trunc && !s1.aborted_ && memo.find(root_mkey) == memo.end())) {
                detail = " [n1_rec_prot_fail]"; return false;
            }
        }
        // Sub-case N2: OR-node abort returning !mated MUST propagate truncated=true
        {
            Position ep = p;
            std::vector<uint64_t> epath;
            std::unordered_map<uint64_t, NominalExclusionSolver::SakuiEnumRes> memo;
            bool trunc = false;
            s1.aborted_ = false;
            s1.enable_1c_ = true;
            s1.same_to_probe_budget_ = 100000;
            s1.max_nodes_ = s1.nodes_; // immediate node-limit abort
            auto er = s1.enumerate_sakui_or(ep, 3, epath, 32, trunc, memo);
            if (!(!er.mated && trunc && s1.aborted_)) {
                detail = " [n2_abort_trunc_fail]"; return false;
            }
        }
        return true;
    }

    // WP-5-1C Fix C counterexample test: Phase 1 mixed-surplus protection on merge helper, bounded, and nominal
    bool test_wp5_1c_phase1_surplus_protect(std::string& detail) {
        // Sub-case C1: Direct merge_sakui_phase1_phase2 counterexample
        // Phase 1: A(surplus=0), B(surplus=1); Phase 2: A(surplus=0), C(surplus=0)
        {
            Move mA = Move::make_drop(GOLD, static_cast<Square>(10));
            Move mB = Move::make_drop(GOLD, static_cast<Square>(11));
            Move mC = Move::make_drop(GOLD, static_cast<Square>(12));
            std::vector<SakuiCandidate> p1 = {{{mA}, 1, 0, 0}, {{mB}, 1, 1, 0}};
            std::vector<SakuiCandidate> p2 = {{{mA}, 1, 0, 0}, {{mC}, 1, 0, 1}};
            bool trunc = false;
            auto out2 = merge_sakui_phase1_phase2(p1, p2, true, 2, trunc);
            if (!(out2.size() == 2 && trunc && out2[0].pv[0] == mA && out2[1].pv[0] == mB)) {
                detail = " [c1_cap2_fail]"; return false;
            }
            std::vector<SakuiCandidate> p1b = {{{mA}, 1, 0, 0}, {{mB}, 1, 1, 0}};
            std::vector<SakuiCandidate> p2b = {{{mA}, 1, 0, 0}, {{mC}, 1, 0, 1}};
            bool trunc3 = false;
            auto out3 = merge_sakui_phase1_phase2(p1b, p2b, true, 3, trunc3);
            if (!(out3.size() == 3 && !trunc3 && out3[0].pv[0] == mA && out3[1].pv[0] == mC && out3[2].pv[0] == mB)) {
                detail = " [c1_cap3_fail]"; return false;
            }
        }
        // Real-board mixed-surplus position (3-ply): Phase 1 has 4 cands (1x surplus=1, 3x surplus=2),
        // Phase 2 adds 2x surplus=1 1C alternatives (5c6b+ / 5c6b).
        Position p;
        if (!p.parse_sfen("3lkl3/3g1p3/3GSG3/9/9/9/9/9/9 b G 1")) { detail = " [sfen]"; return false; }
        // Sub-case C2: Bounded path with cap == Phase 1 count (4)
        {
            Config cfg;
            cfg.max_nodes = 200000;
            cfg.num_threads = 1;
            cfg.find_shortest = true;
            auto sr = solve(p, cfg);
            if (!(sr.verdict == Verdict::MATE && sr.pv.size() == 3)) { detail = " [c2_solve_fail]"; return false; }
            size_t b1 = 50000, zrec = 0;
            uint64_t pb1 = 100000, zprobe = 0, used1 = 0;
            std::unordered_map<uint64_t, BoundedSakuiNode> memo1;
            bool tr1 = false;
            Position p1 = p;
            auto r1 = enumerate_sakui_bounded_rec(p1, 3, 32, tr1, b1, pb1, zprobe, used1, memo1, &zrec, /*enable_1c=*/false);
            if (!(r1.ok && r1.cands.size() == 4)) { detail = " [c2_p1_cnt]"; return false; }
            bool has_s1 = false, has_s2 = false;
            for (const auto& c : r1.cands) {
                if (c.surplus_count == 1) has_s1 = true;
                if (c.surplus_count == 2) has_s2 = true;
            }
            if (!(has_s1 && has_s2)) { detail = " [c2_not_mixed]"; return false; }
            bool btrunc = false;
            uint64_t bpnodes = 0;
            Position pb = p;
            auto bout = enumerate_sakui_from_bounded_tt(pb, 3, /*max_cands=*/4, btrunc, &bpnodes);
            if (!(bout.size() == 4 && btrunc)) { detail = " [c2_bnd_trunc_fail]"; return false; }
            for (const auto& c1 : r1.cands) {
                bool found = false;
                for (const auto& bo : bout) if (bo.pv == c1.pv) { found = true; break; }
                if (!found) { detail = " [c2_bnd_evicted_p1]"; return false; }
            }
        }
        // Sub-case C3: Nominal path with sakui_max_pvs == 4
        {
            Config cfg;
            cfg.max_nodes = 200000;
            cfg.num_threads = 1;
            cfg.find_shortest = true;
            cfg.sakui_mode = true;
            cfg.sakui_max_pvs = 4;
            auto nres = solve(p, cfg);
            if (!(nres.verdict == Verdict::MATE && nres.sakui_source == "nominal" &&
                  nres.sakui_candidates.size() == 4 && nres.sakui_truncated)) {
                detail = " [c3_nom_trunc_fail]"; return false;
            }
            int cnt_s1 = 0, cnt_s2 = 0;
            for (const auto& c : nres.sakui_candidates) {
                if (c.enum_tier != 0) { detail = " [c3_nom_evicted_p1_for_1c]"; return false; }
                if (c.surplus_count == 1) cnt_s1++;
                if (c.surplus_count == 2) cnt_s2++;
            }
            if (!(cnt_s1 == 1 && cnt_s2 == 3)) { detail = " [c3_nom_surplus_mix_fail]"; return false; }
        }
        return true;
    }

    // WP-5-1C Fix D counterexample test: nested nominal probes never double-count probe_nodes
    // or same_to_probe_budget_, and distinguish promo vs 1C budget attribution.
    bool test_wp5_1c_nested_probe_accounting(std::string& detail) {
        Position p;
        if (!p.parse_sfen("3lkl3/3gpp3/3GS4/3G5/9/9/9/9/9 b G 1")) { detail = " [sfen]"; return false; }
        NominalExclusionSolver s1(200000, 5000.0, this, -1, nullptr, 7);
        std::vector<uint64_t> path;
        path.reserve(16);
        auto no = s1.mid_nominal_or(p, INF_PN - 1, INF_PN - 1, 7, path);
        if (s1.aborted_ || no.pn != 0) { detail = " [nom_prove_fail]"; return false; }
        Position ep = p;
        std::vector<uint64_t> epath;
        std::unordered_map<uint64_t, NominalExclusionSolver::SakuiEnumRes> memo;
        bool trunc = false;
        s1.aborted_ = false;
        s1.enable_1c_ = true;
        const uint64_t init_1c_budget = 100000;
        s1.same_to_probe_budget_ = init_1c_budget;
        s1.max_nodes_ = s1.nodes_ + 200000;
        const uint64_t nodes_before = s1.nodes_;
        auto er = s1.enumerate_sakui_or(ep, 7, epath, 32, trunc, memo);
        const uint64_t total_enum_nodes = s1.nodes_ - nodes_before;
        if (!(er.mated && er.cands.size() >= 5 && !trunc)) {
            detail = " [nested_enum_fail]"; return false;
        }
        if (!(s1.sakui_probe_nodes_ > 0 && s1.sakui_promo_probe_nodes_ > 0 && s1.sakui_1c_probe_nodes_ > 0)) {
            detail = " [nested_both_tiers_not_hit]"; return false;
        }
        if (s1.sakui_probe_nodes_ > total_enum_nodes) {
            detail = " [double_count_probe_gt_total]"; return false;
        }
        if (s1.sakui_probe_nodes_ != s1.sakui_promo_probe_nodes_ + s1.sakui_1c_probe_nodes_) {
            detail = " [partition_mismatch]"; return false;
        }
        if ((init_1c_budget - s1.same_to_probe_budget_) != s1.sakui_1c_probe_nodes_) {
            detail = " [budget_attribution_mismatch]"; return false;
        }
        // Verify main search stats_.nodes is unaffected by sakui_mode
        DfPnSolver sv_off(1u << 14), sv_on(1u << 14);
        Config cfg_off;
        cfg_off.max_nodes = 200000;
        cfg_off.num_threads = 1;
        cfg_off.find_shortest = true;
        cfg_off.sakui_mode = false;
        Config cfg_on = cfg_off;
        cfg_on.sakui_mode = true;
        cfg_on.sakui_max_pvs = 32;
        auto r_off = sv_off.solve(p, cfg_off);
        auto r_on  = sv_on.solve(p, cfg_on);
        if (!(r_off.verdict == Verdict::MATE && r_on.verdict == Verdict::MATE &&
              r_off.stats.nodes == r_on.stats.nodes)) {
            detail = " [main_nodes_changed]"; return false;
        }
        return true;
    }

    // WP-5-1C v4 Fix 1 counterexample test: nested 1C with same_to_probe_budget_ <= 60000
    // must not be over-restricted by double reserve deduction, must not double-count, and must not overrun.
    bool test_wp5_1c_v4_nested_reserve(std::string& detail) {
        // Case A: Synthetic 5-ply mate with nested 1C at ply 1 and ply 3 (Auditor B counterexample):
        // init_1c_budget=50000 (<= 60000 PROMO_RESERVE) must yield all 21 candidates with trunc=NO,
        // matching init_1c_budget=100000, with exact probe accounting.
        Position p5;
        if (!p5.parse_sfen("1l2k1l2/1ppppgp2/6S2/2B1NN3/9/9/9/9/9 b - 1")) { detail = " [sfen5]"; return false; }
        auto run_5ply = [&](uint64_t init_b, size_t& out_cnt, bool& out_trunc, std::string& err) -> bool {
            NominalExclusionSolver s(200000, 5000.0, this, -1, nullptr, 5);
            std::vector<uint64_t> path;
            auto no = s.mid_nominal_or(p5, INF_PN - 1, INF_PN - 1, 5, path);
            if (s.aborted_ || no.pn != 0) { err = " [nom5_prove_fail]"; return false; }
            Position ep = p5;
            std::vector<uint64_t> epath;
            std::unordered_map<uint64_t, NominalExclusionSolver::SakuiEnumRes> memo;
            bool trunc = false;
            s.clear_abort();
            s.enable_1c_ = true;
            s.sakui_probe_nodes_ = 0;
            s.sakui_promo_probe_nodes_ = 0;
            s.sakui_1c_probe_nodes_ = 0;
            s.same_to_probe_budget_ = init_b;
            s.max_nodes_ = s.nodes_ + 200000;
            const uint64_t nb = s.nodes_;
            auto er = s.enumerate_sakui_or(ep, 5, epath, 32, trunc, memo);
            const uint64_t total = s.nodes_ - nb;
            out_cnt = er.cands.size();
            out_trunc = trunc;
            if (!er.mated) { err = " [nom5_not_mated]"; return false; }
            if (s.sakui_probe_nodes_ > total ||
                s.sakui_probe_nodes_ != s.sakui_promo_probe_nodes_ + s.sakui_1c_probe_nodes_ ||
                (init_b - s.same_to_probe_budget_) != s.sakui_1c_probe_nodes_) {
                err = " [nom5_accounting]"; return false;
            }
            return true;
        };
        size_t cnt100 = 0, cnt50 = 0;
        bool tr100 = true, tr50 = true;
        if (!run_5ply(100000, cnt100, tr100, detail)) return false;
        if (!run_5ply(50000,  cnt50,  tr50,  detail)) return false;
        if (!(cnt100 == 21 && !tr100 && cnt50 == 21 && !tr50)) {
            detail = " [double_rsv_c100=" + std::to_string(cnt100) + "_c50=" + std::to_string(cnt50) +
                     "_tr50=" + std::to_string(tr50 ? 1 : 0) + "]";
            return false;
        }

        // Case B: Tight 1C budget = 20 -> must not overrun budget and must propagate truncation.
        Position p7;
        if (!p7.parse_sfen("3lkl3/3gpp3/3GS4/3G5/9/9/9/9/9 b G 1")) { detail = " [sfen7]"; return false; }
        NominalExclusionSolver s2(200000, 5000.0, this, -1, nullptr, 7);
        std::vector<uint64_t> path2;
        auto no2 = s2.mid_nominal_or(p7, INF_PN - 1, INF_PN - 1, 7, path2);
        if (s2.aborted_ || no2.pn != 0) { detail = " [nom_prove2_fail]"; return false; }
        Position ep2 = p7;
        std::vector<uint64_t> epath2;
        std::unordered_map<uint64_t, NominalExclusionSolver::SakuiEnumRes> memo2;
        bool trunc2 = false;
        s2.clear_abort();
        s2.enable_1c_ = true;
        const uint64_t tight_b = 20;
        s2.same_to_probe_budget_ = tight_b;
        s2.max_nodes_ = s2.nodes_ + 200000;
        auto er2 = s2.enumerate_sakui_or(ep2, 7, epath2, 32, trunc2, memo2);
        if (!(er2.mated && !er2.cands.empty() && s2.sakui_1c_probe_nodes_ <= tight_b &&
              s2.same_to_probe_budget_ == 0 && trunc2)) {
            detail = " [tight_budget_overrun_1c=" + std::to_string(s2.sakui_1c_probe_nodes_) + "]";
            return false;
        }
        return true;
    }

    // WP-5-1C v4 Fix 2 counterexample test: local node cap recovery must NOT clear TIME_LIMIT, deadline, or EXTERNAL_STOP,
    // including when the local probe cap aligns with a 2048-node boundary along the actual enumerate_sakui_or probe path.
    bool test_wp5_1c_v4_abort_reason(std::string& detail) {
        Position p;
        if (!p.parse_sfen("3lkl3/3gpp3/3GS4/3G5/9/9/9/9/9 b G 1")) { detail = " [sfen]"; return false; }

        // Case A: max_ms_ = 0.0 (already expired) combined with 2048-aligned local 1C probe cap (5 nodes -> hits 4096)
        NominalExclusionSolver s1(200000, 5000.0, this, -1, nullptr, 7);
        std::vector<uint64_t> path1;
        auto no1 = s1.mid_nominal_or(p, INF_PN - 1, INF_PN - 1, 7, path1);
        if (s1.aborted_ || no1.pn != 0) { detail = " [nom_prove1_fail]"; return false; }
        const uint64_t aligned_k = ((s1.nodes_ / 2048u) + 2u) * 2048u;
        s1.nodes_ = aligned_k - 5u;
        Position ep1 = p;
        std::vector<uint64_t> epath1;
        std::unordered_map<uint64_t, NominalExclusionSolver::SakuiEnumRes> memo1;
        bool trunc1 = false;
        s1.clear_abort();
        s1.enable_1c_ = true;
        s1.same_to_probe_budget_ = 5;
        s1.max_nodes_ = s1.nodes_ + 200000;
        s1.max_ms_ = 0.0;  // already expired!
        s1.enumerate_sakui_or(ep1, 7, epath1, 32, trunc1, memo1);
        if (!(s1.aborted_ && s1.abort_reason_ == NominalExclusionSolver::NomAbortReason::TIME_LIMIT && trunc1)) {
            detail = " [time_limit_2048_lost_aborted=" + std::to_string(s1.aborted_ ? 1 : 0) +
                     "_reason=" + std::to_string(static_cast<int>(s1.abort_reason_)) + "]";
            return false;
        }

        // Case B: external_stop_ set -> must abort with EXTERNAL_STOP and never clear
        NominalExclusionSolver s2(200000, 5000.0, this, -1, nullptr, 7);
        std::vector<uint64_t> path2;
        auto no2 = s2.mid_nominal_or(p, INF_PN - 1, INF_PN - 1, 7, path2);
        if (s2.aborted_ || no2.pn != 0) { detail = " [nom_prove2_fail]"; return false; }
        std::atomic<bool> stop_flag{true};
        std::atomic<bool>* saved_ext = external_stop_;
        external_stop_ = &stop_flag;
        Position ep2 = p;
        std::vector<uint64_t> epath2;
        std::unordered_map<uint64_t, NominalExclusionSolver::SakuiEnumRes> memo2;
        bool trunc2 = false;
        s2.clear_abort();
        s2.enable_1c_ = true;
        s2.same_to_probe_budget_ = 50000;
        s2.max_nodes_ = s2.nodes_ + 200000;
        s2.enumerate_sakui_or(ep2, 7, epath2, 32, trunc2, memo2);
        external_stop_ = saved_ext;
        if (!(s2.aborted_ && s2.abort_reason_ == NominalExclusionSolver::NomAbortReason::EXTERNAL_STOP && trunc2)) {
            detail = " [ext_stop_lost]"; return false;
        }

        // Case C: host deadline_ expired -> must abort with TIME_LIMIT and never clear
        NominalExclusionSolver s3(200000, 5000.0, this, -1, nullptr, 7);
        std::vector<uint64_t> path3;
        auto no3 = s3.mid_nominal_or(p, INF_PN - 1, INF_PN - 1, 7, path3);
        if (s3.aborted_ || no3.pn != 0) { detail = " [nom_prove3_fail]"; return false; }
        const bool saved_has_dl = has_deadline_;
        const auto saved_dl = deadline_;
        has_deadline_ = true;
        deadline_ = std::chrono::steady_clock::now() - std::chrono::seconds(1);
        Position ep3 = p;
        std::vector<uint64_t> epath3;
        std::unordered_map<uint64_t, NominalExclusionSolver::SakuiEnumRes> memo3;
        bool trunc3 = false;
        s3.clear_abort();
        s3.enable_1c_ = true;
        s3.same_to_probe_budget_ = 5;
        s3.max_nodes_ = s3.nodes_ + 200000;
        s3.enumerate_sakui_or(ep3, 7, epath3, 32, trunc3, memo3);
        has_deadline_ = saved_has_dl;
        deadline_ = saved_dl;
        if (!(s3.aborted_ && s3.abort_reason_ == NominalExclusionSolver::NomAbortReason::TIME_LIMIT && trunc3)) {
            detail = " [deadline_lost]"; return false;
        }
        return true;
    }

    // WP-5-1C v4 Fix 3 counterexample test: path_contains skip marks path_dep=true (distinct from budget truncated)
    // and MUST NOT pollute shared memo, so a subsequent clean-path call matches a fresh memo exactly.
    bool test_wp5_1c_v4_path_memo_soundness(std::string& detail) {
        Position p;
        if (!p.parse_sfen("2l1k1l2/2pg1pp2/4S4/1B7/9/9/9/9/9 b - 1")) { detail = " [sfen]"; return false; }
        NominalExclusionSolver s1(200000, 5000.0, this, -1, nullptr, 3);
        std::vector<uint64_t> path;
        auto no = s1.mid_nominal_or(p, INF_PN - 1, INF_PN - 1, 3, path);
        if (s1.aborted_ || no.pn != 0) { detail = " [nom_prove_fail]"; return false; }

        MoveList checks;
        p.generate_checks(checks);
        uint64_t pk_8d6bp = 0;
        for (Move cm : checks) {
            if (cm.to_usi() == "8d6b+") {
                Position tmp = p;
                tmp.do_move(cm);
                pk_8d6bp = s1.nominal_key(tmp);
                break;
            }
        }
        if (pk_8d6bp == 0) { detail = " [alt_move_not_found]"; return false; }

        const uint64_t root_mkey = s1.nominal_key(p) ^ (static_cast<uint64_t>(3) * 0x9e3779b97f4a7c15ULL);
        std::unordered_map<uint64_t, NominalExclusionSolver::SakuiEnumRes> shared_memo;

        // Path 1: ancestor path contains pk(8d6b+) -> path_dep=true, trunc=NO (no budget hit), NOT cached in shared_memo!
        Position ep1 = p;
        std::vector<uint64_t> path1 = {pk_8d6bp};
        bool trunc1 = false;
        s1.clear_abort();
        s1.enable_1c_ = true;
        s1.same_to_probe_budget_ = 100000;
        s1.max_nodes_ = s1.nodes_ + 200000;
        auto er1 = s1.enumerate_sakui_or(ep1, 3, path1, 32, trunc1, shared_memo);
        if (!(er1.mated && er1.cands.size() == 7 && er1.path_dep && !trunc1 &&
              shared_memo.find(root_mkey) == shared_memo.end())) {
            detail = " [path1_bad_cnt=" + std::to_string(er1.cands.size()) +
                     "_pdep=" + std::to_string(er1.path_dep ? 1 : 0) +
                     "_tr=" + std::to_string(trunc1 ? 1 : 0) +
                     "_cached=" + std::to_string(shared_memo.find(root_mkey) != shared_memo.end() ? 1 : 0) + "]";
            return false;
        }

        // Path 2: clean ancestor path on the SAME shared_memo -> must find all 12 cands, trunc=NO, and cache cleanly!
        Position ep2 = p;
        std::vector<uint64_t> path2;
        bool trunc2 = false;
        s1.clear_abort();
        s1.same_to_probe_budget_ = 100000;
        s1.max_nodes_ = s1.nodes_ + 200000;
        auto er2 = s1.enumerate_sakui_or(ep2, 3, path2, 32, trunc2, shared_memo);

        // Path 3: clean ancestor path with a fresh memo -> must match Path 2 identically!
        Position ep3 = p;
        std::vector<uint64_t> path3;
        std::unordered_map<uint64_t, NominalExclusionSolver::SakuiEnumRes> clean_memo;
        bool trunc3 = false;
        s1.clear_abort();
        s1.same_to_probe_budget_ = 100000;
        s1.max_nodes_ = s1.nodes_ + 200000;
        auto er3 = s1.enumerate_sakui_or(ep3, 3, path3, 32, trunc3, clean_memo);

        auto to_usi_set = [](const std::vector<SakuiCandidate>& cs) {
            std::vector<std::string> v;
            v.reserve(cs.size());
            for (const auto& c : cs) {
                std::string s;
                for (size_t i = 0; i < c.pv.size(); ++i) {
                    if (i) s += ' ';
                    s += c.pv[i].to_usi();
                }
                v.push_back(std::move(s));
            }
            std::sort(v.begin(), v.end());
            return v;
        };
        if (!(er2.mated && !er2.path_dep && !trunc2 && er2.cands.size() == 12 &&
              er3.mated && !er3.path_dep && !trunc3 && er3.cands.size() == 12 &&
              to_usi_set(er2.cands) == to_usi_set(er3.cands) &&
              shared_memo.find(root_mkey) != shared_memo.end())) {
            detail = " [path2_vs_clean_mismatch_p2=" + std::to_string(er2.cands.size()) +
                     "_p3=" + std::to_string(er3.cands.size()) + "]";
            return false;
        }
        return true;
    }

    // WP-5-1C v4 Check 4 regression test: --sakui-mode ON/OFF produces identical mate proof certificates
    // even when bounded sakui enumeration probes btt_/bproof_.
    bool test_wp5_1c_v4_proof_cert_isolation(std::string& detail) {
        Position p;
        if (!p.parse_sfen("3lkl3/3gpp3/3GS4/3G5/9/9/9/9/9 b G 1")) { detail = " [sfen]"; return false; }
        DfPnSolver sv_off(1u << 14), sv_on(1u << 14);
        Config cfg_off;
        cfg_off.max_nodes = 200000;
        cfg_off.num_threads = 1;
        cfg_off.find_shortest = true;
        cfg_off.find_nominal = true;
        cfg_off.nominal_max_nodes = 1;  // force nominal budget exhaustion -> bounded sakui path (probe_bounded_partner)
        cfg_off.generate_proof_cert = true;
        cfg_off.sakui_mode = false;
        Config cfg_on = cfg_off;
        cfg_on.sakui_mode = true;
        cfg_on.sakui_max_pvs = 32;
        auto r_off = sv_off.solve(p, cfg_off);
        auto r_on  = sv_on.solve(p, cfg_on);
        if (!(r_off.verdict == Verdict::MATE && r_on.verdict == Verdict::MATE &&
              r_off.proof_status == proof::VerificationStatus::VALID &&
              r_on.proof_status == proof::VerificationStatus::VALID &&
              r_on.sakui_source == "bounded" &&
              r_off.proof_dag_nodes == r_on.proof_dag_nodes &&
              r_off.proof_dag_edges == r_on.proof_dag_edges &&
              r_off.proof_cert_json == r_on.proof_cert_json)) {
            detail = " [cert_mismatch_src=" + r_on.sakui_source + "]";
            return false;
        }
        return true;
    }

    // WP-5-1B Fix B counterexample test: nominal partner probe abort & re-enumeration abort
    bool test_wp5_1b_nominal_abort_trunc(std::string& detail) {
        Position p;
        if (!p.parse_sfen("3lkl3/3gpp3/3GS4/9/9/9/9/9/9 b G 1")) { detail = " [sfen]"; return false; }
        NominalExclusionSolver s1(200000, 5000.0, this, -1, nullptr, 7);
        std::vector<uint64_t> path;
        path.reserve(16);
        NominalExclusionSolver::NominalOutcome no = s1.mid_nominal_or(p, INF_PN - 1, INF_PN - 1, 7, path);
        if (s1.aborted_ || no.pn != 0) { detail = " [nom_prove_fail]"; return false; }
        const uint64_t root_mkey = s1.nominal_key(p) ^ (static_cast<uint64_t>(7) * 0x9e3779b97f4a7c15ULL);
        // Sub-case B1: partner probe aborts on global node budget
        bool hit_b1 = false;
        for (uint64_t extra = 1; extra <= 120; ++extra) {
            Position ep = p;
            std::vector<uint64_t> epath;
            std::unordered_map<uint64_t, NominalExclusionSolver::SakuiEnumRes> memo;
            bool trunc = false;
            s1.aborted_ = false;
            s1.max_nodes_ = s1.nodes_ + extra;
            auto er = s1.enumerate_sakui_or(ep, 7, epath, 32, trunc, memo);
            if (er.mated && !er.cands.empty() && er.cands.size() < 4) {
                if (!(trunc && s1.aborted_ && memo.find(root_mkey) == memo.end())) {
                    detail += " [b1_probe_abort_fail]"; return false;
                }
                hit_b1 = true;
                break;
            }
        }
        if (!hit_b1) { detail += " [b1_not_reproduced]"; return false; }
        // Now run full enumeration so BOTH 5c6b+ and partner 5c6b are proved in nproof_
        {
            Position ep = p;
            std::vector<uint64_t> epath;
            std::unordered_map<uint64_t, NominalExclusionSolver::SakuiEnumRes> memo;
            bool trunc = false;
            s1.aborted_ = false;
            s1.max_nodes_ = s1.nodes_ + 200000;
            auto er = s1.enumerate_sakui_or(ep, 7, epath, 32, trunc, memo);
            if (!(er.mated && er.cands.size() == 4 && !trunc && s1.sakui_probe_nodes_ > 0)) {
                detail += " [b_full_fail]"; return false;
            }
        }
        // Sub-case B2: partner is already PROVED in nproof_, abort occurs inside partner enumerate_sakui_and
        bool hit_b2 = false;
        for (uint64_t extra = 1; extra <= 120; ++extra) {
            Position ep = p;
            std::vector<uint64_t> epath;
            std::unordered_map<uint64_t, NominalExclusionSolver::SakuiEnumRes> memo;
            bool trunc = false;
            s1.aborted_ = false;
            s1.max_nodes_ = s1.nodes_ + extra;
            auto er = s1.enumerate_sakui_or(ep, 7, epath, 32, trunc, memo);
            if (er.mated && !er.cands.empty() && er.cands.size() < 4) {
                if (!(trunc && s1.aborted_ && memo.find(root_mkey) == memo.end())) {
                    detail += " [b2_reenum_abort_fail]"; return false;
                }
                hit_b2 = true;
                break;
            }
        }
        if (!hit_b2) { detail += " [b2_not_reproduced]"; return false; }
        return true;
    }
};

// ============================================================================
// 8. Formatting, Self-Test Suite, Benchmark & USI
// ============================================================================

inline std::string format_pv_jp(const std::vector<Move>& pv) {
    std::string out;
    Color c = BLACK;
    Square prev_to = SQ_NONE;
    for (size_t i = 0; i < pv.size(); ++i) {
        if (i > 0) out += ' ';
        out += pv[i].to_jp(c, prev_to);
        prev_to = pv[i].to();
        c = opp(c);
    }
    return out;
}

inline std::string format_pv_usi(const std::vector<Move>& pv) {
    std::string out;
    for (size_t i = 0; i < pv.size(); ++i) {
        if (i > 0) out += ' ';
        out += pv[i].to_usi();
    }
    return out;
}

struct TestCase {
    std::string name;
    std::string sfen;
    Verdict expected;
    int expected_plies;
};

inline void run_usi_stream(std::istream& in, std::ostream& out);

inline int run_self_test(bool verbose_stats = false) {
    std::vector<TestCase> suite = {
        {"T01_1ply_atamakin",         "7kl/9/7P1/9/9/9/9/9/9 b G 1",         Verdict::MATE,    1},
        {"T02_uchifuzume_illegal",    "7kl/9/7G1/9/9/9/9/9/9 b P 1",         Verdict::NO_MATE, -1},
        {"T03_tsukifuzume_legal",     "7kl/9/7P1/5B3/9/9/9/9/9 b - 1",       Verdict::MATE,    1},
        {"T04_1ply_double_check",     "6lkl/9/6PBP/7R1/9/9/9/9/9 b - 1",     Verdict::MATE,    1},
        {"T05_3ply_sacrifice",        "7sk/9/7PP/9/9/9/9/9/9 b R2G 1",       Verdict::MATE,    3},
        {"T06_3ply_rook_battery",     "6skl/9/7S1/9/7R1/9/9/9/9 b G 1",      Verdict::MATE,    3},
        {"T07_3ply_avoid_uchifuzume", "7kl/9/7G1/9/9/9/9/9/9 b RP 1",        Verdict::MATE,    3},
        {"T08_5ply_knight_gold",      "8k/6g1l/7PP/9/9/9/9/9/9 b N2G 1",     Verdict::MATE,    5},
        {"T09_5ply_pin_mate",         "6rkl/7p1/7P1/6B2/9/9/9/9/9 b 2G 1",   Verdict::MATE,    5},
        {"T10_7ply_silver_recap",     "7sk/9/7P1/7S1/9/9/9/9/9 b 2G 1",      Verdict::MATE,    7},
        {"T11_9ply_rook_gold",        "7nk/7g1/6PPP/9/9/9/9/9/9 b R2G 1",    Verdict::MATE,    9},
        {"T12_no_mate_open_king",     "4k4/9/9/9/9/9/9/9/9 b G 1",           Verdict::NO_MATE, -1},
        {"T13_perpetual_loop",        "8k/9/7P1/9/9/9/9/9/9 b R 1",          Verdict::NO_MATE, -1},
        {"T14_9ply_rook_sacrifice",   "6nsk/7g1/6P1P/7S1/9/9/9/9/8R b 2G 1", Verdict::MATE,    9},
        {"T15_11ply_rook_gold",       "7nk/6pg1/5PPPP/9/9/9/9/9/9 b R2G 1",  Verdict::MATE,   11},
        {"T16_no_mate_with_gold",     "6nsk/8l/6P1P/9/9/9/9/9/9 b 2G 1",     Verdict::NO_MATE, -1},
    };

    DfPnSolver solver(1u << 16);
    DfPnSolver::Config cfg;
    cfg.max_nodes = 2000000;
    cfg.find_shortest = true;
    cfg.verify_proof = true;

    int passed = 0;
    uint64_t total_nodes = 0, total_tt = 0, total_mudaai = 0, total_tca = 0;
    double total_ms = 0.0;

    std::cout << "=== Kagero-Tsume v0.6.3 (M2 NEON + #222 Nominal + REQ-003 Eval) Self-Test & Benchmark ===\n";
    for (const auto& tc : suite) {
        Position pos;
        if (!pos.parse_sfen(tc.sfen)) {
            std::cout << "[FAIL] " << tc.name << " (SFEN parse error)\n";
            continue;
        }
        auto res = solver.solve(pos, cfg);
        bool ok = (res.verdict == tc.expected);
        if (res.verdict == Verdict::MATE && !res.verified) ok = false;
        if (ok && tc.expected_plies > 0 && res.verified_max_plies != tc.expected_plies) ok = false;

        total_nodes += res.stats.nodes;
        total_tt += res.stats.tt_hits;
        total_mudaai += res.stats.mudaai_skips;
        total_tca += res.stats.tca_bumps;
        total_ms += res.stats.elapsed_ms;

        const char* vstr = (res.verdict == Verdict::MATE) ? "MATE" :
                           (res.verdict == Verdict::NO_MATE) ? "NO_MATE" : "UNKNOWN";
        std::cout << (ok ? "[PASS] " : "[FAIL] ")
                  << std::left << std::setw(26) << tc.name
                  << " " << std::setw(7) << vstr
                  << " plies=" << std::setw(2) << res.verified_max_plies
                  << " ver=" << (res.verdict == Verdict::MATE ? (res.verified ? "OK" : "NG") : "--")
                  << " nodes=" << std::setw(6) << res.stats.nodes
                  << " ms=" << std::fixed << std::setprecision(2) << std::setw(6) << res.stats.elapsed_ms;
        if (verbose_stats) {
            std::cout << " tt=" << res.stats.tt_hits
                      << " mudaai=" << res.stats.mudaai_skips
                      << " tca=" << res.stats.tca_bumps;
        } else if (res.verdict == Verdict::MATE) {
            std::cout << "  " << format_pv_jp(res.pv);
        }
        std::cout << "\n";
        if (ok) passed++;
    }
    // Synthetic regression test: distant-check mate-in-1 must record White's empty-hand
    // dependency in proof_hand so TT hand-dominance never returns false ST_PROVEN when
    // White later holds an interposition piece (tested in both 1T and 4T paths).
    int extra_total = 0, extra_passed = 0;
    {
        const char* sfen_white_empty_3ply =
            "7l1/7nk/6+R2/6S2/9/snnnlll2/+p+p+p+p+p+p+p+p+p/+p+p+p+p+p+p+p+p1/rbbggggss b P 1";
        const char* sfen_white_has_pawn_nomate =
            "7lk/7n1/7+R1/6S2/9/snnnlll2/+p+p+p+p+p+p+p+p+p/+p+p+p+p+p+p+p+p1/rbbggggss b - 1";
        for (int nthreads : {1, 4}) {
            extra_total++;
            DfPnSolver reg_solver(1u << 14);
            DfPnSolver::Config rcfg;
            rcfg.max_nodes = 200000;
            rcfg.find_shortest = false;
            rcfg.verify_proof = true;
            rcfg.num_threads = nthreads;
            Position p_mate, p_nomate;
            bool ok = p_mate.parse_sfen(sfen_white_empty_3ply) &&
                      p_nomate.parse_sfen(sfen_white_has_pawn_nomate);
            SolveResult r1, r2;
            if (ok) {
                r1 = reg_solver.solve(p_mate, rcfg);
                r2 = reg_solver.solve(p_nomate, rcfg);
                ok = (r1.verdict == Verdict::MATE && r1.verified &&
                      r1.verified_max_plies == 3 &&
                      r2.verdict == Verdict::NO_MATE);
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26)
                      << (nthreads == 1 ? "T17_distant_m1_ph_1T" : "T18_distant_m1_ph_4T")
                      << " " << std::setw(7)
                      << (r2.verdict == Verdict::NO_MATE ? "NO_MATE" :
                          r2.verdict == Verdict::MATE ? "MATE" : "UNKNOWN")
                      << " plies=" << std::setw(2) << r1.verified_max_plies
                      << " ver=" << (ok ? "OK" : "NG")
                      << " nodes=" << std::setw(6) << (r1.stats.nodes + r2.stats.nodes)
                      << " ms=" << std::fixed << std::setprecision(2) << std::setw(6)
                      << (r1.stats.elapsed_ms + r2.stats.elapsed_ms) << "\n";
            if (ok) extra_passed++;
        }
        for (int nthreads : {1, 4}) {
            extra_total++;
            DfPnSolver reg_solver(1u << 14);
            Position p_mate, p_nomate;
            bool ok = p_mate.parse_sfen(sfen_white_empty_3ply) &&
                      p_nomate.parse_sfen(sfen_white_has_pawn_nomate) &&
                      reg_solver.test_bounded_proof_hand_regression(p_mate, p_nomate, nthreads);
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26)
                      << (nthreads == 1 ? "T19_bdom_distant_m1_1T" : "T20_bdom_distant_m1_4T")
                      << " " << std::setw(7) << (ok ? "NO_MATE" : "FAIL")
                      << " plies=3  ver=" << (ok ? "OK" : "NG") << "\n";
            if (ok) extra_passed++;
        }
        // Regression: NominalExclusionSolver descend_from_best must test d=1 from best_len=3.
        const char* sfen_nominal_3to1 = "7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1";
        for (int nthreads : {1, 4}) {
            extra_total++;
            DfPnSolver reg_solver(1u << 14);
            Position p_nom;
            bool ok = p_nom.parse_sfen(sfen_nominal_3to1) &&
                      reg_solver.test_nominal_descend_3to1_regression(p_nom, nthreads);
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26)
                      << (nthreads == 1 ? "T21_nominal_3to1_1T" : "T22_nominal_3to1_4T")
                      << " " << std::setw(7) << (ok ? "MATE" : "FAIL")
                      << " plies=1  ver=" << (ok ? "OK" : "NG") << "\n";
            if (ok) extra_passed++;
        }
        // Regression: staged interposition expansion on interposition-only evasion (MATE)
        // and interposition-refutes-mate (NO_MATE), verified in both 1T and 4T.
        const char* sfen_inter_only_mate = "7lk/7n1/7R1/6B2/9/9/9/9/9 b - 1";
        for (int nthreads : {1, 4}) {
            extra_total++;
            DfPnSolver reg_solver(1u << 14);
            DfPnSolver::Config rcfg;
            rcfg.max_nodes = 200000;
            rcfg.find_shortest = false;
            rcfg.verify_proof = true;
            rcfg.num_threads = nthreads;
            rcfg.staged_interpositions = true;
            Position p_io;
            SolveResult r_on, r_off;
            bool ok = p_io.parse_sfen(sfen_inter_only_mate);
            if (ok) {
                r_on = reg_solver.solve(p_io, rcfg);
                DfPnSolver reg_solver_off(1u << 14);
                rcfg.staged_interpositions = false;
                r_off = reg_solver_off.solve(p_io, rcfg);
                ok = (r_on.verdict == Verdict::MATE && r_on.verified &&
                      r_off.verdict == Verdict::MATE && r_off.verified &&
                      r_on.verified_max_plies == 3 && r_off.verified_max_plies == 3);
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26)
                      << (nthreads == 1 ? "T23_staged_inter_only_1T" : "T24_staged_inter_only_4T")
                      << " " << std::setw(7) << (ok ? "MATE" : "FAIL")
                      << " plies=3  ver=" << (ok ? "OK" : "NG") << "\n";
            if (ok) extra_passed++;
        }
        for (int nthreads : {1, 4}) {
            extra_total++;
            DfPnSolver reg_solver(1u << 14);
            DfPnSolver::Config rcfg;
            rcfg.max_nodes = 200000;
            rcfg.find_shortest = false;
            rcfg.verify_proof = true;
            rcfg.num_threads = nthreads;
            rcfg.staged_interpositions = true;
            Position p_ref;
            bool ok = p_ref.parse_sfen(sfen_white_has_pawn_nomate);
            if (ok) {
                auto r_on = reg_solver.solve(p_ref, rcfg);
                DfPnSolver reg_solver_off(1u << 14);
                rcfg.staged_interpositions = false;
                auto r_off = reg_solver_off.solve(p_ref, rcfg);
                ok = (r_on.verdict == Verdict::NO_MATE && r_off.verdict == Verdict::NO_MATE);
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26)
                      << (nthreads == 1 ? "T25_staged_inter_refute_1T" : "T26_staged_inter_refute_4T")
                      << " " << std::setw(7) << (ok ? "NO_MATE" : "FAIL")
                      << " plies=0  ver=" << (ok ? "OK" : "NG") << "\n";
            if (ok) extra_passed++;
        }
        // Regression: instant futile-interposition collapse + staged interposition under --shortest
        // across all 4 paths (mid/mid_worker/mid_bounded/mid_bounded_worker) in 1T and 4T.
        for (int nthreads : {1, 4}) {
            extra_total++;
            DfPnSolver reg_solver(1u << 14);
            DfPnSolver::Config rcfg;
            rcfg.max_nodes = 200000;
            rcfg.find_shortest = true;
            rcfg.verify_proof = true;
            rcfg.num_threads = nthreads;
            rcfg.staged_interpositions = true;
            Position p_io;
            bool ok = p_io.parse_sfen(sfen_inter_only_mate);
            if (ok) {
                auto r_on = reg_solver.solve(p_io, rcfg);
                DfPnSolver reg_solver_off(1u << 14);
                rcfg.staged_interpositions = false;
                auto r_off = reg_solver_off.solve(p_io, rcfg);
                ok = (r_on.verdict == Verdict::MATE && r_on.verified && r_on.shortest_proven &&
                      r_on.verified_max_plies == 3 && r_on.stats.mudaai_skips > 0 &&
                      r_off.verdict == Verdict::MATE && r_off.verified && r_off.shortest_proven &&
                      r_off.verified_max_plies == 3 && r_off.stats.mudaai_skips > 0);
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26)
                      << (nthreads == 1 ? "T27_instant_mudaai_sh_1T" : "T28_instant_mudaai_sh_4T")
                      << " " << std::setw(7) << (ok ? "MATE" : "FAIL")
                      << " plies=3  ver=" << (ok ? "OK" : "NG") << "\n";
            if (ok) extra_passed++;
        }
        // Regression: split TranspositionTable (dom_clusters_ / work_clusters_) under tight TT budget
        // with --shortest in 1T and 4T.
        for (int nthreads : {1, 4}) {
            extra_total++;
            DfPnSolver reg_solver(1u << 10);
            DfPnSolver::Config rcfg;
            rcfg.max_nodes = 300000;
            rcfg.find_shortest = true;
            rcfg.verify_proof = true;
            rcfg.num_threads = nthreads;
            Position p_tt;
            bool ok = p_tt.parse_sfen(suite[10].sfen); // T11_9ply_rook_gold
            if (ok) {
                auto r_tt = reg_solver.solve(p_tt, rcfg);
                ok = (r_tt.verdict == Verdict::MATE && r_tt.verified &&
                      r_tt.shortest_proven && r_tt.verified_max_plies == 9);
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26)
                      << (nthreads == 1 ? "T29_split_tt_pressure_1T" : "T30_split_tt_pressure_4T")
                      << " " << std::setw(7) << (ok ? "MATE" : "FAIL")
                      << " plies=9  ver=" << (ok ? "OK" : "NG") << "\n";
            if (ok) extra_passed++;
        }
        // Regression: --sakui-mode enumerates same-length (変同) defender branches and ranks
        // surplus=NO before surplus=YES, and NoMudaai takes the same surplus=NO defence (RULING-08).
        const char* sfen_sakui_hendo = "7kl/6g2/6GP1/7RG/9/9/9/9/9 b S 1";
        for (int nthreads : {1, 4}) {
            extra_total++;
            DfPnSolver reg_solver(1u << 14);
            DfPnSolver::Config rcfg;
            rcfg.max_nodes = 200000;
            rcfg.find_shortest = true;
            rcfg.verify_proof = true;
            rcfg.find_nominal = true;
            rcfg.sakui_mode = true;
            rcfg.sakui_max_pvs = 16;
            rcfg.num_threads = nthreads;
            Position p_sh;
            bool ok = p_sh.parse_sfen(sfen_sakui_hendo);
            if (ok) {
                auto r_sh = reg_solver.solve(p_sh, rcfg);
                bool has_surp0 = false, has_surp1 = false;
                for (const auto& c : r_sh.sakui_candidates) {
                    if (c.plies == 3 && c.surplus_count == 0) has_surp0 = true;
                    if (c.plies == 3 && c.surplus_count > 0) has_surp1 = true;
                }
                ok = (r_sh.verdict == Verdict::MATE && r_sh.verified && r_sh.shortest_proven &&
                      r_sh.verified_max_plies == 3 && !r_sh.mudaai_excluded_surplus &&
                      r_sh.sakui_candidates.size() >= 2 &&
                      r_sh.sakui_candidates.front().plies == 3 &&
                      r_sh.sakui_candidates.front().surplus_count == 0 &&
                      has_surp0 && has_surp1);
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26)
                      << (nthreads == 1 ? "T31_sakui_hendo_1T" : "T32_sakui_hendo_4T")
                      << " " << std::setw(7) << (ok ? "MATE" : "FAIL")
                      << " plies=3  ver=" << (ok ? "OK" : "NG") << "\n";
            if (ok) extra_passed++;
        }
        // T33/T34: Stage 2 (mid_bounded / mid_bounded_worker) staged interposition symmetry & shortest equivalence (1T/4T)
        const std::string sfen_bounded_staged = "7nk/6pg1/5PPPP/9/9/9/9/9/9 b R2G 1";
        for (int nthreads : {1, 4}) {
            extra_total++;
            DfPnSolver s_on(1u << 15);
            DfPnSolver s_off(1u << 15);
            DfPnSolver::Config rcfg;
            rcfg.max_nodes = 400000;
            rcfg.find_shortest = true;
            rcfg.verify_proof = true;
            rcfg.find_nominal = false;
            rcfg.num_threads = nthreads;
            Position p_bs, p_io;
            bool ok = p_bs.parse_sfen(sfen_bounded_staged) && p_io.parse_sfen(sfen_inter_only_mate);
            if (ok) {
                rcfg.staged_interpositions = true;
                auto r_on = s_on.solve(p_bs, rcfg);
                auto r_io_on = s_on.solve(p_io, rcfg);
                rcfg.staged_interpositions = false;
                auto r_off = s_off.solve(p_bs, rcfg);
                auto r_io_off = s_off.solve(p_io, rcfg);
                ok = (r_on.verdict == Verdict::MATE && r_on.verified && r_on.shortest_proven &&
                      r_off.verdict == Verdict::MATE && r_off.verified && r_off.shortest_proven &&
                      r_on.verified_max_plies == 11 && r_off.verified_max_plies == 11 &&
                      r_on.stats.staged_inter_nodes > 0 &&
                      r_io_on.verdict == Verdict::MATE && r_io_on.verified && r_io_on.shortest_proven &&
                      r_io_off.verdict == Verdict::MATE && r_io_off.verified && r_io_off.shortest_proven &&
                      r_io_on.verified_max_plies == 3 && r_io_off.verified_max_plies == 3);
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26)
                      << (nthreads == 1 ? "T33_bounded_staged_1T" : "T34_bounded_staged_4T")
                      << " " << std::setw(7) << (ok ? "MATE" : "FAIL")
                      << " plies=11 ver=" << (ok ? "OK" : "NG") << "\n";
            if (ok) extra_passed++;
        }
        // T35/T36: NominalExclusionSolver stripped-hand futility check (must NOT over-exclude a
        // captured interposition whose piece is required to deliver mate within l0 plies, 1T/4T)
        const std::string sfen_nominal_used_inter = "brlll4/lssss4/7gn/5Bnp1/7k1/5RP1P/8p/6pN1/6N2 b - 1";
        for (int nthreads : {1, 4}) {
            extra_total++;
            DfPnSolver sn(1u << 15);
            DfPnSolver::Config ncfg;
            ncfg.max_nodes = 200000;
            ncfg.find_shortest = true;
            ncfg.verify_proof = true;
            ncfg.find_nominal = true;
            ncfg.num_threads = nthreads;
            Position p_nu;
            bool ok = p_nu.parse_sfen(sfen_nominal_used_inter);
            int nm_pl = 0;
            if (ok) {
                auto rn = sn.solve(p_nu, ncfg);
                nm_pl = rn.mudaai_excluded_plies;
                ok = (rn.verdict == Verdict::MATE && rn.verified && rn.shortest_proven &&
                      rn.verified_max_plies == 5 && rn.mudaai_excluded_plies == 5 &&
                      !rn.mudaai_excluded_surplus);
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26)
                      << (nthreads == 1 ? "T35_nominal_used_inter_1T" : "T36_nominal_used_inter_4T")
                      << " " << std::setw(7) << (ok ? "MATE" : "FAIL")
                      << " plies=" << std::setw(2) << nm_pl
                      << " ver=" << (ok ? "OK" : "NG") << "\n";
            if (ok) extra_passed++;
        }
        // T37/T38: Minimax-sound PV minimization ancestor AND-node regression (1T/4T)
        const std::string sfen_pv_minimax = "5l3/5pk2/7p1/5PPPP/9/9/9/9/9 b RG 1";
        for (int nthreads : {1, 4}) {
            extra_total++;
            DfPnSolver spv(1u << 15);
            Position p_pv;
            bool ok = p_pv.parse_sfen(sfen_pv_minimax) &&
                      spv.test_pv_minimax_ancestor_regression(p_pv, nthreads);
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26)
                      << (nthreads == 1 ? "T37_pv_minimax_anc_1T" : "T38_pv_minimax_anc_4T")
                      << " " << std::setw(7) << (ok ? "MATE" : "FAIL")
                      << " plies=5  ver=" << (ok ? "OK" : "NG") << "\n";
            if (ok) extra_passed++;
        }

        // T39/T40: Depth limit returns UNKNOWN (DEPTH_LIMIT), never false NO_MATE (1T/4T)
        for (int nthreads : {1, 4}) {
            extra_total++;
            DfPnSolver sd(1u << 14);
            DfPnSolver::Config dcfg;
            dcfg.max_nodes = 200000;
            dcfg.max_depth = 2;
            dcfg.num_threads = nthreads;
            Position p_d;
            bool ok = p_d.parse_sfen(suite[7].sfen); // T08_5ply_knight_gold
            AbortReason ar = AbortReason::NONE;
            Verdict v = Verdict::UNKNOWN;
            if (ok) {
                auto rd = sd.solve(p_d, dcfg);
                v = rd.verdict;
                ar = rd.abort_reason;
                ok = (rd.verdict == Verdict::UNKNOWN && rd.abort_reason == AbortReason::DEPTH_LIMIT);
            }
            const char* vs = (v == Verdict::MATE ? "MATE" : (v == Verdict::NO_MATE ? "NO_MATE" : "UNKNOWN"));
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26)
                      << (nthreads == 1 ? "T39_depth_limit_unk_1T" : "T40_depth_limit_unk_4T")
                      << " " << std::setw(7) << vs
                      << " reason=" << abort_reason_str(ar) << "\n";
            if (ok) extra_passed++;
        }

        // T41: Independent proof preserved despite truncated sibling + no TT truncation pollution
        {
            extra_total++;
            DfPnSolver st(1u << 15);
            Position p5, p3;
            bool ok = p5.parse_sfen(suite[7].sfen) && p3.parse_sfen(suite[4].sfen); // T08 (5ply), T05 (3ply)
            if (ok) {
                // Step A: truncate T08 at max_depth=2, then solve again on SAME solver with max_depth=200
                DfPnSolver::Config c1;
                c1.max_nodes = 200000;
                c1.max_depth = 2;
                auto r1 = st.solve(p5, c1);
                DfPnSolver::Config c2;
                c2.max_nodes = 200000;
                c2.max_depth = 200;
                c2.find_shortest = true;
                c2.verify_proof = true;
                auto r2 = st.solve(p5, c2);
                // Step B: T05 has a 3-ply mate plus deeper checking branches; max_depth=4 truncates
                // deeper siblings but must preserve the independent 3-ply proof.
                DfPnSolver::Config c3;
                c3.max_nodes = 200000;
                c3.max_depth = 4;
                c3.verify_proof = true;
                auto r3 = st.solve(p3, c3);
                ok = (r1.verdict == Verdict::UNKNOWN && r1.abort_reason == AbortReason::DEPTH_LIMIT &&
                      r2.verdict == Verdict::MATE && r2.verified && r2.verified_max_plies == 5 &&
                      r3.verdict == Verdict::MATE && r3.verified && r3.verified_max_plies == 3);
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T41_indep_proof_no_tt_pol"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << "\n";
            if (ok) extra_passed++;
        }

        // T42/T43: Unified budget (external_stop, max_time_ms) & minimize_strict_pv stop respect (1T/4T)
        for (int nthreads : {1, 4}) {
            extra_total++;
            DfPnSolver sb(1u << 15);
            Position p11;
            bool ok = p11.parse_sfen(suite[10].sfen); // T11_9ply_rook_gold
            if (ok) {
                std::atomic<bool> stop_flag{true};
                DfPnSolver::Config cstop;
                cstop.max_nodes = 500000;
                cstop.num_threads = nthreads;
                cstop.external_stop = &stop_flag;
                auto rs = sb.solve(p11, cstop);

                DfPnSolver::Config ctime;
                ctime.max_nodes = 500000;
                ctime.num_threads = nthreads;
                ctime.force_deadline_expired = true; // deterministic past deadline (clock-tick independent)
                auto rt = sb.solve(p11, ctime);

                // Also verify minimize_strict_pv honors external_stop (once on 1T)
                bool min_ok = true;
                if (nthreads == 1) {
                    DfPnSolver::Config cfull;
                    cfull.max_nodes = 200000;
                    cfull.verify_proof = true;
                    auto rf = sb.solve(p11, cfull);
                    min_ok = (rf.verdict == Verdict::MATE && rf.pv.size() >= 3 &&
                              sb.test_minimize_respects_stop_regression(p11, rf.pv));
                }
                ok = (rs.verdict == Verdict::UNKNOWN && rs.abort_reason == AbortReason::EXTERNAL_STOP &&
                      rt.verdict == Verdict::UNKNOWN && rt.abort_reason == AbortReason::TIME_LIMIT &&
                      min_ok);
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26)
                      << (nthreads == 1 ? "T42_budget_time_stop_1T" : "T43_budget_time_stop_4T")
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << "\n";
            if (ok) extra_passed++;
        }

        // T44: Proof verification failure downgrades MATE to UNKNOWN (VERIFICATION_FAILED)
        {
            extra_total++;
            DfPnSolver sv(1u << 14);
            Position p_nm;
            bool ok = p_nm.parse_sfen(suite[11].sfen) && // T12_no_mate_open_king
                      sv.test_verification_failure_downgrade_regression(p_nm);
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T44_verify_fail_downgrade"
                      << " " << std::setw(7) << (ok ? "UNKNOWN" : "FAIL")
                      << " reason=verification_failed\n";
            if (ok) extra_passed++;
        }

        // T45: Stage 1 verified MATE + Stage 2 shortest abort preserves MATE & strict_mate_upper_bound
        {
            extra_total++;
            DfPnSolver ss(1u << 15);
            Position p14;
            bool ok = p14.parse_sfen(suite[13].sfen); // T14_9ply_rook_sacrifice
            if (ok) {
                DfPnSolver::Config c1;
                c1.max_nodes = 500000;
                c1.find_shortest = false;
                c1.verify_proof = true;
                auto r1 = ss.solve(p14, c1);
                ok = (r1.verdict == Verdict::MATE && r1.verified && r1.stats.nodes > 0);
                if (ok) {
                    DfPnSolver ss2(1u << 15);
                    DfPnSolver::Config c2;
                    c2.max_nodes = r1.stats.nodes + 5; // enough for Stage 1, aborts Stage 2 bounded disproof
                    c2.find_shortest = true;
                    c2.verify_proof = true;
                    auto r2 = ss2.solve(p14, c2);
                    ok = (r2.verdict == Verdict::MATE && r2.verified && !r2.shortest_proven &&
                          r2.strict_claim == "strict_mate_upper_bound" &&
                          r2.abort_reason == AbortReason::NODE_LIMIT);
                }
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T45_stage2_abort_keep_mate"
                      << " " << std::setw(7) << (ok ? "MATE" : "FAIL")
                      << " claim=strict_mate_upper_bound\n";
            if (ok) extra_passed++;
        }

        // T46: check_uniqueness counts depth-limit and stop-aborted branches as unknown_branches
        {
            extra_total++;
            DfPnSolver su(1u << 14);
            Position p8;
            bool ok = p8.parse_sfen(suite[7].sfen); // T08_5ply_knight_gold
            if (ok) {
                DfPnSolver::Config cd;
                cd.max_nodes = 200000;
                cd.max_depth = 2;
                auto ud = su.check_uniqueness(p8, cd);

                std::atomic<bool> stop_flag{true};
                DfPnSolver::Config cs;
                cs.max_nodes = 200000;
                cs.external_stop = &stop_flag;
                auto us = su.check_uniqueness(p8, cs);

                ok = (ud.unknown_branches > 0 && ud.solutions.empty() &&
                      us.unknown_branches > 0 && us.solutions.empty());
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T46_uniqueness_unknown_br"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << "\n";
            if (ok) extra_passed++;
        }

        // T47: MoveList capacity (>256 legal moves) and overflow spill (no silent drop)
        {
            extra_total++;
            // Check >256 legal checks/evasions without drop + explicit CAP overflow spill check
            MoveList ml;
            Move sample{0x1234u};
            for (int i = 0; i < MoveList::CAP + 5; ++i) {
                ml.push_back(sample);
            }
            size_t iter_seen = 0;
            for (Move m : ml) { if (m == sample) ++iter_seen; }
            bool spill_ok = (ml.overflowed &&
                             ml.size() == static_cast<size_t>(MoveList::CAP + 5) &&
                             iter_seen == static_cast<size_t>(MoveList::CAP + 5) &&
                             ml[MoveList::CAP + 4] == sample);
            // Position with White King in center and Black holding all 7 piece types + promoted R/B
            Position p_many;
            bool gen_ok = p_many.parse_sfen("9/9/9/9/4k4/9/9/9/2+R3+B2 b RB2G2S2N2L9P 1");
            size_t cnt = 0;
            if (gen_ok) {
                MoveList checks;
                p_many.generate_checks(checks);
                cnt = checks.size();
                gen_ok = (!checks.overflowed && cnt > 0 && cnt <= 593);
            }
            bool ok = (spill_ok && gen_ok);
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T47_movelist_cap_spill"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL")
                      << " checks=" << cnt << " spill=" << ml.size() << "\n";
            if (ok) extra_passed++;
        }

        // T48/T49: Bounded ply-0 distant-check proof-hand soundness (1T/4T)
        for (int nthreads : {1, 4}) {
            extra_total++;
            DfPnSolver sbp(1u << 15);
            Position p_m, p_nm;
            bool ok = p_m.parse_sfen(sfen_white_empty_3ply) &&
                      p_nm.parse_sfen(sfen_white_has_pawn_nomate);
            if (ok) {
                DfPnSolver::Config c;
                c.max_nodes = 200000;
                c.num_threads = nthreads;
                c.find_shortest = true;
                c.verify_proof = true;
                auto rm = sbp.solve(p_m, c);
                auto rnm = sbp.solve(p_nm, c);
                ok = (rm.verdict == Verdict::MATE && rm.verified && rm.shortest_proven &&
                      rm.verified_max_plies == 3 && rnm.verdict == Verdict::NO_MATE);
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26)
                      << (nthreads == 1 ? "T48_bounded_ply0_hand_1T" : "T49_bounded_ply0_hand_4T")
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << "\n";
            if (ok) extra_passed++;
        }

        // T50: Strict SFEN validation (valid general & tsume accepted; malformed rejected)
        {
            extra_total++;
            auto check_sfen = [](const std::string& s) {
                Position p;
                return p.parse_sfen(s);
            };
            bool ok = true;
            // Valid general shogi & tsume-shogi SFENs
            ok = ok && check_sfen("lnsgkgsnl/1r5b1/ppppppppp/9/9/9/PPPPPPPPP/1B5R1/LNSGKGSNL b - 1");
            ok = ok && check_sfen("7kl/9/7P1/9/9/9/9/9/9 b G");       // 3-token tsume SFEN
            ok = ok && check_sfen("7kl/9/7P1/9/9/9/9/9/9 b G 1");     // 4-token tsume SFEN
            // Invalid SFENs must all be rejected
            ok = ok && !check_sfen("9/9/9/9/9/9/9/9/9 b");                         // missing hand
            ok = ok && !check_sfen("7kl/9/7P1/9/9/9/9/9/9 b G 1 extra");           // extra token
            ok = ok && !check_sfen("44k/9/9/9/9/9/9/9/9 b - 1");                   // consecutive digits
            ok = ok && !check_sfen("7kl/9/7P1/9/9/9/9/9/9 b 0P 1");                // zero hand count
            ok = ok && !check_sfen("7kl/9/7P1/9/9/9/9/9/9 b 1P 1");                // count==1 hand
            ok = ok && !check_sfen("7kl/9/7P1/9/9/9/9/9/9 b 02P 1");               // leading zero hand
            ok = ok && !check_sfen("7kl/9/7P1/9/9/9/9/9/9 b PP 1");                // duplicate piece
            ok = ok && !check_sfen("7kl/9/7P1/9/9/9/9/9/9 b 20P 1");               // piece count overflow
            ok = ok && !check_sfen("7kl/9/7P1/9/9/9/9/9/9 b G abc");               // non-numeric ply
            ok = ok && !check_sfen("7kl/7P1/7P1/9/9/9/9/9/9 b G 1");               // initial nifu
            ok = ok && !check_sfen("7kP/9/9/9/9/9/9/9/9 b G 1");                   // dead-end pawn
            ok = ok && !check_sfen("7kl/9/7R1/9/9/9/9/9/9 b G 1");                 // non-mover in check
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T50_sfen_strict_valid"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << "\n";
            if (ok) extra_passed++;
        }

        // T51: USI state management, invalid position rejection, illegal moves, stop & usinewgame
        {
            extra_total++;
            // Custom streambuf that pauses briefly before delivering "stop" after a valid "go"
            // so the 1-ply mate finishes deterministically before stop arrives.
            struct ScriptedStreamBuf : std::streambuf {
                std::vector<std::pair<std::string, int>> lines;
                size_t idx = 0;
                std::string cur;
                int_type underflow() override {
                    if (gptr() < egptr()) return traits_type::to_int_type(*gptr());
                    if (idx >= lines.size()) return traits_type::eof();
                    if (lines[idx].second > 0) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(lines[idx].second));
                    }
                    cur = lines[idx++].first;
                    setg(cur.data(), cur.data(), cur.data() + cur.size());
                    return traits_type::to_int_type(*gptr());
                }
            };
            ScriptedStreamBuf sbuf;
            sbuf.lines = {
                {"usi\n", 0},
                {"isready\n", 0},
                {"position sfen 7kl/9/7P1/9/9/9/9/9/9 b G 1\n", 0},
                {"go mate infinite\n", 0},
                {"stop\n", 30}, // allow 1-ply mate to complete and emit checkmate G*2b
                {"position sfen 7kl/9/7P1/9/9/9/9/9/9 b G 1 moves 7c7b\n", 0},
                {"go mate infinite\n", 0},
                {"stop\n", 0},
                {"position sfen bad_sfen\n", 0},
                {"go mate infinite\n", 0},
                {"stop\n", 0},
                {"usinewgame\n", 0},
                {"go mate infinite\n", 0},
                {"stop\n", 0},
                {"position sfen " + suite[14].sfen + "\n", 0},
                {"go mate infinite\n", 0},
                {"stop\n", 0}, // immediate stop during search
                {"quit\n", 0}
            };
            std::istream iss(&sbuf);
            std::ostringstream oss;
            run_usi_stream(iss, oss);
            std::string out = oss.str();
            bool ok = (out.find("usiok") != std::string::npos &&
                       out.find("readyok") != std::string::npos &&
                       out.find("checkmate G*2b") != std::string::npos &&
                       out.find("invalid position or illegal move") != std::string::npos &&
                       out.find("no valid position") != std::string::npos);
            // Ensure checkmate G*2b appears ONLY ONCE (never leaked from stale position after invalid/usinewgame)
            if (ok) {
                size_t first = out.find("checkmate G*2b");
                size_t second = out.find("checkmate G*2b", first + 1);
                ok = (second == std::string::npos);
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T51_usi_state_stop_life"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << "\n";
            if (ok) extra_passed++;
        }

        // T52: 4-path parity (1T/4T x normal/bounded) + max_depth=200 stack safety
        {
            extra_total++;
            Position p8, p12, p13;
            bool ok = p8.parse_sfen(suite[7].sfen) &&
                      p12.parse_sfen(suite[11].sfen) &&
                      p13.parse_sfen(suite[12].sfen);
            if (ok) {
                for (int nt : {1, 4}) {
                    DfPnSolver s1(1u << 14);
                    DfPnSolver::Config c;
                    c.max_nodes = 200000;
                    c.max_depth = 200;
                    c.num_threads = nt;
                    c.find_shortest = true;
                    c.verify_proof = true;
                    auto r8 = s1.solve(p8, c);
                    auto r12 = s1.solve(p12, c);
                    auto r13 = s1.solve(p13, c);
                    if (!(r8.verdict == Verdict::MATE && r8.verified && r8.shortest_proven && r8.verified_max_plies == 5 &&
                          r12.verdict == Verdict::NO_MATE &&
                          r13.verdict == Verdict::NO_MATE)) {
                        ok = false;
                        break;
                    }
                }
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T52_4path_parity_stack"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << "\n";
            if (ok) extra_passed++;
        }

        // T53: check_uniqueness shares one TOTAL node budget across root moves, reports every
        // unresolved first move with its reason, and agrees between 1T and 4T.
        {
            extra_total++;
            Position p8;
            bool ok = p8.parse_sfen(suite[7].sfen); // T08_5ply_knight_gold
            std::vector<uint32_t> first_moves[2];
            for (int k = 0; ok && k < 2; ++k) {
                const int nt = (k == 0) ? 1 : 4;
                DfPnSolver su(1u << 14);
                DfPnSolver::Config c;
                c.max_nodes = 1000000;  // 4T spends ~1.5x the nodes of 1T on this position
                c.num_threads = nt;
                auto ur = su.check_uniqueness(p8, c);
                if (ur.unknown_branches != 0 || !ur.unknown_moves.empty() || ur.solutions.empty()) ok = false;
                if (nt == 1 && ur.nodes > c.max_nodes) ok = false;
                for (const auto& sol : ur.solutions) {
                    if (sol.second.empty() || sol.second.front() != sol.first) ok = false;
                    first_moves[k].push_back(sol.first.pack24());
                }
                std::sort(first_moves[k].begin(), first_moves[k].end());
            }
            if (ok && first_moves[0] != first_moves[1]) ok = false;
            if (ok) {
                // Tiny budget: total spend stays within it; every unresolved move is listed as node_limit.
                DfPnSolver su(1u << 14);
                DfPnSolver::Config c;
                c.max_nodes = 40;
                auto ur = su.check_uniqueness(p8, c);
                ok = (ur.nodes <= c.max_nodes && ur.unknown_branches > 0 &&
                      ur.unknown_moves.size() == static_cast<size_t>(ur.unknown_branches));
                for (const auto& um : ur.unknown_moves) {
                    if (um.second != AbortReason::NODE_LIMIT) ok = false;
                }
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T53_unique_total_budget"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << "\n";
            if (ok) extra_passed++;
        }

        // T54: AND-node disproof prefers a pure (non-path-dependent, non-truncated) disproven child.
        // Loop-heavy synthetic positions must agree across 1T/4T x normal/--shortest.
        {
            extra_total++;
            Position pn, pm;
            bool ok = pn.parse_sfen("3s5/6n2/3g1k3/5b1G1/9/9/9/9/9 b RBP 1") &&   // NO_MATE, ~20k loop cuts
                      pm.parse_sfen("9/3l5/3r1+S2k/8l/8S/9/9/9/9 b BGS 1");        // MATE, shortest 7
            for (int nt : {1, 4}) {
                for (bool sh : {false, true}) {
                    if (!ok) break;
                    DfPnSolver s1(1u << 17);
                    DfPnSolver::Config c;
                    c.max_nodes = 2000000;
                    c.num_threads = nt;
                    c.find_shortest = sh;
                    c.verify_proof = true;
                    auto rn = s1.solve(pn, c);
                    DfPnSolver s2(1u << 17);
                    auto rm = s2.solve(pm, c);
                    if (rn.verdict != Verdict::NO_MATE) ok = false;
                    if (rm.verdict != Verdict::MATE || !rm.verified) ok = false;
                    if (sh && !(rm.shortest_proven && rm.verified_max_plies == 7)) ok = false;
                }
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T54_and_pure_disproof"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << "\n";
            if (ok) extra_passed++;
        }

        // T55: an interposition is futile against the longest other counted defence, interpositions included,
        // not only against the real defences (l0). Synthetic positions, 1T/4T x normal/--shortest:
        //  A: after ▲13銀打 △11玉 ▲55角 the defender has no real defence; △44歩/△33歩 are captured by the
        //     bishop and the same 22歩 23桂 mate follows, so the nominal line is 5 plies (was 7).
        //  B: after ▲12金 △同玉 ▲45角 there is a real defence and the 中合 23香 (6 plies); 34桂 同角 then
        //     23合 again leaves the knight unused, so it is futile: nominal 9 plies, no surplus (was 11, surplus).
        {
            extra_total++;
            struct NomCase { const char* sfen; int strict_shortest; int nominal; };
            const NomCase cases[] = {
                {"7l1/8k/9/8B/9/5B3/9/9/9 b SN2r4g3s3n3l18p 1", 9, 5},
                {"7pk/7s1/3B5/7+B1/9/9/9/9/9 b GL2r3g3s4n3l17p 1", 11, 9},
            };
            bool ok = true;
            std::string detail;
            for (const auto& nc : cases) {
                Position pc;
                if (!pc.parse_sfen(nc.sfen)) { ok = false; break; }
                for (int nt : {1, 4}) {
                    for (bool sh : {false, true}) {
                        DfPnSolver sv(1u << 17);
                        DfPnSolver::Config c;
                        c.max_nodes = 2000000;
                        c.num_threads = nt;
                        c.find_shortest = sh;
                        c.verify_proof = true;
                        c.find_nominal = true;
                        auto r = sv.solve(pc, c);
                        bool case_ok = r.verdict == Verdict::MATE && r.verified &&
                                       (!sh || (r.shortest_proven && r.verified_max_plies == nc.strict_shortest)) &&
                                       r.mudaai_excluded_plies == nc.nominal && !r.mudaai_excluded_surplus &&
                                       r.mudaai_method != "incomplete";
                        if (!case_ok) {
                            ok = false;
                            detail += " [" + std::to_string(nt) + "T" + (sh ? " sh" : "") +
                                      " nm=" + std::to_string(r.mudaai_excluded_plies) + "]";
                        }
                    }
                }
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T55_futile_vs_inter"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        // T56/T57: WP-5-1A final-ply multiple mate-in-1 enumeration across mate1/nominal/bounded paths,
        // non-mate check exclusion, Strict PV invariance, and sakui_max_pvs truncation.
        {
            extra_total++;
            bool ok = true;
            std::string detail;
            auto verify_cand_mates = [](const Position& root, const std::vector<SakuiCandidate>& cands) -> bool {
                for (const auto& c : cands) {
                    if (c.pv.empty()) return false;
                    Position p = root;
                    for (size_t i = 0; i < c.pv.size(); ++i) {
                        MoveList legal;
                        if (p.side == BLACK) p.generate_checks(legal);
                        else p.generate_evasions(legal);
                        bool found = false;
                        for (Move lm : legal) if (lm == c.pv[i]) { found = true; break; }
                        if (!found) return false;
                        p.do_move(c.pv[i]);
                    }
                    if (p.side != WHITE || p.has_any_evasion(WHITE)) return false;
                }
                return true;
            };
            // Case 1: 1-ply root with 2 mate-in-1 moves (G*5b, R*5b) + non-mate checks
            {
                Position p1;
                p1.parse_sfen("3lkl3/9/4G4/9/9/9/9/9/9 b RG 1");
                DfPnSolver sv(1u << 14);
                DfPnSolver::Config c;
                c.max_nodes = 100000; c.find_shortest = true; c.verify_proof = true;
                c.sakui_mode = true; c.sakui_max_pvs = 16;
                auto r = sv.solve(p1, c);
                if (!(r.verdict == Verdict::MATE && r.verified && r.verified_max_plies == 1 &&
                      r.sakui_source == "mate1" && !r.sakui_truncated &&
                      r.sakui_candidates.size() >= 2 && verify_cand_mates(p1, r.sakui_candidates))) {
                    ok = false; detail += " [mate1_fail]";
                }
            }
            // Case 2: 3-ply with 2 final-ply mate-in-1 moves (5c5b, 3d5b+) and 1 non-mate check (3d5b)
            // Tested on both nominal path and bounded fallback path + Strict PV invariance vs sakui_mode=false
            {
                Position p3;
                p3.parse_sfen("3lkl3/3g5/4G4/6B2/9/9/9/9/9 b G 1");
                DfPnSolver sv_ref(1u << 14), sv_nom(1u << 14), sv_bnd(1u << 14);
                DfPnSolver::Config c_ref;
                c_ref.max_nodes = 200000; c_ref.find_shortest = true; c_ref.verify_proof = true;
                c_ref.find_nominal = true; c_ref.sakui_mode = false;
                auto r_ref = sv_ref.solve(p3, c_ref);

                DfPnSolver::Config c_nom = c_ref;
                c_nom.sakui_mode = true; c_nom.sakui_max_pvs = 16;
                auto r_nom = sv_nom.solve(p3, c_nom);

                DfPnSolver::Config c_bnd = c_nom;
                c_bnd.nominal_max_nodes = 1;  // force nominal budget exhaustion -> bounded path
                auto r_bnd = sv_bnd.solve(p3, c_bnd);

                if (!(r_nom.verdict == Verdict::MATE && r_nom.verified && r_nom.shortest_proven &&
                      r_nom.pv == r_ref.pv && r_nom.sakui_source == "nominal" &&
                      !r_nom.sakui_truncated && r_nom.sakui_candidates.size() == 2 &&
                      verify_cand_mates(p3, r_nom.sakui_candidates))) {
                    ok = false; detail += " [nom_fail cnt=" + std::to_string(r_nom.sakui_candidates.size()) +
                                          " src=" + r_nom.sakui_source + "]";
                }
                if (!(r_bnd.verdict == Verdict::MATE && r_bnd.verified && r_bnd.shortest_proven &&
                      r_bnd.pv == r_ref.pv && r_bnd.sakui_source == "bounded" &&
                      !r_bnd.sakui_truncated && r_bnd.sakui_candidates.size() == 2 &&
                      verify_cand_mates(p3, r_bnd.sakui_candidates))) {
                    ok = false; detail += " [bnd_fail cnt=" + std::to_string(r_bnd.sakui_candidates.size()) +
                                          " src=" + r_bnd.sakui_source + "]";
                }
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T56_sakui_final_m1_paths"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        {
            extra_total++;
            bool ok = true;
            std::string detail;
            Position p3;
            p3.parse_sfen("3lkl3/3g5/4G4/6B2/9/9/9/9/9 b G 1");
            for (bool force_bounded : {false, true}) {
                DfPnSolver sv(1u << 14);
                DfPnSolver::Config c;
                c.max_nodes = 200000; c.find_shortest = true; c.verify_proof = true;
                c.find_nominal = true; c.sakui_mode = true; c.sakui_max_pvs = 1;
                if (force_bounded) c.nominal_max_nodes = 1;
                auto r = sv.solve(p3, c);
                if (!(r.verdict == Verdict::MATE && r.verified &&
                      r.sakui_candidates.size() == 1 && r.sakui_truncated)) {
                    ok = false; detail += force_bounded ? " [bnd_cap_fail]" : " [nom_cap_fail]";
                }
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T57_sakui_final_m1_cap"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        // T58: WP-5-1B promotion/non-promotion pair where BOTH mate at the same ply count (nominal + bounded)
        {
            extra_total++;
            bool ok = true;
            std::string detail;
            Position p7;
            p7.parse_sfen("3lkl3/3gpp3/3GS4/9/9/9/9/9/9 b G 1");
            auto verify_cand_mates = [](const Position& root, const std::vector<SakuiCandidate>& cands) -> bool {
                for (const auto& c : cands) {
                    if (c.pv.empty()) return false;
                    Position p = root;
                    for (size_t i = 0; i < c.pv.size(); ++i) {
                        MoveList legal;
                        if (p.side == BLACK) p.generate_checks(legal);
                        else p.generate_evasions(legal);
                        bool found = false;
                        for (Move lm : legal) if (lm == c.pv[i]) { found = true; break; }
                        if (!found) return false;
                        p.do_move(c.pv[i]);
                    }
                    if (p.side != WHITE || p.has_any_evasion(WHITE)) return false;
                }
                return true;
            };
            DfPnSolver sv_ref(1u << 14), sv_nom(1u << 14), sv_bnd(1u << 14);
            DfPnSolver::Config c_ref;
            c_ref.max_nodes = 200000; c_ref.find_shortest = true; c_ref.verify_proof = true;
            c_ref.find_nominal = true; c_ref.sakui_mode = false;
            auto r_ref = sv_ref.solve(p7, c_ref);

            DfPnSolver::Config c_nom = c_ref;
            c_nom.sakui_mode = true; c_nom.sakui_max_pvs = 16;
            auto r_nom = sv_nom.solve(p7, c_nom);

            DfPnSolver::Config c_bnd = c_nom;
            c_bnd.nominal_max_nodes = 1;
            auto r_bnd = sv_bnd.solve(p7, c_bnd);

            auto has_both_5c6b = [](const std::vector<SakuiCandidate>& cands) -> bool {
                bool has_promo = false, has_unpromo = false;
                for (const auto& c : cands) {
                    if (!c.pv.empty()) {
                        std::string u = c.pv[0].to_usi();
                        if (u == "5c6b+") has_promo = true;
                        if (u == "5c6b") has_unpromo = true;
                    }
                }
                return has_promo && has_unpromo;
            };
            if (!(r_nom.verdict == Verdict::MATE && r_nom.verified && r_nom.shortest_proven &&
                  r_nom.pv == r_ref.pv && r_nom.sakui_source == "nominal" &&
                  !r_nom.sakui_truncated && has_both_5c6b(r_nom.sakui_candidates) &&
                  verify_cand_mates(p7, r_nom.sakui_candidates))) {
                ok = false; detail += " [nom_fail cnt=" + std::to_string(r_nom.sakui_candidates.size()) +
                                      " src=" + r_nom.sakui_source + "]";
            }
            if (!(r_bnd.verdict == Verdict::MATE && r_bnd.verified && r_bnd.shortest_proven &&
                  r_bnd.pv == r_ref.pv && r_bnd.sakui_source == "bounded" &&
                  !r_bnd.sakui_truncated && has_both_5c6b(r_bnd.sakui_candidates) &&
                  verify_cand_mates(p7, r_bnd.sakui_candidates))) {
                ok = false; detail += " [bnd_fail cnt=" + std::to_string(r_bnd.sakui_candidates.size()) +
                                      " src=" + r_bnd.sakui_source + "]";
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T58_sakui_promo_pair_both"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        // T59: WP-5-1B counterexample where promotion (5c6b+) mates in 3 while unpromoted (5c6b) fails
        {
            extra_total++;
            bool ok = true;
            std::string detail;
            Position p3;
            p3.parse_sfen("2l1k1l2/2pg1pp2/4S4/1B7/9/9/9/9/9 b - 1");
            for (bool force_bounded : {false, true}) {
                DfPnSolver sv(1u << 14);
                DfPnSolver::Config c;
                c.max_nodes = 200000; c.find_shortest = true; c.verify_proof = true;
                c.find_nominal = true; c.sakui_mode = true; c.sakui_max_pvs = 16;
                if (force_bounded) c.nominal_max_nodes = 1;
                auto r = sv.solve(p3, c);
                bool any_unpromo = false, any_promo = false;
                for (const auto& sc : r.sakui_candidates) {
                    if (!sc.pv.empty()) {
                        std::string u = sc.pv[0].to_usi();
                        if (u == "5c6b") any_unpromo = true;
                        if (u == "5c6b+") any_promo = true;
                    }
                }
                if (!(r.verdict == Verdict::MATE && r.verified && r.verified_max_plies == 3 &&
                      !r.sakui_truncated && any_promo && !any_unpromo &&
                      r.sakui_candidates.size() >= 3)) {
                    ok = false; detail += force_bounded ? " [bnd_reject_fail]" : " [nom_reject_fail]";
                }
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T59_sakui_promo_reject"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        // T60: Exact max_cands boundary truncation at AND node with 2 tied defender branches (5 + 5 = 10)
        {
            extra_total++;
            bool ok = true;
            std::string detail;
            Position p3;
            p3.parse_sfen("2l1k1l2/2p3p2/3PPP3/9/9/9/9/9/9 b 2R 1");
            for (bool force_bounded : {false, true}) {
                // cap=5 equals first tied branch size -> must set truncated=true (omits 2nd tied branch)
                {
                    DfPnSolver sv(1u << 14);
                    DfPnSolver::Config c;
                    c.max_nodes = 200000; c.find_shortest = true; c.verify_proof = true;
                    c.find_nominal = true; c.sakui_mode = true; c.sakui_max_pvs = 5;
                    if (force_bounded) c.nominal_max_nodes = 1;
                    auto r = sv.solve(p3, c);
                    if (!(r.verdict == Verdict::MATE && r.verified &&
                          r.sakui_candidates.size() == 5 && r.sakui_truncated)) {
                        ok = false; detail += force_bounded ? " [bnd_cap5_fail]" : " [nom_cap5_fail]";
                    }
                }
                // cap=10 equals exact total across both tied branches -> must keep truncated=false
                {
                    DfPnSolver sv(1u << 14);
                    DfPnSolver::Config c;
                    c.max_nodes = 200000; c.find_shortest = true; c.verify_proof = true;
                    c.find_nominal = true; c.sakui_mode = true; c.sakui_max_pvs = 10;
                    if (force_bounded) c.nominal_max_nodes = 1;
                    auto r = sv.solve(p3, c);
                    if (!(r.verdict == Verdict::MATE && r.verified &&
                          r.sakui_candidates.size() == 10 && !r.sakui_truncated)) {
                        ok = false; detail += force_bounded ? " [bnd_cap10_fail]" : " [nom_cap10_fail]";
                    }
                }
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T60_sakui_exact_cap_trunc"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        // T61: WP-5-1B Fix A counterexample (bounded enumeration budget & probe_budget exhaustion)
        {
            extra_total++;
            DfPnSolver sv(1u << 14);
            std::string detail;
            bool ok = sv.test_wp5_1b_bounded_budget_trunc(detail);
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T61_sakui_bnd_budget_trunc"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        // T62: WP-5-1B Fix B counterexample (nominal partner probe & re-enumeration abort)
        {
            extra_total++;
            DfPnSolver sv(1u << 14);
            std::string detail;
            bool ok = sv.test_wp5_1b_nominal_abort_trunc(detail);
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T62_sakui_nom_abort_trunc"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        // T63: WP-5-1C same-destination intermediate OR-node alternatives (bounded & nominal)
        {
            extra_total++;
            bool ok = true;
            std::string detail;
            Position p;
            p.parse_sfen("2l1k1l2/2pg1pp2/4S4/1B7/9/9/9/9/9 b - 1");
            for (int mode = 0; mode < 2; ++mode) {
                DfPnSolver sv(1u << 14);
                DfPnSolver::Config c;
                c.max_nodes = 200000; c.find_shortest = true; c.verify_proof = true;
                c.find_nominal = true; c.sakui_mode = true; c.sakui_max_pvs = 32;
                if (mode == 1) c.nominal_max_nodes = 1;
                auto r = sv.solve(p, c);
                bool has_5c6bp = false, has_8d6bp = false, has_8d6b = false, has_5c6b = false;
                for (const auto& sc : r.sakui_candidates) {
                    if (sc.plies == 3 && !sc.pv.empty()) {
                        std::string u0 = sc.pv[0].to_usi();
                        if (u0 == "5c6b+") has_5c6bp = true;
                        if (u0 == "8d6b+") has_8d6bp = true;
                        if (u0 == "8d6b") has_8d6b = true;
                        if (u0 == "5c6b") has_5c6b = true;
                    }
                }
                if (!(r.verdict == Verdict::MATE && r.verified && r.verified_max_plies == 3 &&
                      has_5c6bp && has_8d6bp && has_8d6b && !has_5c6b && !r.sakui_truncated)) {
                    ok = false; detail += (mode == 0) ? " [nom_fail]" : " [bnd_fail]";
                }
            }
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T63_sakui_same_to_mid_or"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        // T64: WP-5-1C budget protection & strict 3-way probe outcome classification
        {
            extra_total++;
            DfPnSolver sv(1u << 14);
            std::string detail;
            bool ok = sv.test_wp5_1c_budget_protect(detail);
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T64_sakui_1c_budget_prot"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        // T65: WP-5-1C Fix A/B bounded budget exhaustion & independent 1C recursive budget
        {
            extra_total++;
            DfPnSolver sv(1u << 14);
            std::string detail;
            bool ok = sv.test_wp5_1c_bounded_fail_budget_trunc(detail);
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T65_sakui_bnd_fail_trunc"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        // T66: WP-5-1C Fix A/B nominal 1C post-PROVED recursion budget & abort truncation
        {
            extra_total++;
            DfPnSolver sv(1u << 14);
            std::string detail;
            bool ok = sv.test_wp5_1c_nominal_rec_budget_prot(detail);
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T66_sakui_nom_1c_rec_prot"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        // T67: WP-5-1C Fix C Phase 1 mixed-surplus protection (merge, bounded, nominal)
        {
            extra_total++;
            DfPnSolver sv(1u << 14);
            std::string detail;
            bool ok = sv.test_wp5_1c_phase1_surplus_protect(detail);
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T67_sakui_p1_surplus_prot"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        // T68: WP-5-1C Fix D nested nominal probe single-count & budget attribution
        {
            extra_total++;
            DfPnSolver sv(1u << 14);
            std::string detail;
            bool ok = sv.test_wp5_1c_nested_probe_accounting(detail);
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T68_sakui_nom_nested_probe"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        // T69: WP-5-1C v4 Fix 1 nested nominal reserve (no double deduction / no overrun)
        {
            extra_total++;
            DfPnSolver sv(1u << 14);
            std::string detail;
            bool ok = sv.test_wp5_1c_v4_nested_reserve(detail);
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T69_sakui_nom_nested_rsv"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        // T70: WP-5-1C v4 Fix 2 local cap recovery preserves TIME_LIMIT & EXTERNAL_STOP
        {
            extra_total++;
            DfPnSolver sv(1u << 14);
            std::string detail;
            bool ok = sv.test_wp5_1c_v4_abort_reason(detail);
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T70_sakui_nom_abort_rsn"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        // T71: WP-5-1C v4 Fix 3 path-dependent skip must not pollute nominal memo
        {
            extra_total++;
            DfPnSolver sv(1u << 14);
            std::string detail;
            bool ok = sv.test_wp5_1c_v4_path_memo_soundness(detail);
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T71_sakui_nom_path_memo"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
        // T72: WP-5-1C v4 Check 4 proof certificate isolation from bounded sakui probes
        {
            extra_total++;
            DfPnSolver sv(1u << 14);
            std::string detail;
            bool ok = sv.test_wp5_1c_v4_proof_cert_isolation(detail);
            std::cout << (ok ? "[PASS] " : "[FAIL] ")
                      << std::left << std::setw(26) << "T72_sakui_cert_isolation"
                      << " " << std::setw(7) << (ok ? "PASS" : "FAIL") << detail << "\n";
            if (ok) extra_passed++;
        }
    }

    const int total_cases = static_cast<int>(suite.size()) + extra_total;
    const int total_passed = passed + extra_passed;
    double nps = (total_ms > 0.0) ? (total_nodes * 1000.0 / total_ms) : 0.0;
    std::cout << "Summary: " << total_passed << "/" << total_cases
              << " passed | total_nodes=" << total_nodes
              << " tt_hits=" << total_tt
              << " mudaai_skips=" << total_mudaai
              << " tca_bumps=" << total_tca
              << " total_time=" << std::fixed << std::setprecision(2) << total_ms << "ms"
              << " (" << static_cast<uint64_t>(nps) << " nps)\n";
    return (total_passed == total_cases) ? 0 : 1;
}

inline void run_usi_stream(std::istream& in, std::ostream& out) {
    static const std::string STARTPOS_SFEN =
        "lnsgkgsnl/1r5b1/ppppppppp/9/9/9/PPPPPPPPP/1B5R1/LNSGKGSNL b - 1";

    size_t tt_mb = 64;
    int num_threads = 1;
    bool need_reinit = false;
    auto make_solver = [](size_t mb) {
        size_t tt_bytes = std::max<size_t>(4, mb) * 1024ULL * 1024ULL;
        size_t raw_clusters = tt_bytes / sizeof(TranspositionTable::TTCluster);
        size_t tt_clusters = (1u << 14);
        while ((tt_clusters << 1) <= raw_clusters) tt_clusters <<= 1;
        return std::make_unique<DfPnSolver>(tt_clusters);
    };

    auto solver = make_solver(tt_mb);
    Position cur_pos;
    bool has_valid_pos = false;

    std::mutex out_mtx;
    std::atomic<bool> stop_flag{false};
    std::atomic<uint64_t> active_gen{0};
    pthread_t search_thread{};
    bool search_active = false;

    auto stop_and_join = [&](bool suppress_output) {
        if (suppress_output) {
            active_gen.fetch_add(1, std::memory_order_acq_rel);
        }
        stop_flag.store(true, std::memory_order_release);
        if (search_active) {
            pthread_join(search_thread, nullptr);
            search_active = false;
        }
    };
    struct ScopeExit {
        decltype(stop_and_join)& fn;
        ~ScopeExit() { fn(true); }
    } cleanup_guard{stop_and_join};

    std::string line;
    while (std::getline(in, line)) {
        std::istringstream iss(line);
        std::string cmd;
        if (!(iss >> cmd)) continue;
        if (cmd == "usi") {
            std::lock_guard<std::mutex> lk(out_mtx);
            out << "id name Kagero-Tsume 0.6.3\n"
                << "id author Kagero\n"
                << "option name USI_Hash type spin default 64 min 4 max 4096\n"
                << "option name Threads type spin default 1 min 1 max 32\n"
                << "usiok\n" << std::flush;
        } else if (cmd == "setoption") {
            stop_and_join(true);
            std::string tok, name, val;
            while (iss >> tok) {
                if (tok == "name") {
                    iss >> name;
                } else if (tok == "value") {
                    iss >> val;
                }
            }
            try {
                if (name == "USI_Hash" && !val.empty()) {
                    size_t v = std::max<size_t>(4, std::min<size_t>(4096, std::stoull(val)));
                    if (v != tt_mb) { tt_mb = v; need_reinit = true; }
                } else if (name == "Threads" && !val.empty()) {
                    num_threads = std::max(1, std::min(32, std::stoi(val)));
                }
            } catch (...) {
                std::lock_guard<std::mutex> lk(out_mtx);
                out << "info string invalid setoption value\n" << std::flush;
            }
        } else if (cmd == "isready") {
            stop_and_join(true);
            if (need_reinit) {
                solver = make_solver(tt_mb);
                need_reinit = false;
            }
            std::lock_guard<std::mutex> lk(out_mtx);
            out << "readyok\n" << std::flush;
        } else if (cmd == "usinewgame") {
            stop_and_join(true);
            if (need_reinit) {
                solver = make_solver(tt_mb);
                need_reinit = false;
            } else {
                solver->clear_tables();
            }
            has_valid_pos = false;
            cur_pos.clear();
        } else if (cmd == "position") {
            // Stop any running search and invalidate its generation before touching position
            stop_and_join(true);
            has_valid_pos = false;
            std::string sub;
            if (!(iss >> sub)) {
                std::lock_guard<std::mutex> lk(out_mtx);
                out << "info string error: missing position subcommand\n" << std::flush;
                continue;
            }
            Position tmp;
            bool ok = false;
            std::string next_tok;
            if (sub == "startpos") {
                ok = tmp.parse_sfen(STARTPOS_SFEN);
                if (ok) iss >> next_tok;
            } else if (sub == "sfen") {
                std::string b, s, h;
                if (iss >> b >> s >> h) {
                    std::string maybe_ply;
                    if (iss >> maybe_ply) {
                        if (maybe_ply == "moves") {
                            ok = tmp.parse_sfen(b + " " + s + " " + h);
                            next_tok = "moves";
                        } else {
                            ok = tmp.parse_sfen(b + " " + s + " " + h + " " + maybe_ply);
                            if (ok) iss >> next_tok;
                        }
                    } else {
                        ok = tmp.parse_sfen(b + " " + s + " " + h);
                    }
                }
            }
            if (ok && !next_tok.empty()) {
                if (next_tok != "moves") {
                    ok = false;
                } else {
                    std::string mv;
                    while (iss >> mv) {
                        if (!tmp.parse_and_apply_usi_move(mv)) {
                            ok = false;
                            break;
                        }
                    }
                }
            }
            if (ok) {
                cur_pos = tmp;
                has_valid_pos = true;
            } else {
                cur_pos.clear();
                has_valid_pos = false;
                std::lock_guard<std::mutex> lk(out_mtx);
                out << "info string error: invalid position or illegal move\n" << std::flush;
            }
        } else if (cmd == "go") {
            stop_and_join(true);
            if (!has_valid_pos) {
                std::lock_guard<std::mutex> lk(out_mtx);
                out << "info string error: no valid position\n"
                    << "checkmate timeout\n" << std::flush;
                continue;
            }
            DfPnSolver::Config cfg;
            cfg.max_nodes = 10000000;
            cfg.num_threads = num_threads;
            cfg.find_shortest = true;
            cfg.verify_proof = true;
            cfg.max_time_ms = 0.0;

            std::string tok;
            while (iss >> tok) {
                if (tok == "mate") {
                    std::string mt;
                    if (iss >> mt) {
                        if (mt == "infinite") {
                            cfg.max_time_ms = 0.0;
                            cfg.max_nodes = 100000000ULL;
                        } else {
                            try {
                                double ms = std::stod(mt);
                                if (ms > 0.0) cfg.max_time_ms = ms;
                            } catch (...) {}
                        }
                    }
                } else if (tok == "nodes") {
                    std::string nt;
                    if (iss >> nt) {
                        try { cfg.max_nodes = std::max<uint64_t>(1, std::stoull(nt)); } catch (...) {}
                    }
                }
            }

            stop_flag.store(false, std::memory_order_release);
            cfg.external_stop = &stop_flag;
            const uint64_t my_gen = active_gen.fetch_add(1, std::memory_order_acq_rel) + 1;
            struct UsiJob {
                DfPnSolver* solver_ptr;
                Position pos_copy;
                DfPnSolver::Config cfg;
                uint64_t my_gen;
                std::atomic<uint64_t>* active_gen;
                std::mutex* out_mtx;
                std::ostream* out;
            };
            auto* job = new UsiJob{solver.get(), cur_pos, cfg, my_gen, &active_gen, &out_mtx, &out};
            auto usi_worker = [](void* raw) -> void* {
                std::unique_ptr<UsiJob> j(static_cast<UsiJob*>(raw));
                auto res = j->solver_ptr->solve(j->pos_copy, j->cfg);
                std::lock_guard<std::mutex> lk(*(j->out_mtx));
                if (j->active_gen->load(std::memory_order_acquire) != j->my_gen) {
                    return nullptr; // Superseded by new position / usinewgame / quit
                }
                if (res.verdict == Verdict::MATE && res.verified) {
                    *(j->out) << "checkmate " << format_pv_usi(res.pv) << "\n" << std::flush;
                } else if (res.verdict == Verdict::NO_MATE) {
                    *(j->out) << "checkmate nomate\n" << std::flush;
                } else {
                    *(j->out) << "checkmate timeout\n" << std::flush;
                }
                return nullptr;
            };
            pthread_attr_t attr;
            pthread_attr_init(&attr);
            pthread_attr_setstacksize(&attr, 16u * 1024u * 1024u); // 16 MiB stack for macOS safety
            if (pthread_create(&search_thread, &attr, usi_worker, job) == 0) {
                search_active = true;
            } else {
                delete job;
                std::lock_guard<std::mutex> lk(out_mtx);
                out << "checkmate timeout\n" << std::flush;
            }
            pthread_attr_destroy(&attr);
        } else if (cmd == "stop") {
            // Signal stop and wait for the running search to emit its checkmate response
            stop_and_join(false);
        } else if (cmd == "quit") {
            stop_and_join(true);
            break;
        }
    }
    stop_and_join(true);
}

inline void run_usi() {
    run_usi_stream(std::cin, std::cout);
}

} // namespace kagero

namespace {

inline void print_cli_usage(std::ostream& os) {
    os << "Kagero-Tsume (陽炎詰) v0.6.3 (M2 NEON + #222 Nominal + REQ-003 Eval) - C++20 Tsume-Shogi Solver\n"
       << "Usage:\n"
       << "  kagero_tsume --help | -h\n"
       << "  kagero_tsume --self-test\n"
       << "  kagero_tsume --bench\n"
       << "  kagero_tsume --verify-cert <path> [--scope internal|core_v1] [--max-verify-nodes N] [--max-verify-bytes N]\n"
       << "  kagero_tsume --verify-completeness <path> [--scope internal|core_v1] [--max-verify-nodes N] [--max-verify-bytes N]\n"
       << "  kagero_tsume --sfen \"<SFEN>\" [--shortest] [--json] [--candidate-b] [--candidate-b-ms MS] [--export-bundle PATH] [--completeness] [--completeness-pv \"<USI PV>\"] [--completeness-ms MS] [--completeness-nodes N] [--export-completeness PATH] [--unique] [--eval] [--sakui-mode] [--sakui-max-pvs N] [--surplus-policy defect|note|allowed_note] [--eval-nodes N] [--no-nominal] [--no-staged-inter] [--opt-off tca,mate1,hysteresis,portfolio,hand-dom,bhand-dom,staged-inter] [--nominal-nodes N] [--nominal-ms MS] [--nodes N] [--max-depth N] [--time-ms MS] [--threads N] [--tt-mb MB] [--export-cert <path> [--cert-kind mate|ub|lb|nomate] [--cert-bound N] [--force|--overwrite]]\n"
       << "  kagero_tsume --usi\n";
}

inline std::string cli_json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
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
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned int>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}

inline constexpr const char* cli_cert_kind_str(kagero::proof::CertificateKind k) {
    using kagero::proof::CertificateKind;
    switch (k) {
        case CertificateKind::MATE: return "mate";
        case CertificateKind::VALUE_UPPER_BOUND: return "value_upper_bound";
        case CertificateKind::VALUE_LOWER_BOUND: return "value_lower_bound";
        case CertificateKind::NO_MATE: return "no_mate";
    }
    return "unknown";
}

inline bool parse_cli_u64(const char* s, uint64_t& out, uint64_t min_val);

inline void print_verify_result_json(
    std::ostream& os,
    const kagero::proof::VerificationResult& vr,
    std::optional<kagero::proof::CertificateKind> kind) {
    os << "{\"status\":\"" << kagero::proof::to_string(vr.status) << "\""
       << ",\"failure_kind\":\"" << kagero::proof::to_string(vr.failure_kind) << "\""
       << ",\"certificate_kind\":";
    if (kind.has_value()) {
        os << "\"" << cli_cert_kind_str(*kind) << "\"";
    } else {
        os << "null";
    }
    os << ",\"verified_nodes\":" << vr.verified_nodes
       << ",\"verified_edges\":" << vr.verified_edges
       << ",\"proven_upper_bound\":" << vr.proven_upper_bound
       << ",\"proven_lower_bound\":";
    if (vr.proven_lower_bound.is_infinite()) {
        os << "\"infinite\"";
    } else {
        os << vr.proven_lower_bound.value();
    }
    os << ",\"message\":\"" << cli_json_escape(vr.message) << "\"}\n";
}

inline bool write_file_excl(const std::string& path, const std::string& data, std::string& err) {
    int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd < 0) {
        if (errno == EEXIST) {
            err = "output file already exists (use --force to overwrite): " + path;
        } else {
            err = "failed to create output file (" + std::string(std::strerror(errno)) + "): " + path;
        }
        return false;
    }
    size_t off = 0;
    while (off < data.size()) {
        ssize_t n = ::write(fd, data.data() + off, data.size() - off);
        if (n < 0) {
            if (errno == EINTR) continue;
            err = "write failed (" + std::string(std::strerror(errno)) + "): " + path;
            ::close(fd);
            ::unlink(path.c_str());
            return false;
        }
        off += static_cast<size_t>(n);
    }
    ::close(fd);
    return true;
}

inline int run_verify_cert_cli(int argc, char** argv) {
    using namespace kagero::proof;
    if (argc < 3 || std::string(argv[2]).empty()) {
        std::cerr << "Error: missing path for --verify-cert\n";
        return 2;
    }
    std::string cert_path = argv[2];
    ProfileScope scope = ProfileScope::KAGERO_INTERNAL;
    VerifyBudget budget;

    for (int i = 3; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--scope") {
            if (i + 1 >= argc) {
                std::cerr << "Error: missing value for --scope\n";
                return 2;
            }
            std::string sc = argv[++i];
            if (sc == "internal" || sc == "kagero_internal") {
                scope = ProfileScope::KAGERO_INTERNAL;
            } else if (sc == "core_v1") {
                scope = ProfileScope::CORE_V1;
            } else {
                std::cerr << "Error: invalid --scope (expected internal|core_v1): " << sc << "\n";
                return 2;
            }
        } else if (arg == "--max-verify-nodes") {
            if (i + 1 >= argc) {
                std::cerr << "Error: missing value for --max-verify-nodes\n";
                return 2;
            }
            uint64_t v = 0;
            if (!parse_cli_u64(argv[++i], v, 1)) {
                std::cerr << "Error: invalid integer for --max-verify-nodes (expected >= 1): " << argv[i] << "\n";
                return 2;
            }
            budget.max_verify_nodes = v;
        } else if (arg == "--max-verify-bytes") {
            if (i + 1 >= argc) {
                std::cerr << "Error: missing value for --max-verify-bytes\n";
                return 2;
            }
            uint64_t v = 0;
            if (!parse_cli_u64(argv[++i], v, 1)) {
                std::cerr << "Error: invalid integer for --max-verify-bytes (expected >= 1): " << argv[i] << "\n";
                return 2;
            }
            budget.max_verify_bytes = static_cast<size_t>(v);
        } else {
            std::cerr << "Error: unknown or unexpected argument for --verify-cert: '" << arg << "'\n";
            return 2;
        }
    }

    struct stat st{};
    if (::stat(cert_path.c_str(), &st) != 0) {
        std::string msg = "failed to stat certificate file (" + std::string(std::strerror(errno)) + "): " + cert_path;
        auto vr = VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, msg);
        print_verify_result_json(std::cout, vr, std::nullopt);
        std::cerr << "Error: " << msg << "\n";
        return 1;
    }
    if (!S_ISREG(st.st_mode)) {
        std::string msg = "certificate path is not a regular file: " + cert_path;
        auto vr = VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, msg);
        print_verify_result_json(std::cout, vr, std::nullopt);
        std::cerr << "Error: " << msg << "\n";
        return 1;
    }
    if (st.st_size < 0 || static_cast<uint64_t>(st.st_size) > budget.max_verify_bytes) {
        std::string msg = "certificate file exceeds max_verify_bytes";
        auto vr = VerificationResult::make_failure(VerificationFailureKind::VERIFY_MEMORY_LIMIT, msg);
        print_verify_result_json(std::cout, vr, std::nullopt);
        std::cerr << "Error: " << msg << "\n";
        return 2;
    }

    std::ifstream ifs(cert_path, std::ios::binary);
    if (!ifs.good()) {
        std::string msg = "failed to open certificate file: " + cert_path;
        auto vr = VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, msg);
        print_verify_result_json(std::cout, vr, std::nullopt);
        std::cerr << "Error: " << msg << "\n";
        return 1;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    if (ifs.bad()) {
        std::string msg = "failed while reading certificate file: " + cert_path;
        auto vr = VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, msg);
        print_verify_result_json(std::cout, vr, std::nullopt);
        std::cerr << "Error: " << msg << "\n";
        return 1;
    }
    const std::string raw_json = oss.str();

    // TT and DfPnSolver are never initialized on --verify-cert path (Zero-Trust verifier only).
    ProofCertificate cert;
    VerificationResult vr = parse_certificate_json(raw_json, cert, scope, budget);
    std::optional<CertificateKind> parsed_kind;
    if (vr.status == VerificationStatus::VALID) {
        parsed_kind = cert.header.certificate_kind;
        vr = IndependentVerifier::verify(cert, budget, scope);
    }

    print_verify_result_json(std::cout, vr, parsed_kind);
    if (vr.status == VerificationStatus::VALID) {
        return 0;
    }
    if (vr.status == VerificationStatus::INVALID) {
        if (!vr.message.empty()) std::cerr << "INVALID: " << vr.message << "\n";
        return 1;
    }
    if (!vr.message.empty()) std::cerr << "UNKNOWN: " << vr.message << "\n";
    return 2;
}

inline void print_verify_completeness_json(
    std::ostream& os,
    const kagero::proof::completeness::CompletenessVerification& cv,
    bool has_verdict) {
    os << "{\"status\":\"" << kagero::proof::to_string(cv.overall.status) << "\""
       << ",\"failure_kind\":\"" << kagero::proof::to_string(cv.overall.failure_kind) << "\""
       << ",\"verdict\":";
    if (has_verdict) {
        os << "\"" << kagero::proof::completeness::to_string(cv.verdict.status) << "\"";
    } else {
        os << "null";
    }
    os << ",\"coverage_complete\":" << (cv.coverage_complete ? "true" : "false")
       << ",\"two_kings\":" << (cv.two_kings ? "true" : "false")
       << ",\"bundles_verified\":" << cv.bundles_verified
       << ",\"proofs_verified\":" << cv.proofs_verified
       << ",\"findings_count\":" << cv.findings.size()
       << ",\"unknown_branches_count\":" << cv.unknown_branches.size()
       << ",\"verified_nodes\":" << cv.overall.verified_nodes
       << ",\"verified_edges\":" << cv.overall.verified_edges
       << ",\"message\":\"" << cli_json_escape(cv.overall.message) << "\"}\n";
}

inline int run_verify_completeness_cli(int argc, char** argv) {
    using namespace kagero::proof;
    using namespace kagero::proof::completeness;
    if (argc < 3 || std::string(argv[2]).empty()) {
        std::cerr << "Error: missing path for --verify-completeness\n";
        return 2;
    }
    std::string cert_path = argv[2];
    ProfileScope scope = ProfileScope::KAGERO_INTERNAL;
    VerifyBudget budget;

    for (int i = 3; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--scope") {
            if (i + 1 >= argc) {
                std::cerr << "Error: missing value for --scope\n";
                return 2;
            }
            std::string sc = argv[++i];
            if (sc == "internal" || sc == "kagero_internal") {
                scope = ProfileScope::KAGERO_INTERNAL;
            } else if (sc == "core_v1") {
                scope = ProfileScope::CORE_V1;
            } else {
                std::cerr << "Error: invalid --scope (expected internal|core_v1): " << sc << "\n";
                return 2;
            }
        } else if (arg == "--max-verify-nodes") {
            if (i + 1 >= argc) {
                std::cerr << "Error: missing value for --max-verify-nodes\n";
                return 2;
            }
            uint64_t v = 0;
            if (!parse_cli_u64(argv[++i], v, 1)) {
                std::cerr << "Error: invalid integer for --max-verify-nodes (expected >= 1): " << argv[i] << "\n";
                return 2;
            }
            budget.max_verify_nodes = v;
        } else if (arg == "--max-verify-bytes") {
            if (i + 1 >= argc) {
                std::cerr << "Error: missing value for --max-verify-bytes\n";
                return 2;
            }
            uint64_t v = 0;
            if (!parse_cli_u64(argv[++i], v, 1)) {
                std::cerr << "Error: invalid integer for --max-verify-bytes (expected >= 1): " << argv[i] << "\n";
                return 2;
            }
            budget.max_verify_bytes = static_cast<size_t>(v);
        } else {
            std::cerr << "Error: unknown or unexpected argument for --verify-completeness: '" << arg << "'\n";
            return 2;
        }
    }

    struct stat st{};
    if (::stat(cert_path.c_str(), &st) != 0) {
        std::string msg = "failed to stat completeness certificate file (" + std::string(std::strerror(errno)) + "): " + cert_path;
        CompletenessVerification cv;
        cv.overall = VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, msg);
        print_verify_completeness_json(std::cout, cv, false);
        std::cerr << "Error: " << msg << "\n";
        return 1;
    }
    if (!S_ISREG(st.st_mode)) {
        std::string msg = "completeness certificate path is not a regular file: " + cert_path;
        CompletenessVerification cv;
        cv.overall = VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, msg);
        print_verify_completeness_json(std::cout, cv, false);
        std::cerr << "Error: " << msg << "\n";
        return 1;
    }
    if (st.st_size < 0 || static_cast<uint64_t>(st.st_size) > budget.max_verify_bytes) {
        std::string msg = "completeness certificate file exceeds max_verify_bytes";
        CompletenessVerification cv;
        cv.overall = VerificationResult::make_failure(VerificationFailureKind::VERIFY_MEMORY_LIMIT, msg);
        print_verify_completeness_json(std::cout, cv, false);
        std::cerr << "Error: " << msg << "\n";
        return 2;
    }

    std::ifstream ifs(cert_path, std::ios::binary);
    if (!ifs.good()) {
        std::string msg = "failed to open completeness certificate file: " + cert_path;
        CompletenessVerification cv;
        cv.overall = VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, msg);
        print_verify_completeness_json(std::cout, cv, false);
        std::cerr << "Error: " << msg << "\n";
        return 1;
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    if (ifs.bad()) {
        std::string msg = "failed while reading completeness certificate file: " + cert_path;
        CompletenessVerification cv;
        cv.overall = VerificationResult::make_failure(VerificationFailureKind::MALFORMED_HEADER_OR_SFEN, msg);
        print_verify_completeness_json(std::cout, cv, false);
        std::cerr << "Error: " << msg << "\n";
        return 1;
    }
    const std::string raw_json = oss.str();

    // TT and DfPnSolver are never initialized on --verify-completeness path (Zero-Trust verifier only).
    CompletenessCertificate cert;
    VerificationResult pr = parse_completeness_json(raw_json, cert, budget);
    CompletenessVerification cv;
    bool has_verdict = false;
    if (pr.status != VerificationStatus::VALID) {
        cv.overall = pr;
    } else {
        cv = verify_completeness(cert, budget, scope);
        has_verdict = (cv.overall.status == VerificationStatus::VALID);
    }

    print_verify_completeness_json(std::cout, cv, has_verdict);
    if (cv.overall.status == VerificationStatus::VALID) {
        return 0;
    }
    if (cv.overall.status == VerificationStatus::INVALID) {
        if (!cv.overall.message.empty()) std::cerr << "INVALID: " << cv.overall.message << "\n";
        return 1;
    }
    if (!cv.overall.message.empty()) std::cerr << "UNKNOWN: " << cv.overall.message << "\n";
    return 2;
}

inline bool parse_cli_u64(const char* s, uint64_t& out, uint64_t min_val) {
    if (!s || s[0] == '\0') return false;
    // Reject leading whitespace or +/- signs to prevent silent sign conversion
    if (s[0] < '0' || s[0] > '9') return false;
    errno = 0;
    char* end = nullptr;
    unsigned long long val = std::strtoull(s, &end, 10);
    if (errno == ERANGE || end == s || *end != '\0') return false;
    if (val < min_val) return false;
    out = static_cast<uint64_t>(val);
    return true;
}

inline bool parse_cli_i32(const char* s, int& out, int min_val) {
    if (!s || s[0] == '\0') return false;
    if (s[0] < '0' || s[0] > '9') return false;
    errno = 0;
    char* end = nullptr;
    long val = std::strtol(s, &end, 10);
    if (errno == ERANGE || end == s || *end != '\0') return false;
    if (val < static_cast<long>(min_val) || val > static_cast<long>(std::numeric_limits<int>::max())) {
        return false;
    }
    out = static_cast<int>(val);
    return true;
}

inline bool parse_cli_double(const char* s, double& out, double min_val) {
    if (!s || s[0] == '\0') return false;
    if ((s[0] < '0' || s[0] > '9') && s[0] != '.') return false;
    errno = 0;
    char* end = nullptr;
    double val = std::strtod(s, &end);
    if (errno == ERANGE || end == s || *end != '\0') return false;
    if (!std::isfinite(val) || val < min_val) return false;
    out = val;
    return true;
}

// KT-INSTANT-011: one proof-aware JSON result; no text output on the --json path.
// Run settings echoed in `stats` (Phase 5): the budget contract and the consumption it was measured against.
struct ResultRunInfo {
    int threads = 1;
    size_t tt_mb = 0;
    uint64_t node_limit = 0;
    double time_limit_ms = 0.0;
};

// Peak resident set size of this process in KB (getrusage; Linux reports KB, macOS bytes). -1 if unavailable.
inline long peak_rss_kb() {
    struct rusage ru;
    if (getrusage(RUSAGE_SELF, &ru) != 0) return -1;
#ifdef __APPLE__
    return static_cast<long>(ru.ru_maxrss / 1024);
#else
    return static_cast<long>(ru.ru_maxrss);
#endif
}

struct ResultCompletenessView {
    kagero::proof::completeness::Verdict verdict;
    std::vector<kagero::proof::completeness::Finding> findings;
};

inline std::string result_v1_json(
    const kagero::SolveResult& res,
    const std::optional<kagero::proof::nominal::VerifiedNominalView>& candidate,
    bool sakui_mode, bool convention_enabled, const ResultRunInfo& run = ResultRunInfo{},
    const std::optional<ResultCompletenessView>& completeness = std::nullopt) {
    using namespace kagero;
    namespace n = kagero::proof::nominal;
    auto quote = [](const std::string& s) { return "\"" + cli_json_escape(s) + "\""; };
    auto endpoint = [](const std::optional<uint32_t>& value) {
        if (!value) return std::string("null");
        if (*value == n::INF) return std::string("\"inf\"");
        return std::to_string(*value);
    };
    auto interval = [&](const n::Interval& v) {
        return "[" + endpoint(v.lb) + "," + endpoint(v.ub) + "]";
    };
    auto pv_json = [&](const std::vector<Move>& pv) {
        std::string s = "[";
        for (size_t i = 0; i < pv.size(); ++i) {
            if (i) s += ",";
            s += quote(pv[i].to_usi());
        }
        return s + "]";
    };
    auto stop_reason = [](AbortReason a) -> const char* {
        switch (a) {
            case AbortReason::NONE: return "none";
            case AbortReason::NODE_LIMIT: return "node_limit";
            case AbortReason::TIME_LIMIT: return "time_limit";
            case AbortReason::EXTERNAL_STOP: return "external_stop";
            case AbortReason::DEPTH_LIMIT: return "nominal_budget_exhausted";
            case AbortReason::VERIFICATION_FAILED:
            case AbortReason::MOVELIST_OVERFLOW: return "verification_failed";
        }
        return "verification_failed";
    };
    const bool mate_verified = res.verdict == Verdict::MATE && res.verified;
    const bool exact = mate_verified && res.shortest_proven && res.strict_claim == "strict_mate_exact";
    const char* strict_status = mate_verified ? (exact ? "CERTIFIED" : "UB_ONLY")
                               : res.verdict == Verdict::NO_MATE ? "LB_ONLY" : "UNKNOWN";
    const char* strict_reason = mate_verified || res.verdict == Verdict::NO_MATE
        ? (exact ? "none" : stop_reason(res.abort_reason)) : stop_reason(res.abort_reason);
    if (std::string(strict_reason) == "none" && strict_status == std::string("UNKNOWN"))
        strict_reason = "verification_failed";

    const n::VerifiedNominalView disabled;
    const auto& v = candidate ? *candidate : disabled;
    const bool convention_ok = convention_enabled && mate_verified && !res.mudaai_excluded_pv.empty() &&
                               res.mudaai_status == "OPERATIONAL";
    std::string convention_reason = "none";
    if (!convention_ok) {
        if (!convention_enabled) convention_reason = "nominal_disabled";
        else if (res.verdict != Verdict::MATE) convention_reason = "out_of_scope";
        else convention_reason = res.mudaai_reason == "none"
            ? "nominal_budget_exhausted" : res.mudaai_reason;
        if (convention_reason != "node_limit" && convention_reason != "time_limit" &&
            convention_reason != "external_stop" && convention_reason != "nominal_budget_exhausted" &&
            convention_reason != "nominal_disabled" && convention_reason != "out_of_scope" &&
            convention_reason != "path_dependent" && convention_reason != "verification_failed")
            convention_reason = "verification_failed";
    }
    const bool sakui_ok = sakui_mode && mate_verified && !res.sakui_candidates.empty();
    std::ostringstream os;
    os << "{\"format\":\"kagero.result.v1\",\"verdict\":"
       << quote(res.verdict == Verdict::MATE ? "MATE"
                : res.verdict == Verdict::NO_MATE ? "NO_MATE" : "UNKNOWN");
    os << ",\"strict\":{\"status\":" << quote(strict_status)
       << ",\"plies\":";
    if (mate_verified) os << res.verified_max_plies;
    else if (res.verdict == Verdict::NO_MATE) os << "\"inf\"";
    else os << "null";
    os << ",\"reason\":" << quote(strict_reason)
       << ",\"pv_usi\":" << (mate_verified ? pv_json(res.pv) : "[]") << "}";
    os << ",\"nominal\":{\"status\":" << quote(n::to_string(v.status))
       << ",\"lb\":" << endpoint(v.nominal.lb)
       << ",\"ub\":" << endpoint(v.nominal.ub)
       << ",\"reason\":" << quote(n::to_string(v.reason))
       << ",\"pairs\":{\"yes\":" << v.pairs_yes
       << ",\"no\":" << v.pairs_no
       << ",\"unknown\":" << v.pairs_unknown
       << "},\"pv_usi\":[]}";
    os << ",\"convention\":{\"status\":" << quote(convention_ok ? "OPERATIONAL" : "UNKNOWN")
       << ",\"plies\":";
    if (convention_ok) os << res.mudaai_excluded_plies;
    else os << "null";
    os << ",\"reason\":" << quote(convention_reason) << ",\"method\":";
    if (convention_ok) os << quote(res.mudaai_method);
    else os << "null";
    os << ",\"pv_usi\":" << (convention_ok ? pv_json(res.mudaai_excluded_pv) : "[]") << "}";
    os << ",\"sakui\":{\"status\":" << quote(sakui_ok ? "OPERATIONAL" : "UNKNOWN")
       << ",\"count\":" << (sakui_ok ? res.sakui_candidates.size() : 0)
       << ",\"truncated\":" << (sakui_ok && res.sakui_truncated ? "true" : "false")
       << ",\"source\":" << quote(sakui_ok ? res.sakui_source : "none")
       << ",\"probe_nodes\":" << (sakui_ok ? res.sakui_probe_nodes : 0)
       << ",\"reason\":" << quote(sakui_ok ? "none" : (sakui_mode && mate_verified
            ? "nominal_budget_exhausted" : "out_of_scope")) << "}";
    os << ",\"evidence\":[";
    for (size_t i = 0; i < v.evidence.size(); ++i) {
        if (i) os << ",";
        const auto& e = v.evidence[i];
        os << "{\"pair_id\":" << quote(e.pair_id)
           << ",\"parent_sfen\":" << quote(e.parent_sfen)
           << ",\"interposition\":" << quote(e.interposition)
           << ",\"capture\":" << quote(e.capture)
           << ",\"v_base\":" << interval(e.v_base)
           << ",\"v_pair\":" << interval(e.v_pair)
           << ",\"verdict\":" << quote(n::to_string(e.verdict))
           << ",\"reason\":" << quote(n::to_string(e.reason)) << "}";
    }
    os << "]";
    {
        const auto& st = res.stats;
        const double nps = st.search_ms > 0.0 ? st.nodes / (st.search_ms / 1000.0) : 0.0;
        os << ",\"stats\":{\"nodes\":" << st.nodes
           << ",\"tt_hits\":" << st.tt_hits
           << ",\"mate1_hits\":" << st.mate1_hits
           << ",\"mudaai_skips\":" << st.mudaai_skips
           << ",\"tca_bumps\":" << st.tca_bumps
           << ",\"loop_cuts\":" << st.loop_cuts
           << ",\"inter_nodes\":" << st.staged_inter_nodes
           << ",\"search_ms\":" << std::fixed << std::setprecision(3) << st.search_ms
           << ",\"verify_ms\":" << st.verify_ms
           << ",\"elapsed_ms\":" << st.elapsed_ms
           << ",\"nps\":" << std::setprecision(0) << nps
           << std::defaultfloat
           << ",\"peak_rss_kb\":" << peak_rss_kb()
           << ",\"threads\":" << run.threads
           << ",\"tt_mb\":" << run.tt_mb
           << ",\"node_limit\":" << run.node_limit
           << ",\"time_limit_ms\":" << run.time_limit_ms << "}";
    }
    if (completeness.has_value()) {
        namespace comp = kagero::proof::completeness;
        const auto& cv = completeness->verdict;
        os << ",\"completeness\":{\"status\":" << quote(comp::to_string(cv.status))
           << ",\"reason\":" << quote(comp::to_string(cv.reason))
           << ",\"defects\":" << cv.defects
           << ",\"notes\":" << cv.notes
           << ",\"unknown_branches\":" << cv.unknown
           << ",\"coverage\":{\"attacker_nodes\":" << cv.coverage.attacker_nodes
           << ",\"defender_nodes\":" << cv.coverage.defender_nodes << "}"
           << ",\"findings\":[";
        bool first_finding = true;
        for (const auto& f : completeness->findings) {
            if (!f.verified) continue;
            if (!first_finding) os << ",";
            first_finding = false;
            os << "{\"kind\":" << quote(comp::to_string(f.kind))
               << ",\"path\":[";
            for (size_t j = 0; j < f.path.size(); ++j) {
                if (j) os << ",";
                os << quote(f.path[j]);
            }
            os << "],\"move\":" << quote(f.move)
               << ",\"cert_sha256\":";
            if (f.cert_sha256.has_value()) os << quote(*f.cert_sha256);
            else os << "null";
            os << "}";
        }
        os << "]}";
    }
    os << "}";
    return os.str();
}

} // namespace

int main(int argc, char** argv) {
    using namespace kagero;
    if (argc == 1) {
        print_cli_usage(std::cout);
        return 0;
    }

    const std::string cmd = argv[1];
    if (cmd == "--help" || cmd == "-h") {
        if (argc != 2) {
            std::cerr << "Error: unexpected extra argument(s) for " << cmd << "\n";
            print_cli_usage(std::cerr);
            return 2;
        }
        print_cli_usage(std::cout);
        return 0;
    }
    if (cmd == "--self-test") {
        if (argc != 2) {
            std::cerr << "Error: unexpected extra argument(s) for --self-test\n";
            return 2;
        }
        return run_self_test(false);
    }
    if (cmd == "--bench") {
        if (argc != 2) {
            std::cerr << "Error: unexpected extra argument(s) for --bench\n";
            return 2;
        }
        return run_self_test(true);
    }
    if (cmd == "--usi") {
        if (argc != 2) {
            std::cerr << "Error: unexpected extra argument(s) for --usi\n";
            return 2;
        }
        run_usi();
        return 0;
    }
    if (cmd == "--verify-cert") {
        return run_verify_cert_cli(argc, argv);
    }
    if (cmd == "--verify-completeness") {
        return run_verify_completeness_cli(argc, argv);
    }
    if (cmd == "--export-cert") {
        std::cerr << "Error: --export-cert requires --sfen \"<SFEN>\"\n";
        return 2;
    }
    if (cmd != "--sfen") {
        std::cerr << "Error: unknown option '" << cmd << "'\n";
        print_cli_usage(std::cerr);
        return 2;
    }

    if (argc < 3 || std::string(argv[2]).empty()) {
        std::cerr << "Error: missing SFEN argument for --sfen\n";
        return 2;
    }

    {
        std::string sfen = argv[2];
        bool shortest = false;
        bool unique = false;
        bool run_eval = false;
        bool find_nominal = true;
        bool staged_inter = true;
        bool opt_tca = true, opt_mate1 = true, opt_hysteresis = true, opt_portfolio = true, opt_hand_dom = true, opt_bhand_dom = true;
        bool sakui_mode = false;
        size_t sakui_max_pvs = 32;
        uint64_t max_nodes = 10000000;
        int max_depth = 200;
        double max_time_ms = 0.0;
        uint64_t nominal_nodes = 3000000;
        uint64_t eval_nodes = 200000;
        double nominal_ms = 3000.0;
        // KT-INSTANT-008: candidate-B CLI settings are parsed here but remain gated until 009/010.
        bool candidate_b = false;
        std::string export_bundle_path;
        bool run_completeness = false;
        std::string export_completeness_path;
        bool completeness_ms_explicit = false;
        uint64_t completeness_ms = 30000;
        bool completeness_nodes_explicit = false;
        uint64_t completeness_nodes = 200000;
        bool completeness_pv_explicit = false;
        std::vector<std::string> completeness_pv;
        bool json_output = false;
        bool candidate_b_ms_explicit = false;
        uint64_t candidate_b_ms = 3000;
        DfPnSolver::ConventionRuleset rules;
        int threads = 1;
        size_t tt_mb = 64;
        std::string export_cert_path;
        bool export_cert_requested = false;
        bool cert_kind_explicit = false;
        proof::CertificateKind export_cert_kind = proof::CertificateKind::MATE;
        std::optional<uint32_t> export_cert_bound;
        bool force_overwrite = false;
        for (int i = 3; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--shortest") {
                shortest = true;
            } else if (arg == "--json") {
                json_output = true;
            } else if (arg == "--candidate-b") {
                candidate_b = true;
            } else if (arg == "--completeness") {
                run_completeness = true;
            } else if (arg == "--export-completeness") {
                if (i + 1 >= argc || std::string(argv[i + 1]).empty() ||
                    std::string(argv[i + 1]).rfind("--", 0) == 0) {
                    std::cerr << "Error: missing path for --export-completeness\n";
                    return 2;
                }
                export_completeness_path = argv[++i];
            } else if (arg == "--completeness-ms") {
                if (i + 1 >= argc) {
                    std::cerr << "Error: missing value for --completeness-ms\n";
                    return 2;
                }
                if (!parse_cli_u64(argv[++i], completeness_ms, 1)) {
                    std::cerr << "Error: invalid integer for --completeness-ms (expected >= 1): " << argv[i] << "\n";
                    return 2;
                }
                completeness_ms_explicit = true;
            } else if (arg == "--completeness-nodes") {
                if (i + 1 >= argc) {
                    std::cerr << "Error: missing value for --completeness-nodes\n";
                    return 2;
                }
                if (!parse_cli_u64(argv[++i], completeness_nodes, 1)) {
                    std::cerr << "Error: invalid integer for --completeness-nodes (expected >= 1): " << argv[i] << "\n";
                    return 2;
                }
                completeness_nodes_explicit = true;
            } else if (arg == "--completeness-pv") {
                if (i + 1 >= argc || std::string(argv[i + 1]).empty() ||
                    std::string(argv[i + 1]).rfind("--", 0) == 0) {
                    std::cerr << "Error: missing PV for --completeness-pv\n";
                    return 2;
                }
                completeness_pv.clear();
                std::istringstream pvs(argv[++i]);
                std::string tok;
                while (pvs >> tok) completeness_pv.push_back(tok);
                if (completeness_pv.empty()) {
                    std::cerr << "Error: empty PV for --completeness-pv\n";
                    return 2;
                }
                completeness_pv_explicit = true;
            } else if (arg == "--export-bundle") {
                if (i + 1 >= argc || std::string(argv[i + 1]).empty()) {
                    std::cerr << "Error: missing path for --export-bundle\n";
                    return 2;
                }
                export_bundle_path = argv[++i];
            } else if (arg == "--candidate-b-ms") {
                if (i + 1 >= argc) {
                    std::cerr << "Error: missing value for --candidate-b-ms\n";
                    return 2;
                }
                if (!parse_cli_u64(argv[++i], candidate_b_ms, 1)) {
                    std::cerr << "Error: invalid integer for --candidate-b-ms (expected >= 1): " << argv[i] << "\n";
                    return 2;
                }
                candidate_b_ms_explicit = true;
            } else if (arg == "--unique") {
                unique = true;
            } else if (arg == "--eval") {
                run_eval = true;
            } else if (arg == "--sakui-mode") {
                sakui_mode = true;
            } else if (arg == "--no-nominal") {
                find_nominal = false;
            } else if (arg == "--no-staged-inter") {
                staged_inter = false;
            } else if (arg == "--opt-off") {
                // Phase 6 ablation: comma-separated list of tca,mate1,hysteresis,portfolio,hand-dom,bhand-dom,staged-inter.
                if (i + 1 >= argc) {
                    std::cerr << "Error: missing value for --opt-off\n";
                    return 2;
                }
                std::string list = argv[++i];
                size_t b = 0;
                while (b <= list.size()) {
                    size_t e = list.find(',', b);
                    if (e == std::string::npos) e = list.size();
                    const std::string name = list.substr(b, e - b);
                    if (name == "tca") opt_tca = false;
                    else if (name == "mate1") opt_mate1 = false;
                    else if (name == "hysteresis") opt_hysteresis = false;
                    else if (name == "portfolio") opt_portfolio = false;
                    else if (name == "hand-dom") opt_hand_dom = false;
                    else if (name == "bhand-dom") opt_bhand_dom = false;
                    else if (name == "staged-inter") staged_inter = false;
                    else {
                        std::cerr << "Error: unknown optimization '" << name
                                  << "' for --opt-off (tca, mate1, hysteresis, portfolio, hand-dom, bhand-dom, staged-inter)\n";
                        return 2;
                    }
                    b = e + 1;
                }
            } else if (arg == "--sakui-max-pvs") {
                if (i + 1 >= argc) {
                    std::cerr << "Error: missing value for --sakui-max-pvs\n";
                    return 2;
                }
                uint64_t v = 0;
                if (!parse_cli_u64(argv[++i], v, 1)) {
                    std::cerr << "Error: invalid integer for --sakui-max-pvs (expected >= 1): " << argv[i] << "\n";
                    return 2;
                }
                sakui_max_pvs = static_cast<size_t>(std::min<uint64_t>(256, v));
            } else if (arg == "--surplus-policy") {
                if (i + 1 >= argc) {
                    std::cerr << "Error: missing value for --surplus-policy\n";
                    return 2;
                }
                std::string pol = argv[++i];
                if (pol == "note" || pol == "allowed_note") {
                    rules.same_length_surplus_hand = DfPnSolver::SameLengthSurplusPolicy::AllowedNote;
                } else if (pol == "defect") {
                    rules.same_length_surplus_hand = DfPnSolver::SameLengthSurplusPolicy::Defect;
                } else {
                    std::cerr << "Error: invalid value for --surplus-policy (expected defect|note|allowed_note): " << pol << "\n";
                    return 2;
                }
            } else if (arg == "--eval-nodes") {
                if (i + 1 >= argc) {
                    std::cerr << "Error: missing value for --eval-nodes\n";
                    return 2;
                }
                if (!parse_cli_u64(argv[++i], eval_nodes, 1)) {
                    std::cerr << "Error: invalid integer for --eval-nodes (expected >= 1): " << argv[i] << "\n";
                    return 2;
                }
            } else if (arg == "--nominal-nodes") {
                if (i + 1 >= argc) {
                    std::cerr << "Error: missing value for --nominal-nodes\n";
                    return 2;
                }
                if (!parse_cli_u64(argv[++i], nominal_nodes, 1)) {
                    std::cerr << "Error: invalid integer for --nominal-nodes (expected >= 1): " << argv[i] << "\n";
                    return 2;
                }
            } else if (arg == "--nominal-ms") {
                if (i + 1 >= argc) {
                    std::cerr << "Error: missing value for --nominal-ms\n";
                    return 2;
                }
                if (!parse_cli_double(argv[++i], nominal_ms, 0.0)) {
                    std::cerr << "Error: invalid number for --nominal-ms (expected >= 0): " << argv[i] << "\n";
                    return 2;
                }
            } else if (arg == "--nodes") {
                if (i + 1 >= argc) {
                    std::cerr << "Error: missing value for --nodes\n";
                    return 2;
                }
                if (!parse_cli_u64(argv[++i], max_nodes, 1)) {
                    std::cerr << "Error: invalid integer for --nodes (expected >= 1): " << argv[i] << "\n";
                    return 2;
                }
            } else if (arg == "--max-depth") {
                if (i + 1 >= argc) {
                    std::cerr << "Error: missing value for --max-depth\n";
                    return 2;
                }
                if (!parse_cli_i32(argv[++i], max_depth, 1)) {
                    std::cerr << "Error: invalid integer for --max-depth (expected >= 1): " << argv[i] << "\n";
                    return 2;
                }
            } else if (arg == "--time-ms") {
                if (i + 1 >= argc) {
                    std::cerr << "Error: missing value for --time-ms\n";
                    return 2;
                }
                if (!parse_cli_double(argv[++i], max_time_ms, 0.0)) {
                    std::cerr << "Error: invalid number for --time-ms (expected >= 0): " << argv[i] << "\n";
                    return 2;
                }
            } else if (arg == "--threads") {
                if (i + 1 >= argc) {
                    std::cerr << "Error: missing value for --threads\n";
                    return 2;
                }
                if (!parse_cli_i32(argv[++i], threads, 1)) {
                    std::cerr << "Error: invalid integer for --threads (expected >= 1): " << argv[i] << "\n";
                    return 2;
                }
            } else if (arg == "--tt-mb") {
                if (i + 1 >= argc) {
                    std::cerr << "Error: missing value for --tt-mb\n";
                    return 2;
                }
                uint64_t v = 0;
                if (!parse_cli_u64(argv[++i], v, 1)) {
                    std::cerr << "Error: invalid integer for --tt-mb (expected >= 1): " << argv[i] << "\n";
                    return 2;
                }
                tt_mb = static_cast<size_t>(std::max<uint64_t>(4, v));
            } else if (arg == "--export-cert") {
                if (i + 1 >= argc || std::string(argv[i + 1]).empty()) {
                    std::cerr << "Error: missing path for --export-cert\n";
                    return 2;
                }
                export_cert_path = argv[++i];
                export_cert_requested = true;
            } else if (arg == "--cert-kind") {
                if (i + 1 >= argc) {
                    std::cerr << "Error: missing value for --cert-kind\n";
                    return 2;
                }
                std::string ck = argv[++i];
                cert_kind_explicit = true;
                if (ck == "mate") export_cert_kind = proof::CertificateKind::MATE;
                else if (ck == "ub" || ck == "value_upper_bound") export_cert_kind = proof::CertificateKind::VALUE_UPPER_BOUND;
                else if (ck == "lb" || ck == "value_lower_bound") export_cert_kind = proof::CertificateKind::VALUE_LOWER_BOUND;
                else if (ck == "nomate" || ck == "no_mate") export_cert_kind = proof::CertificateKind::NO_MATE;
                else {
                    std::cerr << "Error: invalid --cert-kind (expected mate|ub|lb|nomate): " << ck << "\n";
                    return 2;
                }
            } else if (arg == "--cert-bound") {
                if (i + 1 >= argc) {
                    std::cerr << "Error: missing value for --cert-bound\n";
                    return 2;
                }
                uint64_t bv = 0;
                if (!parse_cli_u64(argv[++i], bv, 0) || bv > proof::SatBound::MAX_FINITE) {
                    std::cerr << "Error: invalid --cert-bound (expected 0..UINT32_MAX-1): " << argv[i] << "\n";
                    return 2;
                }
                export_cert_bound = static_cast<uint32_t>(bv);
            } else if (arg == "--force" || arg == "--overwrite") {
                force_overwrite = true;
            } else if (arg == "--verify-cert") {
                std::cerr << "Error: --verify-cert is a standalone mode and cannot be combined with --sfen\n";
                return 2;
            } else if (arg == "--verify-completeness") {
                std::cerr << "Error: --verify-completeness is a standalone mode and cannot be combined with --sfen\n";
                return 2;
            } else {
                std::cerr << "Error: unknown or unexpected argument '" << arg << "'\n";
                return 2;
            }
        }
        if (!export_bundle_path.empty() && !candidate_b) {
            std::cerr << "Error: --export-bundle requires --candidate-b\n";
            return 2;
        }
        if (candidate_b_ms_explicit && !candidate_b) {
            std::cerr << "Error: --candidate-b-ms requires --candidate-b\n";
            return 2;
        }
        if (!export_completeness_path.empty() && !run_completeness) {
            std::cerr << "Error: --export-completeness requires --completeness\n";
            return 2;
        }
        if ((completeness_ms_explicit || completeness_nodes_explicit || completeness_pv_explicit) && !run_completeness) {
            std::cerr << "Error: --completeness-pv, --completeness-ms and --completeness-nodes require --completeness\n";
            return 2;
        }
        if (!export_completeness_path.empty() && !export_bundle_path.empty() &&
            export_completeness_path == export_bundle_path) {
            std::cerr << "Error: --export-completeness and --export-bundle must use distinct paths\n";
            return 2;
        }
        if (json_output && (unique || export_cert_requested || run_eval)) {
            std::cerr << "Error: --json cannot be combined with --unique, --export-cert or --eval\n";
            return 2;
        }
        if (candidate_b && (unique || export_cert_requested)) {
            std::cerr << "Error: --candidate-b cannot be combined with --unique or --export-cert\n";
            return 2;
        }
        if (run_completeness && (unique || export_cert_requested)) {
            std::cerr << "Error: --completeness cannot be combined with --unique or --export-cert\n";
            return 2;
        }
        if (unique && (run_eval || sakui_mode)) {
            std::cerr << "Error: --unique cannot be combined with --eval or --sakui-mode\n";
            return 2;
        }
        if (unique && export_cert_requested) {
            std::cerr << "Error: --unique cannot be combined with --export-cert\n";
            return 2;
        }
        if (!export_cert_requested && (cert_kind_explicit || export_cert_bound.has_value())) {
            std::cerr << "Error: --cert-kind and --cert-bound require --export-cert\n";
            return 2;
        }
        if (force_overwrite && !export_cert_requested && export_completeness_path.empty()) {
            std::cerr << "Error: --force/--overwrite requires --export-cert or --export-completeness\n";
            return 2;
        }
        if (cert_kind_explicit && export_cert_bound.has_value() &&
            (export_cert_kind == proof::CertificateKind::MATE ||
             export_cert_kind == proof::CertificateKind::NO_MATE)) {
            std::cerr << "Error: --cert-bound cannot be used with --cert-kind mate or nomate\n";
            return 2;
        }
        if (cert_kind_explicit && export_cert_bound.has_value() &&
            export_cert_kind == proof::CertificateKind::VALUE_UPPER_BOUND &&
            ((*export_cert_bound % 2u) == 0u)) {
            std::cerr << "Error: VALUE_UPPER_BOUND requires an odd --cert-bound >= 1\n";
            return 2;
        }
        if (export_cert_requested && !force_overwrite) {
            struct stat est{};
            if (::lstat(export_cert_path.c_str(), &est) == 0) {
                std::cerr << "Error: output file already exists (use --force to overwrite): "
                          << export_cert_path << "\n";
                return 2;
            }
        }
        if (!export_completeness_path.empty() && !force_overwrite) {
            struct stat est{};
            if (::lstat(export_completeness_path.c_str(), &est) == 0) {
                std::cerr << "Error: output file already exists (use --force to overwrite): "
                          << export_completeness_path << "\n";
                return 2;
            }
        }
        Position pos;
        if (!pos.parse_sfen(sfen)) {
            std::cerr << "Error: Invalid SFEN\n";
            return 1;
        }
        size_t tt_bytes = tt_mb * 1024ULL * 1024ULL;
        size_t raw_clusters = tt_bytes / sizeof(TranspositionTable::TTCluster);
        size_t tt_clusters = (1u << 14);
        while ((tt_clusters << 1) <= raw_clusters) tt_clusters <<= 1;
        DfPnSolver solver(tt_clusters);
        DfPnSolver::Config cfg;
        cfg.max_nodes = max_nodes;
        cfg.max_depth = max_depth;
        cfg.max_time_ms = max_time_ms;
        cfg.num_threads = threads;
        cfg.find_shortest = shortest || run_completeness;
        cfg.verify_proof = true;
        cfg.find_nominal = find_nominal;
        cfg.staged_interpositions = staged_inter;
        cfg.opt_tca = opt_tca;
        cfg.opt_mate1 = opt_mate1;
        cfg.opt_hysteresis = opt_hysteresis;
        cfg.opt_portfolio = opt_portfolio;
        cfg.opt_hand_dominance = opt_hand_dom;
        cfg.opt_bounded_hand_dominance = opt_bhand_dom;
        cfg.sakui_mode = sakui_mode;
        cfg.sakui_max_pvs = sakui_max_pvs;
        cfg.nominal_max_nodes = nominal_nodes;
        cfg.nominal_time_ms = nominal_ms;
        if (unique) {
            auto ures = solver.check_uniqueness(pos, cfg);
            std::cout << "Root-move uniqueness check: " << ures.solutions.size()
                      << " winning first move(s), unknown=" << ures.unknown_branches
                      << " (" << std::fixed << std::setprecision(2) << ures.elapsed_ms << "ms, nodes="
                      << ures.nodes << ")\n";
            for (size_t i = 0; i < ures.solutions.size(); ++i) {
                std::cout << "  [" << (i + 1) << "] " << ures.solutions[i].first.to_jp(BLACK)
                          << " (" << ures.solutions[i].second.size() << " plies): "
                          << format_pv_jp(ures.solutions[i].second) << "\n";
            }
            for (const auto& um : ures.unknown_moves) {
                std::cout << "  [?] " << um.first.to_jp(BLACK) << " (" << um.first.to_usi()
                          << "): unresolved, reason=" << abort_reason_str(um.second) << "\n";
            }
            // >= 2 winning first moves settles non-uniqueness even if other branches are unresolved.
            const char* uverdict = (ures.solutions.size() >= 2) ? "NOT_UNIQUE"
                                 : (ures.unknown_branches > 0) ? "UNKNOWN"
                                 : (ures.solutions.size() == 1) ? "UNIQUE" : "NO_WINNING_MOVE";
            std::cout << "Uniqueness: " << uverdict << "\n";
            return (std::string(uverdict) == "UNKNOWN") ? 2 : 0;
        }
        if (export_cert_requested) {
            if (cert_kind_explicit) {
                cfg.generate_proof_cert = true;
                cfg.proof_cert_kind = export_cert_kind;
                cfg.proof_bound_plies = export_cert_bound;
                cfg.export_proof_json = true;
            } else {
                // Determine verdict first, then extract matching certificate kind (MATE/UB or NO_MATE)
                auto pre = solver.solve(pos, cfg);
                if (pre.verdict == Verdict::UNKNOWN) {
                    std::cerr << "Error: cannot export certificate because search returned UNKNOWN (reason="
                              << abort_reason_str(pre.abort_reason) << ")\n";
                    return 2;
                }
                cfg.generate_proof_cert = true;
                cfg.export_proof_json = true;
                if (pre.verdict == Verdict::NO_MATE) {
                    if (export_cert_bound.has_value()) {
                        cfg.proof_cert_kind = proof::CertificateKind::VALUE_LOWER_BOUND;
                        cfg.proof_bound_plies = export_cert_bound;
                    } else {
                        cfg.proof_cert_kind = proof::CertificateKind::NO_MATE;
                    }
                } else if (shortest) {
                    cfg.proof_cert_kind = proof::CertificateKind::VALUE_UPPER_BOUND;
                    cfg.proof_bound_plies = export_cert_bound;
                } else {
                    cfg.proof_cert_kind = proof::CertificateKind::MATE;
                }
            }
        }
        auto res = solver.solve(pos, cfg);
        if (!find_nominal && res.verdict == Verdict::MATE) {
            // No convention computation was requested, even if the strict path has a PV.
            res.mudaai_status = "UNKNOWN";
            res.mudaai_reason = "nominal_disabled";
            res.mudaai_method = "disabled";
        }
        proof::nominal::NominalBundle export_bundle;
        std::optional<proof::nominal::VerifiedNominalView> candidate_b_view;
        if (candidate_b) {
            if (res.verdict == Verdict::MATE && res.verified) {
                proof::nominal::NominalBudget budget;
                budget.max_time_ms = static_cast<double>(candidate_b_ms);
                candidate_b_view = proof::nominal::evaluate_nominal_for_cli(
                    sfen, pos.side == BLACK ? proof::Color::BLACK : proof::Color::WHITE,
                    proof::Ruleset::core_v1(), budget, true, &export_bundle);
            } else {
                proof::nominal::VerifiedNominalView view;
                view.reason = proof::nominal::Reason::OUT_OF_SCOPE;
                if (res.verdict == Verdict::UNKNOWN) {
                    switch (res.abort_reason) {
                        case AbortReason::NODE_LIMIT: view.reason = proof::nominal::Reason::NODE_LIMIT; break;
                        case AbortReason::TIME_LIMIT: view.reason = proof::nominal::Reason::TIME_LIMIT; break;
                        case AbortReason::EXTERNAL_STOP: view.reason = proof::nominal::Reason::EXTERNAL_STOP; break;
                        case AbortReason::VERIFICATION_FAILED:
                            view.reason = proof::nominal::Reason::VERIFICATION_FAILED; break;
                        default: break;
                    }
                }
                candidate_b_view = view;
            }
        }
        if (!export_bundle_path.empty()) {
            if (!candidate_b_view || !candidate_b_view->can_export_bundle) {
                std::cerr << "Error: no verified bundle to export\n";
                return 2;
            }
            std::string temporary = export_bundle_path + ".tmp.XXXXXX";
            std::vector<char> name(temporary.begin(), temporary.end());
            name.push_back('\0');
            int fd = ::mkstemp(name.data());
            if (fd < 0) {
                std::cerr << "Error: cannot create temporary bundle\n";
                return 2;
            }
            temporary = name.data();
            const std::string data = proof::nominal::bundle_to_json(export_bundle);
            size_t offset = 0;
            while (offset < data.size()) {
                const ssize_t written = ::write(fd, data.data() + offset, data.size() - offset);
                if (written <= 0) break;
                offset += static_cast<size_t>(written);
            }
            const bool closed = ::close(fd) == 0;
            std::ifstream input(temporary, std::ios::binary);
            std::string saved((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
            proof::nominal::NominalBundle parsed;
            bool valid = offset == data.size() && closed && input.good() &&
                proof::nominal::parse_bundle_json(saved, parsed).status == proof::VerificationStatus::VALID &&
                !parsed.proofs.empty() &&
                proof::nominal::verify_bundle(parsed).overall.status == proof::VerificationStatus::VALID;
            input.close();
            if (!valid || ::rename(temporary.c_str(), export_bundle_path.c_str()) != 0) {
                ::unlink(temporary.c_str());
                std::cerr << "Error: failed to verify or publish bundle\n";
                return 2;
            }
        }
        std::optional<ResultCompletenessView> completeness_view;
        if (run_completeness) {
            namespace comp = proof::completeness;
            const comp::SurplusPolicy comp_policy =
                (rules.same_length_surplus_hand == DfPnSolver::SameLengthSurplusPolicy::AllowedNote)
                    ? comp::SurplusPolicy::note
                    : comp::SurplusPolicy::defect;
            const bool has_two_kings = (pos.king_sq[BLACK] != SQ_NONE && pos.king_sq[WHITE] != SQ_NONE);
            comp::WalkRequest comp_req;
            comp_req.ruleset = proof::Ruleset::core_v1();
            comp_req.root_sfen = sfen;
            comp_req.attacker = (pos.side == BLACK) ? proof::Color::BLACK : proof::Color::WHITE;
            comp_req.budget.extract.max_nodes = completeness_nodes;
            double effective_ms = static_cast<double>(completeness_ms);
            bool budget_already_exhausted = false;
            if (!completeness_ms_explicit && max_time_ms > 0.0) {
                const double remaining = max_time_ms - res.stats.elapsed_ms;
                if (remaining <= 0.0) {
                    budget_already_exhausted = true;
                } else {
                    effective_ms = std::min(effective_ms, remaining);
                }
            }
            comp_req.budget.max_time_ms = effective_ms;

            comp::WalkResult comp_walk;
            bool comp_walk_ran = false;
            if (has_two_kings) {
                // D5 takes precedence over solver verdict and budget exhaustion.
                if (completeness_pv_explicit) {
                    comp_req.main_pv = completeness_pv;
                } else if (res.verdict == Verdict::MATE && res.verified) {
                    for (const Move& mv : res.pv) comp_req.main_pv.push_back(mv.to_usi());
                }
                comp_walk = comp::walk(comp_req);
                comp_walk.two_kings = true;
                comp_walk.coverage_complete = false;
                comp_walk_ran = true;
            } else if (completeness_pv_explicit || (res.verdict == Verdict::MATE && res.verified && !res.pv.empty())) {
                if (completeness_pv_explicit) {
                    comp_req.main_pv = completeness_pv;
                } else {
                    const auto& chosen_pv =
                        (res.mudaai_status == "OPERATIONAL" && !res.mudaai_excluded_pv.empty())
                            ? res.mudaai_excluded_pv
                            : res.pv;
                    for (const Move& mv : chosen_pv) comp_req.main_pv.push_back(mv.to_usi());
                }
                if (budget_already_exhausted) {
                    comp_walk.unknown_branches.push_back(comp::UnknownBranch{{}, comp::UnknownReason::budget_exhausted});
                    comp_walk.coverage_complete = false;
                } else {
                    comp_walk = comp::walk(comp_req);
                    comp_walk_ran = true;
                }
            } else {
                comp::UnknownReason r = comp::UnknownReason::proof_missing;
                if (res.verdict == Verdict::MATE && !res.verified) {
                    r = comp::UnknownReason::verification_failed;
                } else if (res.verdict == Verdict::UNKNOWN) {
                    switch (res.abort_reason) {
                        case AbortReason::NODE_LIMIT:
                        case AbortReason::TIME_LIMIT:
                        case AbortReason::DEPTH_LIMIT:
                        case AbortReason::EXTERNAL_STOP:
                            r = comp::UnknownReason::budget_exhausted;
                            break;
                        case AbortReason::VERIFICATION_FAILED:
                        case AbortReason::MOVELIST_OVERFLOW:
                            r = comp::UnknownReason::verification_failed;
                            break;
                        case AbortReason::NONE:
                            r = comp::UnknownReason::proof_missing;
                            break;
                    }
                }
                comp_walk.unknown_branches.push_back(comp::UnknownBranch{{}, r});
                comp_walk.coverage_complete = false;
            }
            const comp::Verdict comp_verdict = comp::judge(
                comp_walk.findings, comp_walk.unknown_branches, comp_walk.coverage_complete,
                comp_policy, comp_walk.two_kings, comp_walk.coverage);
            completeness_view = ResultCompletenessView{comp_verdict, comp_walk.findings};

            if (!export_completeness_path.empty()) {
                if (!comp_walk_ran) {
                    std::cerr << "Error: no verified completeness walk to export\n";
                    return 2;
                }
                const comp::CompletenessCertificate cert =
                    comp::build_completeness_certificate(comp_req, comp_walk, comp_policy);
                const std::string data = comp::completeness_to_json(cert);
                std::string temporary = export_completeness_path + ".tmp.XXXXXX";
                std::vector<char> name(temporary.begin(), temporary.end());
                name.push_back('\0');
                int fd = ::mkstemp(name.data());
                if (fd < 0) {
                    std::cerr << "Error: cannot create temporary completeness certificate\n";
                    return 2;
                }
                temporary = name.data();
                size_t offset = 0;
                while (offset < data.size()) {
                    const ssize_t written = ::write(fd, data.data() + offset, data.size() - offset);
                    if (written < 0) {
                        if (errno == EINTR) continue;
                        break;
                    }
                    if (written == 0) break;
                    offset += static_cast<size_t>(written);
                }
                const bool closed = ::close(fd) == 0;
                std::ifstream input(temporary, std::ios::binary);
                std::string saved((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
                comp::CompletenessCertificate parsed;
                bool valid = offset == data.size() && closed && input.good() &&
                    comp::parse_completeness_json(saved, parsed).status == proof::VerificationStatus::VALID &&
                    comp::verify_completeness(parsed).overall.status == proof::VerificationStatus::VALID;
                input.close();
                bool published = false;
                if (valid) {
                    if (force_overwrite) {
                        published = (::rename(temporary.c_str(), export_completeness_path.c_str()) == 0);
                    } else {
                        if (::link(temporary.c_str(), export_completeness_path.c_str()) == 0) {
                            ::unlink(temporary.c_str());
                            published = true;
                        }
                    }
                }
                if (!published) {
                    ::unlink(temporary.c_str());
                    std::cerr << "Error: failed to verify or publish completeness certificate\n";
                    return 2;
                }
            }
        }
        auto print_candidate_b = [&]() {
            if (!candidate_b_view) return;
            const auto& v = *candidate_b_view;
            auto endpoint = [](const std::optional<uint32_t>& n) {
                if (!n) return std::string("null");
                if (*n == proof::nominal::INF) return std::string("inf");
                return std::to_string(*n);
            };
            std::cout << "Nominal : status=" << proof::nominal::to_string(v.status)
                      << " lb=" << endpoint(v.nominal.lb) << " ub=" << endpoint(v.nominal.ub)
                      << " pairs=yes:" << v.pairs_yes << ",no:" << v.pairs_no
                      << ",unknown:" << v.pairs_unknown
                      << " reason=" << proof::nominal::to_string(v.reason) << "\n";
        };
        auto print_completeness = [&]() {
            if (!completeness_view) return;
            namespace comp = proof::completeness;
            const auto& cv = completeness_view->verdict;
            std::cout << "Completeness : status=" << comp::to_string(cv.status)
                      << " defects=" << cv.defects
                      << " notes=" << cv.notes
                      << " unknown=" << cv.unknown
                      << " reason=" << comp::to_string(cv.reason) << "\n";
        };
        if (json_output) {
            ResultRunInfo run_info;
            run_info.threads = threads;
            run_info.tt_mb = tt_mb;
            run_info.node_limit = max_nodes;
            run_info.time_limit_ms = max_time_ms;
            std::cout << result_v1_json(res, candidate_b_view, sakui_mode, find_nominal, run_info, completeness_view) << "\n";
            return 0;
        }
        if (res.verdict == Verdict::MATE) {
            std::cout << "Verdict : MATE (verified=" << (res.verified ? "YES" : "NO")
                      << ", plies=" << res.verified_max_plies << (shortest ? (res.shortest_proven ? ", shortest=YES" : ", shortest=NO") : "") << ")"
                      << (res.verified ? (std::string(" claim=") + res.strict_claim + (res.surplus ? " surplus=YES" : " surplus=NO") + " surplus_r=" + std::to_string(res.surplus_count)) : "") << "\n"
                      << "PV (JP) : " << format_pv_jp(res.pv) << "\n"
                      << "PV (USI): " << format_pv_usi(res.pv) << "\n";
            print_candidate_b();
            print_completeness();
            if (res.verified && !res.mudaai_excluded_pv.empty()) {
                std::cout << "NoMudaai: plies=" << res.mudaai_excluded_plies
                          << " claim=" << res.mudaai_claim
                          << " method=" << res.mudaai_method
                          << " surplus=" << (res.mudaai_excluded_surplus ? "YES" : "NO")
                          << " (removed_pairs=" << res.mudaai_removed_pairs
                          << ", cut_plies=" << res.mudaai_cut_plies
                          << ", nominal_nodes=" << res.nominal_nodes << ")"
                          << " surplus_r=" << res.mudaai_excluded_surplus_count
                          << " status=" << res.mudaai_status
                          << " reason=" << res.mudaai_reason << "\n";
                if (res.mudaai_excluded_pv != res.pv) {
                    std::cout << "PV (NoMudaai JP) : " << format_pv_jp(res.mudaai_excluded_pv) << "\n"
                              << "PV (NoMudaai USI): " << format_pv_usi(res.mudaai_excluded_pv) << "\n";
                }
            }
            if (sakui_mode && res.verified && !res.sakui_candidates.empty()) {
                const auto& top1 = res.sakui_candidates.front();
                std::cout << "SakuiEst: count=" << res.sakui_candidates.size()
                          << " truncated=" << (res.sakui_truncated ? "YES" : "NO")
                          << " top1_plies=" << top1.plies
                          << " top1_surplus=" << (top1.surplus_count > 0 ? "YES" : "NO")
                          << " top1_surplus_r=" << top1.surplus_count
                          << " source=" << res.sakui_source
                          << " probe_nodes=" << res.sakui_probe_nodes << "\n";
                for (size_t i = 0; i < res.sakui_candidates.size(); ++i) {
                    const auto& c = res.sakui_candidates[i];
                    std::cout << "  [Sakui #" << (i + 1) << "] plies=" << c.plies
                              << " surplus=" << (c.surplus_count > 0 ? "YES" : "NO")
                              << " surplus_r=" << c.surplus_count
                              << " JP: " << format_pv_jp(c.pv)
                              << " | USI: " << format_pv_usi(c.pv) << "\n";
                }
            }
            if (run_eval && res.verified) {
                const auto& eval_pv = !res.mudaai_excluded_pv.empty() ? res.mudaai_excluded_pv : res.pv;
                auto eres = solver.evaluate_composition(pos, eval_pv, rules, eval_nodes);
                std::cout << "Eval    : claim=" << eres.claim
                          << " ruleset=" << eres.ruleset_desc << "\n"
                          << "EvalRes : main_surplus=" << (eres.main_surplus ? "YES" : "NO")
                          << " main_surplus_r=" << eres.main_surplus_count
                          << " shorter_yozume=" << eres.shorter_yozume
                          << " same_len_yozume=" << eres.same_len_yozume
                          << " final_non_unique=" << eres.final_non_unique
                          << " same_len_surplus=" << eres.same_len_surplus
                          << " better_no_surplus=" << eres.better_no_surplus
                          << " variable_len=" << eres.variable_len_defences
                          << " unknown=" << eres.unknown_branches
                          << " complete=" << (eres.complete ? "YES" : "NO")
                          << " (" << std::fixed << std::setprecision(2) << eres.elapsed_ms << "ms)\n";
                for (const auto& f : eres.findings) {
                    std::cout << "  [" << f.kind << "] ply=" << f.ply
                              << " move=" << f.move.to_jp(f.side)
                              << " alt_plies=" << f.alt_plies
                              << " main_rem=" << f.main_rem
                              << " alt_surplus=" << (f.alt_surplus ? "YES" : "NO")
                              << " alt_surplus_r=" << f.alt_surplus_count << "\n";
                }
            }
        } else if (res.verdict == Verdict::NO_MATE) {
            std::cout << "Verdict : NO_MATE\n";
            print_candidate_b();
            print_completeness();
        } else {
            std::cout << "Verdict : UNKNOWN (reason=" << abort_reason_str(res.abort_reason) << ")\n";
            print_candidate_b();
            print_completeness();
        }
        std::cout << "Stats   : nodes=" << res.stats.nodes
                  << " tt_hits=" << res.stats.tt_hits
                  << " mate1_hits=" << res.stats.mate1_hits
                  << " mudaai_skips=" << res.stats.mudaai_skips
                  << " tca_bumps=" << res.stats.tca_bumps
                  << " loop_cuts=" << res.stats.loop_cuts
                  << " inter_nodes=" << res.stats.staged_inter_nodes
                  << " inter_opened=" << res.stats.staged_inter_opened
                  << "/" << res.stats.staged_inter_total
                  << " search_ms=" << std::fixed << std::setprecision(2) << res.stats.search_ms
                  << " verify_ms=" << res.stats.verify_ms
                  << " time=" << res.stats.elapsed_ms << "ms\n";
        if (export_cert_requested) {
            if (res.proof_status == proof::VerificationStatus::INVALID) {
                std::cerr << "Error: exported certificate failed validation (INVALID/"
                          << proof::to_string(res.proof_failure_kind) << "): " << res.proof_message << "\n";
                return 1;
            }
            if (res.proof_status != proof::VerificationStatus::VALID || !res.proof_cert.has_value()) {
                std::cerr << "Error: certificate extraction/verification did not succeed (UNKNOWN/"
                          << proof::to_string(res.proof_failure_kind) << "): " << res.proof_message << "\n";
                return 2;
            }
            auto indep = proof::IndependentVerifier::verify(
                *res.proof_cert, proof::VerifyBudget{}, proof::ProfileScope::KAGERO_INTERNAL);
            if (indep.status == proof::VerificationStatus::INVALID) {
                std::cerr << "Error: independent verification rejected certificate ("
                          << proof::to_string(indep.failure_kind) << "): " << indep.message << "\n";
                return 1;
            }
            if (indep.status != proof::VerificationStatus::VALID) {
                std::cerr << "Error: independent verification returned UNKNOWN ("
                          << proof::to_string(indep.failure_kind) << "): " << indep.message << "\n";
                return 2;
            }
            auto json_opt = proof::ProofStore::certificate_to_json(*res.proof_cert);
            if (!json_opt.has_value()) {
                std::cerr << "Error: certificate_to_json failed (unsupported ruleset or enum)\n";
                return 2;
            }
            if (force_overwrite) {
                auto sr = proof::ProofStore::save_json_atomic(export_cert_path, *json_opt);
                if (!sr.ok) {
                    std::cerr << "Error: atomic certificate save failed: " << sr.error << "\n";
                    return 2;
                }
            } else {
                std::string werr;
                if (!write_file_excl(export_cert_path, *json_opt, werr)) {
                    std::cerr << "Error: " << werr << "\n";
                    return 2;
                }
            }
            std::cout << "CertOut : " << export_cert_path
                      << " (kind=" << cli_cert_kind_str(res.proof_cert->header.certificate_kind)
                      << ", status=VALID, bytes=" << json_opt->size() << ")\n";
        }
        return 0;
    }
}
