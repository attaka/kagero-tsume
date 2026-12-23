// Independent brute-force oracle for tests/test_surplus_tiebreak.py. Shares no code with the engine.
//
//   surplus_oracle solve MAXPLY < sfens     one line per SFEN:  strict L R | nominal L R
//   surplus_oracle play < "sfen|usi usi.."  replays a line:     L R END   (END: mate / futile / open / illegal@N)
//
// L is the mate length and R the attacker's hand at the end of the main line: the attacker takes the shortest
// mate (equal length: fewest pieces left, the engine's current attacker rule), the defender the longest defence
// (equal length: fewest pieces left). "nominal" ignores futile interpositions as NominalExclusionSolver does.
// Single-king problems only; Black attacks and all pieces not listed belong to White's hand.
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
constexpr int INF = 1000;
const std::string KINDS = "PLNSGBRK";  // piece = 1 + kind index, +8 promoted; negative = White
const int TOTAL[7] = {18, 4, 4, 4, 4, 2, 2};

struct Pos {
    std::array<signed char, 81> b{};  // rank * 9 + column (column 0 = file 9)
    std::array<signed char, 7> h[2]{};
    int side = 0;  // 0 = Black (attacker)
};
struct Mv { int from, to, kind; bool promo; };  // from == -1: drop of `kind`

std::string usi(const Mv& m) {
    auto sq = [](int s) { return std::string{char('9' - s % 9), char('a' + s / 9)}; };
    if (m.from < 0) return std::string{KINDS[static_cast<size_t>(m.kind)], '*'} + sq(m.to);
    return sq(m.from) + sq(m.to) + (m.promo ? "+" : "");
}

bool parse(const std::string& sfen, Pos& p) {
    std::istringstream is(sfen);
    std::string bd, sd, hd;
    if (!(is >> bd >> sd >> hd)) return false;
    int s = 0, pro = 0;
    for (char c : bd) {
        if (c == '/') continue;
        if (c == '+') { pro = 8; continue; }
        if (std::isdigit(static_cast<unsigned char>(c))) { s += c - '0'; continue; }
        int k = static_cast<int>(KINDS.find(static_cast<char>(std::toupper(c)))) + 1 + pro;
        p.b[static_cast<size_t>(s++)] = static_cast<signed char>(std::isupper(static_cast<unsigned char>(c)) ? k : -k);
        pro = 0;
    }
    int n = 0;
    for (char c : hd) {
        if (c == '-') break;
        if (std::isdigit(static_cast<unsigned char>(c))) { n = n * 10 + c - '0'; continue; }
        if (std::isupper(static_cast<unsigned char>(c))) p.h[0][KINDS.find(c)] = static_cast<signed char>(n ? n : 1);
        n = 0;
    }
    for (size_t k = 0; k < 7; ++k) {
        int used = p.h[0][k];
        for (int q : p.b) used += (q != 0 && (std::abs(q) - 1) % 8 == static_cast<int>(k));
        p.h[1][k] = static_cast<signed char>(TOTAL[k] - used);
    }
    p.side = (sd == "w");
    return s == 81;
}

template <class F> void targets(const Pos& p, int from, F f) {
    const int q = p.b[static_cast<size_t>(from)], k = std::abs(q), up = q > 0 ? -1 : 1;
    const int r = from / 9, c = from % 9;
    auto ray = [&](int dr, int dc, bool slide) {
        for (int nr = r + dr, nc = c + dc; nr >= 0 && nr < 9 && nc >= 0 && nc < 9; nr += dr, nc += dc) {
            f(nr * 9 + nc);
            if (!slide || p.b[static_cast<size_t>(nr * 9 + nc)]) break;
        }
    };
    auto cross = [&](bool s) { ray(1, 0, s); ray(-1, 0, s); ray(0, 1, s); ray(0, -1, s); };
    auto diag = [&](bool s) { ray(1, 1, s); ray(1, -1, s); ray(-1, 1, s); ray(-1, -1, s); };
    switch (k) {
        case 1: ray(up, 0, false); break;
        case 2: ray(up, 0, true); break;
        case 3: ray(2 * up, 1, false); ray(2 * up, -1, false); break;
        case 4: ray(up, 0, false); diag(false); break;
        case 5: case 9: case 10: case 11: case 12:
            cross(false); ray(up, 1, false); ray(up, -1, false); break;
        case 6: diag(true); break;
        case 7: cross(true); break;
        case 8: cross(false); diag(false); break;
        case 14: diag(true); cross(false); break;
        case 15: cross(true); diag(false); break;
        default: break;
    }
}

int king(const Pos& p, int side) {
    for (int s = 0; s < 81; ++s) if (p.b[static_cast<size_t>(s)] == (side ? -8 : 8)) return s;
    return -1;
}
bool in_check(const Pos& p, int side) {
    const int k = king(p, side);
    bool hit = false;
    for (int s = 0; k >= 0 && s < 81 && !hit; ++s) {
        const int q = p.b[static_cast<size_t>(s)];
        if (q != 0 && (q < 0) != (side == 1)) targets(p, s, [&](int t) { hit = hit || t == k; });
    }
    return hit;
}
Pos play(Pos p, const Mv& m) {
    const int sg = p.side ? -1 : 1;
    if (m.from < 0) {
        --p.h[p.side][static_cast<size_t>(m.kind)];
        p.b[static_cast<size_t>(m.to)] = static_cast<signed char>(sg * (m.kind + 1));
    } else {
        const int cap = std::abs(p.b[static_cast<size_t>(m.to)]);
        if (cap) ++p.h[p.side][static_cast<size_t>((cap - 1) % 8)];
        const int q = p.b[static_cast<size_t>(m.from)];
        p.b[static_cast<size_t>(m.to)] = static_cast<signed char>(m.promo ? q + sg * 8 : q);
        p.b[static_cast<size_t>(m.from)] = 0;
    }
    p.side ^= 1;
    return p;
}
bool dead(int side, int kind, int to) {
    const int r = side ? 8 - to / 9 : to / 9;
    return (kind <= 1 && r == 0) || (kind == 2 && r <= 1);
}

bool is_inter(const Pos& p, const Mv& m) {
    return m.from < 0 || (std::abs(p.b[static_cast<size_t>(m.from)]) != 8 && p.b[static_cast<size_t>(m.to)] == 0);
}
// Black: checks only. White: replies leaving no check; with `probe`, stops at the first one that is not an
// interposition (enough to see that White is not mated).
std::vector<Mv> legal(const Pos& p, bool probe = false) {
    std::vector<Mv> out;
    bool stop = false;
    auto add = [&](const Mv& m) {
        if (stop) return;
        const Pos q = play(p, m);
        if (in_check(q, p.side)) return;
        if (p.side == 0 && !in_check(q, 1)) return;
        if (p.side == 0 && m.from < 0 && m.kind == 0 && legal(q, true).empty()) return;  // pawn-drop mate
        out.push_back(m);
        stop = probe && !is_inter(p, m);
    };
    for (int s = 0; s < 81; ++s) {
        const int q = p.b[static_cast<size_t>(s)];
        if (q == 0 || (q < 0) != (p.side == 1)) continue;
        const int k = std::abs(q);
        targets(p, s, [&](int t) {
            const int cap = p.b[static_cast<size_t>(t)];
            if (cap != 0 && (cap < 0) == (p.side == 1)) return;
            if (k > 8 || !dead(p.side, k - 1, t)) add({s, t, k - 1, false});
            auto zone = [&](int x) { return p.side ? x >= 54 : x < 27; };
            if (k <= 7 && k != 5 && (zone(s) || zone(t))) add({s, t, k - 1, true});
        });
    }
    // A dropped piece checks, or blocks a check, only on a line through the king or a knight's jump away; whether
    // it blocks does not depend on its kind.
    const int wk = king(p, 1);
    for (int t = 0; t < 81; ++t) {
        const int dr = std::abs(t / 9 - wk / 9), dc = std::abs(t % 9 - wk % 9);
        if (p.b[static_cast<size_t>(t)] || (dr != 0 && dc != 0 && dr != dc && !(dr == 2 && dc == 1))) continue;
        if (p.side == 1) {
            Pos q = p;
            q.b[static_cast<size_t>(t)] = -1;
            if (in_check(q, 1)) continue;
        }
        for (int k = 0; k < 7; ++k) {
            if (!p.h[p.side][static_cast<size_t>(k)] || dead(p.side, k, t)) continue;
            bool nifu = false;
            for (int r = 0; k == 0 && r < 9; ++r) nifu = nifu || p.b[static_cast<size_t>(r * 9 + t % 9)] == (p.side ? -1 : 1);
            if (!nifu) add({-1, t, k, false});
        }
    }
    return out;
}

int hand(const Pos& p) { int n = 0; for (int x : p.h[0]) n += x; return n; }

struct Val { int len = INF, sur = 0; };

struct Solver {
    bool nominal;
    std::unordered_map<std::string, Val> memo;
    std::map<std::string, bool> mod;

    static std::string key(const Pos& p, int lim) {
        std::string k(reinterpret_cast<const char*>(p.b.data()), 81);
        for (int x : p.h[0]) k.push_back(static_cast<char>(x));
        k.push_back(static_cast<char>(p.side));
        k.push_back(static_cast<char>(lim));
        return k;
    }
    // Mate up to futile interpositions: every reply is an interposition that can be captured with the same result.
    bool modulo(const Pos& p, int depth = 0) {
        const auto ev = legal(p);
        if (ev.empty()) return true;
        if (depth > 20) return false;
        const std::string k = key(p, 0);
        if (auto it = mod.find(k); it != mod.end()) return it->second;
        bool all = true;
        for (const Mv& d : ev) {
            bool fut = false;
            if (is_inter(p, d)) {
                const Pos q = play(p, d);
                for (const Mv& c : legal(q)) {
                    if (c.from >= 0 && c.to == d.to && modulo(play(q, c), depth + 1)) { fut = true; break; }
                }
            }
            if (!fut) { all = false; break; }
        }
        return mod[k] = all;
    }
    // Interposition d is futile against length thr: captured at once, the attacker still mates within thr
    // without using the captured piece.
    bool strip(const Pos& p, const Mv& d, int thr) {
        const Pos q = play(p, d);
        for (const Mv& c : legal(q)) {
            if (c.from < 0 || c.to != d.to) continue;
            Pos r = play(q, c);
            if (legal(r).empty()) return true;
            const size_t k = static_cast<size_t>((std::abs(q.b[static_cast<size_t>(d.to)]) - 1) % 8);
            --r.h[0][k]; ++r.h[1][k];
            if (thr >= 2 && solve(r, thr).len <= thr) return true;
        }
        return false;
    }
    Val solve(const Pos& p, int lim) {
        if (p.side == 0 && lim < 1) return {};
        const std::string k = key(p, lim);
        if (auto it = memo.find(k); it != memo.end()) return it->second;
        const Val v = p.side == 0 ? attack(p, lim) : defend(p, lim);
        return memo[k] = v;
    }
    Val attack(const Pos& p, int lim) {
        const auto ch = legal(p);
        for (int n = 1; n <= lim; n += 2) {  // shortest length first; then every check of that length
            Val best;
            for (const Mv& m : ch) {
                const Val v = solve(play(p, m), n - 1);
                if (v.len + 1 <= n && (best.len == INF || v.sur < best.sur)) best = {v.len + 1, v.sur};
            }
            if (best.len < INF) return best;
        }
        return {};
    }
    Val defend(const Pos& p, int lim) {
        auto ev = legal(p, lim < 2);
        std::stable_partition(ev.begin(), ev.end(), [&](const Mv& m) { return !is_inter(p, m); });
        if (ev.empty() || (nominal && std::all_of(ev.begin(), ev.end(), [&](const Mv& m) { return is_inter(p, m); }) && modulo(p)))
            return {0, hand(p)};
        if (lim < 2) return {};
        Val best{0, INF};
        struct C { Mv d; Val v; };
        std::vector<C> in;
        for (const Mv& d : ev) {
            Val v = solve(play(p, d), lim - 1);
            if (v.len < INF) ++v.len;
            if (nominal && is_inter(p, d)) { in.push_back({d, v}); continue; }
            if (v.len == INF) return {};
            if (v.len > best.len || (v.len == best.len && v.sur < best.sur)) best = v;
        }
        if (in.empty()) return best;
        std::stable_sort(in.begin(), in.end(), [](const C& a, const C& b) { return a.v.len < b.v.len; });
        for (size_t i = 0; i < in.size();) {
            size_t j = i;
            while (j < in.size() && in[j].v.len == in[i].v.len) ++j;
            const int n = in[i].v.len, below = best.len;
            if (n == INF) {  // not mated within lim: must be futile against the final length
                for (; i < j; ++i) if (!strip(p, in[i].d, below)) return {};
                break;
            }
            if (n >= below && n > 0) {
                std::vector<C> live, tie;
                for (size_t t = i; t < j; ++t) {
                    if (strip(p, in[t].d, below)) continue;
                    live.push_back(in[t]);
                    if (n > below && !strip(p, in[t].d, n - 2)) tie.push_back(in[t]);
                }
                if (!tie.empty()) live = tie;
                for (const C& c : live) if (n > best.len || c.v.sur < best.sur) best = c.v;
            }
            i = j;
        }
        return best;
    }
};
}  // namespace

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    const int lim = argc > 2 ? std::atoi(argv[2]) : 5;
    std::string line;
    while (std::getline(std::cin, line)) {
        if (mode == "solve") {
            Pos p;
            if (!parse(line, p)) { std::cout << "bad\n"; continue; }
            Solver s{false, {}, {}}, n{true, {}, {}};
            const Val a = s.solve(p, lim), b = n.solve(p, lim);
            std::cout << "strict " << a.len << ' ' << a.sur << " | nominal " << b.len << ' ' << b.sur << std::endl;
        } else if (mode == "play") {
            Pos p;
            const size_t bar = line.find('|');
            if (bar == std::string::npos || !parse(line.substr(0, bar), p)) { std::cout << "bad\n"; continue; }
            std::istringstream is(line.substr(bar + 1));
            std::string mv, end;
            int n = 0;
            while (end.empty() && is >> mv) {
                const auto ms = legal(p);
                const auto it = std::find_if(ms.begin(), ms.end(), [&](const Mv& m) { return usi(m) == mv; });
                if (it == ms.end()) { end = "illegal@" + std::to_string(n + 1); break; }
                p = play(p, *it);
                ++n;
            }
            Solver s{true, {}, {}};
            if (end.empty()) end = p.side == 0 ? "open" : legal(p).empty() ? "mate" : s.modulo(p) ? "futile" : "open";
            std::cout << n << ' ' << hand(p) << ' ' << end << std::endl;
        } else {
            std::cerr << "usage: surplus_oracle solve MAXPLY | play\n";
            return 2;
        }
    }
}
