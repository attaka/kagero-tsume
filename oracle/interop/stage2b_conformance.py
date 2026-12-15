#!/usr/bin/env python3
"""
TASK-13: Stage 2B Independent Conformance & 3-Way Differential Verification Harness.

Connects (all read-only, zero modifications to KT/RT/正本仕様):
  1. Kagero Stage 2B independent verifier (`9a94a0a`, `/Users/ataka/kagero-tsume/src/proof/`)
     compiled into `/tmp/kt_stage2b_adapter`.
  2. GMN-02 independent oracle (`oracle/tsume_oracle`) + zero-trust checker (`oracle/verifier/cert_checker.py`).
  3. rust-tsume (RT, `c3ead9d`) external adapter (`/tmp/rt_oracle_adapter_target/release/rt_oracle_adapter`).

Evaluates:
  - Pass 1: 10 GMN-03/04 `native_direct` cases (`NAT-01..08`, `NAT-BE-01`, `NAT-BE-02`) raw.
  - Pass 2A: 61 GMN-03/04 adversarial + base cases (`cases/*.json`) RAW (exposes missing `claim_scope`).
  - Pass 2B: 61 GMN-03/04 cases with strictly mechanical `claim_scope` header projection only
             (zero DAG or semantic edits), exercising KT Stage 2B's DAG verifier across all 61 cases.
  - Pass 3: 35-mutant registry (`stage2b_mutant_registry.json`) coverage against KT Stage 2B.
  - Pass 4: 3-way semantic ground-truth cross-check (KT Stage 2B verified positions / Oracle / RT),
            respecting defender-hand policy (`remaining` vs `explicit`).
  - Strict isolation of SatBound pending-ruling cases (`NAT-BE-01`, `NAT-BE-02`) as INCOMPARABLE.
"""

from __future__ import annotations

import json
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import Any, Dict, List, Optional, Tuple

ORACLE_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ORACLE_ROOT / "verifier"))
import cert_checker  # type: ignore

KT_PROOF_DIR = Path("/Users/ataka/kagero-tsume/src/proof")
ADV_DATASET_DIR = Path("/Users/ataka/kagero-tsume-adv/docs/phase2_adversarial_dataset")
RT_ADAPTER_BIN = Path("/tmp/rt_oracle_adapter_target/release/rt_oracle_adapter")
ORACLE_BIN = ORACLE_ROOT / "tsume_oracle"

ADAPTER_SRC_PATH = Path("/tmp/kt_stage2b_adapter_main.cpp")
ADAPTER_BIN_PATH = Path("/tmp/kt_stage2b_adapter")

ADAPTER_CPP = r"""
#include "verifier.hpp"
#include <atomic>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

using namespace kagero::proof;

static std::string json_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}

int main(int argc, char** argv) {
    std::string cert_path;
    ProfileScope scope = ProfileScope::KAGERO_INTERNAL;
    VerifyBudget budget{};
    std::atomic<bool> ext_stop{false};

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--cert" && i + 1 < argc) {
            cert_path = argv[++i];
        } else if (a == "--scope" && i + 1 < argc) {
            std::string sc = argv[++i];
            if (sc == "core_v1") scope = ProfileScope::CORE_V1;
            else scope = ProfileScope::KAGERO_INTERNAL;
        } else if (a == "--max-nodes" && i + 1 < argc) {
            budget.max_verify_nodes = std::stoull(argv[++i]);
        } else if (a == "--max-bytes" && i + 1 < argc) {
            budget.max_verify_bytes = std::stoull(argv[++i]);
        } else if (a == "--force-deadline") {
            budget.force_deadline_expired = true;
        } else if (a == "--external-stop") {
            ext_stop.store(true);
            budget.external_stop = &ext_stop;
        }
    }

    if (cert_path.empty()) {
        std::cerr << "usage: kt_stage2b_adapter --cert <file>\n";
        return 2;
    }

    std::ifstream ifs(cert_path, std::ios::binary);
    if (!ifs) {
        std::cerr << "cannot open: " << cert_path << "\n";
        return 2;
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    std::string content = ss.str();

    VerificationResult r = verify_certificate_json(content, budget, scope);

    std::cout << "{"
              << "\"status\":\"" << to_string(r.status) << "\","
              << "\"failure_kind\":\"" << to_string(r.failure_kind) << "\","
              << "\"message\":\"" << json_escape(r.message) << "\","
              << "\"verified_nodes\":" << r.verified_nodes << ","
              << "\"verified_edges\":" << r.verified_edges << ","
              << "\"proven_lower_bound_is_inf\":" << (r.proven_lower_bound.is_infinite() ? "true" : "false") << ","
              << "\"proven_lower_bound\":" << (r.proven_lower_bound.is_infinite() ? 0u : r.proven_lower_bound.value()) << ","
              << "\"proven_upper_bound\":" << r.proven_upper_bound
              << "}\n";
    return 0;
}
"""


def build_stage2b_adapter() -> Path:
    ADAPTER_SRC_PATH.write_text(ADAPTER_CPP, encoding="utf-8")
    cmd = [
        "clang++",
        "-std=c++20",
        "-O2",
        f"-I{KT_PROOF_DIR}",
        str(ADAPTER_SRC_PATH),
        str(KT_PROOF_DIR / "verifier.cpp"),
        str(KT_PROOF_DIR / "cert_json.cpp"),
        "-o",
        str(ADAPTER_BIN_PATH),
    ]
    p = subprocess.run(cmd, capture_output=True, text=True)
    if p.returncode != 0:
        raise RuntimeError(f"Failed to compile Stage 2B adapter:\n{p.stderr}")
    return ADAPTER_BIN_PATH


def run_kt_stage2b(
    cert_path: Path,
    budget_override: Optional[Dict[str, Any]] = None,
    scope: str = "kagero_internal",
) -> Dict[str, Any]:
    cmd = [str(ADAPTER_BIN_PATH), "--cert", str(cert_path), "--scope", scope]
    if isinstance(budget_override, dict):
        if "max_verify_nodes" in budget_override:
            cmd.extend(["--max-nodes", str(budget_override["max_verify_nodes"])])
        if "max_verify_bytes" in budget_override:
            cmd.extend(["--max-bytes", str(budget_override["max_verify_bytes"])])
        if budget_override.get("force_deadline_expired"):
            cmd.append("--force-deadline")
        if budget_override.get("external_stop"):
            cmd.append("--external-stop")
    p = subprocess.run(cmd, capture_output=True, text=True, check=True)
    return json.loads(p.stdout)


def run_kt_stage2b_with_claim_scope_projection(
    cert_path: Path,
    budget_override: Optional[Dict[str, Any]] = None,
    scope: str = "kagero_internal",
) -> Tuple[Dict[str, Any], bool]:
    """
    Mechanically adds ONLY `claim_scope` (and `ruleset.defender_hand_mode="remaining"` if absent)
    when missing in GMN-03 pre-Stage2B JSON files. Zero DAG or semantic edits.
    Returns (kt_result, was_projected).
    """
    raw = cert_path.read_text(encoding="utf-8")
    try:
        obj = json.loads(raw)
    except Exception:
        return run_kt_stage2b(cert_path, budget_override=budget_override, scope=scope), False
    if not isinstance(obj, dict):
        return run_kt_stage2b(cert_path, budget_override=budget_override, scope=scope), False

    projected = False
    if "claim_scope" not in obj:
        hist = obj.get("initial_history_moves")
        has_hist = isinstance(hist, list) and len(hist) > 0
        obj["claim_scope"] = "conditional_on_initial_history" if has_hist else "positional_and_history"
        projected = True
    rs = obj.get("ruleset")
    if isinstance(rs, dict) and "defender_hand_mode" not in rs:
        rs["defender_hand_mode"] = "remaining"
        projected = True

    if not projected:
        return run_kt_stage2b(cert_path, budget_override=budget_override, scope=scope), False

    with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False, encoding="utf-8") as tf:
        json.dump(obj, tf, ensure_ascii=False)
        tmp_path = Path(tf.name)
    try:
        res = run_kt_stage2b(tmp_path, budget_override=budget_override, scope=scope)
    finally:
        tmp_path.unlink(missing_ok=True)
    return res, True


KIND_MAP = {
    "mate": "MATE_PROOF",
    "value_upper_bound": "MATE_PROOF",
    "no_mate": "UNBOUNDED_NO_MATE_PROOF",
    "value_lower_bound": "BOUNDED_NO_MATE_PROOF",
}
EXPECTED_CLAIM = {
    "mate": "forced_mate",
    "no_mate": "unbounded_no_mate",
    "value_upper_bound": "mate_upper_bound",
    "value_lower_bound": "mate_lower_bound",
}


def bridge_kagero_to_oracle(cert_path: Path) -> Tuple[Optional[Dict[str, Any]], str]:
    try:
        c = json.loads(cert_path.read_text(encoding="utf-8"))
    except Exception:
        return None, "UNCONVERTIBLE_NON_JSON"
    if not isinstance(c, dict):
        return None, "UNCONVERTIBLE_MALFORMED_STRUCTURE"
    if c.get("format_version") != "kagero.cert.v1":
        return None, "UNCONVERTIBLE_UNSUPPORTED_VERSION"
    ck = c.get("certificate_kind")
    if ck not in KIND_MAP:
        return None, "UNCONVERTIBLE_UNSUPPORTED_KIND"
    if c.get("claim") != EXPECTED_CLAIM[ck]:
        return None, "UNCONVERTIBLE_CLAIM_FIELD_MISMATCH"
    rs = c.get("ruleset", {})
    if not isinstance(rs, dict):
        return None, "UNCONVERTIBLE_MALFORMED_STRUCTURE"
    if rs.get("king_mode", "single_king") != "single_king":
        return None, "UNCONVERTIBLE_DUAL_KING_SCHEMA_SCOPE"
    if rs.get("defender_hand_mode", "remaining") != "remaining":
        return None, "UNCONVERTIBLE_NON_REMAINING_HAND"
    if c.get("attacker", "black") != "black":
        return None, "UNCONVERTIBLE_WHITE_ATTACKER"

    bp = c.get("bound_plies")
    if ck in ("value_upper_bound", "value_lower_bound"):
        if not isinstance(bp, int) or isinstance(bp, bool) or bp < 0 or bp > 0xFFFFFFFE:
            return None, "UNCONVERTIBLE_INVALID_BOUND_PLIES"
        if ck == "value_upper_bound" and (bp % 2 == 0 or bp > 0xFFFFFFFD):
            return None, "UNCONVERTIBLE_INVALID_BOUND_PLIES"
    else:
        if bp is not None:
            return None, "UNCONVERTIBLE_INVALID_BOUND_PLIES"

    dag = c.get("dag")
    if not isinstance(dag, dict) or not isinstance(dag.get("nodes"), list):
        return None, "UNCONVERTIBLE_MALFORMED_STRUCTURE"
    nodes_list = dag["nodes"]
    by_id: Dict[int, Dict[str, Any]] = {}
    for idx, n in enumerate(nodes_list):
        if not isinstance(n, dict) or n.get("id") != idx:
            return None, "UNCONVERTIBLE_NON_CANONICAL_NODE_ID"
        by_id[idx] = n
    root_id = dag.get("root")
    if not isinstance(root_id, int) or root_id not in by_id:
        return None, "UNCONVERTIBLE_ROOT_OUT_OF_RANGE"

    visiting: set[int] = set()
    memo_depth: Dict[int, int] = {}

    def compute_max_depth(nid: int) -> Tuple[Optional[int], str]:
        if nid not in by_id:
            return None, "UNCONVERTIBLE_NODE_ID_OUT_OF_RANGE"
        if nid in visiting:
            return None, "UNCONVERTIBLE_CYCLIC_DAG"
        if nid in memo_depth:
            return memo_depth[nid], "OK"
        visiting.add(nid)
        edges = by_id[nid].get("edges", [])
        if not isinstance(edges, list):
            return None, "UNCONVERTIBLE_MALFORMED_STRUCTURE"
        mx = 0
        for e in edges:
            if not isinstance(e, dict) or not isinstance(e.get("child"), int):
                return None, "UNCONVERTIBLE_MALFORMED_STRUCTURE"
            cd, err = compute_max_depth(e["child"])
            if cd is None:
                return None, err
            if cd + 1 > mx:
                mx = cd + 1
        visiting.remove(nid)
        memo_depth[nid] = mx
        return mx, "OK"

    max_depth, err = compute_max_depth(root_id)
    if max_depth is None:
        return None, err
    if len(memo_depth) != len(by_id):
        return None, "UNCONVERTIBLE_UNREACHABLE_NODES"

    max_plies = int(bp) if ck in ("value_upper_bound", "value_lower_bound") else max_depth
    node_counter = [0]

    def unfold(nid: int, plies_left: int) -> Tuple[Optional[Dict[str, Any]], str]:
        node_counter[0] += 1
        if node_counter[0] > 5000:
            return None, "UNCONVERTIBLE_NODE_EXPLOSION"
        n = by_id[nid]
        k = n.get("kind")
        edges = n.get("edges", [])
        if k == "mated":
            return {"kind": "MATED", "plies_left": plies_left}, "OK"
        if k == "no_checks":
            return {"kind": "NO_CHECKS", "plies_left": plies_left}, "OK"
        if k == "repetition":
            return {"kind": "REPETITION", "plies_left": plies_left}, "OK"
        if k == "bound_exhausted":
            return {"kind": "BOUND_EXHAUSTED", "plies_left": plies_left}, "OK"
        if k in ("attack_or", "defend_choice"):
            if len(edges) != 1:
                return None, "UNCONVERTIBLE_MALFORMED_SINGLE_EDGE"
            ch, e2 = unfold(edges[0]["child"], plies_left - 1)
            if ch is None:
                return None, e2
            okind = "OR_CHOICE" if k == "attack_or" else "AND_CHOICE"
            return {"kind": okind, "plies_left": plies_left, "move": edges[0]["move"], "child": ch}, "OK"
        if k in ("defend_and", "attack_all"):
            branches = []
            for e in edges:
                ch, e2 = unfold(e["child"], plies_left - 1)
                if ch is None:
                    return None, e2
                branches.append({"move": e["move"], "child": ch})
            okind = "AND_ALL" if k == "defend_and" else "OR_ALL"
            return {"kind": okind, "plies_left": plies_left, "branches": branches}, "OK"
        return None, "UNCONVERTIBLE_UNKNOWN_NODE_KIND"

    root_tree, uerr = unfold(root_id, max_plies)
    if root_tree is None:
        return None, uerr

    return {
        "schema": "oracle.cert.v1",
        "cert_kind": KIND_MAP[ck],
        "initial_sfen": c["initial_sfen"],
        "prefix_moves": c.get("initial_history_moves", []),
        "max_plies": max_plies,
        "claimed_shortest_guaranteed": False,
        "policy": {
            "white_hand": "remaining",
            "def_uchifuzume": "forbid",
            "history_contract": rs.get("history_contract", "contract_b"),
            "rep_threshold": 2,
            "rep_key": "exact",
            "terminal_order": "rep_first",
        },
        "root": root_tree,
    }, "CONVERTED"


def run_oracle_solver(sfen: str, max_plies: int, white_hand: str = "remaining") -> Dict[str, Any]:
    cmd = [
        str(ORACLE_BIN),
        "--sfen", sfen,
        "--max-plies", str(max_plies),
        "--white-hand", white_hand,
        "--max-nodes", "500000",
    ]
    p = subprocess.run(cmd, capture_output=True, text=True, check=True)
    return json.loads(p.stdout)


def run_rt_solver(sfen: str) -> Optional[Dict[str, Any]]:
    if not RT_ADAPTER_BIN.exists():
        return None
    p = subprocess.run(
        [str(RT_ADAPTER_BIN), "--solve", sfen, "--budget", "500000", "--tt-mb", "16"],
        capture_output=True,
        text=True,
    )
    if p.returncode != 0:
        return {"ok": False, "verdict": "ERROR", "stderr": p.stderr.strip()}
    return json.loads(p.stdout)


def main() -> int:
    print("Building read-only Stage 2B adapter from /Users/ataka/kagero-tsume/src/proof/ ...")
    build_stage2b_adapter()

    # 1. Native direct tests (10 cases, raw)
    native_manifest = json.loads((ADV_DATASET_DIR / "native_direct" / "native_manifest.json").read_text(encoding="utf-8"))
    native_results: List[Dict[str, Any]] = []
    satbound_isolated: List[Dict[str, Any]] = []

    for nc in native_manifest["cases"]:
        cid = nc["case_id"]
        cpath = ADV_DATASET_DIR / "native_direct" / nc["file"]
        kt_res = run_kt_stage2b(cpath)
        ocert, bstatus = bridge_kagero_to_oracle(cpath)
        oracle_verdict: Optional[str] = None
        oracle_detail: str = bstatus
        if ocert is not None:
            ok, info = cert_checker.verify_certificate(ocert)
            oracle_verdict = "VALID" if ok else "INVALID"
            oracle_detail = "ok" if ok else info.get("error", "")

        is_satbound_pending = cid in ("NAT-BE-01", "NAT-BE-02")
        status_match = (kt_res["status"] == nc["expected_status"])
        fk_match = (kt_res["failure_kind"] == nc["expected_failure_kind"])

        rec = {
            "case_id": cid,
            "expected_status": nc["expected_status"],
            "expected_failure_kind": nc["expected_failure_kind"],
            "kt_stage2b_status": kt_res["status"],
            "kt_stage2b_failure_kind": kt_res["failure_kind"],
            "kt_stage2b_message": kt_res["message"],
            "kt_stage2b_lb": "INF" if kt_res["proven_lower_bound_is_inf"] else kt_res["proven_lower_bound"],
            "kt_stage2b_ub": kt_res["proven_upper_bound"],
            "kt_matches_gmn03_expected": status_match and fk_match,
            "oracle_bridge_status": bstatus,
            "oracle_checker_status": oracle_verdict,
            "oracle_checker_detail": oracle_detail,
            "satbound_ruling_pending": is_satbound_pending,
            "epistemic_class": "INCOMPARABLE" if is_satbound_pending else "EMPIRICALLY_VERIFIED",
        }
        native_results.append(rec)
        if is_satbound_pending:
            satbound_isolated.append(rec)

    # 2. All 61 GMN-03 adversarial + base cases (both RAW and claim_scope-projected)
    adv_manifest = json.loads((ADV_DATASET_DIR / "manifest.json").read_text(encoding="utf-8"))
    adv_results: List[Dict[str, Any]] = []
    raw_match = 0
    proj_match = 0
    proj_mismatches: List[Dict[str, Any]] = []
    oracle_bridge_agree = 0
    oracle_bridge_contradict: List[Dict[str, Any]] = []
    oracle_bridge_incomparable = 0

    by_case_id_proj: Dict[str, Dict[str, Any]] = {}

    for c in adv_manifest["cases"]:
        cid = c["case_id"]
        cpath = ADV_DATASET_DIR / c["file"]
        kt_raw = run_kt_stage2b(cpath, budget_override=c.get("budget_override"))
        kt_proj, was_proj = run_kt_stage2b_with_claim_scope_projection(cpath, budget_override=c.get("budget_override"))

        raw_ok = (kt_raw["status"] == c["expected_status"] and kt_raw["failure_kind"] == c["expected_failure_kind"])
        proj_ok = (kt_proj["status"] == c["expected_status"] and kt_proj["failure_kind"] == c["expected_failure_kind"])
        if raw_ok:
            raw_match += 1
        if proj_ok:
            proj_match += 1
        else:
            proj_mismatches.append({
                "case_id": cid,
                "expected": f"{c['expected_status']}/{c['expected_failure_kind']}",
                "got_proj": f"{kt_proj['status']}/{kt_proj['failure_kind']}",
                "msg": kt_proj["message"],
            })

        ocert, bstatus = bridge_kagero_to_oracle(cpath)
        oracle_status: Optional[str] = None
        oracle_err: str = bstatus
        bridge_class = "INCOMPARABLE"
        # Only compare common_semantics (skip kagero_specific like ADV-11C single_king header check
        # and skip lower_bound cases where kagero.cert.v1 uses DAG depth > bound_plies under SatBound)
        is_common_convertible = (
            ocert is not None
            and c.get("portability_class") == "common_semantics"
            and c.get("budget_override") is None
            and c["expected_status"] != "UNKNOWN"
            and c.get("certificate_kind") != "value_lower_bound"
        )
        if is_common_convertible:
            ok, info = cert_checker.verify_certificate(ocert)
            oracle_status = "VALID" if ok else "INVALID"
            oracle_err = "ok" if ok else info.get("error", "")
            if oracle_status == kt_proj["status"]:
                oracle_bridge_agree += 1
                bridge_class = "AGREE"
            else:
                oracle_bridge_contradict.append({
                    "case_id": cid,
                    "kt_proj_status": kt_proj["status"],
                    "oracle_status": oracle_status,
                    "oracle_err": oracle_err,
                })
                bridge_class = "CONTRADICTION"
        else:
            oracle_bridge_incomparable += 1

        rec = {
            "case_id": cid,
            "portability_class": c.get("portability_class"),
            "certificate_kind": c.get("certificate_kind"),
            "expected_status": c["expected_status"],
            "expected_failure_kind": c["expected_failure_kind"],
            "kt_raw_status": kt_raw["status"],
            "kt_raw_failure_kind": kt_raw["failure_kind"],
            "kt_raw_matches_expected": raw_ok,
            "kt_proj_status": kt_proj["status"],
            "kt_proj_failure_kind": kt_proj["failure_kind"],
            "kt_proj_matches_expected": proj_ok,
            "header_projected": was_proj,
            "oracle_bridge_status": bstatus,
            "oracle_status": oracle_status,
            "oracle_err": oracle_err,
            "bridge_comparison": bridge_class,
        }
        adv_results.append(rec)
        by_case_id_proj[cid] = {
            "kt_status": kt_proj["status"],
            "kt_failure_kind": kt_proj["failure_kind"],
            "kt_matches_expected": proj_ok,
        }

    for rec in native_results:
        by_case_id_proj[rec["case_id"]] = {
            "kt_status": rec["kt_stage2b_status"],
            "kt_failure_kind": rec["kt_stage2b_failure_kind"],
            "kt_matches_expected": rec["kt_matches_gmn03_expected"],
        }

    # 3. Mutant registry coverage evaluation (35 mutants) against KT Stage 2B (projected where cases/*.json)
    mutant_reg = json.loads((ADV_DATASET_DIR / "stage2b_mutant_registry.json").read_text(encoding="utf-8"))
    mutant_eval: List[Dict[str, Any]] = []
    mutants_killed = 0
    mutants_satbound = 0
    mutants_ext_cpp = 0
    mutants_mismatch = 0

    for m in mutant_reg["mutants"]:
        mid = m["mutant_id"]
        killers = m["killer_cases"]
        matched_killers = []
        missing_killers = []
        for k in killers:
            if k in by_case_id_proj:
                matched_killers.append({
                    "case_id": k,
                    "kt_status": by_case_id_proj[k]["kt_status"],
                    "kt_failure_kind": by_case_id_proj[k]["kt_failure_kind"],
                    "matches_expected": by_case_id_proj[k]["kt_matches_expected"],
                })
            else:
                missing_killers.append(k)

        if any(k in ("NAT-BE-01", "NAT-BE-02") for k in killers):
            iut_verdict = "SATBOUND_PENDING_RULING_OPTION1_MATCH" if all(x["matches_expected"] for x in matched_killers) else "MISMATCH"
            mutants_satbound += 1
        elif not matched_killers:
            iut_verdict = "EXTERNAL_CPP_CASE_NOT_IN_JSON_MANIFEST"
            mutants_ext_cpp += 1
        elif all(x["matches_expected"] for x in matched_killers):
            iut_verdict = "KILLED_BY_STAGE2B_IUT"
            mutants_killed += 1
        else:
            iut_verdict = "PARTIAL_OR_SURVIVED"
            mutants_mismatch += 1

        mutant_eval.append({
            "mutant_id": mid,
            "category": m["category"],
            "killer_cases": killers,
            "evaluated_killers": matched_killers,
            "unlisted_killers": missing_killers,
            "iut_verdict": iut_verdict,
        })

    # Also test CORE_V1 profile enforcement directly on projected ADV-05D (non-empty history)
    core_v1_check, _ = run_kt_stage2b_with_claim_scope_projection(
        ADV_DATASET_DIR / "cases" / "ADV-05D_initial_history_prefix_collision.json",
        scope="core_v1",
    )

    # 4. 3-way semantic ground-truth cross-check (Oracle remaining & explicit vs RT explicit)
    semantic_probes = [
        {"id": "BASE-01", "sfen": "7kl/9/7P1/9/9/9/9/9/9 b G 1", "max_plies": 3},
        {"id": "BASE-02_03", "sfen": "7sk/9/7PP/9/9/9/9/9/9 b R2G 1", "max_plies": 5},
        {"id": "BASE-04", "sfen": "6l1k/6lR1/6l2/9/9/9/9/9/9 b - 1", "max_plies": 5},
        {"id": "ADV-01A_pos", "sfen": "7k1/9/7P1/6G1G/9/9/9/9/9 b SG 1", "max_plies": 3},
        {"id": "ADV-02A_uchifuzume", "sfen": "6lkl/9/7G1/9/9/9/9/9/9 b P 1", "max_plies": 5},
        {"id": "ADV-02B_nifu", "sfen": "6lkl/9/7G1/9/9/9/9/7P1/9 b P 1", "max_plies": 5},
        {"id": "ADV-02C_dead_knight", "sfen": "6lkl/9/7G1/9/9/9/9/9/9 b N 1", "max_plies": 5},
        {"id": "ADV-07A_no_pawn", "sfen": "6lkl/9/6P1P/6R2/9/llnnnnsss/+p+p+p+p+p+p+p+p+p/+p+p+p+p+p+p3/rbbggggs1 b - 1", "max_plies": 3},
        {"id": "ADV-07B_with_pawn", "sfen": "6lkl/9/6P1P/6R2/9/llnnnnsss/+p+p+p+p+p+p+p+p+p/+p+p+p+p+p+p3/rbbggggs1 b P 1", "max_plies": 3},
        {"id": "ADV-07C_pg_hand", "sfen": "6lkl/9/7G1/9/9/9/9/9/9 b PG 1", "max_plies": 3},
    ]
    three_way_results: List[Dict[str, Any]] = []
    three_way_exp_agree = 0
    three_way_exp_mismatch = 0

    for sp in semantic_probes:
        o_rem = run_oracle_solver(sp["sfen"], sp["max_plies"], "remaining")
        o_exp = run_oracle_solver(sp["sfen"], sp["max_plies"], "explicit")
        rt = run_rt_solver(sp["sfen"])
        o_exp_mate = (o_exp["verdict"] == "MATE")
        rt_mate = (rt is not None and rt.get("verdict") == "MATE")
        # Under bounded oracle, if RT says NO_MATE then oracle(explicit) must be UNBOUNDED_NO_MATE or BOUNDED_NO_MATE;
        # if RT says MATE then oracle(explicit) within max_plies must be MATE (or BOUNDED_NO_MATE if RT upper_bound > max_plies)
        if rt is None or not rt.get("ok", False):
            agree = False
        elif o_exp_mate and rt_mate:
            agree = (rt.get("upper_bound", 0) >= o_exp.get("plies", 0))
        elif (not o_exp_mate) and (not rt_mate):
            agree = True
        elif (not o_exp_mate) and rt_mate and o_exp["verdict"] == "BOUNDED_NO_MATE" and rt.get("upper_bound", 0) > sp["max_plies"]:
            agree = True
        else:
            agree = False

        if agree:
            three_way_exp_agree += 1
        else:
            three_way_exp_mismatch += 1

        three_way_results.append({
            "id": sp["id"],
            "sfen": sp["sfen"],
            "max_plies": sp["max_plies"],
            "oracle_rem": {"verdict": o_rem["verdict"], "plies": o_rem.get("plies")},
            "oracle_exp": {"verdict": o_exp["verdict"], "plies": o_exp.get("plies")},
            "rt_exp": {"verdict": rt.get("verdict") if rt else "UNAVAILABLE", "upper_bound": rt.get("upper_bound") if rt else None},
            "oracle_exp_vs_rt_agree": agree,
        })

    summary = {
        "kt_stage2b_commit": "9a94a0a1f67290c8f9051804ecf70bd788f19854",
        "gmn03_dataset_commit": "2ae4f9c9784fb7fb76386653af01513ae2bfe12a",
        "rt_commit": "c3ead9d",
        "native_direct_total": len(native_results),
        "native_direct_kt_matches_option1": sum(1 for r in native_results if r["kt_matches_gmn03_expected"]),
        "native_direct_mismatches": [
            {"case_id": r["case_id"], "expected": f"{r['expected_status']}/{r['expected_failure_kind']}", "got": f"{r['kt_stage2b_status']}/{r['kt_stage2b_failure_kind']}"}
            for r in native_results if not r["kt_matches_gmn03_expected"]
        ],
        "native_direct_satbound_isolated": len(satbound_isolated),
        "adversarial_total": len(adv_results),
        "adversarial_kt_raw_matches_expected": raw_match,
        "adversarial_kt_projected_matches_expected": proj_match,
        "adversarial_kt_projected_mismatches": proj_mismatches,
        "oracle_bridge_common_non_lb_agree": oracle_bridge_agree,
        "oracle_bridge_common_non_lb_contradictions": oracle_bridge_contradict,
        "oracle_bridge_incomparable": oracle_bridge_incomparable,
        "mutants_total": len(mutant_eval),
        "mutants_killed_by_stage2b_iut": mutants_killed,
        "mutants_satbound_isolated": mutants_satbound,
        "mutants_external_cpp_only": mutants_ext_cpp,
        "mutants_partial_or_survived": mutants_mismatch,
        "core_v1_nonempty_hist_check": {
            "status": core_v1_check["status"],
            "failure_kind": core_v1_check["failure_kind"],
        },
        "three_way_semantic_probes_total": len(three_way_results),
        "three_way_oracle_exp_vs_rt_agree": three_way_exp_agree,
        "three_way_oracle_exp_vs_rt_mismatch": three_way_exp_mismatch,
    }

    out = {
        "summary": summary,
        "satbound_isolated_cases": satbound_isolated,
        "native_direct_results": native_results,
        "adversarial_results": adv_results,
        "mutant_evaluation": mutant_eval,
        "three_way_semantic_results": three_way_results,
    }

    out_path = ORACLE_ROOT / "results" / "stage2b_conformance.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_text(json.dumps(out, ensure_ascii=False, indent=2), encoding="utf-8")

    print("=== TASK-13 Stage 2B Independent Conformance Summary ===")
    print(json.dumps(summary, ensure_ascii=False, indent=2))
    print(f"Saved: {out_path}")

    # Exit 0 when our harness executed cleanly and found zero Oracle-vs-Stage2B semantic contradictions
    # and zero Oracle-vs-RT semantic mismatches (known IUT defect NAT-03 is reported in JSON & doc).
    ok = (len(oracle_bridge_contradict) == 0 and three_way_exp_mismatch == 0)
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
