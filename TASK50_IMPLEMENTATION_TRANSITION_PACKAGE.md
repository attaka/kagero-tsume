# TASK-50：数学研究の実装移行パッケージ（KT・RT 最終引渡し文書）

- **作成日**: 2026-12-16
- **担当**: GMN-01（独立数学研究・監査責任者）
- **対象範囲**: TASK-01〜49 統合成果（`formal/KageroPhase2.lean` 全 45 定理・各種仕様書）

---

## 1. 定理・擬似コード・証明義務・反例・受入試験の統合対応表

| 領域 | 主要 Lean 定理 / 文書 | 擬似コード / 契約 | 依存仮定・証明義務 | 識別反例 | 必須受入試験 | 確実性ステータス |
| --- | --- | --- | --- | --- | --- | --- |
| **ルート同値・履歴** | `root_equiv_empty`, `histB_implies_pos`, `thm_01_path1_wins/path2_loses` | `ContractB` / `WHistB` 検査、`AncUnion` | `ASM-REP-01..04`（空初期履歴・連続王手） | `ceGame`（6節点） | `ADV-01..03`, `TEST-B04` | `[証明済み]`（9×9接続は `[条件付き]`） |
| **`SatBound` 下界** | `thm_17_unchecked_bound_exhausted_unsound`, `thm_17_guarded_lb_root_soundness` | `BOUND_EXHAUSTED` で `¬IsMated` 検査必須（案1） | `AUD-2A-01`, `OBL-G06b` | `mate1Game` / `BOUNDARY-SB-01/02` | `ACC-SB-01/02`（`SB-01` 拒否、`SB-02` 受理） | `[証明済み]` / `[実測済み]` |
| **不詰み戦略グラフ** | `thm_08_nomate_soundness`, `thm_08_nomate_hist_soundness` | `NoMateCertificate`（循環許容・`MATED`/`REP`禁止） | `initial_history_moves == []`（完全性） | — | Stage 2E P0 ゲート | `[証明済み]` |
| **DAG 共有・TT 再利用** | `thm_dag_01_counterexample`, `thm_23_s5_path_monotone_subset` | `PosInjective` / `Dep(v) ≠ ∅` 共有禁止、S5 `P_now ⊆ P_proof` | `TT_REUSE_FINAL_AUDIT.md` M1〜M8/N1〜N6 | `thm_dag_01_counterexample` | `ADV-04..09`, `PATH_DEPENDENT_SHARING` | `[証明済み]` |
| **持駒優越単調性** | `thm_05_hand_dominance_pos`, `thm_40_bridge_hand_dominance_pos` | 位置ゲーム限定（`PRE-03a` / `PRE-03b` 両側比較） | `ShogiHandDominates`（Layer 1 限定） | 履歴付き非単調（抽象） | 探索上 `hand_ge` 枝刈りの `REP` 混入禁止 | `[条件付き証明済み]`（履歴付9×9は `[未証明]`） |
| **無駄合縮約（`mudaai.v1`）** | `thm_27_global_value_preservation`, `thm_33_seq_exact_preservation`, `thm_27_non_confluence`, `thm_46_*` | `TASK41` 逐次再評価、`TASK45` `VerifyMudaaiV1` | 候補集合 $C$ 固定、決定論的順序 | `simGame`、`CE-SHOGI-01/02`、移動合 `5c4d` | `ACC-MU-01/02` | `[証明済み]` / `[実測済み]` |
| **作意認証（`sakui.cert.v1`）** | `thm_34_cook_free_unique_move`, `thm_48_mainline_only_counterexample`, `thm_48_sakui_bundle_soundness` | `TASK45` `VerifySakuiBundle`、`TASK48` 等級 A/B 分離 | RT 側 `value_lower_bound` DAG 抽出（`G-05`） | `varCookGame`、`z038/z123/z177/z206` | `ACC-SK-01/02` | `[証明済み]` / `[未解決]`(`z206`) |
| **実将棋ブリッジ** | `thm_40_bridge_*`, `thm_49_bridge_bisim_*` | `ShogiRulesetBridge` | `OBL-B01a..d`, `OBL-B03a..c`, `OBL-B04a..b`, `OBL-G06a..c` | `REJ-04`（キー省略） | `TEST-B01/B03/B04/G06` | `[条件付き証明済み]`（実装同値 `[未証明]`） |

---

## 2. Stage 2C〜2G および将来フェーズ：実装可能範囲と実装禁止範囲

### 2.1 Stage 2C〜2G（基本モデル Layer 1）
- **実装可能範囲（数学的基盤確立済み）**：
  - **Stage 2C（`ProofBuilder`）**：`ExactBoardKey` 一意性維持、`hand_ge` 探索枝刈りの `REPETITION` 葉混入禁止。
  - **Stage 2D（`ValueLowerBound`）**：`BOUND_EXHAUSTED` 非詰み検査（案 1）、`Dep(v) ≠ ∅` 節点の共有禁止、`REPETITION` 葉の `P ∈ Rec(π)` 直接検査。
  - **Stage 2E（`NoMateCertificate`）**：`initial_history_moves == []` 必須、位置不変閉戦略グラフの循環許容検証。
  - **Stage 2F（TT 再利用・相互運用）**：M1〜M8 / N1〜N6 / L1〜L6 契約遵守、`dual_king` / `explicit` / `contract_a` に対する `UNKNOWN(UNSUPPORTED_PROFILE)` 返却。
  - **Stage 2G（並列整合・最終凍結）**：1T〜8T 決定性、全敵対的テストおよび `BOUNDARY-SB-01/02` 通過。
- **実装禁止範囲**：
  - `SatBound` 閾値の独自変更（`GMN-00` 裁定案 1 固定）。
  - `Dep(v) ≠ ∅` 節点の共有、および非空履歴下での `NoMateCertificate` 受理。
  - 履歴付き探索での無条件持駒優越 TT 共有（`THM-01` / `THM-06` により禁止）。

### 2.2 将来の無駄合・作意認証フェーズ（Layer 2）
- **実装可能範囲**：
  - `mudaai.v1` に準拠した**逐次再評価方式**（`SequentialFutilityReduce`）の実装と、`VerifyMudaaiV1` による 1 辺ずつの検証。
  - `sakui.cert.v1` 等級 A（`MAINLINE_SAKUI_CERTIFIED`）の実装、および RT `#245`（`derive_basic_nr`）への `(n, r)` 代表選択＋下界出力連携（`G-05` 解消後）。
- **実装禁止範囲**：
  - 同手数合駒群に対する**再評価なしの同時一括除去**（`CE-SHOGI-01` / `simGame` で破綻）。
  - ゲーム値保存（`ExactPrice` 保存）のみを根拠とした「詰将棋上の無駄合認定」の自動付与。
  - 本線のみの `CookFreeAt` を根拠とした「作品全体の完全性（全変化無余詰）保証」（`varCookGame` で反証済み）。
  - 未解決作品（`z206` の `disproof41` 等）に対する完全性・最短性の主張。

---

## 3. 未解決事項（将来研究として分離維持）
1. `OPEN-01` / `THM-06`（単一共通起点 9×9 実将棋 GHI 反例）の探索継続（`[未証明]`）。
2. `ASM-BRIDGE-01/03/04` および `G-06` の 9×9 盤面・駒利きレベルでの完全形式検証（`[未証明]`）。
3. RT 側 `value_lower_bound` DAG 抽出（`G-05`）および `z206` の `disproof41` 完了（`[未解決]`）。
4. 履歴付き持駒優越・打ち歩詰め誘発の 9×9 最小反例 SFEN の特定（`[未証明]`）。
