#!/usr/bin/env python3
"""
Independent Reference Oracle Test Suite, Exhaustive Small-Position Verifier,
and Differential Test Harness against Kagero-Tsume.
"""

import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT_DIR = Path(__file__).resolve().parent.parent
REPO_DIR = ROOT_DIR.parent
ORACLE_BIN = ROOT_DIR / "tsume_oracle"
KAGERO_BIN = REPO_DIR / "kagero_tsume"
TEST_CASES_PATH = ROOT_DIR / "tests" / "test_cases.json"
RESULTS_DIR = ROOT_DIR / "results"


def run_cmd(cmd, timeout=30):
    t0 = time.perf_counter()
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
    dt_ms = (time.perf_counter() - t0) * 1000.0
    return p.returncode, p.stdout, p.stderr, dt_ms


def policy_flags(policy):
    flags = []
    if not policy:
        return flags
    mapping = {
        "history_contract": "--history-contract",
        "rep_threshold": "--rep-threshold",
        "rep_key": "--rep-key",
        "white_hand": "--white-hand",
        "def_uchifuzume": "--def-uchifuzume",
        "terminal_order": "--terminal-order",
    }
    for k, flag in mapping.items():
        if k in policy:
            flags.extend([flag, str(policy[k])])
    return flags


def run_oracle_single(sfen, max_plies=5, max_nodes=2000000, policy=None,
                      prefix_moves=None, check_bounds=False, any_mate=False):
    cmd = [str(ORACLE_BIN), "--sfen", sfen, "--max-plies", str(max_plies), "--max-nodes", str(max_nodes)]
    cmd.extend(policy_flags(policy))
    if prefix_moves:
        cmd.extend(["--prefix-moves", prefix_moves])
    if check_bounds:
        cmd.append("--check-bounds")
    if any_mate:
        cmd.append("--any-mate")
    rc, out, err, dt = run_cmd(cmd, timeout=60)
    data = json.loads(out.strip()) if out.strip() else {"error": err.strip() or f"rc={rc}"}
    return rc, data, dt


def run_oracle_list_moves(sfen, policy=None, prefix_moves=None):
    cmd = [str(ORACLE_BIN), "--list-moves", "--sfen", sfen]
    cmd.extend(policy_flags(policy))
    if prefix_moves:
        cmd.extend(["--prefix-moves", prefix_moves])
    rc, out, err, _ = run_cmd(cmd, timeout=15)
    data = json.loads(out.strip()) if out.strip() else {"error": err.strip()}
    return rc, data


def run_oracle_verify_pv(sfen, pv_moves, policy=None):
    pv_str = " ".join(pv_moves) if isinstance(pv_moves, list) else pv_moves
    cmd = [str(ORACLE_BIN), "--verify-pv", "--sfen", sfen, "--pv", pv_str]
    cmd.extend(policy_flags(policy))
    rc, out, err, _ = run_cmd(cmd, timeout=15)
    data = json.loads(out.strip()) if out.strip() else {"ok": False, "detail": err.strip()}
    return rc == 0 and data.get("ok", False), data


def run_oracle_batch(sfens, max_plies=3, max_nodes=500000, policy=None):
    with tempfile.NamedTemporaryFile("w", suffix=".sfen", delete=False) as tf:
        for s in sfens:
            tf.write(s + "\n")
        tmp_path = tf.name
    try:
        cmd = [str(ORACLE_BIN), "--batch", tmp_path, "--max-plies", str(max_plies), "--max-nodes", str(max_nodes)]
        cmd.extend(policy_flags(policy))
        rc, out, err, dt = run_cmd(cmd, timeout=120)
        results = []
        for line in out.splitlines():
            line = line.strip()
            if not line:
                continue
            results.append(json.loads(line))
        return rc, results, dt
    finally:
        os.unlink(tmp_path)


def parse_kagero_output(stdout):
    verdict = "UNKNOWN"
    plies = None
    verified = None
    shortest = None
    pv = []
    m = re.search(r"Verdict\s*:\s*(\S+)", stdout)
    if m:
        verdict = m.group(1)
    mp = re.search(r"plies=(\d+)", stdout)
    if mp:
        plies = int(mp.group(1))
    mv = re.search(r"verified=(YES|NO)", stdout)
    if mv:
        verified = (mv.group(1) == "YES")
    ms = re.search(r"shortest=(YES|NO)", stdout)
    if ms:
        shortest = (ms.group(1) == "YES")
    mpv = re.search(r"PV \(USI\):\s*(.+)", stdout)
    if mpv:
        raw = mpv.group(1).strip()
        if raw and raw != "(none)":
            pv = raw.split()
    return {
        "verdict": verdict,
        "plies": plies,
        "verified": verified,
        "shortest": shortest,
        "pv": pv,
    }


def run_kagero(sfen, extra_args, nodes=200000, timeout=15):
    cmd = [str(KAGERO_BIN), "--sfen", sfen, "--nodes", str(nodes), "--tt-mb", "16"] + extra_args
    rc, out, err, dt = run_cmd(cmd, timeout=timeout)
    parsed = parse_kagero_output(out)
    parsed["rc"] = rc
    parsed["elapsed_ms"] = round(dt, 3)
    if err.strip():
        parsed["stderr"] = err.strip()
    return parsed


# ============================================================================
# Suite 1: Curated Synthetic Test Cases
# ============================================================================

def run_curated_suite():
    with open(TEST_CASES_PATH, "r", encoding="utf-8") as f:
        spec = json.load(f)

    passed = 0
    failed = 0
    failures = []
    kagero_candidates = []

    for c in spec["cases"]:
        cid = c["id"]
        sfen = c["sfen"]
        pol = c.get("policy")
        prefix = c.get("prefix_moves")
        ok = True
        reasons = []

        if c.get("expect_error"):
            rc, data, _ = run_oracle_single(sfen, max_plies=1, policy=pol)
            if rc == 0 or "error" not in data:
                ok = False
                reasons.append(f"expected error, got rc={rc}, data={data}")
        elif c.get("list_moves_only"):
            rc, data = run_oracle_list_moves(sfen, policy=pol, prefix_moves=prefix)
            if rc != 0 or "moves" not in data:
                ok = False
                reasons.append(f"list_moves failed: {data}")
            else:
                moves = set(data["moves"])
                if "forbid_move" in c and c["forbid_move"] in moves:
                    ok = False
                    reasons.append(f"forbidden move {c['forbid_move']} present in {sorted(moves)}")
                if "require_move" in c and c["require_move"] not in moves:
                    ok = False
                    reasons.append(f"required move {c['require_move']} missing from {sorted(moves)}")
        else:
            max_plies = c.get("max_plies", 5)
            max_nodes = c.get("max_nodes", 2000000)
            rc, data, _ = run_oracle_single(
                sfen, max_plies=max_plies, max_nodes=max_nodes, policy=pol, prefix_moves=prefix
            )
            if rc != 0 or "error" in data:
                ok = False
                reasons.append(f"oracle error: {data}")
            else:
                exp_v = c.get("expected_verdict")
                if exp_v and data["verdict"] != exp_v:
                    ok = False
                    reasons.append(f"verdict={data['verdict']} != expected {exp_v}")
                if "expected_plies" in c and data["plies"] != c["expected_plies"]:
                    ok = False
                    reasons.append(f"plies={data['plies']} != expected {c['expected_plies']}")
                if "expected_path_dependent" in c and data["path_dependent"] != c["expected_path_dependent"]:
                    ok = False
                    reasons.append(f"path_dependent={data['path_dependent']} != expected {c['expected_path_dependent']}")
                if "expected_abort_reason" in c and data["abort_reason"] != c["expected_abort_reason"]:
                    ok = False
                    reasons.append(f"abort_reason={data['abort_reason']} != expected {c['expected_abort_reason']}")
                if data["verdict"] == "MATE":
                    pv_ok, pv_info = run_oracle_verify_pv(sfen, data["pv"], policy=pol)
                    if not pv_ok:
                        ok = False
                        reasons.append(f"PV verification failed: {pv_info}")

                if "forbid_move" in c or "require_move" in c:
                    _, mdata = run_oracle_list_moves(sfen, policy=pol, prefix_moves=prefix)
                    moves = set(mdata.get("moves", []))
                    if "forbid_move" in c and c["forbid_move"] in moves:
                        ok = False
                        reasons.append(f"forbidden move {c['forbid_move']} listed")
                    if "require_move" in c and c["require_move"] not in moves:
                        ok = False
                        reasons.append(f"required move {c['require_move']} not listed")

                if c.get("check_bounds"):
                    brc, bdata, _ = run_oracle_single(
                        sfen, max_plies=max_plies, max_nodes=max_nodes,
                        policy=pol, prefix_moves=prefix, check_bounds=True
                    )
                    if brc != 0 or not bdata.get("monotonic", False):
                        ok = False
                        reasons.append(f"ply-boundary monotonicity failed: {bdata}")

                if c.get("kagero_diff") and ok:
                    kagero_candidates.append({
                        "id": cid,
                        "sfen": sfen,
                        "oracle_max_plies": max_plies,
                        "oracle_verdict": data["verdict"],
                        "oracle_plies": data["plies"],
                        "oracle_shortest": data["shortest_guaranteed"],
                    })

        if ok:
            passed += 1
        else:
            failed += 1
            failures.append({"id": cid, "reasons": reasons})

    return {
        "total": passed + failed,
        "passed": passed,
        "failed": failed,
        "failures": failures,
        "kagero_candidates": kagero_candidates,
    }


# ============================================================================
# Suite 2: Exhaustive Small-Position Generator & Ply-Boundary Verification
# ============================================================================

def board_to_sfen(pieces_map, hand_str):
    """pieces_map: dict[(x, y)] -> sfen_piece_str (x=0..8 file 9..1, y=0..8 rank a..i)"""
    ranks = []
    for y in range(9):
        row = []
        empty = 0
        for x in range(9):
            p = pieces_map.get((x, y))
            if p is None:
                empty += 1
            else:
                if empty > 0:
                    row.append(str(empty))
                    empty = 0
                row.append(p)
        if empty > 0:
            row.append(str(empty))
        ranks.append("".join(row))
    return "/".join(ranks) + f" b {hand_str} 1"


def generate_exhaustive_small_sfens():
    """
    Systematically enumerate synthetic small corner positions in the 3x3 corner
    (files 1..3 => x in {6,7,8}, ranks a..c => y in {0,1,2}):
      - White king at 1a (8,0) or 2a (7,0)
      - Optional white corner blocker (l at 2a/1a/3a or p at 2b/3b)
      - 1 or 2 black attacking pieces on rank c (y=2) or b (y=1): G, S, B, R
      - Black hand in {"-", "G", "S", "P", "2G"}
    Returns deduplicated candidate SFEN list (strictly validated by oracle).
    """
    sfens = []
    seen = set()

    # Family 1: King at 1a (8,0), optional blocker at 2a (7,0) in {None, 'l'},
    # optional blocker at 2b (7,1) in {None, 'p'},
    # 1 black piece at {2c(7,2), 1c(8,2), 3c(6,2)} in {'G', 'S', 'B'},
    # hand in {'-', 'G', 'S', 'P'}
    for blk_2a in [None, "l"]:
        for blk_2b in [None, "p"]:
            for pos1 in [(7, 2), (8, 2), (6, 2)]:
                for pt1 in ["G", "S", "B"]:
                    for hand in ["-", "G", "S", "P"]:
                        b = {(8, 0): "k", pos1: pt1}
                        if blk_2a:
                            b[(7, 0)] = blk_2a
                        if blk_2b:
                            b[(7, 1)] = blk_2b
                        s = board_to_sfen(b, hand)
                        if s not in seen:
                            seen.add(s)
                            sfens.append(s)

    # Family 2: King at 2a (7,0), white lance at 1a (8,0), optional white lance at 3a (6,0),
    # 1 black piece at {2c(7,2), 3c(6,2)} in {'G', 'S'},
    # hand in {'-', 'G', 'S', 'P', '2G'}
    for blk_3a in [None, "l"]:
        for pos1 in [(7, 2), (6, 2)]:
            for pt1 in ["G", "S"]:
                for hand in ["-", "G", "S", "P", "2G"]:
                    b = {(7, 0): "k", (8, 0): "l", pos1: pt1}
                    if blk_3a:
                        b[(6, 0)] = blk_3a
                    s = board_to_sfen(b, hand)
                    if s not in seen:
                        seen.add(s)
                        sfens.append(s)

    # Family 3: Two black pieces on rank c around king at 1a (8,0) with white lance at 2a (7,0)
    for pt1 in ["G", "S"]:
        for pt2 in ["G", "S", "B"]:
            for hand in ["-", "G", "P"]:
                b = {(8, 0): "k", (7, 0): "l", (7, 2): pt1, (8, 2): pt2}
                s = board_to_sfen(b, hand)
                if s not in seen:
                    seen.add(s)
                    sfens.append(s)

    # Family 4: Corner 3-ply sacrifice/chase family (king at 1a, attacker on rank c/d, 2-piece hands)
    for blk_2b in [None, "p"]:
        for pos1 in [(7, 3), (8, 3), (6, 2)]:
            for pt1 in ["G", "S"]:
                for hand in ["2G", "GS", "RG", "RP"]:
                    b = {(8, 0): "k", (7, 0): "l", pos1: pt1}
                    if blk_2b:
                        b[(7, 1)] = blk_2b
                    s = board_to_sfen(b, hand)
                    if s not in seen:
                        seen.add(s)
                        sfens.append(s)

    return sfens


def run_exhaustive_suite():
    raw_sfens = generate_exhaustive_small_sfens()
    rc1, res1, dt1 = run_oracle_batch(raw_sfens, max_plies=1, max_nodes=200000)
    rc3, res3, dt3 = run_oracle_batch(raw_sfens, max_plies=3, max_nodes=500000)

    valid_count = 0
    invalid_filtered = 0
    counts_d3 = {"MATE_1": 0, "MATE_3": 0, "BOUNDED_NO_MATE": 0, "UNBOUNDED_NO_MATE": 0, "UNKNOWN": 0}
    boundary_violations = []
    pv_checked = 0
    pv_failures = []

    by_bucket = {"MATE_1": [], "MATE_3": [], "UNBOUNDED_NO_MATE": [], "BOUNDED_NO_MATE": []}

    for r1, r3 in zip(res1, res3):
        if "error" in r1 or "error" in r3:
            invalid_filtered += 1
            continue
        valid_count += 1
        sfen = r3["sfen"]
        v1 = r1["verdict"]
        v3 = r3["verdict"]

        if v3 == "MATE":
            if r3["plies"] == 1:
                counts_d3["MATE_1"] += 1
                by_bucket["MATE_1"].append(r3)
                if v1 != "MATE" or r1["plies"] != 1:
                    boundary_violations.append({"sfen": sfen, "reason": f"d=3 MATE(1) but d=1 {v1}({r1['plies']})"})
            elif r3["plies"] == 3:
                counts_d3["MATE_3"] += 1
                by_bucket["MATE_3"].append(r3)
                if v1 != "BOUNDED_NO_MATE":
                    boundary_violations.append({"sfen": sfen, "reason": f"d=3 MATE(3) but d=1 {v1}"})
            else:
                boundary_violations.append({"sfen": sfen, "reason": f"unexpected plies={r3['plies']} at d=3"})

            # Independently verify PV
            pv_ok, pv_info = run_oracle_verify_pv(sfen, r3["pv"])
            pv_checked += 1
            if not pv_ok:
                pv_failures.append({"sfen": sfen, "pv": r3["pv"], "info": pv_info})
        elif v3 == "BOUNDED_NO_MATE":
            counts_d3["BOUNDED_NO_MATE"] += 1
            by_bucket["BOUNDED_NO_MATE"].append(r3)
            if v1 == "MATE" or v1 == "UNBOUNDED_NO_MATE":
                boundary_violations.append({"sfen": sfen, "reason": f"d=3 BOUNDED_NO_MATE but d=1 {v1}"})
        elif v3 == "UNBOUNDED_NO_MATE":
            counts_d3["UNBOUNDED_NO_MATE"] += 1
            by_bucket["UNBOUNDED_NO_MATE"].append(r3)
            if v1 == "MATE":
                boundary_violations.append({"sfen": sfen, "reason": f"d=3 UNBOUNDED_NO_MATE but d=1 MATE"})
        else:
            counts_d3["UNKNOWN"] += 1

        # Also check reverse direction: UNBOUNDED_NO_MATE at d=1 must stay UNBOUNDED_NO_MATE at d=3
        if v1 == "UNBOUNDED_NO_MATE" and v3 != "UNBOUNDED_NO_MATE":
            boundary_violations.append({"sfen": sfen, "reason": f"d=1 UNBOUNDED_NO_MATE but d=3 {v3}"})

    return {
        "raw_candidates": len(raw_sfens),
        "valid_positions": valid_count,
        "invalid_filtered": invalid_filtered,
        "elapsed_d1_ms": round(dt1, 2),
        "elapsed_d3_ms": round(dt3, 2),
        "counts_d3": counts_d3,
        "pv_checked": pv_checked,
        "pv_failures": pv_failures,
        "boundary_violations": boundary_violations,
        "by_bucket": by_bucket,
    }


# ============================================================================
# Suite 3: Differential Testing Against Kagero-Tsume
# ============================================================================

def run_differential_suite(curated_candidates, exhaustive_buckets, sample_per_bucket=25):
    if not KAGERO_BIN.exists():
        return {"skipped": True, "reason": f"{KAGERO_BIN} not found"}

    # Build deduplicated differential corpus
    corpus = []
    seen = set()
    for c in curated_candidates:
        if c["sfen"] not in seen:
            seen.add(c["sfen"])
            corpus.append(c)

    for bucket_name in ["MATE_1", "MATE_3", "UNBOUNDED_NO_MATE", "BOUNDED_NO_MATE"]:
        items = exhaustive_buckets.get(bucket_name, [])
        # Evenly spaced deterministic sample
        if len(items) <= sample_per_bucket:
            chosen = items
        else:
            step = len(items) / sample_per_bucket
            chosen = [items[int(i * step)] for i in range(sample_per_bucket)]
        for idx, r in enumerate(chosen):
            if r["sfen"] not in seen:
                seen.add(r["sfen"])
                corpus.append({
                    "id": f"EX_{bucket_name}_{idx+1:02d}",
                    "sfen": r["sfen"],
                    "oracle_max_plies": r["max_plies"],
                    "oracle_verdict": r["verdict"],
                    "oracle_plies": r["plies"],
                    "oracle_shortest": r["shortest_guaranteed"],
                })

    modes = [
        ("1T_default", ["--no-nominal", "--threads", "1"]),
        ("1T_shortest", ["--shortest", "--no-nominal", "--threads", "1"]),
        ("4T_shortest", ["--shortest", "--no-nominal", "--threads", "4"]),
        ("1T_no_staged_inter", ["--shortest", "--no-nominal", "--no-staged-inter", "--threads", "1"]),
    ]

    summary = {
        "corpus_size": len(corpus),
        "modes": {},
        "total_runs": 0,
        "total_pvs_verified": 0,
        "false_mates": [],
        "false_no_mates": [],
        "shortest_ply_mismatches": [],
        "bound_contradictions": [],
        "illegal_pvs": [],
    }

    for mode_name, extra_args in modes:
        is_shortest = ("--shortest" in extra_args)
        mode_stats = {
            "checked": 0,
            "mate": 0,
            "no_mate": 0,
            "unknown": 0,
            "pvs_verified": 0,
            "mismatches": 0,
        }
        for item in corpus:
            sfen = item["sfen"]
            ov = item["oracle_verdict"]
            op = item["oracle_plies"]
            omax = item["oracle_max_plies"]

            kres = run_kagero(sfen, extra_args, nodes=200000, timeout=15)
            summary["total_runs"] += 1
            mode_stats["checked"] += 1

            kv = kres["verdict"]
            kp = kres["plies"]
            if kv == "MATE":
                mode_stats["mate"] += 1
            elif kv == "NO_MATE":
                mode_stats["no_mate"] += 1
            else:
                mode_stats["unknown"] += 1

            # 1. Independently verify EVERY Kagero PV with oracle's independent move generator
            if kv == "MATE" and kres["pv"]:
                pv_ok, pv_info = run_oracle_verify_pv(sfen, kres["pv"])
                summary["total_pvs_verified"] += 1
                mode_stats["pvs_verified"] += 1
                if not pv_ok:
                    mode_stats["mismatches"] += 1
                    summary["illegal_pvs"].append({
                        "mode": mode_name, "id": item["id"], "sfen": sfen,
                        "kagero_pv": kres["pv"], "detail": pv_info
                    })

            # 2. Verdict & ply soundness checks
            if ov == "MATE" and item.get("oracle_shortest", False):
                if kv == "NO_MATE":
                    mode_stats["mismatches"] += 1
                    summary["false_no_mates"].append({
                        "mode": mode_name, "id": item["id"], "sfen": sfen,
                        "oracle_plies": op, "kagero": kres
                    })
                elif kv == "MATE":
                    if is_shortest and kp != op:
                        mode_stats["mismatches"] += 1
                        summary["shortest_ply_mismatches"].append({
                            "mode": mode_name, "id": item["id"], "sfen": sfen,
                            "oracle_plies": op, "kagero_plies": kp, "kagero_pv": kres["pv"]
                        })
                    elif (not is_shortest) and (kp is None or kp < op or kp % 2 == 0):
                        mode_stats["mismatches"] += 1
                        summary["shortest_ply_mismatches"].append({
                            "mode": mode_name, "id": item["id"], "sfen": sfen,
                            "oracle_plies": op, "kagero_plies": kp, "note": "upper bound < exact shortest or even"
                        })
            elif ov == "UNBOUNDED_NO_MATE":
                if kv == "MATE":
                    mode_stats["mismatches"] += 1
                    summary["false_mates"].append({
                        "mode": mode_name, "id": item["id"], "sfen": sfen,
                        "kagero": kres
                    })
            elif ov == "BOUNDED_NO_MATE":
                if kv == "MATE" and kp is not None and kp <= omax:
                    mode_stats["mismatches"] += 1
                    summary["bound_contradictions"].append({
                        "mode": mode_name, "id": item["id"], "sfen": sfen,
                        "oracle_max_plies": omax, "kagero_plies": kp, "kagero_pv": kres["pv"]
                    })

        summary["modes"][mode_name] = mode_stats

    return summary


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--sample-per-bucket", type=int, default=25)
    parser.add_argument("--skip-kagero", action="store_true")
    args = parser.parse_args()

    if not ORACLE_BIN.exists():
        print(f"ERROR: {ORACLE_BIN} not found. Run `make` in oracle/ first.", file=sys.stderr)
        sys.exit(2)

    RESULTS_DIR.mkdir(parents=True, exist_ok=True)
    t_start = time.perf_counter()

    print("=== [1/3] Curated Synthetic Test Suite ===")
    curated = run_curated_suite()
    print(f"Curated: {curated['passed']}/{curated['total']} PASS")
    if curated["failures"]:
        for f in curated["failures"]:
            print(f"  [FAIL] {f['id']}: {f['reasons']}")

    print("\n=== [2/3] Exhaustive Small-Position Verification ===")
    exhaustive = run_exhaustive_suite()
    print(
        f"Enumerated: {exhaustive['raw_candidates']} candidates -> "
        f"{exhaustive['valid_positions']} valid ({exhaustive['invalid_filtered']} invalid filtered)"
    )
    print(f"Verdict distribution (d=3): {exhaustive['counts_d3']}")
    print(
        f"Timing: d=1 {exhaustive['elapsed_d1_ms']} ms, d=3 {exhaustive['elapsed_d3_ms']} ms | "
        f"PV verified: {exhaustive['pv_checked']} (failures={len(exhaustive['pv_failures'])}) | "
        f"Boundary violations: {len(exhaustive['boundary_violations'])}"
    )
    if exhaustive["boundary_violations"]:
        for v in exhaustive["boundary_violations"][:10]:
            print(f"  [BOUNDARY FAIL] {v}")

    diff = {"skipped": True}
    if not args.skip_kagero:
        print("\n=== [3/3] Differential Testing vs Kagero-Tsume ===")
        diff = run_differential_suite(
            curated["kagero_candidates"],
            exhaustive["by_bucket"],
            sample_per_bucket=args.sample_per_bucket,
        )
        if diff.get("skipped"):
            print(f"Skipped: {diff.get('reason')}")
        else:
            print(f"Corpus: {diff['corpus_size']} positions x 4 modes = {diff['total_runs']} runs")
            for mname, ms in diff["modes"].items():
                print(
                    f"  {mname:20s}: checked={ms['checked']}, MATE={ms['mate']}, "
                    f"NO_MATE={ms['no_mate']}, UNKNOWN={ms['unknown']}, "
                    f"PVs_verified={ms['pvs_verified']}, mismatches={ms['mismatches']}"
                )
            print(
                f"Totals: false_mates={len(diff['false_mates'])}, "
                f"false_no_mates={len(diff['false_no_mates'])}, "
                f"shortest_ply_mismatches={len(diff['shortest_ply_mismatches'])}, "
                f"bound_contradictions={len(diff['bound_contradictions'])}, "
                f"illegal_pvs={len(diff['illegal_pvs'])}"
            )

    total_sec = round(time.perf_counter() - t_start, 2)
    report = {
        "elapsed_sec": total_sec,
        "curated": {k: v for k, v in curated.items() if k != "kagero_candidates"},
        "exhaustive": {k: v for k, v in exhaustive.items() if k != "by_bucket"},
        "differential": diff,
    }
    out_path = RESULTS_DIR / "latest_verification.json"
    with open(out_path, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2, ensure_ascii=False)
    print(f"\nSaved JSON summary -> {out_path} (total {total_sec}s)")

    # Exit non-zero if any failure occurred
    has_fail = (
        curated["failed"] > 0
        or len(exhaustive["boundary_violations"]) > 0
        or len(exhaustive["pv_failures"]) > 0
        or (
            not diff.get("skipped", False)
            and (
                len(diff["false_mates"]) > 0
                or len(diff["false_no_mates"]) > 0
                or len(diff["shortest_ply_mismatches"]) > 0
                or len(diff["bound_contradictions"]) > 0
                or len(diff["illegal_pvs"]) > 0
            )
        )
    )
    sys.exit(1 if has_fail else 0)


if __name__ == "__main__":
    main()
