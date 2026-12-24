#!/usr/bin/env python3
"""Phase 4-4 CLI completeness acceptance tests (docs/PHASE4_SPEC.md §6, §7).
Synthetic positions only.
"""
import argparse
import json
import os
import re
import subprocess
import sys
import tempfile

from test_cli_args import is_sanitized_binary


COMP1 = "9/9/9/9/7lp/7pk/7P1/8G/8L b - 1"
SURPLUS1 = "9/9/9/9/7lp/7pk/7P1/8G/8L b P 1"
R0_COMP1 = "7ll/7pk/7l1/8P/8L/9/9/9/9 b - 1"
YOZUME3 = "7k1/8n/6PG1/9/9/9/9/9/9 b N 1"
SHORTER3 = "7k1/8n/6PG1/9/9/9/9/9/9 b GN 1"
YOZUME5 = "5n2n/7k1/5+P3/7+P1/9/9/9/9/9 b SN 1"
UNIQUE3 = "9/7k1/9/9/6N2/9/9/9/9 b 2G 1"
VARLEN = "3p2k1p/3n4n/2G2PPP1/3G5/9/9/9/9/9 b LS 1"
MUDAAI3_COMP = "9/9/5nppp/5plkl/5l2P/5gB1R/6P1L/9/9 b - 1"
TWO_KINGS = "8k/9/7GP/9/9/9/9/9/K8 b - 1"
NO_MATE = "4k4/9/9/9/9/9/9/9/9 b - 1"

VALID_STATUSES = {"Complete", "CompleteWithNotes", "Incomplete", "Unknown"}
VALID_REASONS = {
    "none",
    "budget_exhausted",
    "nominal_gap",
    "unsupported_ruleset",
    "proof_missing",
    "verification_failed",
}
HEX64_RE = re.compile(r"^[0-9a-f]{64}$")
TEXT_LINE_RE = re.compile(
    r"^Completeness : status=(Complete|CompleteWithNotes|Incomplete|Unknown) "
    r"defects=(\d+) notes=(\d+) unknown=(\d+) "
    r"reason=(none|budget_exhausted|nominal_gap|unsupported_ruleset|proof_missing|verification_failed)$"
)
BASE_RESULT_KEYS = {
    "format",
    "verdict",
    "strict",
    "nominal",
    "convention",
    "sakui",
    "evidence",
    "stats",
}


class Runner:
    def __init__(self, binary: str):
        self.binary = binary
        # The heaviest walks take ~9 s natively but ~65 s under ASan, past the default 30 s budget.
        sanitized = is_sanitized_binary(binary)
        self.timeout = 360 if sanitized else 60
        self.heavy_budget = ["--completeness-ms", "300000"] if sanitized else []
        self.passed = 0
        self.failed = 0

    def run(self, args):
        return subprocess.run(
            [self.binary] + args,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            timeout=self.timeout,
        )

    def check(self, cond: bool, name: str, detail: str = ""):
        if cond:
            self.passed += 1
            print(f"[PASS] {name}")
        else:
            self.failed += 1
            msg = f" ({detail})" if detail else ""
            print(f"[FAIL] {name}{msg}")

    def parse_text_completeness(self, stdout: str):
        matches = []
        for line in stdout.splitlines():
            if line.startswith("Completeness"):
                matches.append(line)
        return matches

    def assert_completeness_json(self, proc, name: str):
        if proc.returncode != 0:
            self.check(False, name, f"rc={proc.returncode} stderr={proc.stderr!r}")
            return None
        try:
            data = json.loads(proc.stdout)
        except json.JSONDecodeError as exc:
            self.check(False, name, f"invalid JSON: {exc}; stdout={proc.stdout!r}")
            return None
        expected_keys = BASE_RESULT_KEYS | {"completeness"}
        if set(data) != expected_keys:
            self.check(False, f"{name}_top_keys", f"got={sorted(data)}")
            return None
        c = data["completeness"]
        req_keys = {
            "status",
            "reason",
            "defects",
            "notes",
            "unknown_branches",
            "coverage",
            "findings",
        }
        if not isinstance(c, dict) or set(c) != req_keys:
            self.check(False, f"{name}_comp_keys", f"got={c!r}")
            return None
        if c["status"] not in VALID_STATUSES or c["reason"] not in VALID_REASONS:
            self.check(False, f"{name}_enums", f"status={c['status']} reason={c['reason']}")
            return None
        cov = c["coverage"]
        if (
            not isinstance(cov, dict)
            or set(cov) != {"attacker_nodes", "defender_nodes"}
            or not isinstance(cov["attacker_nodes"], int)
            or not isinstance(cov["defender_nodes"], int)
        ):
            self.check(False, f"{name}_coverage", f"cov={cov!r}")
            return None
        if not isinstance(c["findings"], list):
            self.check(False, f"{name}_findings_list", f"findings={c['findings']!r}")
            return None
        for f in c["findings"]:
            if set(f) != {"kind", "path", "move", "cert_sha256"}:
                self.check(False, f"{name}_finding_keys", f"f={f!r}")
                return None
            if f["cert_sha256"] is not None and not HEX64_RE.match(f["cert_sha256"]):
                self.check(False, f"{name}_finding_sha", f"sha={f['cert_sha256']!r}")
                return None
        return data


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bin", default="./kagero_tsume")
    args = ap.parse_args()
    r = Runner(args.bin)

    # 0. Default (no --completeness): no Completeness line, no completeness key in JSON.
    p_def_txt = r.run(["--sfen", COMP1])
    r.check(
        p_def_txt.returncode == 0 and not r.parse_text_completeness(p_def_txt.stdout),
        "Default_text_omits_completeness",
        p_def_txt.stdout,
    )
    p_def_json = r.run(["--sfen", COMP1, "--json"])
    r.check(
        p_def_json.returncode == 0
        and set(json.loads(p_def_json.stdout)) == BASE_RESULT_KEYS,
        "Default_json_omits_completeness",
        p_def_json.stdout,
    )

    # 1. §7 既知の完全作: Complete (1T / 4T consistent) + exact text line + JSON contract.
    p_c1_txt = r.run(["--sfen", COMP1, "--completeness"])
    lines = r.parse_text_completeness(p_c1_txt.stdout)
    m = TEXT_LINE_RE.match(lines[0]) if len(lines) == 1 else None
    r.check(
        p_c1_txt.returncode == 0
        and m is not None
        and m.groups() == ("Complete", "0", "0", "0", "none")
        and "verified=NO" not in p_c1_txt.stdout,
        "Sec7_1_complete_1ply_text_format",
        f"lines={lines!r}",
    )
    d_c1_1t = r.assert_completeness_json(
        r.run(["--sfen", COMP1, "--completeness", "--threads", "1", "--json"]),
        "Sec7_1_complete_1ply_1T",
    )
    d_c1_4t = r.assert_completeness_json(
        r.run(["--sfen", COMP1, "--completeness", "--threads", "4", "--json"]),
        "Sec7_1_complete_1ply_4T",
    )
    r.check(
        d_c1_1t is not None
        and d_c1_4t is not None
        and d_c1_1t["completeness"] == d_c1_4t["completeness"]
        and d_c1_1t["completeness"]["status"] == "Complete"
        and d_c1_1t["completeness"]["reason"] == "none"
        and d_c1_1t["completeness"]["defects"] == 0
        and d_c1_1t["completeness"]["notes"] == 0
        and d_c1_1t["completeness"]["unknown_branches"] == 0
        and d_c1_1t["completeness"]["coverage"]["attacker_nodes"] == 1,
        "Sec7_1_complete_1ply_1T_4T_match",
    )
    d_m3_1t = r.assert_completeness_json(
        r.run(["--sfen", MUDAAI3_COMP, "--completeness", "--threads", "1", "--json"]),
        "Sec7_1_complete_3ply_mudaai_1T",
    )
    d_m3_4t = r.assert_completeness_json(
        r.run(["--sfen", MUDAAI3_COMP, "--completeness", "--threads", "4", "--json"]),
        "Sec7_1_complete_3ply_mudaai_4T",
    )
    r.check(
        d_m3_1t is not None
        and d_m3_4t is not None
        and d_m3_1t["completeness"] == d_m3_4t["completeness"]
        and d_m3_1t["completeness"]["status"] == "Complete"
        and d_m3_1t["completeness"]["coverage"]["attacker_nodes"] == 2
        and d_m3_1t["completeness"]["coverage"]["defender_nodes"] == 1,
        "Sec7_1_complete_3ply_1T_4T_match",
    )

    # 2. §7 余詰: shorter_yozume, same_length_yozume, final_move_non_unique -> Incomplete (exit 0).
    d_short = r.assert_completeness_json(
        r.run(
            [
                "--sfen",
                SHORTER3,
                "--completeness",
                "--completeness-pv",
                "2c3b 2a1a N*2c",
                "--json",
            ]
        ),
        "Sec7_2_shorter_yozume",
    )
    r.check(
        d_short is not None
        and d_short["completeness"]["status"] == "Incomplete"
        and d_short["completeness"]["reason"] == "none"
        and d_short["completeness"]["defects"] >= 1
        and any(
            f["kind"] == "shorter_yozume"
            and f["move"] == "G*2b"
            and f["path"] == []
            and f["cert_sha256"] is not None
            for f in d_short["completeness"]["findings"]
        ),
        "Sec7_2_shorter_yozume_finding",
        str(d_short["completeness"]) if d_short else "",
    )

    d_same = r.assert_completeness_json(
        r.run(
            [
                "--sfen",
                YOZUME3,
                "--completeness",
                "--completeness-pv",
                "2c3b 2a1a N*2c",
                "--json",
            ]
        ),
        "Sec7_2_same_length_yozume",
    )
    r.check(
        d_same is not None
        and d_same["completeness"]["status"] == "Incomplete"
        and d_same["completeness"]["reason"] == "none"
        and d_same["completeness"]["defects"] >= 1
        and any(
            f["kind"] == "same_length_yozume" and f["cert_sha256"] is not None
            for f in d_same["completeness"]["findings"]
        ),
        "Sec7_2_same_length_yozume_finding",
        str(d_same["completeness"]) if d_same else "",
    )

    d_final = r.assert_completeness_json(
        r.run(
            [
                "--sfen",
                UNIQUE3,
                "--completeness",
                "--completeness-pv",
                "G*2c 2b1a G*1b",
                "--json",
            ]
            + r.heavy_budget
        ),
        "Sec7_2_final_move_non_unique",
    )
    r.check(
        d_final is not None
        and d_final["completeness"]["status"] == "Incomplete"
        and d_final["completeness"]["reason"] == "none"
        and any(
            f["kind"] == "final_move_non_unique"
            and f["path"] == ["G*2c", "2b1a"]
            and f["move"] == "G*2b"
            and f["cert_sha256"] is not None
            for f in d_final["completeness"]["findings"]
        ),
        "Sec7_2_final_move_non_unique_finding",
        str(d_final["completeness"]) if d_final else "",
    )

    # 3. §7 変長: variable_length_defence -> Incomplete (exit 0).
    d_varlen = r.assert_completeness_json(
        r.run(
            [
                "--sfen",
                VARLEN,
                "--completeness",
                "--completeness-pv",
                "L*3b 3a2a S*2b",
                "--json",
            ]
        ),
        "Sec7_3_variable_length_defence",
    )
    r.check(
        d_varlen is not None
        and d_varlen["completeness"]["status"] == "Incomplete"
        and d_varlen["completeness"]["reason"] == "none"
        and any(
            f["kind"] == "variable_length_defence"
            and f["path"] == ["L*3b"]
            and f["move"] == "3a4a"
            and f["cert_sha256"] is not None
            for f in d_varlen["completeness"]["findings"]
        ),
        "Sec7_3_variable_length_defence_finding",
        str(d_varlen["completeness"]) if d_varlen else "",
    )

    # 4. §7 駒余り: default (defect) -> Incomplete; --surplus-policy note / allowed_note -> CompleteWithNotes.
    d_surp_def = r.assert_completeness_json(
        r.run(["--sfen", SURPLUS1, "--completeness", "--json"]),
        "Sec7_4_surplus_default",
    )
    d_surp_note = r.assert_completeness_json(
        r.run(
            [
                "--sfen",
                SURPLUS1,
                "--completeness",
                "--surplus-policy",
                "note",
                "--json",
            ]
        ),
        "Sec7_4_surplus_note",
    )
    d_surp_anote = r.assert_completeness_json(
        r.run(
            [
                "--sfen",
                SURPLUS1,
                "--completeness",
                "--surplus-policy",
                "allowed_note",
                "--json",
            ]
        ),
        "Sec7_4_surplus_allowed_note",
    )
    r.check(
        d_surp_def is not None
        and d_surp_def["completeness"]["status"] == "Incomplete"
        and d_surp_def["completeness"]["defects"] == 1
        and d_surp_def["completeness"]["notes"] == 0,
        "Sec7_4_surplus_default_Incomplete",
    )
    r.check(
        d_surp_note is not None
        and d_surp_note["completeness"]["status"] == "CompleteWithNotes"
        and d_surp_note["completeness"]["defects"] == 0
        and d_surp_note["completeness"]["notes"] == 1
        and d_surp_note["completeness"]["unknown_branches"] == 0
        and d_surp_note["completeness"]["reason"] == "none",
        "Sec7_4_surplus_note_CompleteWithNotes",
    )
    r.check(
        d_surp_anote is not None
        and d_surp_anote["completeness"]["status"] == "CompleteWithNotes"
        and d_surp_anote["completeness"]["notes"] == 1,
        "Sec7_4_surplus_allowed_note_CompleteWithNotes",
    )

    # 5. §7 R0: final-move promotion/non-promotion equivalence does not block Complete.
    d_r0 = r.assert_completeness_json(
        r.run(["--sfen", R0_COMP1, "--completeness", "--json"]),
        "Sec7_5_r0_complete",
    )
    r.check(
        d_r0 is not None
        and d_r0["completeness"]["status"] == "Complete"
        and d_r0["completeness"]["defects"] == 0
        and d_r0["completeness"]["notes"] == 0
        and d_r0["completeness"]["unknown_branches"] == 0
        and any(
            f["kind"] == "promotion_equivalent" for f in d_r0["completeness"]["findings"]
        ),
        "Sec7_5_r0_does_not_block_Complete",
        str(d_r0["completeness"]) if d_r0 else "",
    )

    # 6. §7 予算切れ: low budget -> Unknown (budget_exhausted), never Complete (exit 0).
    d_low = r.assert_completeness_json(
        r.run(
            [
                "--sfen",
                MUDAAI3_COMP,
                "--completeness",
                "--completeness-nodes",
                "1",
                "--json",
            ]
        ),
        "Sec7_6_budget_exhausted_nodes",
    )
    r.check(
        d_low is not None
        and d_low["completeness"]["status"] == "Unknown"
        and d_low["completeness"]["reason"] == "budget_exhausted"
        and d_low["completeness"]["unknown_branches"] >= 1,
        "Sec7_6_low_budget_Unknown_budget_exhausted",
        str(d_low["completeness"]) if d_low else "",
    )

    # 7. §7 双玉: Unknown (unsupported_ruleset), exit 0.
    p_2k_txt = r.run(["--sfen", TWO_KINGS, "--completeness"])
    lines_2k = r.parse_text_completeness(p_2k_txt.stdout)
    r.check(
        p_2k_txt.returncode == 0
        and len(lines_2k) == 1
        and "status=Unknown" in lines_2k[0]
        and "reason=unsupported_ruleset" in lines_2k[0],
        "Sec7_7_two_kings_text",
        f"lines={lines_2k!r}",
    )
    d_2k = r.assert_completeness_json(
        r.run(["--sfen", TWO_KINGS, "--completeness", "--json"]),
        "Sec7_7_two_kings_json",
    )
    r.check(
        d_2k is not None
        and d_2k["completeness"]["status"] == "Unknown"
        and d_2k["completeness"]["reason"] == "unsupported_ruleset",
        "Sec7_7_two_kings_Unknown_unsupported_ruleset",
    )

    # 8. §7 改ざん + --export-completeness / --verify-completeness round-trip + overwrite guard.
    with tempfile.TemporaryDirectory() as td:
        cert_path = os.path.join(td, "comp1.completeness.json")
        p_exp = r.run(
            [
                "--sfen",
                COMP1,
                "--completeness",
                "--export-completeness",
                cert_path,
                "--json",
            ]
        )
        r.check(
            p_exp.returncode == 0 and os.path.isfile(cert_path),
            "Sec7_8_export_completeness_succeeds",
            p_exp.stderr,
        )
        p_ver = r.run(["--verify-completeness", cert_path])
        ver_json = json.loads(p_ver.stdout) if p_ver.stdout.strip() else {}
        r.check(
            p_ver.returncode == 0
            and ver_json.get("status") == "VALID"
            and ver_json.get("verdict") == "Complete",
            "Sec7_8_verify_completeness_roundtrip_VALID",
            f"rc={p_ver.returncode} out={p_ver.stdout!r}",
        )
        # Overwrite refusal without --force, allowed with --force.
        p_no_force = r.run(
            [
                "--sfen",
                COMP1,
                "--completeness",
                "--export-completeness",
                cert_path,
            ]
        )
        r.check(
            p_no_force.returncode == 2 and "already exists" in p_no_force.stderr,
            "Sec7_8_export_completeness_refuses_overwrite_without_force",
            f"rc={p_no_force.returncode} err={p_no_force.stderr!r}",
        )
        p_force = r.run(
            [
                "--sfen",
                COMP1,
                "--completeness",
                "--export-completeness",
                cert_path,
                "--force",
            ]
        )
        r.check(
            p_force.returncode == 0,
            "Sec7_8_export_completeness_allows_force_overwrite",
            p_force.stderr,
        )
        # Tamper 1: drop a proof from `proofs`.
        with open(cert_path, "r", encoding="utf-8") as fh:
            raw_cert = json.load(fh)
        dropped_path = os.path.join(td, "dropped.completeness.json")
        dropped = json.loads(json.dumps(raw_cert))
        first_sha = next(iter(dropped["proofs"]))
        del dropped["proofs"][first_sha]
        with open(dropped_path, "w", encoding="utf-8") as fh:
            json.dump(dropped, fh)
        p_drop = r.run(["--verify-completeness", dropped_path])
        drop_json = json.loads(p_drop.stdout) if p_drop.stdout.strip() else {}
        r.check(
            p_drop.returncode == 1 and drop_json.get("status") == "INVALID",
            "Sec7_8_tamper_drop_proof_INVALID",
            f"rc={p_drop.returncode} out={p_drop.stdout!r}",
        )
        # Tamper 2: mutate proof body in `proofs`.
        swapped_path = os.path.join(td, "swapped.completeness.json")
        swapped = json.loads(json.dumps(raw_cert))
        swapped["proofs"][first_sha] = swapped["proofs"][first_sha] + " "
        with open(swapped_path, "w", encoding="utf-8") as fh:
            json.dump(swapped, fh)
        p_swap = r.run(["--verify-completeness", swapped_path])
        swap_json = json.loads(p_swap.stdout) if p_swap.stdout.strip() else {}
        r.check(
            p_swap.returncode == 1 and swap_json.get("status") == "INVALID",
            "Sec7_8_tamper_replace_proof_INVALID",
            f"rc={p_swap.returncode} out={p_swap.stdout!r}",
        )

    # 9. §7 代表 PV 以外: defect ONLY inside non-作意 side branch (2b1a) while main PV (G*2c 2b2a G*2b) is clean.
    d_side = r.assert_completeness_json(
        r.run(
            [
                "--sfen",
                UNIQUE3,
                "--completeness",
                "--completeness-pv",
                "G*2c 2b2a G*2b",
                "--json",
            ]
            + r.heavy_budget
        ),
        "Sec7_9_side_branch_only_defect",
    )
    r.check(
        d_side is not None
        and d_side["completeness"]["status"] == "Incomplete"
        and any(
            f["kind"] == "final_move_non_unique"
            and f["path"] == ["G*2c", "2b1a"]
            and f["cert_sha256"] is not None
            for f in d_side["completeness"]["findings"]
        ),
        "Sec7_9_side_branch_defect_detected",
        str(d_side["completeness"]) if d_side else "",
    )

    # 10. NO_MATE fail-closed (never Complete, exit 0) & CLI mutual-exclusion checks (exit 2).
    d_nomate = r.assert_completeness_json(
        r.run(["--sfen", NO_MATE, "--completeness", "--json"]),
        "FailClosed_nomate_json",
    )
    r.check(
        d_nomate is not None
        and d_nomate["verdict"] == "NO_MATE"
        and d_nomate["completeness"]["status"] == "Unknown"
        and d_nomate["completeness"]["reason"] == "proof_missing",
        "FailClosed_nomate_Unknown_proof_missing",
    )
    p_nomate_txt = r.run(["--sfen", NO_MATE, "--completeness"])
    lines_nm = r.parse_text_completeness(p_nomate_txt.stdout)
    r.check(
        p_nomate_txt.returncode == 0
        and len(lines_nm) == 1
        and "status=Unknown" in lines_nm[0],
        "FailClosed_nomate_text",
        f"lines={lines_nm!r}",
    )

    for label, cli_args in [
        ("export_without_completeness", ["--sfen", COMP1, "--export-completeness", "/tmp/x.json"]),
        ("ms_without_completeness", ["--sfen", COMP1, "--completeness-ms", "100"]),
        ("nodes_without_completeness", ["--sfen", COMP1, "--completeness-nodes", "100"]),
        ("pv_without_completeness", ["--sfen", COMP1, "--completeness-pv", "1h1g"]),
        ("completeness_with_unique", ["--sfen", COMP1, "--completeness", "--unique"]),
        ("completeness_with_export_cert", ["--sfen", COMP1, "--completeness", "--export-cert", "/tmp/x.json"]),
        ("export_missing_path_flag", ["--sfen", COMP1, "--completeness", "--export-completeness", "--json"]),
        ("ms_zero_rejected", ["--sfen", COMP1, "--completeness", "--completeness-ms", "0"]),
        ("nodes_zero_rejected", ["--sfen", COMP1, "--completeness", "--completeness-nodes", "0"]),
        ("same_bundle_and_completeness_path", ["--sfen", COMP1, "--candidate-b", "--export-bundle", "/tmp/same.json", "--completeness", "--export-completeness", "/tmp/same.json"]),
    ]:
        p = r.run(cli_args)
        r.check(p.returncode == 2, f"CLI_reject_{label}", f"rc={p.returncode} err={p.stderr!r}")

    print(f"Summary: PASS={r.passed} FAIL={r.failed}")
    return 0 if r.failed == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
