# TASK-65：証明付き詰将棋ソルバの全体健全性定理と証明義務台帳

- **基準リポジトリ／コミット**: `/Users/ataka/kagero-tsume` (`5e590b6`), `/Users/ataka/kagero-tsume-theory` (`60cd107` 拡張)
- **形式化ファイル**: `formal/KageroPhase2.lean` (`section Task65GlobalSoundness`)
- **正式裁定留保**: Stage 2A/2B 全体および `SatBound` 案1の正式裁定権は `GMN-00` に留保し、監査上の `HOLD`（`P2-5E590B6-01` 再現性阻害事項）を維持する。

---

## 1. 全体健全性定理の Lean 4 形式化（`formal/KageroPhase2.lean`）

合法手生成・橋渡し義務（`DecomposedBridgeObligations`）・上界詰み証明（`WPos U`）・`SatBound` 案1下界証明木（`LBTree` + `ValidLBTree ... true`）・逐次無駄合縮約チェーン（`ChainPreserves` + `ExactPrice`）・作意完全性認証（`ShortestPos` + `CookFreeAt`）・不詰証明グラフ（`IsClosedDefenderSet`）を単一構造体 `GlobalSolverBundle` として統合し、以下の全体健全性定理を形式証明した。

| 定理名 | 統合内容 | ステータス | 依存公理 |
| :--- | :--- | :--- | :--- |
| `thm_65_global_solver_soundness` | `GlobalSolverBundle` から (1) 仕様側上界 `WPos B_spec.toGame U s_spec`, (2) 仕様側下界 `¬ WPos B_spec.toGame L s_spec`, (3) 上下界整合 `L < U`, (4) 無駄合縮約後の原ゲーム値保存 `ExactPrice B_spec.toGame p0 s_spec v_mudaai`, (5) 最短詰手数 `v_sakui + 1` の一意性, (6) 初手作意 `m_sakui` の一意性を同時に導出 | `[証明済み]` | `propext, Classical.choice, Quot.sound` |
| `thm_65_global_nomate_soundness` | 実装側 `IsClosedDefenderSet B_impl.toGame S_nomate` と `DecomposedBridgeObligations` から、仕様側 `∀ d, ¬ WPos B_spec.toGame d s_spec` および履歴付き `¬ WHistB B_spec.toGame d s_spec []` を導出 | `[証明済み]` | `propext, Quot.sound` |

### 機械検証の健全性指標

- `formal/KageroPhase2.lean` 全体（全 **71** 定理、2,250+ 行）を `leanprover/lean4:v4.36.0` でコンパイルし、`exit_code: 0`・警告 0 件・`sorry` 0 件・`admit` 0 件・独自公理 0 件を確認した。

---

## 2. 証明義務台帳（単一統合台帳）

| 義務／項目ID | 内容 | 区分 | 根拠（定理・実測・ファイル） |
| :--- | :--- | :--- | :--- |
| `OBL-GLOBAL-01` | 履歴あり探索 `WHistB` と位置ゲーム `WPos` の根同値性・S5単調性 | `[証明済み]` | `root_equiv_empty`, `thm_23_s5_path_monotone_subset` |
| `OBL-GLOBAL-02` | `SatBound` 案1（`BOUND_EXHAUSTED` 非詰み検査付き）の下界健全性と案2反例 | `[証明済み]` | `thm_17_guarded_lb_root_soundness`, `thm_17_unchecked_bound_exhausted_unsound` |
| `OBL-GLOBAL-03` | 閉じた受方不詰証明グラフ（`NoMate`）の健全性 | `[証明済み]` | `thm_08_nomate_soundness`, `thm_65_global_nomate_soundness` |
| `OBL-GLOBAL-04` | 逐次再評価無駄合縮約の値保存性・非合流性・最大元不在・順序独立十分条件 | `[証明済み]` | `thm_27_seq_composition`, `thm_27_non_confluence`, `thm_33_seq_exact_preservation`, `thm_46_no_greatest_safe_set`, `thm_46_order_indep_futility_preservation` |
| `OBL-GLOBAL-05` | 作意完全性（上下界＋`CookFreeAt`）の一意性と本手順限定反例 | `[証明済み]` | `thm_48_sakui_bundle_soundness`, `thm_48_mainline_only_counterexample` |
| `OBL-GLOBAL-06` | `STEP_MASK`/`SLIDE_MASK` と 9×9 座標幾何（全240通り）・逆方向走査対称性 | `[証明済み]` | `thm_61_step_mask_equiv_geo`, `thm_61_slide_mask_equiv_geo`, `thm_61_attack_ray_symmetry` |
| `OBL-GLOBAL-07` | 駒コード・SFEN 駒トークン往復単射性・`BoardKeySpec` 正規化冪等性・単射性 | `[証明済み]` | `thm_62_piece_injective`, `thm_62_sfen_token_roundtrip`, `thm_62_normalize_idempotent`, `thm_62_normalized_ext` |
| `OBL-GLOBAL-08` | 打ち歩詰め判定の 2 層整礎性・停止性・健全性・完全性 | `[証明済み]` | `thm_63_tier0_evasions_iff`, `thm_63_uchifuzume_sound_complete` |
| `OBL-GLOBAL-09` | GHI 緩和条件 `DepSet(t) ⊆ hist`・`DepSet(t) = ∅` による共有安全性 | `[証明済み]` | `thm_64_dep_subset_hist_sound`, `thm_64_empty_dep_sound_any_hist` |
| `OBL-GLOBAL-10` | 全層統合の全体健全性定理（上界・下界・無駄合・作意・不詰） | `[証明済み]` | `thm_65_global_solver_soundness`, `thm_65_global_nomate_soundness` |
| `OBL-IMPL-01` | C++ 実装（`5e590b6` `verifier.cpp`, `types.hpp`, `board_key.hpp`）が `DecomposedBridgeObligations`（`ASM-BRIDGE-01..03`）および `parse_sfen_checked` 全構文・パディング不在・`TOTAL_PIECES` を満たすこと | `[仮定依存]` | C++ AST 抽出・形式検証器未接続のため、コード監査＋単体試験＋オラクル突合に依存 |
| `OBL-IMPL-02` | 双玉逆王手時の `--def-uchifuzume` 設定整合（C++ vs `tsume_oracle`） | `[仮定依存]` | 攻方打ち歩詰めは一致、受方側は設定依存 |
| `OBL-EXP-01` | `BOUNDARY-SB-01/02`・`5e590b6` Stage 2A/2B テスト実測および単一共通起点 GHI 有界探索（368,998 ノード / 0 件） | `[実測済み]` | `AUDIT_5E590B6_TASK51..55`, `TASK64` |
| `OBL-OPEN-01` | 9×9 実将棋における単一共通起点 GHI 反例（`OPEN-01`, `THM-06`）の一般的存在／非存在 | `[未証明]` | 有界探索で 0 件だが全空間未網羅 |
| `OBL-OPEN-02` | 実作品未解決事項（`z038` 23手対19手、`z123`/`z177` 縮約不足、`z206` 11手目分岐 `disproof41`） | `[未証明]` | 実装側 Stage 2C〜2G での回帰試験・証明書検証待ち |
| `OBL-BLOCKER-01` | `P2-5E590B6-01`（`manifest.json` 未追跡による `git archive` 再現性欠陥） | `[実測済み]`（阻害中） | Stage 2A/2B 全体 `HOLD` 継続（`GMN-00` 裁定待ち） |

---

## 3. 引渡しおよび監査総括

1. **数学的基盤の完結**: 抽象ゲーム意味論から 9×9 盤面幾何・SFEN/BoardKey・打ち歩詰め・GHI 緩和・逐次無駄合縮約・作意認証までを貫く全体健全性定理が Lean 4.36.0 で `[証明済み]` となった。
2. **残余境界の透明化**: 実装と形式モデルの境界（`OBL-IMPL-01/02`）は `[仮定依存]`、有界探索と境界試験は `[実測済み]`、未構成の9×9単一起点 GHI および実作品課題は `[未証明]` として厳格に分離した。
