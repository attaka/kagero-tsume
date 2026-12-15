// Phase 2 trial implementation (DS-01): independent shogi position primitives
// for the independent verifier. Does not include or call DfPnSolver / TT.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace kagero::proof {

enum Color : uint8_t { BLACK = 0, WHITE = 1 };

inline constexpr Color opposite(Color c) { return static_cast<Color>(c ^ 1u); }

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
};

inline constexpr uint8_t make_piece(Color c, PieceType pt) {
    return static_cast<uint8_t>((static_cast<uint8_t>(c) << 4) | static_cast<uint8_t>(pt));
}
inline constexpr Color piece_color(uint8_t p) { return static_cast<Color>((p >> 4) & 1u); }
inline constexpr PieceType piece_type(uint8_t p) { return static_cast<PieceType>(p & 0x0Fu); }

inline constexpr PieceType base_type(PieceType pt) {
    switch (pt) {
        case PRO_PAWN: return PAWN;
        case PRO_LANCE: return LANCE;
        case PRO_KNIGHT: return KNIGHT;
        case PRO_SILVER: return SILVER;
        case HORSE: return BISHOP;
        case DRAGON: return ROOK;
        default: return pt;
    }
}
inline constexpr bool is_promotable(PieceType pt) {
    return pt == PAWN || pt == LANCE || pt == KNIGHT || pt == SILVER || pt == BISHOP || pt == ROOK;
}
inline constexpr PieceType promoted_type(PieceType pt) {
    switch (pt) {
        case PAWN: return PRO_PAWN;
        case LANCE: return PRO_LANCE;
        case KNIGHT: return PRO_KNIGHT;
        case SILVER: return PRO_SILVER;
        case BISHOP: return HORSE;
        case ROOK: return DRAGON;
        default: return pt;
    }
}

// Standard total counts for non-king piece classes (index = base PieceType 1..7).
// P=18, L=4, N=4, S=4, G=4, B=2, R=2.  Kings are handled separately.
inline constexpr std::array<uint8_t, 8> kTotalPieces = {0, 18, 4, 4, 4, 4, 2, 2};

// Squares indexed by (rank - 1) * 9 + (file - 1), file 1..9 left-to-right in USI
// (file 9 is leftmost in SFEN display; SFEN parsing maps accordingly).
struct ExactBoardKey {
    std::array<uint8_t, 81> board{};
    std::array<uint8_t, 8> hand_black{};
    std::array<uint8_t, 8> hand_white{};
    uint8_t side = 0;

    bool operator==(const ExactBoardKey& o) const {
        return side == o.side && board == o.board && hand_black == o.hand_black &&
               hand_white == o.hand_white;
    }
    bool operator!=(const ExactBoardKey& o) const { return !(*this == o); }
};

struct ExactBoardKeyHash {
    size_t operator()(const ExactBoardKey& k) const noexcept;
};

struct Position {
    std::array<uint8_t, 81> board{}; // 0 or make_piece(color, piece_type)
    std::array<uint8_t, 8> hand[2]{}; // index 1..7 base piece types
    Color side = BLACK;
};

bool parse_sfen_strict(const std::string& sfen, Position& out, std::string& err);
// `remaining` defender-hand completion for the given defender colour.
bool apply_remaining_hand(Position& pos, Color defender, std::string& err);
ExactBoardKey exact_key(const Position& pos);

bool in_check(const Position& pos, Color color);
bool attacks_square(const Position& pos, int target_sq, Color by);
int count_kings(const Position& pos, Color color);

std::vector<std::string> legal_general_moves(const Position& pos);
std::vector<std::string> legal_tsume_checks(const Position& pos);
std::vector<std::string> legal_tsume_evasions(const Position& pos);

bool apply_usi_move(const Position& pos, const std::string& usi, Position& out);

inline bool is_square(int sq) { return sq >= 0 && sq < 81; }
inline int make_square(int file, int rank) { return (rank - 1) * 9 + (file - 1); }

} // namespace kagero::proof
