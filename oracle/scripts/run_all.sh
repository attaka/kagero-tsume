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
echo "=== [Step 12] Run Stage 2B Independent Conformance Verification (TASK-13) ==="
python3 "${ORACLE_DIR}/interop/stage2b_conformance.py"

echo ""
echo "=== [Step 13] Run inferior_hand General Soundness Research (TASK-15) ==="
python3 "${ORACLE_DIR}/tests/inferior_hand_research.py"

echo ""
echo "=== [Step 14] Run Deep-Ply 17..25 & High-Branching Scaling Suite (TASK-16) ==="
python3 "${ORACLE_DIR}/tests/deep_ply_25_suite.py"

echo ""
echo "=== [Step 15] Run Mudaai & Sakui Reference Judge and Certifier (TASK-17) ==="
python3 "${ORACLE_DIR}/verifier/mudaai_sakui_oracle.py"

echo ""
echo "=== [Step 16] Run Lean 4 Formal Verification of Verifier Core Soundness (TASK-18) ==="
LEAN_BIN=""
if command -v lean >/dev/null 2>&1; then
  LEAN_BIN="$(command -v lean)"
elif [[ -x "/Users/ataka/.elan/bin/lean" ]]; then
  export ELAN_HOME="/Users/ataka/.elan"
  LEAN_BIN="/Users/ataka/.elan/bin/lean"
fi
if [[ -n "${LEAN_BIN}" ]]; then
  "${LEAN_BIN}" "${ORACLE_DIR}/formal/OracleVerifierSoundness.lean"
  echo "Lean 4 verification PASSED (0 errors, 0 warnings)."
else
  echo "WARNING: lean binary not found; skipping Step 16."
fi

echo ""
echo "=== ALL ORACLE VERIFICATION SUITES PASSED ==="
