# PHASE2 DS-01 Report — Proof Codec / Independent Verifier Trial

**Repository:** `/Users/ataka/kagero-tsume-ds01`  
**Branch:** `feat/phase2-trial-ds01`  
**Implementation commit:** `d151642745344f30e372fa18011aa5f7132d3434` (`d151642`)  
**Verification-tool commit:** `3b09c1a` (`tests/adversarial_driver.cpp`, Makefile targets)  
**Report commits:** `1ba7172` (initial report) and this docs update (see `git log -- PHASE2_DS01_REPORT.md`)

No changes were made to `reference/`, `src/kagero_tsume.cpp`, the `main` branch, or the GMN/oracle/adv repositories. No merge or push was performed.

## 1. Final Results

All checks below were run on the working tree state containing `d151642` plus the verification-tool commit `3b09c1a`.

| Command | Result | Notes |
| --- | --- | --- |
| `make -B kagero_tsume && ./kagero_tsume --self-test` | **52/52 passed** | Forced rebuild via `c++ -O3 -std=c++20 -mcpu=apple-m2 -flto=thin -Wall -Wextra -Werror -pthread`; `total_nodes=18914 tt_hits=12867 mudaai_skips=159 tca_bumps=123 total_time=32.79ms (576762 nps)`. |
| `make test-phase2` | **318 passed, 0 failed (318 checks)** | `tests/phase2_test.cpp` + `tests/data/adversarial_47`; exit 0. |
| `make phase2a-test` | **801/801 checks passed** | `tests/test_phase2a.cpp`, built with `-Wall -Wextra -Werror`; exit 0. (Prompt estimated 797; current file has 801 checks.) |
| `make adversarial-driver` | **confirmed 47/47 PASS** | Independent manifest-driven driver against fixed reference manifest `reference/docs/phase2_adversarial_dataset/manifest.json`; provisional 0/0, open 0/0; exit 0. |
| `make test-asan` | **ASan/UBSan clean, exit 0** | `build/kagero_tsume_asan --self-test` 52/52 passed; `build/phase2_test_asan tests/data/adversarial_47` 318 passed / 0 failed; zero AddressSanitizer/UBSan runtime error lines. |

Dataset / expectation integrity checks:
- All 47 case files in `tests/data/adversarial_47/cases/` are byte-identical to the corresponding files under `reference/docs/phase2_adversarial_dataset/`.
- `tests/data/adversarial_47/expectations.json` has 0 differences from the reference manifest in `expected_status`, `expected_failure_kind`, `expected_derived_plies`, `expected_cli_exit_code`, and `budget_override`. Expectations were not changed or weakened.
- `reference/` and `build/` remain untracked/ignored; `tests/data/adversarial_61` does not exist (removed; only `tests/data/adversarial_47` is present).
- Run logs are kept under `build/logs/` (git-ignored).

## 2. Changes Made

### Implementation (committed in `d151642`)

- `src/proof/` (new module; `src/kagero_tsume.cpp` untouched): `cert_types.hpp`, `checked_arith.hpp`, `sat_bound.hpp`, `json.hpp/.cpp`, `cert_json.hpp/.cpp`, `shogi_position.hpp/.cpp`, `verifier.hpp/.cpp`.
- `tests/phase2_test.cpp`: Phase 2A/2B tests, deterministic budget separation, and the 47-case adversarial suite.
- `tests/test_phase2a.cpp`: additional unit/boundary suite (801 checks).
- `tests/data/adversarial_47/`: copy of the fixed v1 reference dataset (47 cases + expectations).
- `Makefile`: added `test-phase2`, `test-asan`, `test-all`, and updated `clean`; default target/flags and Phase 1 source untouched.

Verification-phase change in `src/proof/verifier.cpp` (folded into `d151642`):
- For acyclic certificate kinds, cycle detection on the reachable subgraph now runs before state-binding/semantic checks, yielding `CYCLE_DETECTED` for reachable structural cycles (ADV-09A/09B).
- Per-node semantic checks are restricted to the reachable subgraph and run before unreachable-node rejection, so coverage failures on reachable nodes (e.g. ADV-01C missing branch with an orphaned node) take precedence over `UNREACHABLE_NODE`, while an unreachable cycle island still yields `UNREACHABLE_NODE` (ADV-09C).

### Test-side fixes (`tests/test_phase2a.cpp`, committed in `d151642`)

1. **Prefix-repetition history fixture**
   - Old fixture `["5i5h","5a5b","5h5i","5b5a"]` from `4k4/.../4P4 b - 1` contained the illegal backward pawn move `5h5i`; the parser correctly rejected it as `MALFORMED_HEADER_OR_SFEN` before repetition analysis.
   - Replacement is a legal 4-ply cycle (`single_king`): SFEN `4k4/9/9/9/9/9/9/9/5G3 b - 1` (white king 5a, black gold 4i), history `["4i4h","5a5b","4h4i","5b5a"]`, returning to Q0 after 4 plies.
   - Intent preserved: `contract_b` rejects with `INVALID/HISTORY_REVISIT`; `contract_a` excludes the index-0 prefix position and parses successfully.
2. **SatBound overflow / BASE-03 fixture**
   - Replaced the removed provisional 61-case path with `tests/data/adversarial_47/cases/BASE-03_lower_bound_1ply.json` (has `claim_scope`, verifies `VALID`, `derived_plies=1`).
   - The test still asserts `UNKNOWN/VERIFY_BOUND_OVERFLOW` / exit code 2 under `simulate_sat_bound_overflow=true`.
3. **Cycle-detection test**
   - Left as-is (reachable 2-node cycle must yield `INVALID/CYCLE_DETECTED`); it passes with the committed verifier ordering. The failure was not dismissed as a test error.

No verifier defect was exposed by the remaining `test_phase2a` failures; both were test-side fixtures. The cycle case exercised the verifier's failure-kind ordering, which was corrected in `verifier.cpp`.

### Verification tooling (committed in `3b09c1a`)

- `tests/adversarial_driver.cpp`: manifest-driven driver (`parse_certificate_json` → `budget_override` → `verify_certificate`), compares `expected_status` / `expected_failure_kind` / `expected_derived_plies` / `expected_cli_exit_code`, separates confirmed/provisional/open cases, exits non-zero on confirmed mismatch.
- `Makefile`: added `$(PHASE2A_TEST)` / `phase2a-test` and `$(ADV_DRIVER)` / `adversarial-driver` targets (with `V1_MANIFEST ?= reference/docs/phase2_adversarial_dataset/manifest.json`).

## 3. Spec Mapping

| Area | Spec reference | Implementation |
| --- | --- | --- |
| Header / schema / strict JSON / field whitelist / `claim_scope` / DAG | `CERTIFICATE_FORMAT.md`, `PHASE2_SPEC` | `cert_json.hpp/.cpp`, `json.hpp/.cpp` (rejects unknown fields, unsupported versions/profiles/rulesets with `UNKNOWN/UNSUPPORTED_*`) |
| Certificate semantics (MATE / NO_MATE / VALUE_UPPER_BOUND / VALUE_LOWER_BOUND), node kinds, exact state binding | `PROOF_MODEL.md` | `verifier.cpp`, `cert_types.hpp` |
| `SatBound` with checked arithmetic (`Infinite \| Finite(0..UINT32_MAX-1)`, overflow is not `Infinite`) | `PROOF_MODEL.md §4.2` | `sat_bound.hpp`, `checked_arith.hpp` |
| History contracts A/B, claim scope, path-dependent sharing | `PROOF_MODEL.md` | `verifier.cpp` (`HISTORY_REVISIT`, `PATH_DEPENDENT_SHARING`) |
| SFEN / movegen (uchifuzume, nifu, dead squares, remaining hand) | Phase 2 specs / test plan | `shogi_position.hpp/.cpp` |
| Deterministic budget separation (`UNKNOWN`) | `PHASE2_SPEC` / `CERTIFICATE_FORMAT.md` | `verifier.cpp` (`VerifyBudget`) |
| Test plan A-* / adversarial 47 (GMN-04 v1) | `PHASE2_TEST_PLAN.md`, `reference/docs/phase2_adversarial_dataset/manifest.json` | `tests/phase2_test.cpp`, `tests/test_phase2a.cpp`, `tests/adversarial_driver.cpp` |

## 4. Verified / Unverified / Not Started

### Implemented + verified
- Strict `kagero.cert.v1` JSON codec (parse/serialize, unknown-field and header validation).
- Independent verifier behavior for all four certificate kinds on the 47-case adversarial dataset (`47/47`, two independent harnesses) and 318 Phase 2A/2B checks.
- `SatBound` arithmetic, overflow injection path (`simulate_sat_bound_overflow`), and budget `UNKNOWN` separation.
- `tests/test_phase2a.cpp` unit/boundary suite (`801/801`).
- Phase 1 solver self-test (`52/52`) after forced rebuild, and ASan/UBSan runs for both solver self-test and Phase 2 tests.
- Local commits `d151642`, `1ba7172`, `3b09c1a`; no merge, no push.

### Implemented + partially verified / needs ruling
- The open questions in §5 (threshold offset `d+1` vs `d`, `d==0`, `id==index`, budget approximateness, SFEN strictness, failure-kind precedence). Code behaves as described and passes the fixed 47-case suite, but normative acceptance is pending.

### Not implemented / not started
- Solver-side certificate extraction/search integration (Stages 2C/2D/2E/2F) and `--export-cert` / `--verify-cert` CLI boundary — the Phase 2 module is not wired into `src/kagero_tsume.cpp`.
- Oracle (`tsume_oracle`) differential comparison and RT interop checks.
- TSan run (optional; not run).
- 61-case v3 manifest compliance (see §5.7).

## 5. Open Questions / Spec Differences (not self-adjudicated)

1. **`SatBound` threshold offset: `d+1` vs RC1 `d`**
   - RC1 `reference/docs/PROOF_MODEL.md §4.2` states `proven_lb(v) >= Finite(d)`.
   - `sat_bound.hpp::sat_ge_offset(b, d)` implements the stricter `>= Finite(d+1)` (i.e. `L* > d`), citing the final-audit requirement, avoiding `uint32_t` wraparound; `tests/test_phase2a.cpp` pins this choice.
   - `d == 0` is treated as the vacuous `NoMate_{<=0}` claim: `verifier.cpp` skips the numeric threshold when `d > 0` is false.
   - **Ruling requested:** which threshold is normative, and whether the `d == 0` skip is acceptable.

2. **`node.id == array index` assumption**
   - Parser and verifier reject any node whose `id` differs from its array index with `NODE_ID_OUT_OF_RANGE`; all algorithms index by array position.
   - `CERTIFICATE_FORMAT.md` specifies `root < nodes.size()` and `edge.child < nodes.size()` but does not explicitly require contiguous IDs or `id == index`.
   - All 47 cases use contiguous IDs. **Ruling requested.**

3. **Budget model is deterministic and approximate**
   - Defaults: `max_verify_nodes = 10'000'000`, `max_verify_bytes = 512 MiB`, `max_verify_time_ms = 0` (wall-clock disabled by default for determinism).
   - Memory budget uses a static estimate `256 + 512*n + 64*edges + 64*history_len`, not actual heap allocation.
   - Node budget checks DAG node count `n` up front, not total visited work across history propagation/DFS.
   - Wall-clock deadline is checked only inside the state-binding BFS loop; `external_stop` and `force_deadline_expired` are checked once at entry.
   - **Ruling requested:** whether these approximations satisfy the budget contract.

4. **SFEN / check-state strictness observations**
   - `parse_sfen_strict` accepts an uppercase side letter `B`/`W` (side token is lowercased before validation) and accepts 3-token SFEN (move count is validated only when a 4th token exists). This matches Phase 1 `parse_sfen` leniency but is not explicitly required by the Phase 2 format doc.
   - `parse_certificate_json` rejects a root where the defender is already in check (`"defender is already in check at the root"`); `parse_sfen_strict` rejects initial SFEN where the non-mover king is already in check (`"non-mover king already in check"`).
   - **Ruling requested:** whether Phase 2 should be stricter (reject uppercase/3-token) and whether these check-state rules are the intended ones.

5. **Failure-kind precedence**
   - Current order: budget → forbidden node kind → reachability computation → reachable-subgraph cycle check (acyclic kinds) → root derivation → state binding (with BFS deadline check) → per-node semantics on reachable subgraph → unreachable-node rejection → history/lower-bound analysis.
   - Consequences: missing/duplicate branch errors on reachable nodes outrank orphan `UNREACHABLE_NODE`; unreachable cycle islands yield `UNREACHABLE_NODE`; reachable cycles yield `CYCLE_DETECTED`.
   - Consistent with the 47-case expectations (ADV-01C, ADV-09A/09B/09C); **spec codification requested**.

6. **Omitted `defender_hand_mode` in dataset headers**
   - All 47 cases omit `defender_hand_mode`; the parser defaults it to `remaining`. `CERTIFICATE_FORMAT.md` lists the ruleset object's fields; confirm omission remains permitted for v1 dataset compatibility.

7. **Dataset lineage: fixed 47-case v1 vs provisional 61-case v3**
   - This report verifies compliance with the fixed `reference/docs/phase2_adversarial_dataset/` **47-case v1** dataset and the corresponding RC1 docs.
   - The 61-case manifest in `/Users/ataka/kagero-tsume-adv/` (v3) has a different schema (most cases lack `claim_scope`) and differs on at least ADV-08D (`INVALID/BOUND_VIOLATION` vs v1's `UNKNOWN/VERIFY_BOUND_OVERFLOW` with `simulate_sat_bound_overflow`). It was under active modification and was **not** used as a gate or copied into this worktree.
   - **47-case v1 compliance must not be read as compliance with the latest GMN/v3 spec.**

8. **Minor non-functional note**
   - `src/proof/sat_bound.hpp` contains an absolute developer-machine path (`/Users/ataka/kagero-tsume/SPEC_DIFF_FINAL_AUDIT.md`) in a comment; consider replacing it with a repository-relative reference.

## 6. Audit Requests

1. Adjudicate the `SatBound` threshold rule: RC1 `proven_lb >= Finite(d)` vs implemented stricter `>= Finite(d+1)`, including the `d == 0` special case.
2. Confirm or reject the `node.id == array index` normalization requirement in `kagero.cert.v1`.
3. Confirm the budget model (static memory estimate, upfront node-count limit, BFS-only wall-clock check, default-disabled time limit, test-only `simulate_sat_bound_overflow` injection).
4. Confirm SFEN strictness policy (uppercase side letter, 3-token SFEN, root/non-mover-in-check rejection).
5. Confirm whether missing `defender_hand_mode` should continue to default to `remaining`.
6. Codify the failure-kind precedence (reachable coverage before unreachable-node rejection; reachable-subgraph cycle check before state binding).
7. Independently verify that all 47 expectations in `tests/data/adversarial_47/expectations.json` match the fixed reference manifest and that the `test_phase2a.cpp` fixture edits preserve their intended assertions.
8. Clarify the relationship between the fixed 47-case v1 dataset and the evolving 61-case v3 GMN manifest, and which one is the acceptance gate for Phase 2.

## 7. Run Metadata

- Model: DeepSeek V4.1 Flash (single agent; no Pro/subagent calls); model breakdown Flash 100% / Pro 0%.
- This report-update session: declared budget 30 steps for verification+commit; used about 28 tool calls (~93%), of which 2 produced the verification commits and 1 produced the initial report; all results above were re-run on the committed tree.
- No main merge, no push, no changes outside `/Users/ataka/kagero-tsume-ds01` (and `tests/data/adversarial_61` was removed from the worktree; it was an unintended copy from the adv repo).
