#pragma once

#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>

namespace kagero::proof {

enum class Color : uint8_t {
    BLACK = 0,
    WHITE = 1
};

inline constexpr Color opp(Color c) {
    return (c == Color::BLACK) ? Color::WHITE : Color::BLACK;
}

enum class PieceType : uint8_t {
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

// Piece encoding matches kagero::Piece: 0 = empty, bit 4 = color (0=BLACK, 1=WHITE), bits 0..3 = PieceType.
using Piece = uint8_t;
inline constexpr Piece EMPTY_PIECE = 0;

inline constexpr Piece make_piece(Color c, PieceType pt) {
    return static_cast<Piece>((static_cast<uint8_t>(c) << 4) | static_cast<uint8_t>(pt));
}

inline constexpr Color piece_color(Piece p) {
    return static_cast<Color>((p >> 4) & 1u);
}

inline constexpr PieceType piece_type(Piece p) {
    return static_cast<PieceType>(p & 0x0Fu);
}

inline constexpr bool can_promote(PieceType pt) {
    return pt == PieceType::PAWN || pt == PieceType::LANCE || pt == PieceType::KNIGHT ||
           pt == PieceType::SILVER || pt == PieceType::BISHOP || pt == PieceType::ROOK;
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

inline constexpr std::array<int, 9> TOTAL_PIECES = {0, 18, 4, 4, 4, 4, 2, 2, 2};

// ExactBoardKey: exact state equality over (81-square board, black_hand, white_hand, turn).
// Zobrist hash-only equivalence is strictly forbidden in the independent verifier.
// Hand arrays store counts at indices 1..7 (PAWN..ROOK); index 0 is always 0.
struct ExactBoardKey {
    std::array<Piece, 81> board{};
    std::array<uint8_t, 8> black_hand{};
    std::array<uint8_t, 8> white_hand{};
    Color turn = Color::BLACK;

    constexpr bool operator==(const ExactBoardKey& other) const = default;
    constexpr auto operator<=>(const ExactBoardKey& other) const = default;

    constexpr uint8_t hand_count(Color c, PieceType pt) const {
        const auto idx = static_cast<size_t>(pt);
        if (idx < 1 || idx > 7) return 0;
        return (c == Color::BLACK) ? black_hand[idx] : white_hand[idx];
    }

    constexpr void set_hand_count(Color c, PieceType pt, uint8_t count) {
        const auto idx = static_cast<size_t>(pt);
        if (idx < 1 || idx > 7) return;
        if (c == Color::BLACK) black_hand[idx] = count;
        else white_hand[idx] = count;
    }

    constexpr void normalize_unused_slots() {
        black_hand[0] = 0;
        white_hand[0] = 0;
    }

    constexpr bool is_normalized() const {
        if (black_hand[0] != 0 || white_hand[0] != 0) return false;
        if (turn != Color::BLACK && turn != Color::WHITE) return false;
        for (Piece p : board) {
            if (p == EMPTY_PIECE) continue;
            uint8_t pt_raw = p & 0x0Fu;
            if (pt_raw < 1 || pt_raw > 14) return false;
            if ((p & 0xE0u) != 0) return false;
        }
        return true;
    }
};

static_assert(sizeof(ExactBoardKey) == 98, "ExactBoardKey must be 98 bytes with zero padding");

// Hash functor for unordered_map bucket indexing only; equality always uses ExactBoardKey::operator==.
struct ExactBoardKeyHash {
    size_t operator()(const ExactBoardKey& k) const noexcept {
        uint64_t h = 14695981039346656037ULL;
        auto mix = [&](uint8_t b) {
            h ^= static_cast<uint64_t>(b);
            h *= 1099511628211ULL;
        };
        for (Piece p : k.board) mix(p);
        for (uint8_t c : k.black_hand) mix(c);
        for (uint8_t c : k.white_hand) mix(c);
        mix(static_cast<uint8_t>(k.turn));
        h ^= h >> 33;
        h *= 0xff51afd7ed558ccdULL;
        h ^= h >> 33;
        return static_cast<size_t>(h);
    }
};

} // namespace kagero::proof
