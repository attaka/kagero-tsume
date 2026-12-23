#!/usr/bin/env python3
"""Regression: among equally long defences the defender takes the one that leaves the attacker fewer pieces.

The NoMudaai main line used to take the one that leaves more. Expected values come from tests/surplus_oracle.cpp,
a brute-force search that shares no code with the engine; it is run again here where it is fast enough, and it
replays every printed line (legality, length, mate at the end, pieces left). Synthetic positions only.
"""
import argparse
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

# (what ties, SFEN, plies, pieces left, plies searched by the oracle here; 0 = too slow, checked offline)
CASES = [
    ("drop / drop", "6kg1/3B5/3+N4S/6B2/9/9/9/9/9 b G 1", 7, 0, 7),
    ("drop / drop, both leave pieces", "5G3/7n1/8k/9/6R2/6B2/9/9/9 b SN 1", 7, 1, 7),
    ("drop / drop at ply 4", "8k/9/8S/5R3/9/9/9/9/9 b P 1", 9, 0, 0),
    ("moving interpositions", "3s+lkS+B1/5n3/9/9/9/9/5L3/9/9 b BG 1", 3, 0, 3),
    ("interposition / king move", "9/4Bs3/6k2/9/7L1/9/9/9/9 b BL 1", 3, 0, 3),
    ("king moves at ply 2", "5B3/7k1/9/9/9/9/9/9/9 b GS 1", 3, 0, 3),
    ("king moves at ply 4", "6B1k/9/8s/8+N/8G/9/9/9/9 b G 1", 5, 0, 5),
    ("king moves at ply 4, 7 plies", "8k/8+l/8G/6S1B/9/9/9/9/9 b P 1", 7, 0, 7),
    ("king moves at ply 8", "9/7sk/8p/8+B/9/9/9/9/3R5 b 2GS 1", 9, 0, 0),
    # Reversing the comparisons alone leaves these wrong: the attacker cannot hold *every* reply to the minimum.
    ("not forced", "5g1kp/8g/7SG/4R2L1/9/9/9/9/9 b G 1", 3, 0, 3),
    ("not forced, pieces left either way", "6p1k/9/6S+lr/8N/9/9/9/9/8R b GSL 1", 3, 1, 3),
]


SAKUI = ["--shortest", "--sakui-mode", "--sakui-max-pvs", "256"]


def field(pattern, text):
    m = re.search(pattern, text)
    return m.group(1) if m else None


def check(binary, oracle, case, threads, mode):
    _, sfen, plies, left, _ = case
    out = subprocess.run([binary, "--sfen", sfen, "--threads", str(threads), "--tt-mb", "16"] + mode,
                         capture_output=True, text=True, timeout=120)
    text = out.stdout
    errors = []
    if out.returncode != 0 or "Verdict : MATE (verified=YES" not in text:
        errors.append("no verified mate")
    if "--shortest" in mode and f"plies={plies}, shortest=YES" not in text:
        errors.append("strict length")
    nominal = field(r"(NoMudaai: .*)", text) or ""
    if not (nominal.startswith(f"NoMudaai: plies={plies} ") and f" surplus_r={left} " in nominal
            and f" surplus={'YES' if left else 'NO'} " in nominal and "status=OPERATIONAL" in nominal):
        errors.append("NoMudaai: want plies=%d surplus_r=%d" % (plies, left))
    line = field(r"PV \(NoMudaai USI\): (.*)", text) or field(r"PV \(USI\): (.*)", text) or ""
    replay = subprocess.run([oracle, "play"], input=f"{sfen}|{line}\n", capture_output=True, text=True).stdout.strip()
    if replay not in (f"{plies} {left} mate", f"{plies} {left} futile"):
        errors.append(f"replay: {replay}")
    if "--sakui-mode" in mode:
        if field(r"top1_plies=(\d+)", text) != str(plies) or field(r"top1_surplus_r=(\d+)", text) != str(left):
            errors.append("sakui #1")
        if f"USI: {line}\n" not in text:
            errors.append("main line missing from the sakui list")
    return errors, text


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", default="./kagero_tsume")
    ap.add_argument("--oracle", default="build_test/surplus_oracle")
    args = ap.parse_args()
    fails = runs = 0
    for name, sfen, plies, left, limit in CASES:
        if not limit:
            continue
        got = subprocess.run([args.oracle, "solve", str(limit)], input=sfen + "\n", capture_output=True, text=True,
                             timeout=120).stdout.strip()
        ok = got.endswith(f"nominal {plies} {left}")
        runs += 1
        fails += not ok
        print(f"[{'PASS' if ok else 'FAIL'}] oracle: {name}: {got}")
    jobs = [(c, t, m) for c in CASES for t in (1, 4) for m in ([], ["--shortest"], SAKUI)]
    with ThreadPoolExecutor(2) as pool:
        results = list(pool.map(lambda j: check(args.bin, args.oracle, *j), jobs))
    for (case, threads, mode), (errors, text) in zip(jobs, results):
        runs += 1
        fails += bool(errors)
        print(f"[{'FAIL' if errors else 'PASS'}] {case[0]} {threads}T {' '.join(mode)} {'; '.join(errors)}")
        if errors:
            print(text)
    print(f"Summary: PASS={runs - fails} FAIL={fails}")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
