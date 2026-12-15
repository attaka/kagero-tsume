# PHASE2 DS-01 Report — Proof Codec / Independent Verifier Trial

**Repository:** `/Users/ataka/kagero-tsume-ds01`  
**Branch:** `feat/phase2-trial-ds01`  
**Implementation commit:** `d151642745344f30e372fa18011aa5f7132d3434` (`d151642`)  
**Report commit:** a separate docs commit directly following `d151642` (this file).

## 1. Final Results

All checks below were run on the committed working tree state (`d151642`).

| Command | Result | Notes |
| --- | --- | --- |
| `./build/other_2a` | **801/801 checks passed** | `tests/test_phase2a.cpp` rebuilt from current sources; prompt estimated 797, current file contains 801 checks. |
| `make test-phase2` | **318 passed, 0 failed (318 checks)** | `tests/phase2_test.cpp` + `tests/data/adversarial_47`. |
| `./build/adversarial_driver tests/data/adversarial_47/expectations.json` | **confirmed 47/47 PASS** | Driver rebuilt from current `src/proof/*.cpp`; provisional 0/0, open 0/0. |
| `make test` | **52/52 passed** | Solver self-test; `total_nodes=18914`, no failures. |
| `make test-asan` | **ASan/UBSan clean** | `kagero_tsume_asan --self-test` exit 0 (52/52) and `phase2_test_asan tests/data/adversarial_47` exit 0 (318/318). |

Additional checks performed:
- `git diff --cached --check`: clean.
- No changes were made to `reference/`, the `main` branch, GMN repositories, or `src/kagero_tsume.cpp`.
- `tests/data/adversarial_47/expectations.json` was not modified in this run; all 47 expectations remain intact.
- `tests/adversarial_driver.cpp` and `tests/data/adversarial_61/` remain untracked and were intentionally not committed.

## 2. Changes Made in This Run

### Test-only fixes (`tests/test_phase2a.cpp`)

1. **Prefix-repetition history fixture (previously lines ~951–966)**
   - Old fixture used `["5i5h","5a5b","5h5i","5b5a"]` with `4k4/.../4P4 b - 1`; `5h5i` is an illegal backward pawn move, so the parser correctly rejected it as `MALFORMED_HEADER_OR_SFEN` before the intended repetition check.
   - Replacement is a legal 4-ply cycle under `single_king`:
     - SFEN: `4k4/9/9/9/9/9/9/9/5G3 b - 1` (defender king 5a, attacker gold 4i)
     - History: `["4i4h","5a5b","4h4i","5b5a"]`
     - `Q0=(K5a,G4i,b) → Q1=(K5a,G4h,w) → Q2=(K5b,G4h,b) → Q3=(K5b,G4i,w) → Q4=(K5a,G4i,b)=Q0`.
   - Intent preserved: `contract_b` rejects with `INVALID/HISTORY_REVISIT` (root repeat not allowed for `mate`), while `contract_a` excludes index 0 from the repetition record and parses successfully.

2. **SatBound overflow test fixture (previously line ~1304)**
   - Changed path from `tests/data/adversarial_61/cases/BASE-03_lower_bound_1ply.json` (provisional file lacks `claim_scope` and is correctly rejected) to the verified `tests/data/adversarial_47/cases/BASE-03_lower_bound_1ply.json` (has `claim_scope`, verifies `VALID`, `derived_plies=1`).
   - Test still asserts `UNKNOWN/VERIFY_BOUND_OVERFLOW` and exit code 2 when `simulate_sat_bound_overflow=true`.

No verifier defect was exposed by these failures; both were test-side fixture issues. No 47 expectation was weakened or changed.

### Committed prior work

The commit includes the prior run #2 verifier/parser work, including the previously unstaged cycle-check reordering in `src/proof/verifier.cpp`:
- For acyclic certificate kinds, cycle detection on the reachable subgraph now runs before state-binding/semantic checks, producing `CYCLE_DETECTED` for structural cycles (ADV-09A/09B).
- Reachable-node coverage is checked before unreachable-node rejection, preserving `UNREACHABLE_NODE` for an unreachable cycle island (ADV-09C).

## 3. Verified / Unverified / Not Started

### Verified
- Strict `kagero.cert.v1` JSON parsing/codec and header/ruleset/SFEN/history validation.
- Independent verifier behavior for all four certificate kinds on the 47-case adversarial dataset (`47/47`) and 318 Phase 2A/2B checks.
- `SatBound` saturating arithmetic, overflow detection path, and budget `UNKNOWN` separation.
- `tests/test_phase2a.cpp` unit/boundary checks (`801/801`).
- Phase 1 solver self-test (`52/52`) and ASan/UBSan runs for both solver self-test and Phase 2 tests.
- Local commit `d151642`; no merge and no push performed.

### Unverified
- Full solver-to-certificate extraction / search integration (Stages 2C/2D/2E/2F) — not exercised by this trial implementation.
- `--export-cert` / `--verify-cert` CLI boundary behavior (not implemented/verified here).
- Independent oracle (`tsume_oracle`) differential comparison and RT interop checks.
- Proposed 61-case dataset (`tests/data/adversarial_61/`); it remains untracked and is not part of the verified suite.
- `tests/adversarial_driver.cpp` remains untracked; it was used locally for the 47/47 summary check only.

### Not started
- Solver-side certificate extraction, shortest-mate upper/lower-bound integration, CLI, and interop (2F) work beyond the verifier/codec scope of DS-01.

## 4. Remaining Defects / Spec Differences / Open Questions

1. **`SatBound` threshold offset: `d+1` vs RC1 `d`**
   - RC1 `reference/docs/PROOF_MODEL.md §4.2` states comparison `proven_lb(v) >= Finite(d)`.
   - Implementation uses stricter `sat_ge_offset(b, d)` requiring `proven_lb >= Finite(d+1)` (i.e. `L* > d`), avoiding `uint32_t d+1` wraparound. `d == 0` is special-cased as a vacuous `NoMate_{<=0}` claim and skips the numeric threshold.
   - `sat_bound.hpp` comments cite an external final-audit document requiring `d+1`; `tests/test_phase2a.cpp` pins this stricter choice.
   - **Audit needed:** confirm which rule is normative for this branch and whether the `d == 0` skip is acceptable.

2. **`node.id == array index` assumption**
   - Parser (`cert_json.cpp`) and verifier (`verifier.cpp`) both reject any node whose `id` differs from its array index with `NODE_ID_OUT_OF_RANGE`; internal algorithms index nodes by array position.
   - `CERTIFICATE_FORMAT.md §3.1` specifies nonempty nodes, `root < nodes.size()`, and `edge.child < nodes.size()`, but does not explicitly require contiguous IDs or `id == index`.
   - The 47 dataset uses contiguous IDs `0..N-1`, so all current tests pass.
   - **Audit needed:** confirm whether `id == index` is intended or whether arbitrary unique uint32 IDs must be supported.

3. **Budget model is deterministic and approximate**
   - Defaults: `max_verify_nodes = 10,000,000`, `max_verify_bytes = 512 MiB`, `max_verify_time_ms = 0` (wall-clock disabled by default for determinism).
   - Memory budget is checked using a static estimate `256 + 512*n + 64*edges + 64*history_len`, not actual heap allocation.
   - Node budget checks DAG node count `n` up front, not total visited work across history propagation/DFS.
   - Wall-clock time is checked only inside the state-binding BFS loop (`verifier.cpp`), not in every semantic/lower-bound/DFS loop.
   - `external_stop` and `force_deadline_expired` are checked once at entry; `simulate_sat_bound_overflow` is a test-only injection flag for ADV-08D (normal `sat_add1` overflow paths are also handled).
   - **Audit needed:** confirm whether these deterministic approximations satisfy the budget contract or need stricter enforcement.

4. **Dataset compatibility: omitted `defender_hand_mode`**
   - The 47 dataset cases omit `defender_hand_mode` in `ruleset`; parser defaults it to `remaining` (documented/test-pinned) rather than rejecting the header. `CERTIFICATE_FORMAT.md` lists the ruleset fields as a required object; confirm whether omission should remain allowed for dataset compatibility.

5. **Test-only fixture corrections**
   - The two `test_phase2a.cpp` failures were invalid test fixtures, not verifier defects; see §2.
   - Current `test_phase2a` check count is 801 (not 797 as estimated in the handoff prompt).

6. **Minor non-functional note**
   - `src/proof/sat_bound.hpp` contains an absolute developer-machine path (`/Users/ataka/kagero-tsume/SPEC_DIFF_FINAL_AUDIT.md`) in a source comment; consider replacing it with a repository-relative reference during review.

## 5. Audit Requests

1. Adjudicate the `SatBound` threshold rule: RC1 `proven_lb >= Finite(d)` vs implemented stricter `>= Finite(d+1)`, including the `d == 0` special case.
2. Confirm or reject the `node.id == array index` normalization requirement in `kagero.cert.v1`.
3. Confirm the budget model (static memory estimate, upfront node-count limit, BFS-only wall-clock check, default-disabled time limit, test-only `simulate_sat_bound_overflow` injection).
4. Confirm whether missing `defender_hand_mode` should continue to default to `remaining`.
5. Independently review that all 47 expectations in `tests/data/adversarial_47/expectations.json` are unchanged and that the two `test_phase2a.cpp` fixture edits preserve their intended contract assertions.
6. Decide whether `tests/adversarial_driver.cpp` and the provisional 61-case dataset should be committed in a future change after verification.

## 6. Run Metadata

- Model: DeepSeek V4.1 Flash (single agent, no Pro/subagent calls).
- Step budget: standard verification/commit task (~20 tool steps); approximately 15 steps used (~75%).
- Model breakdown: Flash 100%, Pro 0%.
