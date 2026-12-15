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
echo "=== [Step 3] Ensure Kagero-Tsume Solver Binary Exists (Read-Only Build) ==="
if [[ ! -x "${REPO_DIR}/kagero_tsume" ]]; then
  make -C "${REPO_DIR}"
else
  echo "Using existing ${REPO_DIR}/kagero_tsume"
fi

echo ""
echo "=== [Step 4] Run Curated, Exhaustive, and Differential Verification Suite ==="
python3 "${ORACLE_DIR}/tests/run_oracle_suite.py" "$@"

echo ""
echo "=== ALL ORACLE VERIFICATION SUITES PASSED ==="
