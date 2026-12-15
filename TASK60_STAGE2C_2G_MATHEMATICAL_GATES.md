# TASK-60：Stage 2C〜2G 数学的受入ゲートの最終化（53 定理完全対応表）

- **作成日**: 2026-12-16（JST）
- **作成担当**: GMN-01（独立数学監査担当）
- **基準 Lean ファイル**: `formal/KageroPhase2.lean`（**53 定理**、Lean 4.36.0、0 `sorry`・0 カスタム公理）

---

## 1. Stage 2C〜2G 数学的性質（健全性・完全性・停止性・合成条件）

| 段階 | 対象機能 | 健全性（Soundness） | 完全性（Completeness） | 停止性（Termination） | 証明合成条件（Composition） |
|---|---|---|---|---|---|
| **Stage 2C**<br>詰み証明抽出 | `MateCertificate` / `ValueUpperBound` | **`[証明済み]`**: `AncUnion(v) ∩ Reach(v) = ∅`（または `ContractB` + 空履歴 + 単一局面正規化） | 空初期履歴位置ゲームに完全（`root_equiv_empty`）。非空履歴は条件付き | DAG 非巡回性（`CYCLE_DETECTED`）＋予算上限 | 共有ノードでの合流は `ExactBoardKey` 完全一致かつ `AncUnion` 伝播必須 |
| **Stage 2D**<br>上下界証明 | `ValueLowerBound` (`SatBound` 案 1) | **`[証明済み]`**: `BOUND_EXHAUSTED` `¬IsMated` ＋ `proven_lb >= Finite(d)` | 有限深さ・`MAX_FINITE` 上限により不完全（超過時 `UNKNOWN`） | DAG 非巡回性＋`sat_add1` オーバーフロー停止 | `Dep(v) ≠ ∅` 節点の共有禁止（`in_degree <= 1`）＋ `REPETITION` 一意経路検査 |
| **Stage 2E**<br>不詰み・TT再利用 | `NoMateCertificate` ＋ TT `S5` ガード | **`[証明済み]`**: 閉じた位置不変戦略（`IsClosedDefenderSet`） | 履歴条件付き不詰み（`THM-01`）には不完全（位置戦略のみ） | 有界グラフ検査（サイクル許容・訪問色付け） | `MATED` / `BOUND_EXHAUSTED` / `REPETITION` 禁止、`P_now ⊆ P_proof` 保護 |
| **Stage 2F**<br>逐次無駄合縮約・相互運用 | `ExactPrice` 保存縮約 ＋ `tsume.cert.v1` | **`[証明済み]`**: 局所再評価付き逐次縮約が根の `ExactPrice` を大域保存 | 極大安全集合は非一意（`thm_46_no_greatest_safe_set`）、最小要素数最大は不完全 | 辺価格の単調減少（有限候補辺集合上の降鎖）により必ず停止 | 同時一括縮約禁止（`thm_27_non_confluence`）；決定論的順序の逐次再評価必須 |
| **Stage 2G**<br>作意集合・完全性認証・並列 | `sakui.cert.v1` ＋ 1T〜8T 決定性 | **`[証明済み]`**: 上下界一致＋全変化 `CookFreeAt` で最短手数・作意一意化 | 本線のみの余詰検査は不完全（`thm_48_mainline_only_counterexample`） | 並列ワーカー停止＋予算上限 | 順序独立作意値認証（`thm_34_order_independent_sakui_cert`）＋独立検証器全通過 |

---

## 2. 既存 53 定理と Stage 2C〜2G 証明義務の対応表

| 段階 | 対応 Lean 4 定理（`formal/KageroPhase2.lean`） | 検証状態 | 依存する未証明仮定（C++ 実装境界） |
|---|---|---|---|
| **Stage 2C** | `wpos_mono`, `histB_implies_pos`, `wpos_to_histB_inv`, `pos_implies_histB_empty`, `root_equiv_empty`, `thm_dag_01_counterexample`, `thm_01_path1_wins`, `thm_01_path2_loses`, `thm_40_bridge_root_equiv` | **`[証明済み]`**（抽象モデル）<br>**`[条件付き証明済み]`**（9×9） | `OBL-B03a..c`, `OBL-B04a..b`（`oracle_differential_moves` 10/10 実測） |
| **Stage 2D** | `leOptNat_of_succ`, `leOptNat_of_add1`, `leOptNat_min_left`, `leOptNat_min_right`, `leOptNat_lbFold_mem`, `whistB_not_mem_hist`, `thm_17_unchecked_bound_exhausted_unsound`, `thm_17_guarded_lb_hist_soundness`, `thm_17_guarded_lb_root_soundness`, `thm_17_unguarded_lb_hist_requires_d_plus_1`, `thm_17_unguarded_lb_root_requires_d_plus_1`, `thm_40_bridge_satbound_sound` | **`[証明済み]`**（抽象モデル）<br>**`[条件付き証明済み]`**（9×9） | `OBL-G06b`, `NAT-BE-01/02` 境界検査（ASan/UBSan 実測） |
| **Stage 2E** | `thm_08_nomate_soundness`, `thm_08_nomate_hist_soundness`, `thm_05_hand_dominance_pos`, `thm_23_s5_path_monotone_subset`, `thm_40_bridge_nomate_sound`, `thm_40_bridge_hand_dominance_pos` | **`[証明済み]`**（抽象モデル）<br>**`[条件付き証明済み]`**（9×9） | `OBL-B01a..d`, `OBL-G06a`（`INTEROP-01` 実測） |
| **Stage 2F** | `thm_23_price_wins_mono`, `thm_23_local_preservation_iff`, `sim_unit_not_1`, `sim_zero1_not_1`, `sim_zero2_not_1`, `sim_zeroBoth_wins_1`, `price_wins_height_mono`, `list_max_witness`, `thm_27_local_subtree_sound`, `thm_27_global_value_preservation`, `thm_27_seq_composition`, `sim_unit_wins_2`, `sim_exact_2_unit`, `sim_exact_2_zero1`, `sim_exact_2_zero2`, `thm_27_non_confluence`, `thm_33_exact_price_unique`, `thm_33_global_exact_preservation`, `thm_33_seq_exact_preservation`, `thm_46_zero1_maximal`, `thm_46_zero2_maximal`, `thm_46_no_greatest_safe_set`, `thm_46_order_indep_futility_preservation` | **`[証明済み]`**（価格ゲーム） | 9×9 無駄合候補生成と `PriceWins` の接続（Stage 2F 実装試験） |
| **Stage 2G** | `thm_34_shortest_pos_unique`, `thm_34_cook_free_unique_move`, `thm_34_order_independent_sakui_cert`, `thm_40_bridge_mated_iff`, `thm_48_mainline_only_counterexample`, `thm_48_sakui_bundle_soundness`, `thm_49_bridge_bisim_wpos`, `thm_49_bridge_bisim_root_hist`, **`thm_58_decomposed_implies_bisim`, `thm_58_decomposed_wpos_equiv`, `thm_58_decomposed_hist_equiv`, `thm_58_piece_conservation_drop`, `thm_58_piece_conservation_capture`, `thm_58_uchifuzume_filter_sound`** | **`[証明済み]`**（抽象・分解）<br>**`[条件付き証明済み]`**（9×9） | `OBL-G06a..c`, `OBL-B01a..d`（1T〜8T 決定性試験） |
