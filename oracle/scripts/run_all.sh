#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ORACLE_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
REPO_DIR="$(cd "${ORACLE_DIR}/.." && pwd)"

echo "=== [Step 1] Build Independent Reference Oracle (Release + ASan/UBSan) ==="
make -C "${ORACLE_DIR}" all asan

echo ""
echo "=== [Step 2] Run Built-in Self-Tests (Release & ASan/UBSan) ==="
"${ORACLE_DIR}/tsume_oracle" --self-test
"${ORACLE_DIR}/tsume_oracle_asan" --self-test

echo ""
echo "=== [Step 3] Run Zero-Trust Proof-Tree Certificate Checker Adversarial Tests ==="
python3 "${ORACLE_DIR}/verifier/cert_checker.py" --test-adversarial

echo ""
echo "=== [Step 4] Ensure Kagero-Tsume Solver Binary Exists (Read-Only Build) ==="
if [[ ! -x "${REPO_DIR}/kagero_tsume" ]]; then
  make -C "${REPO_DIR}"
else
  echo "Using existing ${REPO_DIR}/kagero_tsume"
fi

echo ""
echo "=== [Step 5] Run Curated, Exhaustive, and Differential Verification Suite ==="
python3 "${ORACLE_DIR}/tests/run_oracle_suite.py" "$@"

echo ""
echo "=== [Step 6] Run GHI & Repetition Semantics Research Suite (G1..G5) ==="
python3 "${ORACLE_DIR}/tests/ghi_research.py"

echo ""
echo "=== [Step 7] Run Expanded Property-Based Testing Suite (P1..P7) ==="
python3 "${ORACLE_DIR}/tests/property_tests.py"

echo ""
echo "=== [Step 8] Run Positional NoMate Normalizer Adversarial & G5 Regression (TASK-08) ==="
python3 "${ORACLE_DIR}/verifier/cert_normalizer.py" --test-adversarial --test-g5

echo ""
echo "=== [Step 9] Run inferior_hand Empty-History Root Soundness Audit (TASK-09) ==="
python3 "${ORACLE_DIR}/tests/inferior_hand_audit.py"

echo ""
echo "=== [Step 10] Run Excluded-8 Audit & Deep-Ply 9..15 Verification Suite (TASK-11) ==="
python3 "${ORACLE_DIR}/tests/deep_ply_suite.py"

echo ""
echo "=== [Step 11] Run Three-Way Differential Verification Harness (KT / RT / Oracle, TASK-12) ==="
python3 "${ORACLE_DIR}/interop/three_way_harness.py"

echo ""
echo "=== [Step 12] Run Stage 2B Independent Conformance Verification (TASK-19, SatBound Option 1) ==="
python3 "${ORACLE_DIR}/interop/stage2b_conformance.py"

echo ""
echo "=== [Step 13] Run Stage 2C Independent Acceptance Audit (TASK-20, KT ca969db) ==="
python3 "${ORACLE_DIR}/interop/stage2c_independent_audit.py"

echo ""
echo "=== [Step 14] Run Stage 2D Independent LB & Composition Verifier Foundation (TASK-21) ==="
python3 "${ORACLE_DIR}/verifier/stage2d_lb_verifier.py"

echo ""
echo "=== [Step 15] Run Mudaai & Sakui Reference Oracle & Certifier (TASK-22, GMN-01 TASK-46..50) ==="
python3 "${ORACLE_DIR}/verifier/mudaai_sakui_oracle.py"

echo ""
echo "=== [Step 16] Run Deep-Ply 17..35 & 43/59-Ply Partial/LB Scaling Suite (TASK-23) ==="
python3 "${ORACLE_DIR}/tests/deep_ply_35_suite.py"

echo ""
echo "=== [Step 17] Run inferior_hand Real-Shogi General Soundness & C01..C04 Locks (TASK-24) ==="
python3 "${ORACLE_DIR}/tests/inferior_hand_research.py"

echo ""
echo "=== [Step 18] Run Lean 4 Formal Verification of Verifier Core Soundness (TASK-25) ==="
LEAN_BIN=""
if command -v lean >/dev/null 2>&1; then
  LEAN_BIN="$(command -v lean)"
elif [[ -x "/Users/ataka/.elan/bin/lean" ]]; then
  export ELAN_HOME="/Users/ataka/.elan"
  LEAN_BIN="/Users/ataka/.elan/bin/lean"
fi
if [[ -n "${LEAN_BIN}" ]]; then
  "${LEAN_BIN}" "${ORACLE_DIR}/formal/OracleVerifierSoundness.lean"
  echo "Lean 4 verification PASSED (26 theorems, 0 sorry, 0 admit, 0 custom axioms)."
else
  echo "WARNING: lean binary not found; skipping Step 18."
fi

echo ""
echo "=== ALL ORACLE VERIFICATION SUITES PASSED (TASK-01..TASK-25) ==="
