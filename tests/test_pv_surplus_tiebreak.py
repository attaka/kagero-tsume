#!/usr/bin/env python3
"""Regression: among equally long defences the representative line must take the one that leaves the
attacker the fewest pieces in hand (RULING-08). It used to take the one that left the most, so the PV
showed a surplus although a same-length defence without surplus existed, and --eval filed genuine
same-length second solutions under "surplus".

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
    # The attacker cannot hold *every* longest defence to the minimum, so asking only for that misses the line
    # the defender prefers. In the third one both sides' best line still leaves a piece. The normal strict PV
    # compares only mates already proven, so its surplus is not checked (None).
    ("9/4Bs3/6k2/9/7L1/9/9/9/9 b BL 1", NORMAL, None, (3, 0)),
    ("9/4Bs3/6k2/9/7L1/9/9/9/9 b BL 1", SHORTEST, (3, 0), (3, 0)),
    ("5g1kp/8g/7SG/4R2L1/9/9/9/9/9 b G 1", NORMAL, None, (3, 0)),
    ("5g1kp/8g/7SG/4R2L1/9/9/9/9/9 b G 1", SHORTEST, (3, 0), (3, 0)),
    ("6p1k/9/6S+lr/8N/9/9/9/9/8R b GSL 1", NORMAL, None, (3, 1)),
    ("6p1k/9/6S+lr/8N/9/9/9/9/8R b GSL 1", SHORTEST, (3, 1), (3, 1)),
    ("3r1k3/9/9/6N+P1/4R4/9/9/9/9 b 2SP 1", NORMAL, None, (5, 0)),
    ("3r1k3/9/9/6N+P1/4R4/9/9/9/9 b 2SP 1", SHORTEST, (5, 0), (5, 0)),
    # The first line found is already the shortest and leaves one piece; another first check mates in the
    # same 5 plies and leaves none. --shortest has to compare the two.
    ("9/7k1/4p4/4+p4/3s2+R1+S/3g5/9/9/9 b 2GP 1", SHORTEST, (5, 0), (5, 0)),
]

# (sfen, first move, finding): another first move of the same length, also without surplus.
EVALS = [
    ("9/6+P1k/6r2/9/8B/9/9/9/9 b RG 1", "▲１一飛打", "same_length_yozume"),
    ("6kS1/5g3/4R2+R1/9/9/9/9/9/9 b B 1", "▲５一飛", "same_length_yozume"),
]

# Comparing same-length interpositions is optional work: it must not use up the nominal node budget and
# lose a length that fits in it (this ended with status=UNKNOWN). 1 thread, about a third of the budget.
BUDGET = ("6nk1/9/2R5p/6G2/1+B7/9/9/9/9 b SL 1",
          ["--shortest", "--nodes", "100000", "--nominal-nodes", "20000", "--nominal-ms", "60000"], "7")

# Looking for a line with fewer pieces left must keep the line already found when the budget runs out on it.
TIGHT = ("5g1kp/8g/7SG/4R2L1/9/9/9/9/9 b G 1", [(10, 2), (14, 2), (18, 2), (100000, 0)])


def run(binary, sfen, opts):
    return subprocess.run([binary, "--sfen", sfen] + opts, capture_output=True, text=True, timeout=120)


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
            ok = p.returncode == 0 and strict in (None, got_s) and got_n == nominal
            results.append(ok)
            print(f"[{'PASS' if ok else 'FAIL'}] {sfen} {' '.join(opts) or 'normal'}"
                  f" strict={got_s} (want {strict}) nominal={got_n} (want {nominal})")
    for sfen, move, kind in EVALS:
        for opts in SHORTEST:
            p = run(args.bin, sfen, opts + ["--eval"])
            m = re.search(rf"\[(\w+)\] ply=1 move={move} .*alt_surplus_r=(\d+)", p.stdout)
            ok = p.returncode == 0 and m is not None and m.groups() == (kind, "0")
            results.append(ok)
            print(f"[{'PASS' if ok else 'FAIL'}] {sfen} {' '.join(opts)} --eval {move}"
                  f" got={m and m.groups()} (want {kind}, 0)")
    sfen, opts, want = BUDGET
    p = run(args.bin, sfen, opts)
    m = re.search(r"NoMudaai: plies=(\d+) .* status=(\w+)", p.stdout)
    ok = p.returncode == 0 and m is not None and m.groups() == (want, "OPERATIONAL")
    results.append(ok)
    print(f"[{'PASS' if ok else 'FAIL'}] {sfen} nominal budget got={m and m.groups()} (want {want}, OPERATIONAL)")
    for nodes, most in TIGHT[1]:
        p = run(args.bin, TIGHT[0], ["--shortest", "--threads", "1", "--nominal-nodes", str(nodes),
                                     "--nominal-ms", "60000"])
        m = re.search(r"NoMudaai: plies=3 .* surplus_r=(\d+) status=OPERATIONAL", p.stdout)
        ok = p.returncode == 0 and m is not None and int(m.group(1)) <= most
        results.append(ok)
        print(f"[{'PASS' if ok else 'FAIL'}] {TIGHT[0]} nominal-nodes={nodes} got={m and m.groups()} (want <= {most})")
    fails = results.count(False)
    print(f"Summary: PASS={len(results) - fails} FAIL={fails}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
