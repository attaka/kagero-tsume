# TASK-15：`SatBound` 裁定反映監査報告書

- **作成担当**: GMN-03（相互運用・適合性検証責任者）
- **提出先**: 主任エージェント（GMN-00・最終裁定権留保）
- **監査時点基準**: `b4d88dc`（正本仕様）、`206e95c` / `cb5f478`（GMN-01 Lean 4.36.0 + `BOUNDARY_SB_01/02`）、`9ad2e9f`（GMN-02 `oracle.cert.v1`）、`be82218`（GMN-04 `NAT-BE-01`）、`d93fdc5` + `feat/phase2b-independent-verifier` 作業ツリー（C++ Stage 2A/2B）

---

## 1. 4 系統の意味論的一致監査（正本仕様・Lean・C++・独立オラクル）

| 系統 | 参照対象 | 採用意味論 | 玉方 `BOUND_EXHAUSTED` 非詰み検査（P0） | 監査ステータス |
| --- | --- | --- | --- | --- |
| **正本仕様（GMN-00）** | `b4d88dc:docs/PROOF_MODEL.md` §4.2, `CERTIFICATE_FORMAT.md` §3 | `proven_lb(root) >= Finite(d)`、`BOUND_EXHAUSTED = Finite(0)` | `CERTIFICATE_FORMAT.md` §3 に規定あり | **正式裁定補遺未コミット**（`PROOF_MODEL.md` §4.2 への $L^* \ge k+1$ 明記待ち） |
| **Lean 形式化（GMN-01）** | `206e95c` / `cb5f478:formal/KageroPhase2.lean` | `guardNotMated = true` で `leOptNat d (lbVal t) → ¬ WHistB G d t.pos hist`（0 `sorry`） | `G.turn p = Turn.atk ∨ G.isMated p = false` 機械証明済み | **一致確認済み**（ただし空 `attackAll` 禁止と `MAX_FINITE` 飽和は C++ 側で補完） |
| **C++ 実装（GMN-00 Stage 2A/2B）** | `src/proof/sat_bound.hpp` + `verifier.cpp`（未コミット作業ツリー） | `meets_lower_bound(proven_lb, d)`（`>= Finite(d)`）、`MAX_FINITE = UINT32_MAX - 1` | `verifier.cpp` が `BOUNDARY_SB_01` を `INVALID (INVALID_TERMINAL: BOUND_EXHAUSTED on MATED/non-check position)` で拒否実測 | **実測一致（未コミット）** |
| **独立オラクル（GMN-02）** | `9ad2e9f:oracle/verifier/cert_checker.py` (L203-217, L264) | `expected_plies_left == 0`、`max_plies == d`（オフセット `0`） | `cur_pos.side == "w"` で `in_check && len(evasions) > 0` 必須 | **一致確認済み（オフセット `0`）** |

---

## 2. D1／D2 識別木の正式適合性ケース編入および実測結果

| 識別木 | 正式ケース ID | 実測元ファイル | C++ Stage 2B 実測結果 | 検出したスキーマ整合課題 |
| --- | --- | --- | --- | --- |
| **D1（P0 健全性：玉方 `MATED` の `BOUND_EXHAUSTED` 偽装）** | `CONF-02G-BE-MATED` / `NAT-BE-01` / `BOUNDARY_SB_01` | GMN-01 `cb5f478:formal/satbound_boundary_cases/BOUNDARY_SB_01_mated_bound_exhausted_invalid.json`<br>GMN-04 `be82218:native_direct/NAT-BE-01_bound_exhausted_on_mated_leaf.json` | `_audit_note` 除去＋`path_dependent: false` 付与後：**`INVALID (INVALID_TERMINAL)`**（`BOUND_EXHAUSTED on MATED/non-check position`） | 生入力では (1) GMN-01 側の独自フィールド `_audit_note` が `additionalProperties: false` で `MALFORMED_HEADER_OR_SFEN` 拒否、(2) GMN-04 `NAT-BE-01` がノードの `path_dependent` 省略により `MALFORMED_HEADER_OR_SFEN` で先行拒否（`INVALID_TERMINAL` に未到達）。 |
| **D2（完全性：`>= Finite(d)` vs `>= Finite(d+1)` 識別）** | `BOUNDARY_SB_02` / `CONF-D2-ZERO` | GMN-01 `cb5f478:formal/satbound_boundary_cases/BOUNDARY_SB_02_d_vs_d_plus_1_valid.json` | `_audit_note` 除去＋`path_dependent: false` 付与後：**`VALID (NONE, lb=1)`** | 同上（`_audit_note` 除去と `path_dependent` スキーマ統一が必要）。 |

---

## 3. 残存ゲート（GMN-00 正式裁定待ち）

1. **GMN-00 正式裁定コミット**: `PROOF_MODEL.md` §4.2 への「`Finite(k)` $\iff L^* \ge k + 1$」「玉方 `BOUND_EXHAUSTED` 非詰み検査の P0 必須化」の正式反映を確認後、TASK-15 を完全クローズとする。
2. **`_audit_note` 除去および `path_dependent` 必須／任意の統一**: D1/D2 ケースを無加工の生 JSON で `INVALID_TERMINAL` / `VALID` へ到達させるため、`BOUNDARY_SB_01/02` から `_audit_note` を除外し、`cert_json.cpp` での `path_dependent` 扱い（必須 vs 既定 `false`）を GMN-00 で一意決定されたい。
