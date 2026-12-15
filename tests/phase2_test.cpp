// Phase 2A/2B execution tests (DS-01 independent trial).
// - Phase 2A: SatBound, checked arithmetic, ExactBoardKey, strict SFEN,
//   independent-naive legal-move differential for the shared TCB.
// - Phase 2B: strict JSON codec round-trip, deterministic VerifyBudget
//   separation, and the 47-case GMN-04 adversarial manifest (status /
//   failure_kind / derived_plies / exit code).
//
// Usage: phase2_test [adversarial_dataset_dir]
//   default: tests/data/adversarial_47 (expectations.json or manifest.json)

#include "proof/cert_json.hpp"
#include "proof/checked_arith.hpp"
#include "proof/json.hpp"
#include "proof/sat_bound.hpp"
#include "proof/shogi_position.hpp"
#include "proof/verifier.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace kagero::proof;

namespace {

struct TestContext {
    int checks = 0;
    int failures = 0;
    void check(bool condition, const std::string& name, const std::string& detail = {}) {
        ++checks;
        if (!condition) {
            ++failures;
            std::cout << "FAIL: " << name;
            if (!detail.empty()) std::cout << " [" << detail << "]";
            std::cout << "\n";
        }
    }
};

bool read_file(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

// ---------------------------------------------------------------------------
// Independent naive shogi move generator (test oracle for TCB differential).
// Intentionally does not call pseudo_legal_moves / legal_* from src/proof.
// ---------------------------------------------------------------------------

int n_file(int sq) { return sq % 9 + 1; }
int n_rank(int sq) { return sq / 9 + 1; }
int n_sq(int f, int r) { return (r - 1) * 9 + (f - 1); }
bool n_on(int f, int r) { return f >= 1 && f <= 9 && r >= 1 && r <= 9; }

bool n_promotable(PieceType pt) {
    return pt == PAWN || pt == LANCE || pt == KNIGHT || pt == SILVER || pt == BISHOP ||
           pt == ROOK;
}
PieceType n_promoted(PieceType pt) {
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
PieceType n_base(PieceType pt) {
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
bool n_dead(Color c, PieceType pt, int rank) {
    if (c == BLACK) {
        if ((pt == PAWN || pt == LANCE) && rank == 1) return true;
        if (pt == KNIGHT && rank <= 2) return true;
    } else {
        if ((pt == PAWN || pt == LANCE) && rank == 9) return true;
        if (pt == KNIGHT && rank >= 8) return true;
    }
    return false;
}
bool n_in_zone(Color c, int rank) { return c == BLACK ? rank <= 3 : rank >= 7; }
char n_letter(PieceType pt) {
    switch (n_base(pt)) {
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
PieceType n_from_char(char ch) {
    switch (ch) {
        case 'P': return PAWN;
        case 'L': return LANCE;
        case 'N': return KNIGHT;
        case 'S': return SILVER;
        case 'G': return GOLD;
        case 'B': return BISHOP;
        case 'R': return ROOK;
        case 'K': return KING;
        default: return PT_NONE;
    }
}
std::string n_sq_usi(int sq) {
    std::string s;
    s.push_back(static_cast<char>('0' + n_file(sq)));
    s.push_back(static_cast<char>('a' + n_rank(sq) - 1));
    return s;
}

bool n_attacks(const Position& pos, int target_sq, Color by) {
    const int tf = n_file(target_sq);
    const int tr = n_rank(target_sq);
    const int s = by == BLACK ? -1 : 1;

    auto step_hits = [&](int f, int r, int df, int dr) {
        const int nf = f + df;
        const int nr = r + dr * s;
        return n_on(nf, nr) && n_file(n_sq(nf, nr)) == tf && n_rank(n_sq(nf, nr)) == tr;
    };
    auto ray_hits = [&](int f, int r, int df, int dr) {
        int cf = f + df;
        int cr = r + dr * s;
        while (n_on(cf, cr)) {
            if (cf == tf && cr == tr) return true;
            if (pos.board[n_sq(cf, cr)] != 0) return false;
            cf += df;
            cr += dr * s;
        }
        return false;
    };

    for (int sq = 0; sq < 81; ++sq) {
        const uint8_t p = pos.board[sq];
        if (p == 0 || piece_color(p) != by) continue;
        const PieceType pt = piece_type(p);
        const int f = n_file(sq);
        const int r = n_rank(sq);
        switch (pt) {
            case PAWN:
                if (step_hits(f, r, 0, 1)) return true;
                break;
            case LANCE:
                if (ray_hits(f, r, 0, 1)) return true;
                break;
            case KNIGHT:
                if (step_hits(f, r, -1, 2) || step_hits(f, r, 1, 2)) return true;
                break;
            case SILVER:
                if (step_hits(f, r, -1, 1) || step_hits(f, r, 0, 1) ||
                    step_hits(f, r, 1, 1) || step_hits(f, r, -1, -1) ||
                    step_hits(f, r, 1, -1))
                    return true;
                break;
            case GOLD:
            case PRO_PAWN:
            case PRO_LANCE:
            case PRO_KNIGHT:
            case PRO_SILVER:
                if (step_hits(f, r, -1, 1) || step_hits(f, r, 0, 1) ||
                    step_hits(f, r, 1, 1) || step_hits(f, r, -1, 0) ||
                    step_hits(f, r, 1, 0) || step_hits(f, r, 0, -1))
                    return true;
                break;
            case KING:
                for (int df = -1; df <= 1; ++df) {
                    for (int dr = -1; dr <= 1; ++dr) {
                        if ((df != 0 || dr != 0) && step_hits(f, r, df, dr)) return true;
                    }
                }
                break;
            case BISHOP:
                if (ray_hits(f, r, -1, 1) || ray_hits(f, r, 1, 1) ||
                    ray_hits(f, r, -1, -1) || ray_hits(f, r, 1, -1))
                    return true;
                break;
            case HORSE:
                if (ray_hits(f, r, -1, 1) || ray_hits(f, r, 1, 1) ||
                    ray_hits(f, r, -1, -1) || ray_hits(f, r, 1, -1) ||
                    step_hits(f, r, -1, 0) || step_hits(f, r, 1, 0) ||
                    step_hits(f, r, 0, 1) || step_hits(f, r, 0, -1))
                    return true;
                break;
            case ROOK:
                if (ray_hits(f, r, 0, 1) || ray_hits(f, r, 0, -1) ||
                    ray_hits(f, r, -1, 0) || ray_hits(f, r, 1, 0))
                    return true;
                break;
            case DRAGON:
                if (ray_hits(f, r, 0, 1) || ray_hits(f, r, 0, -1) ||
                    ray_hits(f, r, -1, 0) || ray_hits(f, r, 1, 0) ||
                    step_hits(f, r, -1, 1) || step_hits(f, r, 1, 1) ||
                    step_hits(f, r, -1, -1) || step_hits(f, r, 1, -1))
                    return true;
                break;
            default:
                break;
        }
    }
    return false;
}

bool n_in_check(const Position& pos, Color color) {
    int king_sq = -1;
    for (int sq = 0; sq < 81; ++sq) {
        const uint8_t p = pos.board[sq];
        if (p != 0 && piece_color(p) == color && piece_type(p) == KING) {
            king_sq = sq;
            break;
        }
    }
    if (king_sq < 0) return false;
    return n_attacks(pos, king_sq, opposite(color));
}

std::vector<std::string> n_pseudo(const Position& pos) {
    const Color us = pos.side;
    std::vector<std::string> out;
    const int s = us == BLACK ? -1 : 1;

    auto emit = [&](int from, int to, PieceType pt) {
        const Color c = us;
        const uint8_t dst = pos.board[to];
        if (dst != 0 && piece_color(dst) == c) return;
        if (dst != 0 && piece_type(dst) == KING) return;
        const bool can =
            n_promotable(pt) &&
            (n_in_zone(c, n_rank(from)) || n_in_zone(c, n_rank(to)));
        const std::string base = n_sq_usi(from) + n_sq_usi(to);
        if (can) out.push_back(base + "+");
        if (!n_dead(c, pt, n_rank(to))) out.push_back(base);
    };

    for (int sq = 0; sq < 81; ++sq) {
        const uint8_t p = pos.board[sq];
        if (p == 0 || piece_color(p) != us) continue;
        const PieceType pt = piece_type(p);
        const int f = n_file(sq);
        const int r = n_rank(sq);
        auto step = [&](int df, int dr) {
            const int nf = f + df;
            const int nr = r + dr * s;
            if (n_on(nf, nr)) emit(sq, n_sq(nf, nr), pt);
        };
        auto ray = [&](int df, int dr) {
            int nf = f + df;
            int nr = r + dr * s;
            while (n_on(nf, nr)) {
                const int tsq = n_sq(nf, nr);
                const uint8_t dst = pos.board[tsq];
                emit(sq, tsq, pt);
                if (dst != 0) break;
                nf += df;
                nr += dr * s;
            }
        };
        switch (pt) {
            case PAWN: step(0, 1); break;
            case LANCE: ray(0, 1); break;
            case KNIGHT: step(-1, 2); step(1, 2); break;
            case SILVER:
                step(-1, 1); step(0, 1); step(1, 1); step(-1, -1); step(1, -1);
                break;
            case GOLD:
            case PRO_PAWN:
            case PRO_LANCE:
            case PRO_KNIGHT:
            case PRO_SILVER:
                step(-1, 1); step(0, 1); step(1, 1); step(-1, 0); step(1, 0); step(0, -1);
                break;
            case KING:
                for (int df = -1; df <= 1; ++df)
                    for (int dr = -1; dr <= 1; ++dr)
                        if (df != 0 || dr != 0) step(df, dr);
                break;
            case BISHOP: ray(-1, 1); ray(1, 1); ray(-1, -1); ray(1, -1); break;
            case HORSE:
                ray(-1, 1); ray(1, 1); ray(-1, -1); ray(1, -1);
                step(-1, 0); step(1, 0); step(0, 1); step(0, -1);
                break;
            case ROOK: ray(0, 1); ray(0, -1); ray(-1, 0); ray(1, 0); break;
            case DRAGON:
                ray(0, 1); ray(0, -1); ray(-1, 0); ray(1, 0);
                step(-1, 1); step(1, 1); step(-1, -1); step(1, -1);
                break;
            default: break;
        }
    }

    bool pawn_on_file[10] = {};
    for (int sq = 0; sq < 81; ++sq) {
        const uint8_t p = pos.board[sq];
        if (p != 0 && piece_color(p) == us && piece_type(p) == PAWN)
            pawn_on_file[n_file(sq)] = true;
    }
    for (PieceType pt : {PAWN, LANCE, KNIGHT, SILVER, GOLD, BISHOP, ROOK}) {
        if (pos.hand[us][pt] == 0) continue;
        for (int r = 1; r <= 9; ++r) {
            if (n_dead(us, pt, r)) continue;
            for (int f = 1; f <= 9; ++f) {
                const int sq = n_sq(f, r);
                if (pos.board[sq] != 0) continue;
                if (pt == PAWN && pawn_on_file[f]) continue;
                std::string mv;
                mv.push_back(n_letter(pt));
                mv.push_back('*');
                mv += n_sq_usi(sq);
                out.push_back(mv);
            }
        }
    }
    return out;
}

bool n_apply(const Position& pos, const std::string& usi, Position& out) {
    if (usi.size() < 4) return false;
    Position next = pos;
    const Color us = pos.side;
    if (usi[1] == '*') {
        if (usi.size() != 4 || usi[2] < '1' || usi[2] > '9' || usi[3] < 'a' ||
            usi[3] > 'i')
            return false;
        const PieceType pt = n_from_char(usi[0]);
        if (pt == PT_NONE || pt == KING) return false;
        const int sq = n_sq(usi[2] - '0', usi[3] - 'a' + 1);
        if (next.board[sq] != 0) return false;
        if (n_dead(us, pt, n_rank(sq))) return false;
        if (next.hand[us][pt] == 0) return false;
        next.hand[us][pt] -= 1;
        next.board[sq] = make_piece(us, pt);
        next.side = opposite(us);
        out = next;
        return true;
    }
    if (usi[0] < '1' || usi[0] > '9' || usi[1] < 'a' || usi[1] > 'i' ||
        usi[2] < '1' || usi[2] > '9' || usi[3] < 'a' || usi[3] > 'i')
        return false;
    const bool promote = usi.size() == 5 && usi[4] == '+';
    if (usi.size() != 4 && !promote) return false;
    const int from = n_sq(usi[0] - '0', usi[1] - 'a' + 1);
    const int to = n_sq(usi[2] - '0', usi[3] - 'a' + 1);
    const uint8_t p = next.board[from];
    if (p == 0 || piece_color(p) != us) return false;
    const uint8_t dst = next.board[to];
    if (dst != 0 && piece_color(dst) == us) return false;
    if (dst != 0 && piece_type(dst) == KING) return false;
    const PieceType pt = piece_type(p);
    next.board[from] = 0;
    if (dst != 0) {
        const PieceType base = n_base(piece_type(dst));
        if (base >= PAWN && base <= ROOK) next.hand[us][base] += 1;
    }
    PieceType final_pt = pt;
    if (promote) {
        if (!n_promotable(pt)) return false;
        if (!n_in_zone(us, n_rank(from)) && !n_in_zone(us, n_rank(to))) return false;
        final_pt = n_promoted(pt);
    } else if (n_dead(us, pt, n_rank(to))) {
        return false;
    }
    next.board[to] = make_piece(us, final_pt);
    next.side = opposite(us);
    out = next;
    return true;
}

bool n_is_pawn_drop(const std::string& m) {
    return m.size() >= 4 && m[0] == 'P' && m[1] == '*';
}

bool n_has_evasion(const Position& pos, int depth) {
    const Color us = pos.side;
    const Color them = opposite(us);
    for (const std::string& m : n_pseudo(pos)) {
        Position nxt;
        if (!n_apply(pos, m, nxt)) continue;
        if (n_in_check(nxt, us)) continue;
        if (n_is_pawn_drop(m) && n_in_check(nxt, them)) {
            if (depth < 18 && !n_has_evasion(nxt, depth + 1)) continue;
        }
        return true;
    }
    return false;
}

std::vector<std::string> n_legal_moves(const Position& pos) {
    const Color us = pos.side;
    const Color them = opposite(us);
    std::vector<std::string> out;
    for (const std::string& m : n_pseudo(pos)) {
        Position nxt;
        if (!n_apply(pos, m, nxt)) continue;
        if (n_in_check(nxt, us)) continue;
        if (n_is_pawn_drop(m) && n_in_check(nxt, them) && !n_has_evasion(nxt, 1)) continue;
        out.push_back(m);
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> n_checks(const Position& pos) {
    const Color them = opposite(pos.side);
    std::vector<std::string> out;
    for (const std::string& m : n_legal_moves(pos)) {
        Position nxt;
        if (!n_apply(pos, m, nxt)) continue;
        if (n_in_check(nxt, them)) out.push_back(m);
    }
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<std::string> n_evasions(const Position& pos) {
    if (!n_in_check(pos, pos.side)) return {};
    return n_legal_moves(pos);
}

std::vector<std::string> sorted(std::vector<std::string> v) {
    std::sort(v.begin(), v.end());
    return v;
}

std::string diff_moves(const std::vector<std::string>& expected,
                       const std::vector<std::string>& actual) {
    const std::vector<std::string> a = sorted(expected);
    const std::vector<std::string> b = sorted(actual);
    std::size_t i = 0, j = 0;
    std::string msg;
    while (i < a.size() || j < b.size()) {
        if (j == b.size() || (i < a.size() && a[i] < b[j])) {
            msg += "missing:" + a[i++] + " ";
        } else if (i == a.size() || b[j] < a[i]) {
            msg += "extra:" + b[j++] + " ";
        } else {
            ++i;
            ++j;
        }
        if (msg.size() > 140) break;
    }
    return msg;
}

// ---------------------------------------------------------------------------

void test_phase2a(TestContext& ctx) {
    // SatBound arithmetic and representation limits.
    {
        SatBound inf = SatBound::Infinite();
        SatBound zero = SatBound::Finite(0);
        SatBound f = SatBound::Finite(0);
        SatBound out;
        ctx.check(inf >= zero && !(zero >= inf), "SatBound Infinite ordering");
        ctx.check(sat_min(inf, SatBound::Finite(7)).finite_value() == 7,
                  "SatBound sat_min finite");
        ctx.check(SatBound::sat_add1(inf, out) && out.is_infinite(),
                  "SatBound add1 Infinite");
        ctx.check(SatBound::sat_add1(zero, out) && !out.is_infinite() &&
                      out.finite_value() == 1,
                  "SatBound add1 Finite(0)");
        ctx.check(SatBound::sat_add1(SatBound::Finite(SatBound::kMaxFinite), out) == false,
                  "SatBound add1 kMaxFinite overflow");
        ctx.check(SatBound::Finite(SatBound::kMaxFinite) >=
                      SatBound::Finite(SatBound::kMaxFinite),
                  "SatBound kMaxFinite compare");
        ctx.check(SatBound::Finite(3) >= SatBound::Finite(2) &&
                      !(SatBound::Finite(2) >= SatBound::Finite(3)),
                  "SatBound finite compare");
        (void)f;
    }
    // Checked arithmetic.
    {
        ctx.check(checked_add<uint32_t>(0xFFFFFFFFu, 1u).ok == false,
                  "checked_add uint32 overflow");
        ctx.check(checked_add<uint32_t>(10u, 20u).ok &&
                      checked_add<uint32_t>(10u, 20u).value == 30u,
                  "checked_add normal");
        ctx.check(checked_mul<uint32_t>(0x10000u, 0x10000u).ok == false,
                  "checked_mul uint32 overflow");
        ctx.check(checked_mul<uint32_t>(0u, 0xFFFFFFFFu).ok &&
                      checked_mul<uint32_t>(0u, 0xFFFFFFFFu).value == 0u,
                  "checked_mul zero");
        const std::string max_s = "18446744073709551615";
        const std::string over_s = "18446744073709551616";
        const auto p = parse_u64_exact(max_s.data(), max_s.data() + max_s.size());
        ctx.check(p.has_value() && *p == UINT64_MAX, "parse_u64_exact max");
        ctx.check(!parse_u64_exact(over_s.data(), over_s.data() + over_s.size())
                       .has_value(),
                  "parse_u64_exact overflow");
    }
    // ExactBoardKey exact equality and hash.
    {
        Position p1, p2;
        std::string err;
        const bool ok1 = parse_sfen_strict("7kl/9/7P1/9/9/9/9/9/9 b G 1", p1, err);
        const bool ok2 = parse_sfen_strict("7kl/9/7P1/9/9/9/9/9/9 b G 1", p2, err);
        ctx.check(ok1 && ok2, "parse BASE-01 sfen");
        ctx.check(exact_key(p1) == exact_key(p2) &&
                      ExactBoardKeyHash{}(exact_key(p1)) ==
                          ExactBoardKeyHash{}(exact_key(p2)),
                  "ExactBoardKey equality/hash");
        p2.side = WHITE;
        ctx.check(exact_key(p1) != exact_key(p2), "ExactBoardKey side sensitive");
        p2 = p1;
        p2.hand[WHITE][PAWN] += 1;
        ctx.check(exact_key(p1) != exact_key(p2), "ExactBoardKey hand sensitive");
    }
    // Strict SFEN rejection cases.
    {
        const std::vector<std::string> bad = {
            "7kl/9/7P1/9/9/9/9/9/9 b - 0",             // move count 0
            "7kl/9/7P1/9/9/9/9/9/9 b - x",             // bad move count
            "7kk/9/9/9/9/9/9/9/9 b - 1",               // two defender kings
            "9/9/9/9/9/9/9/9/9 b - 1",                 // no king
            "7kl/7P1/7P1/9/9/9/9/9/9 b - 1",           // initial nifu
            "P6k1/9/9/9/9/9/9/9/9 b - 1",              // dead-end pawn
            "7kl/9/7P1/9/9/9/9/9/9 b 18P 1",           // 19 pawns total
            "4k4/9/9/4R4/9/9/9/9/9 b - 1",             // non-mover already checked
            "7kl/9/7P1/9/9/9/9/9/9 b 1P 1",            // 1P shorthand forbidden
        };
        for (const std::string& s : bad) {
            Position p;
            std::string err;
            ctx.check(!parse_sfen_strict(s, p, err), "reject malformed SFEN: " + s);
        }
    }
}

void test_tcb_differential(TestContext& ctx, const std::vector<std::string>& sfens) {
    int parsed = 0;
    for (const std::string& sfen : sfens) {
        Position p;
        std::string err;
        if (!parse_sfen_strict(sfen, p, err)) {
            ctx.check(false, "dataset SFEN parse failed: " + sfen, err);
            continue;
        }
        // Compare on the verifier's completed remaining-hand position.
        std::string herr;
        if (!apply_remaining_hand(p, opposite(p.side), herr)) {
            ctx.check(false, "apply_remaining_hand failed: " + sfen, herr);
            continue;
        }
        ++parsed;
        const auto expected_general = n_legal_moves(p);
        const auto actual_general = legal_general_moves(p);
        if (expected_general != actual_general) {
            ctx.check(false, "TCB general moves: " + sfen,
                      diff_moves(expected_general, actual_general));
        } else {
            ctx.check(true, "TCB general moves: " + sfen);
        }
        const auto expected_checks = n_checks(p);
        const auto actual_checks = legal_tsume_checks(p);
        if (expected_checks != actual_checks) {
            ctx.check(false, "TCB checks: " + sfen,
                      diff_moves(expected_checks, actual_checks));
        } else {
            ctx.check(true, "TCB checks: " + sfen);
        }
        const auto expected_evasions = n_evasions(p);
        const auto actual_evasions = legal_tsume_evasions(p);
        if (expected_evasions != actual_evasions) {
            ctx.check(false, "TCB evasions: " + sfen,
                      diff_moves(expected_evasions, actual_evasions));
        } else {
            ctx.check(true, "TCB evasions: " + sfen);
        }
    }
    ctx.check(parsed > 0, "TCB differential ran on dataset SFENs");
}

void test_certificate_json_units(TestContext& ctx, const std::string& base_json) {
    // Roundtrip unit checks on BASE-01 and rejection behavior.
    {
        auto pr = parse_certificate_json(base_json);
        ctx.check(pr.certificate.has_value(), "BASE-01 parses");
        if (pr.certificate) {
            const std::string serialized = serialize_certificate_json(*pr.certificate);
            auto pr2 = parse_certificate_json(serialized);
            ctx.check(pr2.certificate.has_value() &&
                          certificate_equal(*pr.certificate, *pr2.certificate),
                      "BASE-01 serialize roundtrip");

            VerifyBudget b;
            const auto ok = verify_certificate(*pr.certificate, b);
            ctx.check(ok.status == VerificationStatus::VALID && ok.derived_plies == 1,
                      "BASE-01 verify default VALID 1 ply");

            b = VerifyBudget{};
            b.force_deadline_expired = true;
            const auto tl = verify_certificate(*pr.certificate, b);
            ctx.check(tl.status == VerificationStatus::UNKNOWN &&
                          tl.failure_kind == VerificationFailureKind::VERIFY_TIME_LIMIT,
                      "budget force_deadline_expired UNKNOWN VERIFY_TIME_LIMIT");

            b = VerifyBudget{};
            b.external_stop = true;
            const auto es = verify_certificate(*pr.certificate, b);
            ctx.check(es.status == VerificationStatus::UNKNOWN &&
                          es.failure_kind == VerificationFailureKind::VERIFY_EXTERNAL_STOP,
                      "budget external_stop UNKNOWN VERIFY_EXTERNAL_STOP");

            b = VerifyBudget{};
            b.max_verify_nodes = 0;
            const auto nl = verify_certificate(*pr.certificate, b);
            ctx.check(nl.status == VerificationStatus::UNKNOWN &&
                          nl.failure_kind == VerificationFailureKind::VERIFY_NODE_LIMIT,
                      "budget max_verify_nodes UNKNOWN VERIFY_NODE_LIMIT");

            b = VerifyBudget{};
            b.max_verify_bytes = 0;
            const auto ml = verify_certificate(*pr.certificate, b);
            ctx.check(ml.status == VerificationStatus::UNKNOWN &&
                          ml.failure_kind == VerificationFailureKind::VERIFY_MEMORY_LIMIT,
                      "budget max_verify_bytes UNKNOWN VERIFY_MEMORY_LIMIT");
        }
    }

    auto expect_parse_fail = [&](const std::string& modified, VerificationStatus st,
                                 VerificationFailureKind kind, const std::string& name) {
        auto pr = parse_certificate_json(modified);
        ctx.check(!pr.certificate.has_value() && pr.error.status == st &&
                      pr.error.failure_kind == kind,
                  name);
    };

    // Truncated / malformed JSON.
    expect_parse_fail(base_json.substr(0, base_json.size() / 2),
                      VerificationStatus::INVALID,
                      VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                      "truncated JSON INVALID MALFORMED_HEADER_OR_SFEN");

    // Duplicate object key.
    {
        std::string s = base_json;
        const auto pos = s.find('{');
        s.insert(pos + 1, "\n  \"certificate_kind\": \"mate\",");
        expect_parse_fail(s, VerificationStatus::INVALID,
                          VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                          "duplicate JSON key INVALID MALFORMED_HEADER_OR_SFEN");
    }

    // Unknown top-level field.
    {
        std::string s = base_json;
        const auto pos = s.find('{');
        s.insert(pos + 1, "\n  \"unexpected_field\": 1,");
        expect_parse_fail(s, VerificationStatus::INVALID,
                          VerificationFailureKind::MALFORMED_HEADER_OR_SFEN,
                          "unknown field INVALID MALFORMED_HEADER_OR_SFEN");
    }

    // Unknown format version.
    {
        std::string s = base_json;
        const auto pos = s.find("kagero.cert.v1");
        ctx.check(pos != std::string::npos, "BASE-01 contains format_version");
        if (pos != std::string::npos) s.replace(pos, 14, "kagero.cert.v2");
        expect_parse_fail(s, VerificationStatus::UNKNOWN,
                          VerificationFailureKind::UNSUPPORTED_FORMAT_VERSION,
                          "unknown format_version UNKNOWN UNSUPPORTED_FORMAT_VERSION");
    }

    // Unsupported explicit defender hand profile.
    {
        std::string s = base_json;
        const auto pos = s.find("\"king_mode\"");
        const auto colon = s.find(':', pos);
        const auto comma = s.find(',', colon);
        ctx.check(comma != std::string::npos, "ruleset comma found");
        if (comma != std::string::npos) {
            s.insert(comma + 1, "\n    \"defender_hand_mode\": \"explicit\",");
        }
        expect_parse_fail(s, VerificationStatus::UNKNOWN,
                          VerificationFailureKind::UNSUPPORTED_PROFILE,
                          "explicit profile UNKNOWN UNSUPPORTED_PROFILE");
    }

    // Unknown proof rule node kind.
    {
        std::string s = base_json;
        const auto pos = s.find("\"mated\"");
        ctx.check(pos != std::string::npos, "mated node found");
        if (pos != std::string::npos) s.replace(pos, 7, "\"future_rule\"");
        expect_parse_fail(s, VerificationStatus::UNKNOWN,
                          VerificationFailureKind::UNSUPPORTED_PROOF_RULE,
                          "unknown proof rule UNKNOWN UNSUPPORTED_PROOF_RULE");
    }
}

void apply_budget_override(const json::Value& override_obj, VerifyBudget& budget,
                           TestContext& ctx, const std::string& case_id) {
    for (const auto& kv : override_obj.object) {
        const json::Value& v = kv.second;
        if (kv.first == "simulate_sat_bound_overflow" && v.is(json::Value::Type::Bool)) {
            budget.simulate_sat_bound_overflow = v.boolean;
        } else if (kv.first == "external_stop" && v.is(json::Value::Type::Bool)) {
            budget.external_stop = v.boolean;
        } else if (kv.first == "force_deadline_expired" &&
                   v.is(json::Value::Type::Bool)) {
            budget.force_deadline_expired = v.boolean;
        } else if (kv.first == "max_verify_nodes" &&
                   v.is(json::Value::Type::Number)) {
            uint64_t n = 0;
            ctx.check(v.as_u64(n), "budget max_verify_nodes parse " + case_id);
            budget.max_verify_nodes = n;
        } else if (kv.first == "max_verify_bytes" &&
                   v.is(json::Value::Type::Number)) {
            uint64_t n = 0;
            ctx.check(v.as_u64(n), "budget max_verify_bytes parse " + case_id);
            budget.max_verify_bytes = n;
        } else {
            ctx.check(false, "unknown budget override key for " + case_id, kv.first);
        }
    }
}

bool run_adversarial_suite(TestContext& ctx, const std::string& dataset_dir,
                           std::vector<std::string>& sfen_out,
                           std::string& base01_text) {
    std::string manifest_text;
    std::string manifest_path = dataset_dir + "/expectations.json";
    if (!read_file(manifest_path, manifest_text)) {
        manifest_path = dataset_dir + "/manifest.json";
        if (!read_file(manifest_path, manifest_text)) {
            ctx.check(false, "read adversarial manifest", manifest_path);
            return false;
        }
    }
    json::Value root;
    json::ParseError perr;
    if (!json::parse(manifest_text, root, perr)) {
        ctx.check(false, "parse adversarial manifest", perr.message);
        return false;
    }
    const json::Value* cases = root.find("cases");
    if (cases == nullptr || !cases->is(json::Value::Type::Array)) {
        ctx.check(false, "adversarial manifest cases array");
        return false;
    }
    ctx.check(cases->array.size() == 47, "adversarial manifest has 47 cases",
              std::to_string(cases->array.size()));

    for (const json::Value& c : cases->array) {
        const json::Value* idv = c.find("case_id");
        const json::Value* filev = c.find("file");
        const json::Value* stv = c.find("expected_status");
        const json::Value* fkv = c.find("expected_failure_kind");
        const json::Value* dpv = c.find("expected_derived_plies");
        const json::Value* exv = c.find("expected_cli_exit_code");
        if (!idv || !filev || !stv || !fkv || !dpv || !exv ||
            !idv->is(json::Value::Type::String) ||
            !filev->is(json::Value::Type::String) ||
            !stv->is(json::Value::Type::String) ||
            !fkv->is(json::Value::Type::String) ||
            !dpv->is(json::Value::Type::Number) ||
            !exv->is(json::Value::Type::Number)) {
            ctx.check(false, "malformed manifest entry");
            continue;
        }
        const std::string case_id = idv->text;
        const std::string case_path = dataset_dir + "/" + filev->text;
        uint64_t expected_plies = 0, expected_exit = 0;
        if (!dpv->as_u64(expected_plies) || !exv->as_u64(expected_exit)) {
            ctx.check(false, "manifest numeric fields for " + case_id);
            continue;
        }
        std::string case_text;
        if (!read_file(case_path, case_text)) {
            ctx.check(false, "read case file " + case_id, case_path);
            continue;
        }
        if (case_id == "BASE-01") base01_text = case_text;

        // Collect every case's initial SFEN for the TCB differential test.
        {
            json::Value cv;
            json::ParseError cerr;
            if (json::parse(case_text, cv, cerr)) {
                const json::Value* sfen = cv.find("initial_sfen");
                if (sfen && sfen->is(json::Value::Type::String)) {
                    sfen_out.push_back(sfen->text);
                }
            }
        }

        VerifyBudget budget;
        const json::Value* bo = c.find("budget_override");
        if (bo != nullptr && !bo->is(json::Value::Type::Null)) {
            if (!bo->is(json::Value::Type::Object)) {
                ctx.check(false, "budget_override type for " + case_id);
            } else {
                apply_budget_override(*bo, budget, ctx, case_id);
            }
        }

        auto parsed = parse_certificate_json(case_text);
        VerificationResult result;
        if (!parsed.certificate) {
            result = parsed.error;
        } else {
            result = verify_certificate(*parsed.certificate, budget);
        }
        const bool status_ok = std::string(status_name(result.status)) == stv->text;
        const bool kind_ok = std::string(failure_kind_name(result.failure_kind)) == fkv->text;
        const bool plies_ok = static_cast<uint64_t>(result.derived_plies) == expected_plies;
        const bool exit_ok = static_cast<uint64_t>(result.exit_code()) == expected_exit;
        const bool all_ok = status_ok && kind_ok && plies_ok && exit_ok;
        std::string detail;
        if (!all_ok) {
            detail = "got " + std::string(status_name(result.status)) + "/" +
                     failure_kind_name(result.failure_kind) + "/" +
                     std::to_string(result.derived_plies) + "/" +
                     std::to_string(result.exit_code()) + " expected " + stv->text + "/" +
                     fkv->text + "/" + std::to_string(expected_plies) + "/" +
                     std::to_string(expected_exit) + " " + result.detail;
        }
        ctx.check(all_ok, "adversarial " + case_id, detail);

        // Serialization/deserialization round-trip + re-verification for every
        // JSON-parseable certificate (including semantically INVALID cases).
        if (parsed.certificate) {
            const std::string serialized = serialize_certificate_json(*parsed.certificate);
            auto reparsed = parse_certificate_json(serialized);
            const bool rt_ok = reparsed.certificate.has_value() &&
                               certificate_equal(*parsed.certificate, *reparsed.certificate);
            ctx.check(rt_ok, "roundtrip " + case_id);
            if (rt_ok) {
                VerifyBudget budget2;
                const json::Value* bo = c.find("budget_override");
                if (bo != nullptr && bo->is(json::Value::Type::Object)) {
                    apply_budget_override(*bo, budget2, ctx, case_id + " (rt)");
                }
                const VerificationResult r2 =
                    verify_certificate(*reparsed.certificate, budget2);
                const bool rv_ok =
                    r2.status == result.status &&
                    r2.failure_kind == result.failure_kind &&
                    r2.derived_plies == result.derived_plies;
                ctx.check(rv_ok, "reverify serialized " + case_id);
            }
        }
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    const std::string dataset_dir =
        argc > 1 ? std::string(argv[1]) : std::string("tests/data/adversarial_47");
    TestContext ctx;

    test_phase2a(ctx);

    std::vector<std::string> sfens;
    std::string base01_text;
    const bool suite_ok = run_adversarial_suite(ctx, dataset_dir, sfens, base01_text);
    if (!suite_ok) {
        std::cout << "Phase 2A/2B: " << ctx.checks << " checks, " << ctx.failures
                  << " failures (suite could not run)\n";
        return 1;
    }
    if (!base01_text.empty()) test_certificate_json_units(ctx, base01_text);
    test_tcb_differential(ctx, sfens);

    std::cout << "Phase 2A/2B tests: " << (ctx.checks - ctx.failures) << " passed, "
              << ctx.failures << " failed (total " << ctx.checks << " checks)\n";
    return ctx.failures == 0 ? 0 : 1;
}
