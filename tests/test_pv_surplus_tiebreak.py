#!/usr/bin/env python3
"""Regression: among equally long defences the representative line must take the one that leaves the
attacker the fewest pieces in hand (RULING-08). It used to take the one that left the most, so the PV
showed a surplus although a same-length defence without surplus existed, and --eval filed genuine
same-length second solutions under "surplus". With --shortest the attacker must likewise take the
equally short check that leaves the fewest. --eval must not call a second solution better than the main
line unless one of its shortest lines really leaves fewer pieces.

Synthetic positions. The strict lengths and surplus counts were confirmed by an independent full-width
search over all checks and all replies.
"""
import argparse
import re
import subprocess
import sys

NORMAL = [[], ["--threads", "4"]]
SHORTEST = [["--shortest"], ["--shortest", "--threads", "4"]]

# (sfen, option sets, strict (plies, surplus_r), NoMudaai (plies, surplus_r))
LINES = [
    ("7k1/8l/6n1+P/4L4/9/9/9/9/9 b RS 1", NORMAL + SHORTEST, (3, 0), (3, 0)),
    ("6R2/7lk/6G2/7s1/6Gp1/9/9/9/9 b S 1", NORMAL + SHORTEST, (5, 0), (5, 0)),
    # The normal search finds 7 plies here, so --shortest takes the bounded-search line.
    ("6k2/4B4/5p3/5+B3/9/9/9/9/9 b GN 1", SHORTEST, (5, 0), (5, 0)),
    # The defence without surplus is an interposition exactly as long as the best king move or capture.
    ("6k2/9/3+R4p/4R2+p1/9/9/9/9/9 b S 1", SHORTEST, (5, 0), (5, 0)),
    # Several interpositions longer than any king move or capture tie with each other.
    ("5lR2/9/8k/9/9/7NB/9/9/9 b S 1", SHORTEST, (7, 0), (7, 0)),
    # A first check that leaves the fewest possible pieces must not stop the search for a shorter mate: this
    # was 11 plies. Normal search, 1 thread only (the length found with 4 threads depends on timing).
    ("9/9/5+Bs1k/8n/5+P3/6R2/9/9/9 b S 1", [[]], (7, 0), (5, 0)),
    # The normal search already finds the shortest length, but through a check that leaves more pieces than
    # another equally short one. The NoMudaai line is chosen separately and is not checked here.
    ("9/8k/6+S2/9/9/9/9/9/9 b BSP 1", SHORTEST, (5, 0), None),
    ("4Sn1kl/9/5P3/6G+S1/9/9/9/9/9 b GSP 1", SHORTEST, (5, 0), None),
    ("4Bl1k1/8p/9/6G2/9/9/9/9/9 b 2GLP 1", SHORTEST, (5, 1), None),
    ("4k+l3/9/6R2/9/9/9/9/9/9 b G2SN 1", SHORTEST, (7, 0), None),
]

# (sfen, ply, move, finding, alt_surplus_r): another move there with the same length as the main line, and the
# fewest pieces its shortest lines leave.
EVALS = [
    ("9/6+P1k/6r2/9/8B/9/9/9/9 b RG 1", 1, "▲１一飛打", "same_length_yozume", 0),
    ("6kS1/5g3/4R2+R1/9/9/9/9/9/9 b B 1", 1, "▲５一飛", "same_length_yozume", 0),
    # A line that leaves fewer pieces exists, but only if one side plays a longer or shorter move than it should.
    ("7k1/4B1g1p/7+l1/6+S2/3B5/9/9/9/9 b G 1", 1, "▲３二角", "same_length_yozume", 1),
    ("5G1s1/6pk1/6s2/5p1s1/8N/9/9/9/9 b RSNL 1", 5, "▲１二銀", "same_length_yozume", 2),
    ("1B2k4/3s5/2G+s1p+l2/5+S3/9/9/9/9/9 b RG 1", 3, "▲６三角", "same_length_yozume", 1),
]

# (sfen, NoMudaai (plies, surplus_r)): the NoMudaai line must be the one with the fewest pieces left among the
# lines of its length, so --eval finds no better one, and the sakui candidates include it and start with an
# equally good line.
NOMINALS = [
    ("9/5Pk2/9/6PS1/1R7/9/9/9/9 b R2S 1", (5, 0)),
    ("5b2k/9/9/6SP1/9/9/9/9/9 b G2S 1", (9, 0)),
    ("9/8k/6Gg1/5NP2/9/9/9/9/9 b GSL 1", (9, 0)),
    # The length rests on interpositions that a threshold two plies shorter would all call futile.
    ("6l2/4slk2/1R3np2/2B4+R1/7P1/9/9/9/9 b BL 1", (5, 1)),
    ("5G1g1/7gk/9/6+N+L1/9/9/7R1/9/9 b SLP 1", (5, 2)),
    # The candidate enumeration does not reach the best line by itself.
    ("9/7k1/5G3/6+S2/9/9/9/9/9 b GN 1", (7, 0)),
    # The enumeration found nothing at this length and listed 11-ply lines instead.
    ("5Sl1k/6P2/6nP1/9/9/9/2+R6/9/9 b S 1", (3, 0)),
]

# (sfen, extra options, n, start): the sakui candidates hold at least n lines as good as the NoMudaai line, that
# line among them, and none that begins with `start`, a defence that is mated sooner than the others.
CANDIDATES = [
    ("7k1/9/9/6L2/9/9/9/9/9 b RG 1", [], 2, None),
    # Off the NoMudaai line, where the checks stored with the proofs leave more pieces.
    ("9/8k/6G2/9/9/9/9/9/9 b RBP 1", [], 5, None),
    # The surplus search stops early here: a line that leaves fewer pieces must not push the NoMudaai line out.
    ("7k1/7n1/3R4S/9/1b7/9/8R/9/9 b 2L 1",
     ["--nominal-nodes", "100000", "--nominal-ms", "60000", "--sakui-max-pvs", "1"], 1, None),
    ("9/7k1/5P3/6L2/7G1/6R2/9/9/9 b BS 1", [], 1, "3d3c+ 2b1c "),
]

# Comparing same-length interpositions is optional work: it must not use up the nominal node budget and
# lose a length that fits in it (this ended with status=UNKNOWN). 1 thread, about a third of the budget.
BUDGET = ("6nk1/9/2R5p/6G2/1+B7/9/9/9/9 b SL 1",
          ["--shortest", "--nodes", "100000", "--nominal-nodes", "20000", "--nominal-ms", "60000"], "7")


def run(binary, sfen, opts):
    return subprocess.run([binary, "--sfen", sfen] + opts, capture_output=True, text=True, timeout=120)


def sakui_lines(out):
    """NoMudaai (plies, surplus_r) and line, and the candidates as (plies, surplus_r, line)."""
    n = re.search(r"NoMudaai: plies=(\d+) .* surplus_r=(\d+)", out)
    pv = re.search(r"PV \(NoMudaai USI\): (.*)", out) or re.search(r"PV \(USI\): (.*)", out)
    cands = re.findall(r"\[Sakui #\d+\] plies=(\d+) .*surplus_r=(\d+) .*\| USI: (.*)", out)
    return n and tuple(map(int, n.groups())), pv and pv[1], [(int(p), int(s), line) for p, s, line in cands]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", default="./kagero_tsume")
    args = ap.parse_args()
    results = []
    for sfen, modes, strict, nominal in LINES:
        for opts in modes:
            p = run(args.bin, sfen, opts)
            s = re.search(r"verified=YES, plies=(\d+).* surplus_r=(\d+)", p.stdout)
            n = re.search(r"NoMudaai: plies=(\d+) .* surplus_r=(\d+)", p.stdout)
            got_s = s and tuple(map(int, s.groups()))
            got_n = n and tuple(map(int, n.groups()))
            ok = p.returncode == 0 and got_s == strict and nominal in (None, got_n)
            results.append(ok)
            print(f"[{'PASS' if ok else 'FAIL'}] {sfen} {' '.join(opts) or 'normal'}"
                  f" strict={got_s} (want {strict}) nominal={got_n} (want {nominal})")
    for sfen, ply, move, kind, surplus in EVALS:
        # With 4 threads the main line may take the other of two equally good moves; then only ply 1 is fixed.
        for opts in SHORTEST if ply == 1 else SHORTEST[:1]:
            p = run(args.bin, sfen, opts + ["--eval"])
            m = re.search(rf"\[(\w+)\] ply={ply} move={move} .*alt_surplus_r=(\d+)", p.stdout)
            ok = p.returncode == 0 and m is not None and m.groups() == (kind, str(surplus))
            results.append(ok)
            print(f"[{'PASS' if ok else 'FAIL'}] {sfen} {' '.join(opts)} --eval {ply} {move}"
                  f" got={m and m.groups()} (want {kind}, {surplus})")
    for sfen, want in NOMINALS:
        for opts in SHORTEST:
            out = run(args.bin, sfen, opts + ["--eval", "--sakui-mode"]).stdout
            nominal, line, cands = sakui_lines(out)
            b = re.search(r"better_no_surplus=(\d+)", out)
            k = re.search(r"top1_plies=(\d+) .*top1_surplus_r=(\d+)", out)
            listed = line in [c[2] for c in cands]
            got = (nominal, b and int(b[1]), k and tuple(map(int, k.groups())), listed)
            ok = got == (want, 0, want, True)
            results.append(ok)
            print(f"[{'PASS' if ok else 'FAIL'}] {sfen} {' '.join(opts)} nominal, better, top1, listed={got}"
                  f" (want {(want, 0, want, True)})")
    for sfen, extra, want, start in CANDIDATES:
        for opts in SHORTEST:
            nominal, line, cands = sakui_lines(run(args.bin, sfen, opts + ["--sakui-mode"] + extra).stdout)
            equal = sum(c[:2] == nominal for c in cands)
            listed = line in [c[2] for c in cands]
            longest = start is None or not any(c[2].startswith(start) for c in cands)
            ok = equal >= want and listed and longest
            results.append(ok)
            print(f"[{'PASS' if ok else 'FAIL'}] {sfen} {' '.join(opts + extra)} candidates as good={equal}"
                  f" (want {want}+), listed={listed}, only the longest defences={longest}")
    sfen, opts, want = BUDGET
    p = run(args.bin, sfen, opts)
    m = re.search(r"NoMudaai: plies=(\d+) .* status=(\w+)", p.stdout)
    ok = p.returncode == 0 and m is not None and m.groups() == (want, "OPERATIONAL")
    results.append(ok)
    print(f"[{'PASS' if ok else 'FAIL'}] {sfen} nominal budget got={m and m.groups()} (want {want}, OPERATIONAL)")
    fails = results.count(False)
    print(f"Summary: PASS={len(results) - fails} FAIL={fails}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
