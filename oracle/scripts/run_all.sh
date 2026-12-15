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
echo "=== ALL ORACLE VERIFICATION SUITES PASSED ==="
