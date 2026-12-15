# TASK-31：SatBound 正式裁定の最終数学監査報告書

- **作成日**: 2026-12-16
- **担当**: GMN-01（独立数学研究・監査責任者）
- **監査対象**: `kagero-tsume` 正本仕様（`docs/PROOF_MODEL.md`, `docs/CERTIFICATE_FORMAT.md`, `docs/PHASE2_FREEZE_READINESS.md`）、Lean 4 形式検証（`formal/KageroPhase2.lean`）、独立オラクル（`tsume_oracle`）、および Stage 2B 実装（`src/proof/verifier.cpp` @ `9a94a0a`）

---

## 1. 4者突合サマリ（正本・Lean・独立オラクル・C++ 実装）

| 監査項目 | 正本仕様 (`PROOF_MODEL.md` / `CERTIFICATE_FORMAT.md`) | Lean 4 (`KageroPhase2.lean`) | 独立オラクル (`tsume_oracle`) | C++ Stage 2B (`verifier.cpp`) | 整合状態 |
| --- | --- | --- | --- | --- | --- |
| **深度 $d$ の意味・包含境界** | `bound_plies = d`（$0 \le d \le \text{UINT32\_MAX}-1$）、`proven_lb(root) >= Finite(d)`（`PROOF_MODEL.md:120`） | `leOptNat d (lbVal t)`（`Finite(d) <= lbVal`） | `BOUNDED_NO_MATE(d)` が $\ge d$ に対応（`PROOF_MODEL.md:121`） | `meets_lower_bound(proven_lb[root_idx], *cert.header.bound_plies)`（L941） | **完全一致** |
| **`BOUND_EXHAUSTED` 下界値** | `Finite(0)` | `lbVal (.boundExhausted _) = .finite 0` | $d=0$ で `bound_exhausted_leaves=1` | `BOUND_EXHAUSTED_LB = SatBound::zero()`（L838） | **完全一致** |
| **`BOUND_EXHAUSTED` 非詰み検査** | 攻方手番、または `Legal_def(P) != ∅` の玉方手番のみ（`CERTIFICATE_FORMAT.md:74`） | `ValidLBTree true`：`G.turn p = .atk ∨ G.isMated p = false` | `BOUNDARY-SB-01` 子局面 `G*1b` で `count: 0`（詰み）実測 | `st.turn != atk` 時に `!is_in_check \|\| evasions.empty()` で `INVALID_TERMINAL`（L662-673） | **完全一致** |
| **`d` / `d+1` 境界分離** | 案1（`>= Finite(d)` + `¬IsMated`） | `thm_17_guarded_lb_root_soundness` vs `thm_17_unguarded_lb_root_requires_d_plus_1` | `BOUNDARY-SB-02` で `d=1` `BOUNDED_NO_MATE` を実測 | `BOUNDARY-SB-02` を `VALID` として受理（`>= Finite(1)`） | **完全一致** |
| **偶奇性・終端優先順位** | `rep_first` / `bound_first`（`REPETITION` は `Infinite` かつ `Dep(v) ≠ ∅`） | `WHistB` は 0 手でも `¬(p ∈ hist)` を検査 | `--terminal-order rep_first\|bound_first` | `BOUND_EXHAUSTED` は `¬IsMated` のみ、`REPETITION` は `Dep(v)` 検査 | **完全一致** |

---

## 2. `REC-01` の残存不整合追跡結果

2026-12-16 時点の `kagero-tsume` 最新コミット `9a94a0a` を読み取り専用で監査した結果、以下の**1箇所のみ**に旧提案の残存不整合が確認された：

- **残存箇所**: `kagero-tsume/docs/PHASE2_FREEZE_READINESS.md:32`（GMN-03 作成のチェックリスト `REC-01`）
  > `1. **REC-01（P0）**: GMN-00 にて PROOF_MODEL.md §4.2 / CERTIFICATE_FORMAT.md §3 の proven_lb(root) >= Finite(d) を **proven_lb(root) >= Finite(d + 1)**（または > Finite(d)）へ補遺確定すること。`
- **評価**: `PROOF_MODEL.md:120`、`CERTIFICATE_FORMAT.md:74`、Lean 4 形式証明（`thm_17_guarded_lb_root_soundness`）、および Stage 2B 実装（`verifier.cpp:662-673, 838, 941`）の**4者はすべて案1（`>= Finite(d)` + `¬IsMated` 検査）で完全に整合**している。
- **勧告（GMN-00 裁定要請）**: `PHASE2_FREEZE_READINESS.md` §3 `REC-01` を「案1（`BOUND_EXHAUSTED` の `¬IsMated` 検査必須化 + `proven_lb(root) >= Finite(d)` 維持）により解消済み」として更新・クローズすることを上申する（`Finite(d+1)` への変更は `BOUNDARY-SB-02` を誤拒否するため採用不可）。
