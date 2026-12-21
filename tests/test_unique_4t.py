#!/usr/bin/env python3
"""Regression: --unique must not report UNKNOWN(reason=none) under 4 threads.

Synthetic position. With 4 workers sharing the TT, a pn/dn sum used to saturate at INF_PN, the
root left the loop as "unsolved, no abort reason", and the branch was reported
`unresolved, reason=none` even though the node budget was nowhere near spent (about 1 run in 8).
The overflow is timing dependent, so the 4T run is repeated.
"""
import argparse
import subprocess
import sys

POS = "7nk/6pg1/5PPPP/9/9/9/9/9/9 b R2G 1"
REPEAT_4T = 8


def run(binary, threads):
    p = subprocess.run(
        [binary, "--sfen", POS, "--unique", "--threads", str(threads), "--nodes", "30000000"],
        capture_output=True, text=True, timeout=300,
    )
    return p.stdout


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", default="./kagero_tsume")
    args = ap.parse_args()
    fails = 0
    runs = [(1, 1)] + [(4, i) for i in range(REPEAT_4T)]
    for threads, i in runs:
        out = run(args.bin, threads)
        ok = "Uniqueness: UNIQUE" in out and "unknown=0" in out and "reason=none" not in out
        print(f"[{'PASS' if ok else 'FAIL'}] unique_{threads}T_run{i}")
        if not ok:
            fails += 1
            print(out)
    print(f"Summary: PASS={len(runs) - fails} FAIL={fails}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
