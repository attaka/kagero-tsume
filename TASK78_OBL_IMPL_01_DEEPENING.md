# TASK-78：`OBL-IMPL-01` 実装ブリッジの深化

**担当**: 独立数学監査担当 (`GMN-01`)
**基準コミット**: `9656154`（作業ブランチ `audit/phase2-theory`）
**対象**: `OBL-IMPL-01a..01f` の依存関係、C++ 実装ブリッジ、`GlobalSolverBundle` 多手数分岐証人、`OPEN-01` / `THM-06` の条件絞込み

---

## 1. `OBL-IMPL-01a..01f` 依存関係有向グラフ（DAG）

```text
[OBL-IMPL-01a: ExactBoardKey <-> BoardKeySpec 単射・正規化]
   ├──> [OBL-IMPL-01b: 盤面・持駒状態遷移 & PRE-03a 駒数保存]
   │       └──> [OBL-IMPL-01d: 合法応手・王手生成 & 打ち歩詰め2層同値]
   └──> [OBL-IMPL-01c: 幾何移動 (STEP/SLIDE/桂/香/歩/成り/二歩) 網羅一致]
           └──> [OBL-IMPL-01d]
                   └──> [OBL-IMPL-01e: DecomposedBridgeObligations (双模倣成立)]
                           └──> [OBL-IMPL-01f: 独立検証器 Fail-Closed & GlobalSolverBundle]
```

- `01a`（表現）と `01c`（幾何移動）が独立基盤となり、`01b`（遷移）・`01d`（合法手集合）・`01e`（双模倣 `thm_58_decomposed_wpos_equiv`）を経て、`01f`（全体健全性 `thm_65_global_solver_soundness`）へ合流する非循環 DAG を構成する。

---

## 2. C++ 実装との対応条件の精査と認識ラベルの厳格分離

各ブリッジ要素について、`[証明済み]`（Lean 4 定理）・`[全有限領域網羅実測]`・`[構文対応]`（コード読解による対応確認であり形式証明ではない）を厳密に区別する。

| 義務 ID | 対象要素 | Lean 形式化 | C++ との接続区分 | 残余条件 |
| :--- | :--- | :--- | :--- | :--- |
| `OBL-IMPL-01a` | 駒コード・SFEN トークン・`BoardKeySpec` | `thm_62_piece_roundtrip`, `thm_62_normalized_ext` `[証明済み]` | `[構文対応]`（`types.hpp`） | `format_sfen` 未実装・`PRE-03a` 上書き（TASK-76） |
| `OBL-IMPL-01b` | 駒打ち・捕獲時の駒数保存 | `thm_58_piece_conservation_drop`, `capture` `[証明済み]` | `[構文対応]`（`verifier.cpp`） | 状態遷移の全命令等価性は `[未証明]` |
| `OBL-IMPL-01c` | `DX`/`DY`・`STEP_MASK`・`SLIDE_MASK`・遮蔽対称性 | `thm_61_step_mask_equiv_geo`, `slide_mask_equiv_geo`, `attack_ray_symmetry` `[証明済み]` | `[構文対応]` ＋ 桂・二歩・成りは `[全有限領域網羅実測]` | C++ ソースからの自動抽出検証は未実施 |
| `OBL-IMPL-01d` | 打ち歩詰め2層非循環・双玉分離 | `thm_63_uchifuzume_sound_complete`, `thm_72_single_king_obs_equiv` `[証明済み]` | `[構文対応]`（`verifier.cpp:259-293`） | 双玉受方打ち歩詰めは KT が実質 `allow`（TASK-77） |
| `OBL-IMPL-01e` | 双模倣による `WPos` / `WHistB` 保存 | `thm_58_decomposed_wpos_equiv`, `hist_equiv` `[証明済み]` | `[仮定依存]`（`01a..01d` の C++ 側充当に依存） | C++ 実行バイナリの直接検証は未実施 |
| `OBL-IMPL-01f` | 独立検証器 Fail-Closed・Budget | `thm_71_fail_closed_gate`, `thm_79_mudaai_fail_closed` `[証明済み]` | `[構文対応]`（`verifier.cpp`） | `BudgetTracker` と資源枯渇経路の形式化 |

**重要**: `[構文対応]` は「人間および静的監査が C++ コードと Lean モデルの定義一致を確認した」状態であり、**決して `[証明済み]` と混同してはならない**。

---

## 3. 多手数・分岐・合駒・無駄合連鎖を含む `GlobalSolverBundle` 非空虚性証人

TASK-74 の1手詰証人（`thm_74_global_bundle_nonvacuous`）を拡張し、**3手詰・受方分岐（移動/合駒の2枝）・非自明な無駄合縮約連鎖（`[red13Cost]`）**を備えた具体的な `GlobalSolverBundle` 構成を Lean 4 で証明した。

- **モデル (`mate3BranchBridge`)**:
  - `0`（攻方）→ `1`（受方、王手）
  - `1`（受方）→ `2`（攻方：玉移動等の非無駄合応手）、`3`（攻方：無駄合応手）
  - `2`（攻方）→ `4`（受方詰み）、`3`（攻方）→ `4`（受方詰み）
- **上界・下界・無駄合・作意の結合**:
  - 上界 `U = 3` (`WPos 3 0`)、下界 `L = 2` (`LBTree.attackAll 0 [LBTree.defendChoice 1 (LBTree.boundExhausted 2)]`)。なお、詰み局面 `4` ではなく非詰み局面 `2` に `boundExhausted` を置くことで `SatBound` 案1の `¬IsMated` ガードを満たす。
  - 無駄合連鎖 `ps = [red13Cost]`：`mate3_p1_preserves` `[証明済み]` により、枝 `(1, 3)` のコストを `1 → 0` へ縮約しても全節点の `ExactPrice`（根 `0` で値 `3`）が保存される。
  - 結合定理 `thm_78_multipath_bundle_nonvacuous` `[証明済み]`：0 `sorry`・0 独自公理。

---

## 4. `OPEN-01` / `THM-06` 条件の絞込み

1. **`OPEN-01`（C++ 実装全体の形式検証ギャップ）**:
   幾何移動・マスク・打ち歩詰め・駒保存は Lean 4 で形式証明済みであるため、`OPEN-01` の実質的残余は「C++ `ExactBoardKey` / `generate_shogi_legal_moves` が Lean 定義 `ShogiRulesetBridge` を忠実に実装していることの機械的検証（または C++ ↔ Lean 間の網羅的差分テスト）」へ絞り込まれた。
2. **`THM-06`（持ち駒優越・GHI 条件付き再利用）**:
   `thm_64_dep_subset_hist_sound` `[証明済み]` および `thm_69_unsound_lb_sharing_without_depset` `[証明済み]` により、下界・TT 再利用の条件は「`DepSet(t) ⊆ hist`（空なら任意履歴で健全）」および上界側「`P_now ⊆ P_proof`（`thm_23_s5_path_monotone_subset`）」へ完全に特定された。
