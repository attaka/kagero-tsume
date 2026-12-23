#!/usr/bin/env python3
"""Regression: --unique must not lose a root move whose mate passes through the root board with fewer
pieces in hand (e.g. a knight drop, sacrificed and recaptured). The root used to be on the search path
with hand dominance, so such a branch was cut as a repetition and reported as "no win". Conversely, a
move that only gets back to the root position (same hand) must not count as a win, even when the proof
crosses the root board with a different hand and is reused through TT hand dominance.

Synthetic positions; expected first moves confirmed by an independent full-reply search.
The same positions are also run through the normal and --shortest searches (unchanged by the fix).
"""
import argparse
import re
import subprocess
import sys

OPT_OFF = ["--opt-off", "hand-dom"]
CASES = [
    ("7k1/8n/6PG1/9/9/9/9/9/9 b N 1", 3, "NOT_UNIQUE"),
    ("7k1/5G3/7S1/9/3P5/9/9/9/9 b N 1", 3, "NOT_UNIQUE"),  # was reported UNIQUE
    # 3c2b mates in 7 only by returning to the root position itself: not a winning first move.
    ("6kS1/3np4/4g1+BSG/7+P+P/9/9/9/9/9 b G 1", 12, "NOT_UNIQUE"),
    # Neighbour of the above where 3c2b does mate without returning to the root.
    ("6kS1/3np4/+p3g1+BRG/6S+P+P/9/9/9/9/9 b G 1", 11, "NOT_UNIQUE"),
]


# Mate length of each case, in CASES order; same values measured before and after the fix.
PLIES = [3, 3, 1, 1]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", default="./kagero_tsume")
    args = ap.parse_args()
    fails = 0
    runs = 0
    for sfen, wins, verdict in CASES:
        for threads in (1, 4):
            for opts in ([], OPT_OFF):
                p = subprocess.run(
                    [args.bin, "--sfen", sfen, "--unique", "--threads", str(threads)] + opts,
                    capture_output=True, text=True, timeout=120,
                )
                m = re.search(r"check: (\d+) winning first move\(s\), unknown=(\d+)", p.stdout)
                ok = (p.returncode == 0 and m is not None and m.groups() == (str(wins), "0")
                      and f"Uniqueness: {verdict}\n" in p.stdout)
                runs += 1
                print(f"[{'PASS' if ok else 'FAIL'}] {sfen} {threads}T {' '.join(opts)}")
                if not ok:
                    fails += 1
                    print(p.stdout + p.stderr)
    for (sfen, _, _), plies in zip(CASES, PLIES):
        for threads in (1, 4):
            for mode, tag in (([], ""), (["--shortest"], ", shortest=YES")):
                p = subprocess.run(
                    [args.bin, "--sfen", sfen, "--threads", str(threads)] + mode,
                    capture_output=True, text=True, timeout=120,
                )
                ok = (p.returncode == 0 and "verified=NO" not in p.stdout
                      and f"Verdict : MATE (verified=YES, plies={plies}{tag})" in p.stdout)
                runs += 1
                print(f"[{'PASS' if ok else 'FAIL'}] {sfen} {threads}T {' '.join(mode)}")
                if not ok:
                    fails += 1
                    print(p.stdout + p.stderr)
    print(f"Summary: PASS={runs - fails} FAIL={fails}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
