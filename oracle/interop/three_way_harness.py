#!/usr/bin/env python3
"""
TASK-12: Three-Way Differential Verification Harness (KT / RT / Independent Oracle).

Architecture:
- Zero modifications to Kagero-Tsume (`src/`) or rust-tsume (`rust-tsume/src/`).
- Builds an external Rust adapter binary in `/tmp/rt_oracle_adapter` that depends
  read-only on `/Users/ataka/rust-tsume/rust-tsume` via Cargo path dependency
  (`CARGO_TARGET_DIR=/tmp/rt_oracle_adapter_target`).
- Executes three suites:
  Suite A: 3-way verdict agreement (KT vs RT vs Oracle) on policy-invariant
           forced-mate and no-mate positions.
  Suite B: Rule-profile boundary separation (`remaining` vs `explicit` defender hand),
           verifying KT == Oracle(remaining) and RT == Oracle(explicit).
  Suite C: 3-way independent legal move-generation equivalence (C++ Oracle vs
           Python independent_shogi vs Rust rust-tsume) across 100 deterministic
           positions (50 OR checking + 50 AND evasion, including uchifuzume cases).
"""

import json
import os
import random
import subprocess
import sys
import time
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

ROOT_DIR = Path(__file__).resolve().parent.parent
REPO_DIR = ROOT_DIR.parent
ORACLE_BIN = ROOT_DIR / "tsume_oracle"
KAGERO_BIN = REPO_DIR / "kagero_tsume"
RT_CRATE_DIR = Path("/Users/ataka/rust-tsume/rust-tsume")
ADAPTER_DIR = Path("/tmp/rt_oracle_adapter")
ADAPTER_TARGET = Path("/tmp/rt_oracle_adapter_target")
ADAPTER_BIN = ADAPTER_TARGET / "release" / "rt_oracle_adapter"

TESTS_DIR = ROOT_DIR / "tests"
VERIFIER_DIR = ROOT_DIR / "verifier"
sys.path.insert(0, str(TESTS_DIR))
sys.path.insert(0, str(VERIFIER_DIR))

from independent_shogi import (  # noqa: E402
    in_check,
    legal_tsume_checks,
    legal_tsume_evasions,
    parse_sfen_strict,
)
from run_oracle_suite import parse_kagero_output  # noqa: E402


ADAPTER_CARGO_TOML = f"""[package]
name = "rt_oracle_adapter"
version = "0.1.0"
edition = "2021"

[dependencies]
rust-tsume = {{ path = "{RT_CRATE_DIR}" }}
"""

ADAPTER_MAIN_RS = r"""use rust_tsume::board::Board;
use rust_tsume::control::Control;
use rust_tsume::movegen::{checking_moves, evasion_moves};
use rust_tsume::proof::verify_proof_dag_strict;
use rust_tsume::tt_dfpn::{TtSolver, TtVerifiedVerdict};
use std::env;
use std::time::Instant;

fn json_escape(s: &str) -> String {
    let mut out = String::with_capacity(s.len());
    for ch in s.chars() {
        match ch {
            '"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\r' => out.push_str("\\r"),
            '\t' => out.push_str("\\t"),
            c => out.push(c),
        }
    }
    out
}

fn format_str_array(items: &[String]) -> String {
    let mut out = String::from("[");
    for (i, s) in items.iter().enumerate() {
        if i > 0 {
            out.push(',');
        }
        out.push('"');
        out.push_str(&json_escape(s));
        out.push('"');
    }
    out.push(']');
    out
}

fn main() {
    let args: Vec<String> = env::args().collect();
    if args.len() < 3 {
        eprintln!("Usage: rt_oracle_adapter (--list-checks | --list-evasions | --solve) <sfen> [--budget N] [--tt-mb M]");
        std::process::exit(2);
    }
    let mode = args[1].as_str();
    let sfen = args[2].as_str();
    let mut budget: u64 = 500_000;
    let mut tt_mb: usize = 16;
    let mut i = 3;
    while i < args.len() {
        if args[i] == "--budget" && i + 1 < args.len() {
            budget = args[i + 1].parse().unwrap_or(500_000);
            i += 2;
        } else if args[i] == "--tt-mb" && i + 1 < args.len() {
            tt_mb = args[i + 1].parse().unwrap_or(16);
            i += 2;
        } else {
            i += 1;
        }
    }

    let board = match Board::from_sfen(sfen) {
        Ok(b) => b,
        Err(e) => {
            println!("{{\"ok\":false,\"error\":\"{}\"}}", json_escape(&e));
            return;
        }
    };

    match mode {
        "--list-checks" => {
            let mut mvs: Vec<String> = checking_moves(&board).iter().map(|m| m.to_usi()).collect();
            mvs.sort();
            mvs.dedup();
            println!("{{\"ok\":true,\"moves\":{}}}", format_str_array(&mvs));
        }
        "--list-evasions" => {
            let (real, inter) = evasion_moves(&board);
            let mut mvs: Vec<String> = real
                .iter()
                .chain(inter.iter())
                .map(|m| m.to_usi())
                .collect();
            mvs.sort();
            mvs.dedup();
            println!("{{\"ok\":true,\"moves\":{}}}", format_str_array(&mvs));
        }
        "--solve" => {
            let t0 = Instant::now();
            let mut solver = TtSolver::new(tt_mb);
            solver.configure(true, true, budget, None, None);
            let mut ctl = Control::new(None, None, Some(budget));
            match solver.solve_verified(&board, &mut ctl) {
                Ok(stats) => {
                    let ms = t0.elapsed().as_secs_f64() * 1000.0;
                    match stats.verdict {
                        TtVerifiedVerdict::Mate(dag) => {
                            let mut vctl = Control::unlimited();
                            let vp = verify_proof_dag_strict(&board, &dag, board.turn, &mut vctl)
                                .ok()
                                .flatten();
                            let ub = vp.as_ref().map(|x| x.upper_bound).unwrap_or(0);
                            let pv: Vec<String> = vp
                                .as_ref()
                                .map(|x| x.pv.iter().map(|m| m.to_usi()).collect())
                                .unwrap_or_default();
                            println!(
                                "{{\"ok\":true,\"verdict\":\"MATE\",\"upper_bound\":{},\"pv\":{},\"nodes\":{},\"elapsed_ms\":{:.2}}}",
                                ub,
                                format_str_array(&pv),
                                stats.raw.visits,
                                ms
                            );
                        }
                        TtVerifiedVerdict::NoMate(cert) => {
                            println!(
                                "{{\"ok\":true,\"verdict\":\"NO_MATE\",\"cert_nodes\":{},\"nodes\":{},\"elapsed_ms\":{:.2}}}",
                                cert.len(),
                                stats.raw.visits,
                                ms
                            );
                        }
                        TtVerifiedVerdict::Unknown => {
                            println!(
                                "{{\"ok\":true,\"verdict\":\"UNKNOWN\",\"nodes\":{},\"elapsed_ms\":{:.2}}}",
                                stats.raw.visits, ms
                            );
                        }
                    }
                }
                Err(reason) => {
                    let ms = t0.elapsed().as_secs_f64() * 1000.0;
                    println!(
                        "{{\"ok\":true,\"verdict\":\"UNKNOWN\",\"stop_reason\":\"{:?}\",\"elapsed_ms\":{:.2}}}",
                        reason, ms
                    );
                }
            }
        }
        _ => {
            eprintln!("Unknown mode: {mode}");
            std::process::exit(2);
        }
    }
}
"""


def build_rt_adapter() -> Path:
    if not RT_CRATE_DIR.exists():
        raise RuntimeError(f"rust-tsume crate not found at {RT_CRATE_DIR}")
    (ADAPTER_DIR / "src").mkdir(parents=True, exist_ok=True)
    cargo_toml = ADAPTER_DIR / "Cargo.toml"
    main_rs = ADAPTER_DIR / "src" / "main.rs"
    if not cargo_toml.exists() or cargo_toml.read_text(encoding="utf-8") != ADAPTER_CARGO_TOML:
        cargo_toml.write_text(ADAPTER_CARGO_TOML, encoding="utf-8")
    if not main_rs.exists() or main_rs.read_text(encoding="utf-8") != ADAPTER_MAIN_RS:
        main_rs.write_text(ADAPTER_MAIN_RS, encoding="utf-8")

    env = os.environ.copy()
    cargo_bin_dir = Path("/Users/ataka/.cargo/bin")
    if cargo_bin_dir.exists():
        env["PATH"] = f"{cargo_bin_dir}:{env.get('PATH', '')}"
        env.setdefault("CARGO_HOME", "/Users/ataka/.cargo")
        env.setdefault("RUSTUP_HOME", "/Users/ataka/.rustup")
    env["CARGO_TARGET_DIR"] = str(ADAPTER_TARGET)
    cargo_exe = str(cargo_bin_dir / "cargo") if (cargo_bin_dir / "cargo").exists() else "cargo"
    cmd = [cargo_exe, "build", "--release", "--offline", "--manifest-path", str(cargo_toml)]
    p = subprocess.run(cmd, capture_output=True, text=True, env=env, timeout=180)
    if p.returncode != 0:
        raise RuntimeError(f"Failed to build rt_oracle_adapter:\n{p.stderr}")
    if not ADAPTER_BIN.exists():
        raise RuntimeError(f"Adapter binary missing at {ADAPTER_BIN}")
    return ADAPTER_BIN


def run_rt(mode: str, sfen: str, budget: int = 500_000) -> Dict[str, Any]:
    cmd = [str(ADAPTER_BIN), mode, sfen, "--budget", str(budget), "--tt-mb", "16"]
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    if p.returncode != 0:
        raise RuntimeError(f"rt_oracle_adapter error: {p.stderr}")
    return json.loads(p.stdout)


def run_oracle_solve(sfen: str, max_plies: int, def_hand: str = "remaining") -> Dict[str, Any]:
    cmd = [
        str(ORACLE_BIN),
        "--sfen", sfen,
        "--max-plies", str(max_plies),
        "--max-nodes", "500000",
        "--white-hand", def_hand,
    ]
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    return json.loads(p.stdout)


def run_oracle_moves(sfen: str, is_or: bool, def_hand: str = "explicit") -> List[str]:
    cmd = [
        str(ORACLE_BIN),
        "--sfen", sfen,
        "--list-moves",
        "--white-hand", def_hand,
    ]
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=15)
    data = json.loads(p.stdout)
    if not data.get("ok", True) and "error" in data:
        raise RuntimeError(f"oracle --list-moves error on {sfen}: {data['error']}")
    return sorted(data["moves"])


def run_kagero(sfen: str) -> Dict[str, Any]:
    cmd = [
        str(KAGERO_BIN),
        "--sfen", sfen,
        "--shortest", "--no-nominal",
        "--threads", "1",
        "--nodes", "500000",
        "--tt-mb", "16",
    ]
    t0 = time.perf_counter()
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
    dt_ms = round((time.perf_counter() - t0) * 1000.0, 2)
    res = parse_kagero_output(p.stdout)
    res["elapsed_ms"] = dt_ms
    return res


def normalize_verdict(v: str) -> str:
    if v == "MATE":
        return "MATE"
    if v in ("NO_MATE", "UNBOUNDED_NO_MATE"):
        return "NO_MATE"
    return v


# Suite A: Policy-invariant cases (no interposition ambiguity or explicit==remaining)
SUITE_A_CASES = [
    {"id": "A01_mate1_gold_head", "sfen": "4k4/9/4P4/9/9/9/9/9/9 b G 1", "max_plies": 5, "expect": "MATE", "expect_plies": 1},
    {"id": "A02_mate1_rook_drop", "sfen": "7pk/9/7PP/9/9/9/9/9/9 b R 1", "max_plies": 5, "expect": "MATE", "expect_plies": 1},
    {"id": "A03_mate3_avoid_uchi_explicit_p", "sfen": "7kl/9/7G1/9/9/9/9/9/9 b RPp 1", "max_plies": 5, "expect": "MATE", "expect_plies": 3},
    {"id": "A04_mate3_corridor", "sfen": "9/9/9/9/9/9/GG+L+L+N+N+S+SG/PPPPPPPPP/1k1G1R3 b - 1", "max_plies": 5, "expect": "MATE", "expect_plies": 3},
    {"id": "A05_mate5_corridor", "sfen": "9/9/9/9/9/9/GG+L+L+N+N+S+SG/PPPPPPPPP/2k1G1R2 b - 1", "max_plies": 7, "expect": "MATE", "expect_plies": 5},
    {"id": "A06_mate7_corridor", "sfen": "9/9/9/9/9/9/GG+L+L+N+N+S+SG/PPPPPPPPP/3k1G1R1 b - 1", "max_plies": 9, "expect": "MATE", "expect_plies": 7},
    {"id": "A07_mate9_corridor", "sfen": "9/9/9/9/9/9/GG+L+L+N+N+S+SG/PPPPPPPPP/4k1G1R b - 1", "max_plies": 11, "expect": "MATE", "expect_plies": 9},
    {"id": "A08_mate11_corridor", "sfen": "9/9/9/9/9/9/GG+L+L+N+N+S+SG/PPPPPPPPP/5k1GR b - 1", "max_plies": 13, "expect": "MATE", "expect_plies": 11},
    {"id": "A09_uchifuzume_nomate", "sfen": "4k4/9/4P4/9/9/9/9/9/9 b P 1", "max_plies": 5, "expect": "NO_MATE"},
    {"id": "A10_no_check_nomate", "sfen": "4k4/9/9/9/9/9/9/9/9 b - 1", "max_plies": 5, "expect": "NO_MATE"},
    {"id": "A11_bare_knight_nomate", "sfen": "4k4/9/9/9/9/9/9/9/9 b N 1", "max_plies": 5, "expect": "NO_MATE"},
    {"id": "A12_dual_king_mate1", "sfen": "4k4/9/4P4/9/9/9/9/9/4K4 b G 1", "max_plies": 5, "expect": "MATE", "expect_plies": 1},
    {"id": "A13_dual_king_nomate", "sfen": "4k4/9/4P4/9/9/9/9/9/4K4 b P 1", "max_plies": 5, "expect": "NO_MATE"},
    {"id": "A14_promotion_mate1", "sfen": "7lk/6P2/7PP/9/9/9/9/9/9 b G 1", "max_plies": 5, "expect": "MATE", "expect_plies": 1},
]

# Suite B: Remaining vs Explicit defender-hand boundary cases
SUITE_B_CASES = [
    {
        "id": "B01_distant_rook_drop_explicit_mate1_remaining_nomate",
        "sfen": "7pk/9/7P1/9/9/9/9/9/9 b R 1",
        "desc": "Empty defender SFEN hand: explicit=MATE(1) via R*1b/R*1c..1i; remaining=NO_MATE (defender can interpose with remaining pieces)",
        "max_plies": 5,
        "expect_remaining": "NO_MATE",
        "expect_explicit": "MATE",
    },
    {
        "id": "B02_distant_lance_drop_explicit_mate1_remaining_nomate",
        "sfen": "7pk/9/7P1/9/9/9/9/9/9 b L 1",
        "desc": "Empty defender SFEN hand: explicit=MATE(1) via L*1c..1i; remaining=NO_MATE (defender interposes)",
        "max_plies": 5,
        "expect_remaining": "NO_MATE",
        "expect_explicit": "MATE",
    },
    {
        "id": "B03_distant_rook_with_explicit_pawn_both_nomate",
        "sfen": "7pk/9/7P1/9/9/9/9/9/9 b Rp 1",
        "desc": "Defender explicitly holds pawn 'p': interposition available in both remaining and explicit -> both NO_MATE",
        "max_plies": 5,
        "expect_remaining": "NO_MATE",
        "expect_explicit": "NO_MATE",
    },
    {
        "id": "B04_avoid_uchi_remaining_mate3_vs_explicit_mate1",
        "sfen": "7kl/9/7G1/9/9/9/9/9/9 b RP 1",
        "desc": "Empty defender SFEN hand: explicit=MATE(1) via distant R*4a; remaining=MATE(3) due to interposition",
        "max_plies": 5,
        "expect_remaining": "MATE",
        "expect_explicit": "MATE",
        "expect_rem_plies": 3,
        "expect_exp_plies": 1,
    },
]


def run_suite_a() -> Dict[str, Any]:
    cases = []
    failures = []
    for c in SUITE_A_CASES:
        if c["expect"] == "SKIP":
            continue
        sfen = c["sfen"]
        o_rem = run_oracle_solve(sfen, c["max_plies"], "remaining")
        o_exp = run_oracle_solve(sfen, c["max_plies"], "explicit")
        kt = run_kagero(sfen)
        rt = run_rt("--solve", sfen)

        v_o_rem = normalize_verdict(o_rem["verdict"])
        v_o_exp = normalize_verdict(o_exp["verdict"])
        v_kt = normalize_verdict(kt["verdict"])
        v_rt = normalize_verdict(rt["verdict"])

        ok = (v_o_rem == c["expect"] and v_o_exp == c["expect"] and v_kt == c["expect"] and v_rt == c["expect"])
        if c["expect"] == "MATE":
            ep = c["expect_plies"]
            ok = ok and (o_rem.get("plies") == ep) and (o_exp.get("plies") == ep) and (kt.get("plies") == ep)
            ok = ok and (rt.get("upper_bound", 0) >= ep)

        rec = {
            "id": c["id"],
            "sfen": sfen,
            "expect": c["expect"],
            "oracle_rem": {"verdict": v_o_rem, "plies": o_rem.get("plies")},
            "oracle_exp": {"verdict": v_o_exp, "plies": o_exp.get("plies")},
            "kt": {"verdict": v_kt, "plies": kt.get("plies"), "ms": kt.get("elapsed_ms")},
            "rt": {"verdict": v_rt, "upper_bound": rt.get("upper_bound"), "ms": rt.get("elapsed_ms")},
            "pass": ok,
        }
        cases.append(rec)
        if not ok:
            failures.append(rec)
    return {
        "total": len(cases),
        "passed": len(cases) - len(failures),
        "failed": len(failures),
        "cases": cases,
    }


def run_suite_b() -> Dict[str, Any]:
    cases = []
    failures = []
    for c in SUITE_B_CASES:
        sfen = c["sfen"]
        o_rem = run_oracle_solve(sfen, c["max_plies"], "remaining")
        o_exp = run_oracle_solve(sfen, c["max_plies"], "explicit")
        kt = run_kagero(sfen)
        rt = run_rt("--solve", sfen)

        v_o_rem = normalize_verdict(o_rem["verdict"])
        v_o_exp = normalize_verdict(o_exp["verdict"])
        v_kt = normalize_verdict(kt["verdict"])
        v_rt = normalize_verdict(rt["verdict"])

        # For NO_MATE under finite max_plies, Oracle may report UNBOUNDED_NO_MATE (NO_MATE) or BOUNDED_NO_MATE
        rem_ok = (v_o_rem in ("NO_MATE", "BOUNDED_NO_MATE")) if c["expect_remaining"] == "NO_MATE" else (v_o_rem == c["expect_remaining"])
        kt_ok = (v_kt == c["expect_remaining"])
        exp_ok = (v_o_exp in ("NO_MATE", "BOUNDED_NO_MATE")) if c["expect_explicit"] == "NO_MATE" else (v_o_exp == c["expect_explicit"])
        rt_ok = (v_rt == c["expect_explicit"])
        if "expect_rem_plies" in c:
            rem_ok = rem_ok and (o_rem.get("plies") == c["expect_rem_plies"])
            kt_ok = kt_ok and (kt.get("plies") == c["expect_rem_plies"])
        if "expect_exp_plies" in c:
            exp_ok = exp_ok and (o_exp.get("plies") == c["expect_exp_plies"])
            rt_ok = rt_ok and (rt.get("upper_bound") == c["expect_exp_plies"])
        ok = rem_ok and kt_ok and exp_ok and rt_ok

        rec = {
            "id": c["id"],
            "sfen": sfen,
            "desc": c["desc"],
            "oracle_rem": v_o_rem,
            "kt": v_kt,
            "oracle_exp": v_o_exp,
            "rt": v_rt,
            "kt_matches_oracle_rem": kt_ok and rem_ok,
            "rt_matches_oracle_exp": rt_ok and exp_ok,
            "pass": ok,
        }
        cases.append(rec)
        if not ok:
            failures.append(rec)
    return {
        "total": len(cases),
        "passed": len(cases) - len(failures),
        "failed": len(failures),
        "cases": cases,
    }


def generate_random_sfen(rng: random.Random, want_in_check: bool) -> Optional[str]:
    """Generate a random legal small tsume position (single or dual king) with explicit hands."""
    board = [[None for _ in range(9)] for _ in range(9)]
    # Place white king near top corner/edge
    wk_r = rng.randint(0, 2)
    wk_c = rng.randint(5, 8)
    board[wk_r][wk_c] = "k"

    used = {(wk_r, wk_c)}
    # 30% dual king
    if rng.random() < 0.30:
        bk_r = rng.randint(6, 8)
        bk_c = rng.randint(0, 4)
        board[bk_r][bk_c] = "K"
        used.add((bk_r, bk_c))

    # Place 2-5 random pieces around white king
    atk_pieces = ["P", "L", "N", "S", "G", "B", "R", "+P", "+S", "+B", "+R"]
    def_pieces = ["p", "l", "n", "s", "g", "b", "r"]
    n_pieces = rng.randint(2, 5)
    for _ in range(n_pieces):
        r = rng.randint(0, 4)
        c = rng.randint(4, 8)
        if (r, c) in used:
            continue
        is_atk = rng.random() < 0.65
        pc = rng.choice(atk_pieces if is_atk else def_pieces)
        # Avoid dead-rank pieces
        if pc in ("P", "L") and r == 0:
            continue
        if pc == "N" and r <= 1:
            continue
        if pc in ("p", "l") and r == 8:
            continue
        if pc == "n" and r >= 7:
            continue
        # Avoid nifu
        if pc == "P" and any(board[rr][c] == "P" for rr in range(9)):
            continue
        if pc == "p" and any(board[rr][c] == "p" for rr in range(9)):
            continue
        board[r][c] = pc
        used.add((r, c))

    # Build board SFEN
    rows = []
    for r in range(9):
        empty = 0
        s = ""
        for c in range(9):
            if board[r][c] is None:
                empty += 1
            else:
                if empty:
                    s += str(empty)
                    empty = 0
                s += board[r][c]
        if empty:
            s += str(empty)
        rows.append(s)
    board_str = "/".join(rows)

    # Hands (respecting piece caps trivially by keeping <= 1 per kind)
    hand_tokens = []
    for pc in ("R", "B", "G", "S", "N", "L", "P"):
        if rng.random() < 0.30:
            hand_tokens.append(pc)
    for pc in ("g", "s", "p"):
        if rng.random() < 0.25:
            hand_tokens.append(pc)
    hand_str = "".join(hand_tokens) if hand_tokens else "-"
    turn = "w" if want_in_check else "b"
    sfen = f"{board_str} {turn} {hand_str} 1"

    try:
        pos = parse_sfen_strict(sfen, white_hand_policy="explicit")
    except ValueError:
        return None

    if want_in_check:
        if not in_check(pos, "w"):
            return None
    else:
        if in_check(pos, "w"):
            return None
    return sfen


def run_suite_c(seed: int = 20261217, n_or: int = 50, n_and: int = 50) -> Dict[str, Any]:
    rng = random.Random(seed)
    or_sfens = [
        # Explicit uchifuzume & edge-case checks first
        "4k4/9/4P4/9/9/9/9/9/9 b P 1",
        "4k4/9/4P4/9/9/9/9/9/9 b PG 1",
        "7pk/9/7P1/9/9/9/9/9/9 b PR 1",
        "4k4/9/4P4/9/9/9/9/9/4K4 b P 1",
    ]
    and_sfens = [
        "4k4/4G4/4P4/9/9/9/9/9/9 w - 1",
        "7pk/8R/7P1/9/9/9/9/9/9 w p 1",
        "7pk/9/7P1/9/9/9/9/9/8R w gsp 1",
    ]

    attempts = 0
    while len(or_sfens) < n_or and attempts < 5000:
        attempts += 1
        s = generate_random_sfen(rng, want_in_check=False)
        if s and s not in or_sfens:
            or_sfens.append(s)

    attempts = 0
    while len(and_sfens) < n_and and attempts < 10000:
        attempts += 1
        s = generate_random_sfen(rng, want_in_check=True)
        if s and s not in and_sfens:
            and_sfens.append(s)

    mismatches = []
    checked_or = 0
    checked_and = 0

    for sfen in or_sfens:
        pos = parse_sfen_strict(sfen, white_hand_policy="explicit")
        py_mvs = sorted(legal_tsume_checks(pos))
        cpp_mvs = run_oracle_moves(sfen, is_or=True, def_hand="explicit")
        rt_res = run_rt("--list-checks", sfen)
        if not rt_res.get("ok"):
            mismatches.append({"kind": "OR", "sfen": sfen, "error": rt_res.get("error")})
            continue
        rt_mvs = sorted(rt_res["moves"])
        checked_or += 1
        if not (py_mvs == cpp_mvs == rt_mvs):
            mismatches.append({
                "kind": "OR",
                "sfen": sfen,
                "py_only": sorted(set(py_mvs) - set(rt_mvs)),
                "rt_only": sorted(set(rt_mvs) - set(py_mvs)),
                "cpp_vs_py": cpp_mvs != py_mvs,
            })

    for sfen in and_sfens:
        pos = parse_sfen_strict(sfen, white_hand_policy="explicit")
        py_mvs = sorted(legal_tsume_evasions(pos))
        cpp_mvs = run_oracle_moves(sfen, is_or=False, def_hand="explicit")
        rt_res = run_rt("--list-evasions", sfen)
        if not rt_res.get("ok"):
            mismatches.append({"kind": "AND", "sfen": sfen, "error": rt_res.get("error")})
            continue
        rt_mvs = sorted(rt_res["moves"])
        checked_and += 1
        if not (py_mvs == cpp_mvs == rt_mvs):
            mismatches.append({
                "kind": "AND",
                "sfen": sfen,
                "py_only": sorted(set(py_mvs) - set(rt_mvs)),
                "rt_only": sorted(set(rt_mvs) - set(py_mvs)),
                "cpp_vs_py": cpp_mvs != py_mvs,
            })

    return {
        "seed": seed,
        "or_checked": checked_or,
        "and_checked": checked_and,
        "total_checked": checked_or + checked_and,
        "mismatches_count": len(mismatches),
        "mismatches": mismatches[:10],
    }


def main():
    print("=== Building External rust-tsume Adapter (/tmp/rt_oracle_adapter) ===")
    t0 = time.perf_counter()
    build_rt_adapter()
    build_s = round(time.perf_counter() - t0, 2)
    print(f"Adapter ready at {ADAPTER_BIN} ({build_s}s)")

    print("\n=== Suite A: Three-Way Verdict Agreement (KT / RT / Oracle) ===")
    sa = run_suite_a()
    for c in sa["cases"]:
        st = "PASS" if c["pass"] else "FAIL"
        print(f"  [{st}] {c['id']:24s} exp={c['expect']:7s} O(rem)={c['oracle_rem']} KT={c['kt']['verdict']}/{c['kt']['plies']} RT={c['rt']['verdict']}/{c['rt']['upper_bound']}")
    print(f"Suite A: {sa['passed']}/{sa['total']} PASS")

    print("\n=== Suite B: Rule-Profile Boundary Separation (remaining vs explicit) ===")
    sb = run_suite_b()
    for c in sb["cases"]:
        st = "PASS" if c["pass"] else "FAIL"
        print(f"  [{st}] {c['id']:50s} O(rem)={c['oracle_rem']} KT={c['kt']} | O(exp)={c['oracle_exp']} RT={c['rt']}")
    print(f"Suite B: {sb['passed']}/{sb['total']} PASS")

    print("\n=== Suite C: Three-Way Independent Movegen Equivalence (C++ Oracle / Python / RT) ===")
    sc = run_suite_c()
    print(f"Suite C: {sc['total_checked'] - sc['mismatches_count']}/{sc['total_checked']} exact matches (OR={sc['or_checked']}, AND={sc['and_checked']}, mismatches={sc['mismatches_count']})")
    if sc["mismatches"]:
        for m in sc["mismatches"]:
            print("  MISMATCH:", m)

    out = {
        "adapter_build_s": build_s,
        "suite_a_three_way_verdicts": sa,
        "suite_b_policy_boundary": sb,
        "suite_c_three_way_movegen": sc,
    }
    out_path = ROOT_DIR / "results" / "three_way_diff.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(out, indent=2, ensure_ascii=False), encoding="utf-8")

    ok = (sa["failed"] == 0 and sb["failed"] == 0 and sc["mismatches_count"] == 0)
    print(f"\nThree-Way Harness Overall: {'PASS' if ok else 'FAIL'}")
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
