# TASK-53：Stage 2C〜2G 実装受入基準（定理・試験・証明義務対応表）

- **作成日**: 2026-12-16
- **担当**: GMN-01（独立数学監査担当）
- **注記**: `SatBound` 閾値（案 1）の最終裁定権は `GMN-00` に留保する。

---

## Stage 2C〜2G 統合受入マトリクス

| 段階 | P0 受入基準（必須ゲート） | 根拠 Lean 定理 | 依存証明義務 | 必須試験（合格基準） |
| --- | --- | --- | --- | --- |
| **Stage 2C**<br>（`ProofBuilder`） | 1. 抽出 DAG が `ExactBoardKey` 一意性（または `path_dependent` 分離）を維持すること。<br>2. `hand_ge` 枝刈りを `REPETITION` 葉へ混入しないこと（`ADV-06C`）。<br>3. `initial_history_moves` の 5 条件を維持すること。 | `thm_dag_01_counterexample`<br>`root_equiv_empty`<br>`thm_01_path1_wins/path2_loses` | `OBL-B03a..c`<br>`OBL-B04a..b` | `ADV-04..06C` 全件拒否<br>`TEST-B03` 往復正規化 100% 通過 |
| **Stage 2D**<br>（`ValueLowerBound`） | 1. **`BOUND_EXHAUSTED` 葉で `turn == DEF ⇒ Legal_def(P) ≠ ∅`（`¬IsMated`）を必ず検査**（`AUD-2A-01`）。<br>2. `Dep(v) ≠ ∅` 節点の共有を禁止（`PATH_DEPENDENT_SHARING`）。<br>3. `REPETITION` 葉の `P ∈ Rec(π)` を直接検証。<br>4. `sat_add1` オーバーフロー時は `UNKNOWN(VERIFY_BOUND_OVERFLOW)` 返却。 | `thm_17_unchecked_bound_exhausted_unsound`<br>`thm_17_guarded_lb_root_soundness`<br>`thm_23_s5_path_monotone_subset` | `OBL-G06b`<br>`AUD-2A-01` | **`BOUNDARY-SB-01` を `INVALID_TERMINAL` で拒否**<br>**`BOUNDARY-SB-02` を `VALID` で受理**<br>`ADV-07..09` 通過 |
| **Stage 2E**<br>（`NoMateCertificate`） | 1. `initial_history_moves == []` 必須。<br>2. `MATED`・`BOUND_EXHAUSTED`・`REPETITION` ノード全面禁止（`FORBIDDEN_NODE_KIND`）。<br>3. 循環許容下で全流入辺の `STATE_MISMATCH` 検査。 | `thm_08_nomate_soundness`<br>`thm_08_nomate_hist_soundness` | `OBL-B01a..d`<br>`OBL-B03a..c` | `FORBIDDEN_NODE_KIND` 拒否試験<br>閉じた位置戦略グラフ受理試験 |
| **Stage 2F**<br>（TT 再利用・相互運用） | 1. `TT_REUSE_FINAL_AUDIT.md` の M1〜M8 / N1〜N6 / L1〜L6 契約遵守。<br>2. 未対応プロファイル（`dual_king`, `explicit`, `contract_a`）は `UNKNOWN(UNSUPPORTED_PROFILE)`。<br>3. `ExactBoardKey::is_normalized()` 明示検証（`AUD-2A-02`）。 | `thm_23_s5_path_monotone_subset`<br>`thm_40_bridge_hand_dominance_pos` | `OBL-B03a`<br>`OBL-G06a` | `INTEROP-01`（KT/RT/Oracle 相互検証）<br>M1〜M8 違反変異体の全件拒否 |
| **Stage 2G**<br>（並列整合・最終凍結） | 1. 並列探索（1T〜8T）での証明 DAG 生成の健全性・決定性。<br>2. `is_square_attacked_naive` と `MoveGen::is_in_check` の全盤面整合（`AUD-2A-03`）。<br>3. 全敵対的テストおよび独立オラクル差分テスト通過。 | `thm_49_bridge_bisim_wpos`<br>`thm_49_bridge_bisim_root_hist` | `OBL-G06a..c`<br>`OBL-B01a..d` | `ADV-01..12` 全通過<br>1T〜8T 同一入力に対する証明書全件 `VALID` |
