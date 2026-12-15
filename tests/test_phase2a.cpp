// Phase 2 trial implementation (DS-01): unit tests for the proof-type layer
// (SatBound, checked arithmetic, strict SFEN, JSON, kagero.cert.v1 codec) and a
// few verifier boundary checks.  Test-only target: does not link the solver.
//
// Build: see Makefile target `phase2-test`.
#include "cert_json.hpp"
#include "checked_arith.hpp"
#include "json.hpp"
#include "sat_bound.hpp"
#include "shogi_position.hpp"
#include "verifier.hpp"

#include <cstdint>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

using namespace kagero::proof;

namespace {

int g_total = 0;
int g_fail = 0;

void report_fail(int line, const std::string& what) {
    ++g_fail;
    std::cout << "FAIL line " << line << ": " << what << "\n";
}

#define CHECK(cond)                                                       \
    do {                                                                  \
        ++g_total;                                                        \
        if (!(cond)) report_fail(__LINE__, #cond);                        \
    } while (0)

#define CHECK_MSG(cond, msg)                                              \
    do {                                                                  \
        ++g_total;                                                        \
        if (!(cond)) report_fail(__LINE__, std::string(#cond) + " [" + (msg) + "]"); \
    } while (0)

bool replace_once(std::string& s, const std::string& from, const std::string& to) {
    const std::size_t p = s.find(from);
    if (p == std::string::npos) return false;
    s.replace(p, from.size(), to);
    return true;
}

// ---------------------------------------------------------------------------
// SatBound
// ---------------------------------------------------------------------------
void test_sat_bound() {
    constexpr uint32_t kMax = std::numeric_limits<uint32_t>::max();
    CHECK(SatBound::kMaxFinite == kMax - 1u);
    CHECK(SatBound().is_infinite());
    CHECK(SatBound::Infinite().is_infinite());
    CHECK(!SatBound::Finite(0).is_infinite());
    CHECK(SatBound::Finite(7).finite_value() == 7u);

    // Ordering: Infinite is larger than every Finite.
    CHECK(SatBound::Infinite() >= SatBound::Finite(kMax - 1u));
    CHECK(SatBound::Infinite() >= SatBound::Infinite());
    CHECK(!(SatBound::Finite(kMax - 1u) >= SatBound::Infinite()));
    CHECK(SatBound::Finite(5) >= SatBound::Finite(5));
    CHECK(SatBound::Finite(6) >= SatBound::Finite(5));
    CHECK(!(SatBound::Finite(4) >= SatBound::Finite(5)));
    CHECK(SatBound::Finite(0) == SatBound::Finite(0));
    CHECK(SatBound::Infinite() == SatBound::Infinite());
    CHECK(!(SatBound::Finite(0) == SatBound::Infinite()));

    // sat_add1 boundaries.
    SatBound out = SatBound::Finite(123);
    CHECK(SatBound::sat_add1(SatBound::Finite(0), out));
    CHECK(out == SatBound::Finite(1));
    CHECK(SatBound::sat_add1(SatBound::Finite(1), out));
    CHECK(out == SatBound::Finite(2));
    CHECK(SatBound::sat_add1(SatBound::Finite(kMax - 2u), out));
    CHECK(out == SatBound::Finite(kMax - 1u));
    CHECK(SatBound::sat_add1(SatBound::Infinite(), out));
    CHECK(out.is_infinite());

    // Overflow at Finite(UINT32_MAX-1): must return false, never manufacture Infinite.
    SatBound sentinel = SatBound::Finite(42);
    CHECK(!SatBound::sat_add1(SatBound::Finite(SatBound::kMaxFinite), sentinel));
    CHECK(sentinel == SatBound::Finite(42)); // out untouched on failure

    // sat_min.
    CHECK(sat_min(SatBound::Finite(3), SatBound::Finite(5)) == SatBound::Finite(3));
    CHECK(sat_min(SatBound::Finite(5), SatBound::Finite(3)) == SatBound::Finite(3));
    CHECK(sat_min(SatBound::Infinite(), SatBound::Finite(9)) == SatBound::Finite(9));
    CHECK(sat_min(SatBound::Finite(9), SatBound::Infinite()) == SatBound::Finite(9));
    CHECK(sat_min(SatBound::Infinite(), SatBound::Infinite()).is_infinite());

    // sat_ge_offset: current implementation implements the stricter d+1 offset
    // (L* >= d+1).  This test pins the implemented choice; see the report's
    // "unresolved spec questions" section (RC1 says d, final audit says d+1).
    CHECK(SatBound::Infinite() >= SatBound::Finite(0));
    // Infinite always meets a finite threshold, even for d = UINT32_MAX.
    CHECK(sat_ge_offset(SatBound::Infinite(), 0));
    CHECK(sat_ge_offset(SatBound::Infinite(), kMax));
    // threshold = d + 1
    CHECK(!sat_ge_offset(SatBound::Finite(0), 0));
    CHECK(sat_ge_offset(SatBound::Finite(1), 0));
    CHECK(!sat_ge_offset(SatBound::Finite(1), 1));
    CHECK(sat_ge_offset(SatBound::Finite(2), 1));
    CHECK(!sat_ge_offset(SatBound::Finite(SatBound::kMaxFinite - 1u), SatBound::kMaxFinite - 1u));
    CHECK(sat_ge_offset(SatBound::Finite(SatBound::kMaxFinite), SatBound::kMaxFinite - 1u));
    // threshold = UINT32_MAX or 2^32 must not wrap around (uint32 d+1 would wrap to 0).
    CHECK(!sat_ge_offset(SatBound::Finite(SatBound::kMaxFinite), SatBound::kMaxFinite));
    CHECK(!sat_ge_offset(SatBound::Finite(0), kMax));
    CHECK(!sat_ge_offset(SatBound::Finite(SatBound::kMaxFinite), kMax));
}

// ---------------------------------------------------------------------------
// Checked arithmetic
// ---------------------------------------------------------------------------
void test_checked_arith() {
    constexpr uint32_t u32max = std::numeric_limits<uint32_t>::max();
    constexpr uint64_t u64max = std::numeric_limits<uint64_t>::max();

    CHECK(checked_add<uint32_t>(0, 0).ok && checked_add<uint32_t>(0, 0).value == 0);
    CHECK(checked_add<uint32_t>(u32max, 0).ok && checked_add<uint32_t>(u32max, 0).value == u32max);
    CHECK(checked_add<uint32_t>(0, u32max).ok);
    CHECK(checked_add<uint32_t>(u32max - 1u, 1).ok &&
          checked_add<uint32_t>(u32max - 1u, 1).value == u32max);
    CHECK(!checked_add<uint32_t>(u32max, 1).ok);
    CHECK(!checked_add<uint32_t>(1, u32max).ok);
    CHECK(!checked_add<uint32_t>(u32max, u32max).ok);
    // Failure result must not carry a wrapped value.
    CHECK(checked_add<uint32_t>(u32max, 1).value == 0);

    CHECK(checked_add<uint64_t>(u64max - 1u, 1).ok &&
          checked_add<uint64_t>(u64max - 1u, 1).value == u64max);
    CHECK(!checked_add<uint64_t>(u64max, 1).ok);

    CHECK(checked_mul<uint32_t>(0, u32max).ok && checked_mul<uint32_t>(0, u32max).value == 0);
    CHECK(checked_mul<uint32_t>(u32max, 0).ok);
    CHECK(checked_mul<uint32_t>(65535, 65535).ok &&
          checked_mul<uint32_t>(65535, 65535).value == 65535u * 65535u);
    CHECK(!checked_mul<uint32_t>(65536, 65536).ok);
    CHECK(!checked_mul<uint32_t>(2, u32max / 2 + 1u).ok);
    CHECK(checked_mul<uint32_t>(2, u32max / 2).ok);
    CHECK(checked_mul<uint32_t>(1, u32max).ok && checked_mul<uint32_t>(1, u32max).value == u32max);
    CHECK(!checked_mul<uint32_t>(u32max, u32max).ok);

    auto pu = [](const std::string& s) {
        return parse_u64_exact(s.data(), s.data() + s.size());
    };
    CHECK(pu("0").has_value() && *pu("0") == 0);
    CHECK(pu("123456789").has_value() && *pu("123456789") == 123456789u);
    CHECK(pu("18446744073709551615").has_value() && *pu("18446744073709551615") == u64max);
    CHECK(!pu("18446744073709551616").has_value());
    CHECK(!pu("99999999999999999999999999").has_value());
    CHECK(!pu("").has_value());
    CHECK(!pu("-1").has_value());
    CHECK(!pu("+1").has_value());
    CHECK(!pu("12a").has_value());
    CHECK(!pu(" 1").has_value());
    CHECK(!pu("1 ").has_value());
}

// ---------------------------------------------------------------------------
// JSON
// ---------------------------------------------------------------------------
bool value_equal(const json::Value& a, const json::Value& b) {
    if (a.type != b.type) return false;
    switch (a.type) {
        case json::Value::Type::Null: return true;
        case json::Value::Type::Bool: return a.boolean == b.boolean;
        case json::Value::Type::Number: return a.text == b.text;
        case json::Value::Type::String: return a.text == b.text;
        case json::Value::Type::Array:
            if (a.array.size() != b.array.size()) return false;
            for (std::size_t i = 0; i < a.array.size(); ++i)
                if (!value_equal(a.array[i], b.array[i])) return false;
            return true;
        case json::Value::Type::Object:
            if (a.object.size() != b.object.size()) return false;
            for (std::size_t i = 0; i < a.object.size(); ++i) {
                if (a.object[i].first != b.object[i].first) return false;
                if (!value_equal(a.object[i].second, b.object[i].second)) return false;
            }
            return true;
    }
    return false;
}

void test_json() {
    json::Value v;
    json::ParseError err;
    const std::string good =
        "{\"a\": [1, 2, {\"b\": null}], \"c\": true, \"d\": false, \"e\": \"x\\u3042\\ud83d\\ude00\\n\","
        " \"f\": -1.5e+3, \"g\": 0}";
    CHECK(json::parse(good, v, err));
    CHECK(v.is(json::Value::Type::Object));
    CHECK(v.find("a") != nullptr && v.find("a")->is(json::Value::Type::Array));
    CHECK(v.find("a")->array.size() == 3);
    uint64_t n = 99;
    CHECK(v.find("a")->array[0].as_u64(n) && n == 1);
    CHECK(v.find("a")->array[1].as_u64(n) && n == 2);
    CHECK(!v.find("a")->array[2].as_u64(n));
    CHECK(v.find("c")->boolean == true);
    CHECK(v.find("d")->boolean == false);
    CHECK(v.find("e")->text == "x\xE3\x81\x82\xF0\x9F\x98\x80\n");
    CHECK(!v.find("f")->as_u64(n));
    CHECK(v.find("g")->as_u64(n) && n == 0);
    CHECK(v.find("missing") == nullptr);

    // Write -> parse round trip preserves value.
    std::string written;
    json::write(v, written);
    json::Value v2;
    CHECK(json::parse(written, v2, err));
    CHECK(value_equal(v, v2));

    // Writer escapes control characters and round-trips them.
    {
        json::Value s;
        s.type = json::Value::Type::String;
        s.text = std::string("q\"b\\n\n\t") + std::string(1, '\x01') + "\xE3\x81\x82";
        std::string out;
        json::write(s, out);
        CHECK(out.find("\\\"") != std::string::npos);
        CHECK(out.find("\\\\") != std::string::npos);
        CHECK(out.find("\\n") != std::string::npos);
        CHECK(out.find("\\t") != std::string::npos);
        CHECK(out.find("\\u0001") != std::string::npos);
        json::Value back;
        CHECK(json::parse(out, back, err));
        CHECK(back.text == s.text);
    }

    // Rejections.
    json::Value bad;
    CHECK(!json::parse("", bad, err));
    CHECK(!json::parse("   ", bad, err));
    CHECK(!json::parse("{} trailing", bad, err));
    CHECK(!json::parse("{\"a\":1} {}", bad, err));
    CHECK(!json::parse("{\"a\":1,\"a\":2}", bad, err));   // duplicate key
    CHECK(!json::parse("{\"a\":01}", bad, err));           // leading zero
    CHECK(!json::parse("{\"a\":+1}", bad, err));
    CHECK(!json::parse("{\"a\":.5}", bad, err));
    CHECK(!json::parse("{\"a\":1.}", bad, err));
    CHECK(!json::parse("{\"a\":1e}", bad, err));
    CHECK(!json::parse("{\"a\":\"unterminated}", bad, err));
    CHECK(!json::parse("{\"a\":\"bad\nctrl\"}", bad, err));
    CHECK(!json::parse("{\"a\":\"\\q\"}", bad, err));
    CHECK(!json::parse("{\"a\":\"\\ud800\"}", bad, err));         // lone high surrogate
    CHECK(!json::parse("{\"a\":\"\\udc00\"}", bad, err));         // lone low surrogate
    CHECK(!json::parse("{\"a\":\"\\ud800\\u0041\"}", bad, err));  // bad low surrogate
    CHECK(!json::parse("{\"a\":tru}", bad, err));
    CHECK(!json::parse("{\"a\":nullx}", bad, err));
    CHECK(!json::parse("[1,2,]", bad, err));
    CHECK(!json::parse("{\"a\":1,}", bad, err));
    CHECK(!json::parse("{\"a\" 1}", bad, err));
    CHECK(!json::parse("nul", bad, err));

    // Nesting depth limit (128): 100 ok, 200 rejected.
    {
        std::string deep_ok;
        for (int i = 0; i < 100; ++i) deep_ok += "[";
        for (int i = 0; i < 100; ++i) deep_ok += "]";
        CHECK(json::parse(deep_ok, bad, err));
        std::string deep_bad;
        for (int i = 0; i < 200; ++i) deep_bad += "[";
        for (int i = 0; i < 200; ++i) deep_bad += "]";
        CHECK(!json::parse(deep_bad, bad, err));
    }

    // as_u64 exactness.
    {
        json::Value num;
        num.type = json::Value::Type::Number;
        uint64_t out = 0;
        num.text = "18446744073709551615";
        CHECK(num.as_u64(out) && out == std::numeric_limits<uint64_t>::max());
        num.text = "18446744073709551616";
        CHECK(!num.as_u64(out));
        num.text = "1e3";
        CHECK(!num.as_u64(out));
        num.text = "-0";
        CHECK(!num.as_u64(out));
        num.text = "1.0";
        CHECK(!num.as_u64(out));
    }
}

// ---------------------------------------------------------------------------
// Strict SFEN / position primitives
// ---------------------------------------------------------------------------
void test_sfen() {
    std::string err;
    Position p;

    // Valid base position; square mapping: file 9..1 = left..right in SFEN.
    CHECK_MSG(parse_sfen_strict("7kl/9/7P1/9/9/9/9/9/9 b G 1", p, err), err);
    CHECK(p.side == BLACK);
    CHECK(p.board[make_square(2, 1)] == make_piece(WHITE, KING));   // 2a
    CHECK(p.board[make_square(1, 1)] == make_piece(WHITE, LANCE));  // 1a
    CHECK(p.board[make_square(2, 3)] == make_piece(BLACK, PAWN));   // 2c
    CHECK(p.hand[BLACK][GOLD] == 1);
    CHECK(p.hand[WHITE][GOLD] == 0); // before remaining completion

    // `remaining` completion for defender WHITE.
    Position full = p;
    CHECK_MSG(apply_remaining_hand(full, WHITE, err), err);
    CHECK(full.hand[WHITE][PAWN] == 17);   // 18 - 1 on board - 0 attacker hand
    CHECK(full.hand[WHITE][LANCE] == 3);   // 4 - 1 on board
    CHECK(full.hand[WHITE][KNIGHT] == 4);
    CHECK(full.hand[WHITE][SILVER] == 4);
    CHECK(full.hand[WHITE][GOLD] == 3);    // 4 - 1 attacker hand
    CHECK(full.hand[WHITE][BISHOP] == 2);
    CHECK(full.hand[WHITE][ROOK] == 2);
    CHECK(full.hand[BLACK][GOLD] == 1);    // attacker hand unchanged
    // Idempotent.
    Position full2 = full;
    CHECK(apply_remaining_hand(full2, WHITE, err));
    CHECK(full2.hand[WHITE] == full.hand[WHITE]);
    // Remaining completion fails if explicit defender hand would exceed total
    // (unreachable from parse_sfen_strict, which already enforces totals; tested
    // on a directly constructed Position).
    {
        Position over;
        over.board[make_square(5, 3)] = make_piece(BLACK, PAWN);
        over.hand[BLACK][PAWN] = 1;
        over.hand[WHITE][PAWN] = 17; // 1 + 1 + 17 = 19 > 18
        CHECK(!apply_remaining_hand(over, WHITE, err));
    }

    // Dual king SFEN parses (king_mode validation is a header-level concern).
    CHECK_MSG(parse_sfen_strict("4k4/9/4K4/9/9/9/9/9/9 b - 1", p, err), err);
    CHECK(count_kings(p, BLACK) == 1 && count_kings(p, WHITE) == 1);

    // Promoted pieces parse; promoted pawn on the last rank is legal (not dead).
    CHECK_MSG(parse_sfen_strict("4k4/9/4+P4/9/9/9/9/9/9 b - 1", p, err), err);
    CHECK(piece_type(p.board[make_square(5, 3)]) == PRO_PAWN);
    CHECK_MSG(parse_sfen_strict("k3+P4/9/9/9/9/9/9/9/9 b - 1", p, err), err);
    CHECK(piece_type(p.board[make_square(5, 1)]) == PRO_PAWN);
    CHECK_MSG(parse_sfen_strict("4k4/9/9/9/9/9/+L8/+B8/+R8 b - 1", p, err), err);
    CHECK(piece_type(p.board[make_square(9, 8)]) == HORSE);
    CHECK(piece_type(p.board[make_square(9, 9)]) == DRAGON);
    CHECK(piece_type(p.board[make_square(9, 7)]) == PRO_LANCE);

    // 3-token SFEN (no move count) accepted, matching Phase 1 parse_sfen.
    CHECK_MSG(parse_sfen_strict("7kl/9/7P1/9/9/9/9/9/9 b G", p, err), err);
    // 4-token move count accepted.
    CHECK_MSG(parse_sfen_strict("7kl/9/7P1/9/9/9/9/9/9 b G 42", p, err), err);

    // Invalid: token count.
    CHECK(!parse_sfen_strict("7kl/9/7P1/9/9/9/9/9/9 b", p, err));
    CHECK(!parse_sfen_strict("7kl/9/7P1/9/9/9/9/9/9 b G 1 extra", p, err));
    CHECK(!parse_sfen_strict("", p, err));
    // Invalid move count.
    CHECK(!parse_sfen_strict("7kl/9/7P1/9/9/9/9/9/9 b G 0", p, err));
    CHECK(!parse_sfen_strict("7kl/9/7P1/9/9/9/9/9/9 b G -1", p, err));
    CHECK(!parse_sfen_strict("7kl/9/7P1/9/9/9/9/9/9 b G 1x", p, err));
    CHECK(!parse_sfen_strict("7kl/9/7P1/9/9/9/9/9/9 b G 99999999999999999999999", p, err));
    // Invalid side.
    CHECK(!parse_sfen_strict("7kl/9/7P1/9/9/9/9/9/9 x G 1", p, err));
    CHECK(!parse_sfen_strict("7kl/9/7P1/9/9/9/9/9/9 bb G 1", p, err));
    // Documented leniency: uppercase side token is accepted (consistent with Phase 1).
    {
        Position up;
        std::string e2;
        const bool accepted = parse_sfen_strict("7kl/9/7P1/9/9/9/9/9/9 B G 1", up, e2);
        CHECK_MSG(accepted, "known leniency: uppercase side token accepted");
        CHECK(up.side == BLACK);
    }

    // Invalid board shapes.
    CHECK(!parse_sfen_strict("7kl/9/7P1/9/9/9/9/9/9/9 b G 1", p, err));  // 10 ranks
    CHECK(!parse_sfen_strict("7kl/9/7P1/9/9/9/9/9 b G 1", p, err));      // 8 ranks
    CHECK(!parse_sfen_strict("8kl/9/7P1/9/9/9/9/9/9 b G 1", p, err));    // rank width 10
    CHECK(!parse_sfen_strict("6kl/9/7P1/9/9/9/9/9/9 b G 1", p, err));    // rank width 8
    CHECK(!parse_sfen_strict("7k2l/9/7P1/9/9/9/9/9/9 b G 1", p, err));   // width 10
    CHECK(!parse_sfen_strict("44kl/9/7P1/9/9/9/9/9/9 b G 1", p, err));   // consecutive digits
    CHECK(!parse_sfen_strict("7k+/9/7P1/9/9/9/9/9/9 b G 1", p, err));    // dangling +
    CHECK(!parse_sfen_strict("7++k/9/7P1/9/9/9/9/9/9 b G 1", p, err));   // double +
    CHECK(!parse_sfen_strict("7kX/9/7P1/9/9/9/9/9/9 b G 1", p, err));    // unknown piece
    CHECK(!parse_sfen_strict("7+G/9/7P1/9/9/9/9/9/9 b G 1", p, err));    // gold cannot promote
    CHECK(!parse_sfen_strict("7+K/9/7P1/9/9/9/9/9/9 b G 1", p, err));    // king cannot promote
    CHECK(!parse_sfen_strict("7k?/9/7P1/9/9/9/9/9/9 b G 1", p, err));    // punctuation

    // Kings: single/dual counts.
    CHECK(!parse_sfen_strict("9/9/9/9/9/9/9/9/9 b - 1", p, err));           // zero kings
    CHECK(!parse_sfen_strict("4k4/9/4K4/9/9/9/9/9/4K4 b - 1", p, err));     // two black kings
    CHECK(!parse_sfen_strict("4k4/9/4k4/9/9/9/9/9/9 b - 1", p, err));       // two white kings
    CHECK(!parse_sfen_strict("4k4/9/4K4/9/9/9/9/9/4k4 b - 1", p, err));     // two of each

    // Non-mover king already in check is rejected at SFEN level.
    CHECK(!parse_sfen_strict("4k4/4P4/9/9/9/9/9/9/9 b - 1", p, err));  // white king 5a checked by pawn 5b
    CHECK(!parse_sfen_strict("4k4/4K4/9/9/9/9/9/9/9 w - 1", p, err));  // adjacent kings, white to move
    // Mover king in check is fine (own turn).
    CHECK_MSG(parse_sfen_strict("4k4/4P4/9/9/9/9/9/9/9 w - 1", p, err), err);

    // Initial nifu on board (per colour).
    CHECK(!parse_sfen_strict("4k4/4P4/4P4/9/9/9/9/9/9 b - 1", p, err)); // two black pawns on file 5
    CHECK_MSG(parse_sfen_strict("4k4/9/4p4/4P4/9/9/9/9/9 b - 1", p, err), err); // same file, different colours
    // Dead-end pieces on board (square rank == SFEN rank token; rank 1 is the first token).
    CHECK(!parse_sfen_strict("k3P4/9/9/9/9/9/9/9/9 b - 1", p, err));   // black pawn rank 1
    CHECK(!parse_sfen_strict("k3L4/9/9/9/9/9/9/9/9 b - 1", p, err));   // black lance rank 1
    CHECK(!parse_sfen_strict("k3N4/9/9/9/9/9/9/9/9 b - 1", p, err));   // black knight rank 1
    CHECK(!parse_sfen_strict("4k4/4N4/9/9/9/9/9/9/9 b - 1", p, err));  // black knight rank 2
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/4n4/9 b - 1", p, err));  // white knight rank 8
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/4n4 b - 1", p, err));  // white knight rank 9
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/4p4 b - 1", p, err));  // white pawn rank 9
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/4l4 b - 1", p, err));  // white lance rank 9
    CHECK_MSG(parse_sfen_strict("4k4/9/4N4/9/9/9/9/9/9 b - 1", p, err), err);  // black knight rank 3 ok
    CHECK_MSG(parse_sfen_strict("4k4/9/9/9/9/9/9/4N4/9 b - 1", p, err), err);  // black knight rank 8 ok
    CHECK_MSG(parse_sfen_strict("4k4/9/9/9/9/9/9/9/4+p4 b - 1", p, err), err); // promoted pawn not dead
    CHECK_MSG(parse_sfen_strict("9/9/9/9/9/9/9/4N4/4k4 b - 1", p, err), err);  // black knight rank 8 ok
    CHECK(!parse_sfen_strict("9/9/9/9/9/9/9/4n4/4k4 b - 1", p, err));          // white knight rank 8 dead
    CHECK_MSG(parse_sfen_strict("4k4/9/9/9/9/9/9/4P4/9 b - 1", p, err), err);  // black pawn rank 8 ok

    // Hand syntax and totals.
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b 1P 1", p, err));   // 1P form rejected
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b 0P 1", p, err));   // leading zero
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b P0 1", p, err));   // leading zero
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b PP 1", p, err));   // duplicate piece in hand
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b K 1", p, err));    // king in hand
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b 19P 1", p, err));  // count > 18
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b P2 1", p, err));   // dangling digits
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b 3R 1", p, err));   // rooks > 2 total
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b 5B 1", p, err));   // bishops > 2
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b 5G 1", p, err));   // golds > 4
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b 5S 1", p, err));   // silvers > 4
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b 5N 1", p, err));   // knights > 4
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b 5L 1", p, err));   // lances > 4
    // Board + hand total > 18 pawns (board 1 + hand 18).
    CHECK(!parse_sfen_strict("4k4/4P4/9/9/9/9/9/9/9 b 18P 1", p, err));
    // Exactly 18 pawns (9 black one per file + 9 white? build 9 black pawns on rank 5 files 1..9, 9 white in hand).
    CHECK_MSG(parse_sfen_strict("4k4/9/4P4/9/9/9/9/9/9 b 17P 1", p, err), err); // 1 board + 17 hand = 18
    CHECK_MSG(parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b 2P 1", p, err), err);    // explicit count 2
    CHECK_MSG(parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b 18P 1", p, err), err);
    CHECK_MSG(parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b 2R2B4G4S4N4L18P 1", p, err), err);
    // Mixed case: black and white share the total.
    CHECK(!parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b 2R1r 1", p, err)); // 3 rooks total
    CHECK_MSG(parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b 2R1r 1", p, err) == false, "3 rooks");

    // Dropping the defender's remaining pieces cannot exceed totals (s defensive hand explicit).
    {
        Position q;
        CHECK_MSG(parse_sfen_strict("4k4/9/4P4/9/9/9/9/9/9 b 18P 1", q, err) == false,
                  "board+hand pawns 19");
    }
}

// ---------------------------------------------------------------------------
// Legal move generation primitives (nifu / dead square / uchifuzume)
// ---------------------------------------------------------------------------
bool has_move(const std::vector<std::string>& v, const std::string& m) {
    for (const auto& x : v)
        if (x == m) return true;
    return false;
}

void test_movegen() {
    std::string err;
    Position p;

    // BASE-01 root: G*2b is a legal check (and mate).
    CHECK_MSG(parse_sfen_strict("7kl/9/7P1/9/9/9/9/9/9 b G 1", p, err), err);
    const auto checks = legal_tsume_checks(p);
    CHECK(has_move(checks, "G*2b"));
    // After G*2b, defender has no legal evasion.
    {
        Position nxt;
        CHECK(apply_usi_move(p, "G*2b", nxt));
        CHECK(in_check(nxt, WHITE));
        CHECK(legal_tsume_evasions(nxt).empty());
        CHECK(!in_check(nxt, BLACK));
    }

    // Nifu: pawn already on file 5 (5c) forbids P*5b / any P drop on file 5.
    CHECK_MSG(parse_sfen_strict("4k4/9/4P4/9/9/9/9/9/9 b P 1", p, err), err);
    {
        const auto moves = legal_general_moves(p);
        for (const auto& m : moves) {
            if (m.size() >= 4 && m[0] == 'P' && m[1] == '*') {
                CHECK_MSG(m[2] != '5', "nifu drop generated: " + m);
            }
        }
        CHECK(has_move(moves, "P*4b"));
        CHECK(!has_move(moves, "P*5b"));
    }

    // Dead squares for drops (black): L*1a, N*1a, N*1b, N*2a, N*2b impossible; N*3c allowed.
    CHECK_MSG(parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b LN 1", p, err), err);
    {
        const auto moves = legal_general_moves(p);
        CHECK(!has_move(moves, "L*1a"));
        CHECK(!has_move(moves, "L*5a"));
        CHECK(!has_move(moves, "L*9a"));
        CHECK(!has_move(moves, "N*1a"));
        CHECK(!has_move(moves, "N*1b"));
        CHECK(!has_move(moves, "N*9a"));
        CHECK(!has_move(moves, "N*9b"));
        CHECK(has_move(moves, "L*1b"));
        CHECK(has_move(moves, "N*1c"));
        CHECK(has_move(moves, "L*9i"));
        CHECK(has_move(moves, "N*9g"));
    }
    // Dead squares for drops (white): L*9i, N*9i, N*9h... impossible; N*1g allowed.
    CHECK_MSG(parse_sfen_strict("4K4/9/9/9/9/9/9/9/9 w ln 1", p, err), err);
    {
        const auto moves = legal_general_moves(p);
        CHECK(!has_move(moves, "L*9i"));
        CHECK(!has_move(moves, "N*9i"));
        CHECK(!has_move(moves, "N*9h"));
        CHECK(!has_move(moves, "N*1i"));
        CHECK(has_move(moves, "L*9h"));
        CHECK(has_move(moves, "N*1g"));
        CHECK(has_move(moves, "L*1a"));
    }

    // Uchifuzume: P*1b mates but is an illegal pawn-drop mate, so it must not be
    // generated.  With a gold in hand the analogous G*1b mate IS generated.
    // Layout: white king 1a, white lance 2a, black gold 2c, hand P / G.
    {
        Position pp;
        CHECK_MSG(parse_sfen_strict("7lk/9/7G1/9/9/9/9/9/9 b P 1", pp, err), err);
        const auto chk = legal_tsume_checks(pp);
        CHECK_MSG(!has_move(chk, "P*1b"), "uchifuzume P*1b must be excluded");
        CHECK(!has_move(legal_general_moves(pp), "P*1b"));
        // Non-pawn drop mate with the same geometry is legal.
        Position pg;
        CHECK_MSG(parse_sfen_strict("7lk/9/7G1/9/9/9/9/9/9 b G 1", pg, err), err);
        CHECK(has_move(legal_tsume_checks(pg), "G*1b"));
        // Same pawn drop is legal when the defender can capture the pawn.
        Position pfree;
        CHECK_MSG(parse_sfen_strict("7lk/9/9/9/9/9/9/9/9 b P 1", pfree, err), err);
        CHECK(has_move(legal_tsume_checks(pfree), "P*1b"));
    }

    // Evasions: not in check -> empty; in check -> legal moves that leave check.
    CHECK_MSG(parse_sfen_strict("4k4/4P4/9/9/9/9/9/9/9 w - 1", p, err), err);
    {
        const auto ev = legal_tsume_evasions(p);
        CHECK(has_move(ev, "5a5b"));
        CHECK(has_move(ev, "5a4a"));
        CHECK(!has_move(ev, "5a5a"));
    }
    CHECK_MSG(parse_sfen_strict("4k4/9/9/9/9/9/9/9/9 b - 1", p, err), err);
    CHECK(legal_tsume_evasions(p).empty());

    // apply_usi_move rejects malformed USI strings.
    {
        Position nxt;
        CHECK(!apply_usi_move(p, "", nxt));
        CHECK(!apply_usi_move(p, "5", nxt));
        CHECK(!apply_usi_move(p, "0a0a", nxt));
        CHECK(!apply_usi_move(p, "5j5e", nxt));
        CHECK(!apply_usi_move(p, "P*5j", nxt));
        CHECK(!apply_usi_move(p, "P*5e", nxt)); // no pawn in hand
        CHECK(!apply_usi_move(p, "5a5b+", nxt)); // king cannot promote / wrong side to move
        CHECK(!apply_usi_move(p, "5e5d=", nxt));
    }
}

// ---------------------------------------------------------------------------
// kagero.cert.v1 JSON codec / strict header parsing
// ---------------------------------------------------------------------------
std::string base_mate_json() {
    return R"JSON({
  "format_version": "kagero.cert.v1",
  "certificate_kind": "mate",
  "ruleset": {
    "king_mode": "single_king",
    "defender_hand_mode": "remaining",
    "history_contract": "contract_b",
    "mudaai_mode": "none_base_model",
    "uchifuzume": "forbidden"
  },
  "initial_sfen": "7kl/9/7P1/9/9/9/9/9/9 b G 1",
  "initial_history_moves": [],
  "attacker": "black",
  "bound_plies": null,
  "claim": "forced_mate",
  "dag": {
    "root": 0,
    "nodes": [
      {
        "id": 0,
        "kind": "attack_or",
        "path_dependent": false,
        "edges": [ { "move": "G*2b", "child": 1 } ]
      },
      {
        "id": 1,
        "kind": "mated",
        "path_dependent": false,
        "edges": []
      }
    ]
  },
  "claim_scope": "positional_and_history"
})JSON";
}

CertificateParseResult parse_text(const std::string& s) { return parse_certificate_json(s); }

void expect_parse_error(const std::string& text, VerificationStatus st, VerificationFailureKind fk,
                        int line) {
    ++g_total;
    const CertificateParseResult r = parse_text(text);
    if (r.certificate.has_value()) {
        report_fail(line, "expected parse error, got a certificate");
        return;
    }
    if (r.error.status != st || r.error.failure_kind != fk) {
        report_fail(line, std::string("expected ") + status_name(st) + "/" +
                             failure_kind_name(fk) + ", got " + status_name(r.error.status) +
                             "/" + failure_kind_name(r.error.failure_kind) + " detail=" +
                             r.error.detail);
    }
}

#define EXPECT_PARSE_ERROR(text, st, fk) expect_parse_error((text), (st), (fk), __LINE__)

void test_cert_json_header() {
    std::string base = base_mate_json();
    // Sanity: base parses and verifies.
    {
        const auto r = parse_text(base);
        CHECK_MSG(r.certificate.has_value(), r.error.detail);
        if (r.certificate) {
            const VerificationResult v = verify_certificate(*r.certificate, VerifyBudget{});
            CHECK(v.status == VerificationStatus::VALID);
            CHECK(v.derived_plies == 1);
        }
    }

    // Round-trip (serialize -> parse -> equal; serialize stable).
    {
        const auto r = parse_text(base);
        CHECK(r.certificate.has_value());
        if (r.certificate) {
            const std::string s1 = serialize_certificate_json(*r.certificate);
            const auto r2 = parse_text(s1);
            CHECK_MSG(r2.certificate.has_value(), r2.error.detail);
            if (r2.certificate) {
                CHECK(certificate_equal(*r.certificate, *r2.certificate));
                CHECK(serialize_certificate_json(*r2.certificate) == s1);
            }
        }
    }

    // Missing defender_hand_mode (as in the GMN-04 dataset) defaults to remaining.
    {
        std::string s = base;
        CHECK(replace_once(s, "    \"defender_hand_mode\": \"remaining\",\n", ""));
        CHECK(parse_text(s).certificate.has_value());
    }

    // JSON syntax error -> INVALID MALFORMED_HEADER_OR_SFEN.
    EXPECT_PARSE_ERROR("{not json", VerificationStatus::INVALID,
                       VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    EXPECT_PARSE_ERROR("[]", VerificationStatus::INVALID,
                       VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    {
        std::string s = base;
        CHECK(replace_once(s, "\"root\": 0,", "\"root\": 0, \"root\": 0,"));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }

    // Unknown fields are forbidden at every level -> INVALID MALFORMED_HEADER_OR_SFEN.
    {
        std::string s = base;
        CHECK(replace_once(s, "\"format_version\": \"kagero.cert.v1\",",
                           "\"format_version\": \"kagero.cert.v1\",\n  \"profile\": \"core_v1\","));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"mudaai_mode\": \"none_base_model\",",
                           "\"mudaai_mode\": \"none_base_model\",\n    \"extra\": 1,"));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"root\": 0,", "\"root\": 0,\n    \"extra\": 1,"));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"kind\": \"attack_or\",", "\"kind\": \"attack_or\",\n        \"extra\": 1,"));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"move\": \"G*2b\",", "\"move\": \"G*2b\", \"comment\": \"x\","));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }

    // Unknown format version -> UNKNOWN UNSUPPORTED_FORMAT_VERSION.
    {
        std::string s = base;
        CHECK(replace_once(s, "\"format_version\": \"kagero.cert.v1\"",
                           "\"format_version\": \"kagero.cert.v2\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::UNKNOWN,
                           VerificationFailureKind::UNSUPPORTED_FORMAT_VERSION);
    }
    // Evaluation order: unknown version is reported even if an unknown field is also present.
    {
        std::string s = base;
        CHECK(replace_once(s, "\"format_version\": \"kagero.cert.v1\"",
                           "\"format_version\": \"kagero.cert.v2\", \"profile\": \"x\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::UNKNOWN,
                           VerificationFailureKind::UNSUPPORTED_FORMAT_VERSION);
    }
    // Missing / non-string format_version -> INVALID MALFORMED (header syntax).
    {
        std::string s = base;
        CHECK(replace_once(s, "\"format_version\": \"kagero.cert.v1\",", ""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"format_version\": \"kagero.cert.v1\"", "\"format_version\": 1"));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }

    // Unknown / unsupported profile values -> UNKNOWN UNSUPPORTED_PROFILE.
    {
        std::string s = base;
        CHECK(replace_once(s, "\"king_mode\": \"single_king\"", "\"king_mode\": \"triple_king\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::UNKNOWN,
                           VerificationFailureKind::UNSUPPORTED_PROFILE);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"defender_hand_mode\": \"remaining\"",
                           "\"defender_hand_mode\": \"explicit\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::UNKNOWN,
                           VerificationFailureKind::UNSUPPORTED_PROFILE);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"defender_hand_mode\": \"remaining\"",
                           "\"defender_hand_mode\": \"weird\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::UNKNOWN,
                           VerificationFailureKind::UNSUPPORTED_PROFILE);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"history_contract\": \"contract_b\"",
                           "\"history_contract\": \"contract_c\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::UNKNOWN,
                           VerificationFailureKind::UNSUPPORTED_PROFILE);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"mudaai_mode\": \"none_base_model\"", "\"mudaai_mode\": \"standard\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::UNKNOWN,
                           VerificationFailureKind::UNSUPPORTED_PROFILE);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"uchifuzume\": \"forbidden\"", "\"uchifuzume\": \"allowed\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::UNKNOWN,
                           VerificationFailureKind::UNSUPPORTED_PROFILE);
    }
    // Missing ruleset -> INVALID (missing required field, not an unsupported profile).
    {
        std::string s = base;
        const std::size_t a = s.find("\"ruleset\": {");
        const std::size_t b = s.find("},", a);
        CHECK(a != std::string::npos && b != std::string::npos);
        s.replace(a, b + 2 - a, "");
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    // contract_a is an accepted ruleset value for kagero.cert.v1.
    {
        std::string s = base;
        CHECK(replace_once(s, "\"history_contract\": \"contract_b\"",
                           "\"history_contract\": \"contract_a\""));
        CHECK(parse_text(s).certificate.has_value());
    }

    // Unknown proof rule kind -> UNKNOWN UNSUPPORTED_PROOF_RULE (after header validation).
    {
        std::string s = base;
        CHECK(replace_once(s, "\"kind\": \"attack_or\"", "\"kind\": \"quantum_or\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::UNKNOWN,
                           VerificationFailureKind::UNSUPPORTED_PROOF_RULE);
    }
    // Unknown kind in a node that also fails header checks: header (3) precedes DAG (4).
    {
        std::string s = base;
        CHECK(replace_once(s, "\"kind\": \"mated\"", "\"kind\": \"quantum_mated\""));
        CHECK(replace_once(s, "\"initial_sfen\": \"7kl/9/7P1/9/9/9/9/9/9 b G 1\"",
                           "\"initial_sfen\": \"garbage\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }

    // certificate_kind / claim pairing.
    {
        std::string s = base;
        CHECK(replace_once(s, "\"claim\": \"forced_mate\"", "\"claim\": \"unbounded_no_mate\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"certificate_kind\": \"mate\"", "\"certificate_kind\": \"win\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"certificate_kind\": \"mate\"", "\"certificate_kind\": \"value_upper_bound\""));
        CHECK(replace_once(s, "\"claim\": \"forced_mate\"", "\"claim\": \"mate_upper_bound\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN); // bound_plies null
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"bound_plies\": null", "\"bound_plies\": 1"));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN); // mate must be null
    }

    // claim_scope consistency.
    {
        std::string s = base;
        CHECK(replace_once(s, "\"claim_scope\": \"positional_and_history\"",
                           "\"claim_scope\": \"conditional_on_initial_history\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"claim_scope\": \"positional_and_history\"", "\"claim_scope\": \"other\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, ",\n  \"claim_scope\": \"positional_and_history\"", ""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }

    // Header/SFEN syntax (3): invalid SFEN, king invariants, attacker mismatch.
    {
        std::string s = base;
        CHECK(replace_once(s, "\"initial_sfen\": \"7kl/9/7P1/9/9/9/9/9/9 b G 1\"",
                           "\"initial_sfen\": \"4k4/4P4/9/9/9/9/9/9/9 b - 1\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "7kl/9/7P1/9/9/9/9/9/9 b G 1", "4k4/9/4K4/9/9/9/9/9/9 b - 1"));
        // dual count violates single_king invariant (attacker king present).
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"attacker\": \"black\"", "\"attacker\": \"white\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"attacker\": \"black\"", "\"attacker\": \"red\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    // Piece totals exceed the 40-piece budget (extra hand pawns on defender).
    {
        std::string s = base;
        CHECK(replace_once(s, "7kl/9/7P1/9/9/9/9/9/9 b G 1", "7kl/9/7P1/9/9/9/9/9/9 b G 17p 1"));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    // dual_king profile requires both kings; the base single-king SFEN fails header check.
    {
        std::string s = base;
        CHECK(replace_once(s, "\"king_mode\": \"single_king\"", "\"king_mode\": \"dual_king\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }

    // Initial history validation.
    {
        // Legal 2-ply prefix: P*5e, 5a5b (root side black, attacker black).
        std::string s = base;
        CHECK(replace_once(s, "\"initial_sfen\": \"7kl/9/7P1/9/9/9/9/9/9 b G 1\"",
                           "\"initial_sfen\": \"4k4/9/9/9/9/9/9/9/9 b P 1\""));
        CHECK(replace_once(s, "\"initial_history_moves\": []",
                           "\"initial_history_moves\": [\"P*5e\", \"5a5b\"]"));
        CHECK(replace_once(s, "\"claim_scope\": \"positional_and_history\"",
                           "\"claim_scope\": \"conditional_on_initial_history\""));
        // The DAG itself is no longer valid for the new root (G*2b is unapplicable),
        // but parse only checks header/history, so it must parse successfully.
        const auto r = parse_text(s);
        CHECK_MSG(r.certificate.has_value(), r.error.detail);

        // Non-empty history with positional_and_history -> INVALID MALFORMED.
        {
            std::string t = s;
            CHECK(replace_once(t, "\"claim_scope\": \"conditional_on_initial_history\"",
                               "\"claim_scope\": \"positional_and_history\""));
            EXPECT_PARSE_ERROR(t, VerificationStatus::INVALID,
                               VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
        }
        // Illegal history move -> INVALID MALFORMED.
        {
            std::string t = s;
            CHECK(replace_once(t, "\"P*5e\", \"5a5b\"", "\"P*5e\", \"5a5c\""));
            EXPECT_PARSE_ERROR(t, VerificationStatus::INVALID,
                               VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
        }
        // History that leaves the root with the defender in check -> INVALID MALFORMED
        // (root: defender already in check; here black's last move P*5b? pawn cannot reach 5b from 5e.)
        // no_mate with non-empty history -> INVALID MALFORMED.
        {
            std::string t = s;
            CHECK(replace_once(t, "\"certificate_kind\": \"mate\"", "\"certificate_kind\": \"no_mate\""));
            CHECK(replace_once(t, "\"claim\": \"forced_mate\"", "\"claim\": \"unbounded_no_mate\""));
            EXPECT_PARSE_ERROR(t, VerificationStatus::INVALID,
                               VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
        }
        // Repetition inside the prefix (starter returns to start): use a king shuffle.
    }
    {
        // Prefix repetition under contract_b: 4-ply cycle returning to Q0.
        // single_king: defender (white) king 5a, attacker (black) gold 4i.
        // 4i4h is a legal gold move; 5a5b / 4h4i / 5b5a complete the cycle.
        // Q0=(K5a,G4i,b) Q1=(K5a,G4h,w) Q2=(K5b,G4h,b)
        // Q3=(K5b,G4i,w) Q4=(K5a,G4i,b)=Q0.
        std::string s = base;
        CHECK(replace_once(s, "\"initial_sfen\": \"7kl/9/7P1/9/9/9/9/9/9 b G 1\"",
                           "\"initial_sfen\": \"4k4/9/9/9/9/9/9/9/5G3 b - 1\""));
        CHECK(replace_once(s, "\"initial_history_moves\": []",
                           "\"initial_history_moves\": [\"4i4h\", \"5a5b\", \"4h4i\", \"5b5a\"]"));
        CHECK(replace_once(s, "\"claim_scope\": \"positional_and_history\"",
                           "\"claim_scope\": \"conditional_on_initial_history\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::HISTORY_REVISIT);
        // Under contract_a the index-0 prefix position is excluded from the
        // repetition record, so Q4==Q0 does not repeat and parse succeeds.
        {
            std::string t = s;
            CHECK(replace_once(t, "\"history_contract\": \"contract_b\"",
                               "\"history_contract\": \"contract_a\""));
            const auto r = parse_text(t);
            CHECK_MSG(r.certificate.has_value(), r.error.detail);
        }
    }

    // DAG payload syntax / ranges.
    {
        std::string s = base;
        CHECK(replace_once(s, "\"id\": 1,", "\"id\": 2,"));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::NODE_ID_OUT_OF_RANGE);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"root\": 0,", "\"root\": 5,"));
        const auto r = parse_text(s);
        CHECK(r.certificate.has_value());
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"path_dependent\": false,", "\"path_dependent\": \"no\","));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"path_dependent\": false,", ""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"edges\": []", "\"edges\": \"none\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"move\": \"G*2b\", \"child\": 1", "\"move\": 5, \"child\": 1"));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"move\": \"G*2b\", \"child\": 1", "\"move\": \"G*2b\", \"child\": 99999999999999"));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"move\": \"G*2b\", \"child\": 1", "\"move\": \"G*2b\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    // Empty nodes array at parse level -> INVALID MALFORMED (schema).
    {
        std::string s = base;
        const std::size_t a = s.find("\"nodes\": [");
        CHECK(a != std::string::npos);
        std::size_t i = s.find('[', a);
        int depth = 0;
        for (; i < s.size(); ++i) {
            if (s[i] == '[') ++depth;
            else if (s[i] == ']') {
                if (--depth == 0) break;
            }
        }
        CHECK(i < s.size());
        if (i < s.size()) {
            s.replace(a, i + 1 - a, "\"nodes\": []");
            EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                               VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
        }
    }
}

void test_bound_plies_header() {
    const std::string base = base_mate_json();

    auto to_upper = [&](uint32_t u) {
        std::string s = base;
        CHECK(replace_once(s, "\"certificate_kind\": \"mate\"", "\"certificate_kind\": \"value_upper_bound\""));
        CHECK(replace_once(s, "\"claim\": \"forced_mate\"", "\"claim\": \"mate_upper_bound\""));
        CHECK(replace_once(s, "\"bound_plies\": null", "\"bound_plies\": " + std::to_string(u)));
        return s;
    };
    // Upper bound: odd 1..UINT32_MAX-2 only.
    CHECK(parse_text(to_upper(1)).certificate.has_value());
    CHECK(parse_text(to_upper(3)).certificate.has_value());
    CHECK(parse_text(to_upper(4294967293u)).certificate.has_value()); // UINT32_MAX-2
    EXPECT_PARSE_ERROR(to_upper(0), VerificationStatus::INVALID,
                       VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    EXPECT_PARSE_ERROR(to_upper(2), VerificationStatus::INVALID,
                       VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    EXPECT_PARSE_ERROR(to_upper(4), VerificationStatus::INVALID,
                       VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    EXPECT_PARSE_ERROR(to_upper(4294967294u), VerificationStatus::INVALID,
                       VerificationFailureKind::MALFORMED_HEADER_OR_SFEN); // UINT32_MAX-1 (even)
    EXPECT_PARSE_ERROR(to_upper(4294967295u), VerificationStatus::INVALID,
                       VerificationFailureKind::MALFORMED_HEADER_OR_SFEN); // UINT32_MAX
    {
        std::string s = base;
        CHECK(replace_once(s, "\"certificate_kind\": \"mate\"", "\"certificate_kind\": \"value_upper_bound\""));
        CHECK(replace_once(s, "\"claim\": \"forced_mate\"", "\"claim\": \"mate_upper_bound\""));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN); // missing bound_plies
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"certificate_kind\": \"mate\"", "\"certificate_kind\": \"value_upper_bound\""));
        CHECK(replace_once(s, "\"claim\": \"forced_mate\"", "\"claim\": \"mate_upper_bound\""));
        CHECK(replace_once(s, "\"bound_plies\": null", "\"bound_plies\": 3.0"));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        std::string s = base;
        CHECK(replace_once(s, "\"certificate_kind\": \"mate\"", "\"certificate_kind\": \"value_upper_bound\""));
        CHECK(replace_once(s, "\"claim\": \"forced_mate\"", "\"claim\": \"mate_upper_bound\""));
        CHECK(replace_once(s, "\"bound_plies\": null", "\"bound_plies\": 4294967296"));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }

    // Lower bound: 0..UINT32_MAX-1.
    // Minimal parseable lower-bound certificate: root=0 attack_all with edge to
    // bound_exhausted; parse does not run the verifier.
    const std::string lb = R"JSON({
  "format_version": "kagero.cert.v1",
  "certificate_kind": "value_lower_bound",
  "ruleset": {
    "king_mode": "single_king",
    "defender_hand_mode": "remaining",
    "history_contract": "contract_b",
    "mudaai_mode": "none_base_model",
    "uchifuzume": "forbidden"
  },
  "initial_sfen": "7sk/9/7PP/9/9/9/9/9/9 b R2G 1",
  "initial_history_moves": [],
  "attacker": "black",
  "bound_plies": 0,
  "claim": "mate_lower_bound",
  "dag": {
    "root": 0,
    "nodes": [
      { "id": 0, "kind": "attack_all", "path_dependent": false,
        "edges": [ { "move": "5g5f", "child": 1 } ] },
      { "id": 1, "kind": "bound_exhausted", "path_dependent": false, "edges": [] }
    ]
  },
  "claim_scope": "positional_and_history"
})JSON";
    CHECK(parse_text(lb).certificate.has_value());
    {
        std::string s = lb;
        CHECK(replace_once(s, "\"bound_plies\": 0", "\"bound_plies\": 4294967294"));
        CHECK(parse_text(s).certificate.has_value()); // UINT32_MAX-1
    }
    {
        std::string s = lb;
        CHECK(replace_once(s, "\"bound_plies\": 0", "\"bound_plies\": 4294967295"));
        EXPECT_PARSE_ERROR(s, VerificationStatus::INVALID,
                           VerificationFailureKind::MALFORMED_HEADER_OR_SFEN);
    }
    {
        // Nodes attack_or/mated are not allowed for lower bound; parse succeeds and
        // the verifier reports FORBIDDEN_NODE_KIND (checked in the verifier section).
        std::string s = base;
        CHECK(replace_once(s, "\"certificate_kind\": \"mate\"", "\"certificate_kind\": \"value_lower_bound\""));
        CHECK(replace_once(s, "\"claim\": \"forced_mate\"", "\"claim\": \"mate_lower_bound\""));
        CHECK(replace_once(s, "\"bound_plies\": null", "\"bound_plies\": 0"));
        CHECK(parse_text(s).certificate.has_value());
    }
}

// ---------------------------------------------------------------------------
// VerificationResult 3-value mapping
// ---------------------------------------------------------------------------
void test_result_mapping() {
    const VerificationResult v = make_valid(7);
    CHECK(v.status == VerificationStatus::VALID);
    CHECK(v.failure_kind == VerificationFailureKind::NONE);
    CHECK(v.is_valid());
    CHECK(v.derived_plies == 7);
    CHECK(v.exit_code() == 0);

    const VerificationResult i = make_invalid(VerificationFailureKind::BOUND_VIOLATION, "x");
    CHECK(i.status == VerificationStatus::INVALID);
    CHECK(!i.is_valid());
    CHECK(i.exit_code() == 1);
    CHECK(std::string(failure_kind_name(i.failure_kind)) == "BOUND_VIOLATION");

    const VerificationResult u = make_unknown(VerificationFailureKind::UNSUPPORTED_PROFILE, "y");
    CHECK(u.status == VerificationStatus::UNKNOWN);
    CHECK(!u.is_valid());
    CHECK(u.exit_code() == 2);
    CHECK(std::string(failure_kind_name(u.failure_kind)) == "UNSUPPORTED_PROFILE");

    CHECK(std::string(status_name(VerificationStatus::VALID)) == "VALID");
    CHECK(std::string(status_name(VerificationStatus::INVALID)) == "INVALID");
    CHECK(std::string(status_name(VerificationStatus::UNKNOWN)) == "UNKNOWN");
    CHECK(std::string(failure_kind_name(VerificationFailureKind::NONE)) == "NONE");
    CHECK(std::string(failure_kind_name(VerificationFailureKind::UNSUPPORTED_FORMAT_VERSION)) ==
          "UNSUPPORTED_FORMAT_VERSION");
    CHECK(std::string(failure_kind_name(VerificationFailureKind::VERIFY_BOUND_OVERFLOW)) ==
          "VERIFY_BOUND_OVERFLOW");
    CHECK(std::string(failure_kind_name(VerificationFailureKind::FORBIDDEN_NODE_KIND)) ==
          "FORBIDDEN_NODE_KIND");
    CHECK(std::string(failure_kind_name(VerificationFailureKind::VERIFY_EXTERNAL_STOP)) ==
          "VERIFY_EXTERNAL_STOP");

    // Distinctness of the 13 INVALID + 8 UNKNOWN + NONE names.
    const std::vector<VerificationFailureKind> all = {
        VerificationFailureKind::NONE,
        VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
        VerificationFailureKind::ILLEGAL_MOVE,
        VerificationFailureKind::MISSING_BRANCH,
        VerificationFailureKind::EXTRA_OR_DUPLICATE_BRANCH,
        VerificationFailureKind::INVALID_TERMINAL,
        VerificationFailureKind::BOUND_VIOLATION,
        VerificationFailureKind::CYCLE_DETECTED,
        VerificationFailureKind::HISTORY_REVISIT,
        VerificationFailureKind::PATH_DEPENDENT_SHARING,
        VerificationFailureKind::NODE_ID_OUT_OF_RANGE,
        VerificationFailureKind::UNREACHABLE_NODE,
        VerificationFailureKind::STATE_MISMATCH,
        VerificationFailureKind::FORBIDDEN_NODE_KIND,
        VerificationFailureKind::UNSUPPORTED_FORMAT_VERSION,
        VerificationFailureKind::UNSUPPORTED_PROFILE,
        VerificationFailureKind::UNSUPPORTED_PROOF_RULE,
        VerificationFailureKind::VERIFY_NODE_LIMIT,
        VerificationFailureKind::VERIFY_TIME_LIMIT,
        VerificationFailureKind::VERIFY_MEMORY_LIMIT,
        VerificationFailureKind::VERIFY_EXTERNAL_STOP,
        VerificationFailureKind::VERIFY_BOUND_OVERFLOW,
    };
    CHECK(all.size() == 22);
    for (std::size_t a = 0; a < all.size(); ++a) {
        CHECK(std::string(failure_kind_name(all[a])) != "UNKNOWN_KIND");
        for (std::size_t b = a + 1; b < all.size(); ++b) {
            CHECK(std::string(failure_kind_name(all[a])) != failure_kind_name(all[b]));
        }
    }
}

// ---------------------------------------------------------------------------
// Verifier boundary checks (small subset; the adversarial driver covers semantics)
// ---------------------------------------------------------------------------
void test_verifier_boundaries() {
    const std::string base = base_mate_json();
    const auto parsed = parse_text(base);
    CHECK(parsed.certificate.has_value());
    if (!parsed.certificate) return;
    const Certificate cert = *parsed.certificate;

    // Budget gates (deterministic).
    {
        VerifyBudget b;
        b.external_stop = true;
        const auto r = verify_certificate(cert, b);
        CHECK(r.status == VerificationStatus::UNKNOWN);
        CHECK(r.failure_kind == VerificationFailureKind::VERIFY_EXTERNAL_STOP);
        CHECK(r.exit_code() == 2);
    }
    {
        VerifyBudget b;
        b.force_deadline_expired = true;
        const auto r = verify_certificate(cert, b);
        CHECK(r.status == VerificationStatus::UNKNOWN);
        CHECK(r.failure_kind == VerificationFailureKind::VERIFY_TIME_LIMIT);
    }
    {
        VerifyBudget b;
        b.max_verify_nodes = 1;
        const auto r = verify_certificate(cert, b);
        CHECK(r.status == VerificationStatus::UNKNOWN);
        CHECK(r.failure_kind == VerificationFailureKind::VERIFY_NODE_LIMIT);
    }
    {
        VerifyBudget b;
        b.max_verify_bytes = 128;
        const auto r = verify_certificate(cert, b);
        CHECK(r.status == VerificationStatus::UNKNOWN);
        CHECK(r.failure_kind == VerificationFailureKind::VERIFY_MEMORY_LIMIT);
    }
    {
        VerifyBudget b;
        b.max_verify_nodes = 2; // n == 2 passes the node check
        const auto r = verify_certificate(cert, b);
        CHECK(r.status == VerificationStatus::VALID);
    }

    // Structural boundaries.
    {
        Certificate c = cert;
        c.dag.nodes.clear();
        const auto r = verify_certificate(c, VerifyBudget{});
        CHECK(r.status == VerificationStatus::INVALID);
        CHECK(r.failure_kind == VerificationFailureKind::NODE_ID_OUT_OF_RANGE);
    }
    {
        Certificate c = cert;
        c.dag.root = 2;
        const auto r = verify_certificate(c, VerifyBudget{});
        CHECK(r.failure_kind == VerificationFailureKind::NODE_ID_OUT_OF_RANGE);
    }
    {
        Certificate c = cert;
        c.dag.nodes[0].edges[0].child = 2;
        const auto r = verify_certificate(c, VerifyBudget{});
        CHECK(r.failure_kind == VerificationFailureKind::NODE_ID_OUT_OF_RANGE);
    }
    {
        Certificate c = cert;
        c.dag.nodes[1].id = 5;
        const auto r = verify_certificate(c, VerifyBudget{});
        CHECK(r.failure_kind == VerificationFailureKind::NODE_ID_OUT_OF_RANGE);
    }
    {
        Certificate c = cert;
        c.dag.nodes[1].kind = DagNodeKind::ATTACK_OR;
        c.dag.nodes[1].edges.push_back(DagEdge{"G*2b", 0});
        // cycle 0->1->0
        const auto r = verify_certificate(c, VerifyBudget{});
        CHECK(r.status == VerificationStatus::INVALID);
        CHECK(r.failure_kind == VerificationFailureKind::CYCLE_DETECTED);
    }

    // Lower-bound sat-bound overflow simulation -> UNKNOWN VERIFY_BOUND_OVERFLOW.
    // Uses the real BASE-03 lower-bound certificate from the GMN-04 dataset so the
    // per-node semantic checks pass before the SatBound branch is reached.
    {
        const std::string path =
            std::string(__FILE__).substr(0, std::string(__FILE__).find_last_of('/')) +
            "/data/adversarial_47/cases/BASE-03_lower_bound_1ply.json";
        std::ifstream f(path, std::ios::binary);
        std::ostringstream ss;
        ss << f.rdbuf();
        const auto pr = parse_text(ss.str());
        CHECK_MSG(pr.certificate.has_value(), pr.error.detail);
        if (pr.certificate) {
            const auto r0 = verify_certificate(*pr.certificate, VerifyBudget{});
            CHECK_MSG(r0.status == VerificationStatus::VALID, r0.detail);
            CHECK(r0.derived_plies == 1);
            VerifyBudget b;
            b.simulate_sat_bound_overflow = true;
            const auto r = verify_certificate(*pr.certificate, b);
            CHECK(r.status == VerificationStatus::UNKNOWN);
            CHECK(r.failure_kind == VerificationFailureKind::VERIFY_BOUND_OVERFLOW);
            CHECK(r.exit_code() == 2);
        }
    }

    // Forbidden node kind for value_lower_bound.
    {
        Certificate c = cert;
        c.header.certificate_kind = CertificateKind::VALUE_LOWER_BOUND;
        c.header.claim = "mate_lower_bound";
        c.header.bound_plies = 0;
        const auto r = verify_certificate(c, VerifyBudget{});
        CHECK(r.status == VerificationStatus::INVALID);
        CHECK(r.failure_kind == VerificationFailureKind::FORBIDDEN_NODE_KIND);
    }
}

} // namespace

int main() {
    test_sat_bound();
    test_checked_arith();
    test_json();
    test_sfen();
    test_movegen();
    test_cert_json_header();
    test_bound_plies_header();
    test_result_mapping();
    test_verifier_boundaries();
    std::cout << "test_phase2a: " << (g_total - g_fail) << "/" << g_total << " checks passed\n";
    if (g_fail != 0) {
        std::cout << "test_phase2a: " << g_fail << " FAILURES\n";
        return 1;
    }
    return 0;
}
