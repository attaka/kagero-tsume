#!/usr/bin/env python3
"""TASK-47: Phase 2 Proof-Chain Integrated 10-Mutant Campaign on isolated d352ab7."""
import os
import shutil
import subprocess
import sys
import tempfile

BASE_DIR = "/tmp/kt_task42_48_run"
ISO_SRC = os.path.join(BASE_DIR, "iso_d352ab7")
SUITE_CPP = os.path.join(BASE_DIR, "chain_suite.cpp")

MUTANTS = [
    ("MC01_INVERT_UB_LB_CMP", "src/proof/extractor_lb.cpp",
     "if (!lb.is_finite() || lb.value() > ub)",
     "if (!lb.is_finite() || lb.value() < ub)",
     "上下界比較演算子の反転 (lb > ub -> lb < ub)"),
    ("MC02_DELETE_CONTRADICTION_CHECK", "src/proof/extractor_lb.cpp",
     "if (!lb.is_finite() || lb.value() > ub)",
     "if (false && (!lb.is_finite() || lb.value() > ub))",
     "矛盾検査の削除"),
    ("MC03_DELETE_PARITY_ADJUSTMENT", "src/proof/extractor_lb.cpp",
     "if (lb.value() == ub || (ub >= 1u && (ub % 2u) == 1u && lb.value() == ub - 1u))",
     "if (lb.value() == ub)",
     "偶奇補正の削除"),
    ("MC04_MISCONVERT_INFINITE", "src/proof/extractor_lb.cpp",
     "if (!lb.is_finite() || lb.value() > ub)",
     "if (lb.is_finite() && lb.value() > ub)",
     "Infinite の誤変換 (!lb.is_finite() 無視)"),
    ("MC05_DELETE_REMAINING_HAND", "src/proof/types.hpp",
     "key.white_hand[pi] = static_cast<uint8_t>(TOTAL_PIECES[pi] - board_pt_count[pt] - explicit_black[pt]);",
     "key.white_hand[pi] = static_cast<uint8_t>(explicit_white[pt]);",
     "SFEN 残余持駒補完の削除"),
    ("MC06_FORCE_NORMALIZE_UNSUPPORTED", "src/proof/types.hpp",
     "if (r.defender_hand_mode != DefenderHandMode::REMAINING) {\n        return VerificationFailureKind::UNSUPPORTED_PROFILE;\n    }",
     "if (false && r.defender_hand_mode != DefenderHandMode::REMAINING) {\n        return VerificationFailureKind::UNSUPPORTED_PROFILE;\n    }",
     "非対応形式の強制正規化"),
    ("MC07_PROMOTE_UNKNOWN_TO_VALID", "src/proof/verifier.cpp",
     'return VerificationResult::make_failure(\n                VerificationFailureKind::VERIFY_NODE_LIMIT, "max_verify_nodes exceeded");',
     'return VerificationResult::make_valid(nodes_visited, 0, SatBound::zero(), 0);',
     "UNKNOWN から VALID への昇格 (VERIFY_NODE_LIMIT)"),
    ("MC08_DIRECT_FORGE_VALID", "src/proof/extractor_lb.cpp",
     "out.ub_verification = IndependentVerifier::verify(*ub_cert, budget, scope);",
     "out.ub_verification = VerificationResult::make_valid(0, 0, SatBound::zero(), ub_cert->header.bound_plies.value_or(1));",
     "検証済み状態の直接生成 (IndependentVerifier バイパス)"),
    ("MC09_CROSS_SFEN_COMPOSITION", "src/proof/extractor_lb.cpp",
     "if (!headers_compatible(ub_cert->header, lb_cert->header, scope, compat_err))",
     "if (false && !headers_compatible(ub_cert->header, lb_cert->header, scope, compat_err))",
     "異なる局面・規則の証明書合成"),
    ("MC10_BUDGET_EXHAUSTED_AS_VALID", "src/proof/extractor_nomate.cpp",
     "if (auto berr = check_budget(depth)) {\n            return *berr;\n        }",
     "if (false) { (void)check_budget(depth); }",
     "予算枯渇状態の成功扱い (NoMateDagExtractor)"),
]

def build_and_run(work_dir):
    bin_path = os.path.join(work_dir, "chain_bin")
    cmd = [
        "clang++", "-std=c++20", "-O1", "-fsanitize=address,undefined",
        f"-I{work_dir}",
        SUITE_CPP,
        os.path.join(work_dir, "src/proof/verifier.cpp"),
        os.path.join(work_dir, "src/proof/cert_json.cpp"),
        os.path.join(work_dir, "src/proof/extractor_mate.cpp"),
        os.path.join(work_dir, "src/proof/extractor_lb.cpp"),
        os.path.join(work_dir, "src/proof/extractor_nomate.cpp"),
        "-o", bin_path,
    ]
    c = subprocess.run(cmd, capture_output=True, text=True)
    if c.returncode != 0:
        return ("COMPILE_ERROR", c.stderr[:300])
    r = subprocess.run([bin_path], capture_output=True, text=True, timeout=15)
    return ("PASS" if r.returncode == 0 else "FAIL", (r.stdout + r.stderr).strip())

def main():
    print("=== TASK-47: PHASE 2 PROOF-CHAIN INTEGRATED MUTATION CAMPAIGN (d352ab7, ASan/UBSan) ===")
    with tempfile.TemporaryDirectory() as tmp:
        base_copy = os.path.join(tmp, "base")
        shutil.copytree(ISO_SRC, base_copy)
        st, out = build_and_run(base_copy)
        print(f"BASELINE: {st} | {out}")
        if st != "PASS":
            sys.exit(2)

        counts = {"KILLED": 0, "SURVIVED": 0, "EQUIVALENT": 0, "UNVERIFIED": 0}
        for mid, relpath, old, new, desc in MUTANTS:
            m_dir = os.path.join(tmp, mid)
            shutil.copytree(ISO_SRC, m_dir)
            fpath = os.path.join(m_dir, relpath)
            txt = open(fpath, "r", encoding="utf-8").read()
            if old not in txt:
                counts["UNVERIFIED"] += 1
                print(f"[UNVERIFIED] {mid:<34} | pattern not found in {relpath} ({desc})")
                continue
            txt2 = txt.replace(old, new, 1)
            open(fpath, "w", encoding="utf-8").write(txt2)
            st, out = build_and_run(m_dir)
            if st == "FAIL":
                counts["KILLED"] += 1
                first_line = out.splitlines()[0] if out else ""
                print(f"[KILLED    ] {mid:<34} | {first_line} | {desc}")
            elif st == "PASS":
                counts["SURVIVED"] += 1
                print(f"[SURVIVED  ] {mid:<34} | passed all live proof-chain checks (requires soundness-broken input or dedicated unit test) | {desc}")
            else:
                counts["UNVERIFIED"] += 1
                print(f"[UNVERIFIED] {mid:<34} | {st}: {out} | {desc}")

        print("\n=== TASK-47 SUMMARY ===")
        print(f"Total Mutants : {len(MUTANTS)}")
        for k, v in counts.items():
            print(f"{k:<14}: {v}")

if __name__ == "__main__":
    main()
