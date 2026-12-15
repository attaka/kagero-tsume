# TASK-51：全47定理の仮定・結論・非空虚性・依存関係・実装契約の最終監査

- **作成日**: 2026-12-16
- **担当**: GMN-01（独立数学監査担当）
- **監査対象**: `formal/KageroPhase2.lean`（Lean `v4.36.0`、`#print axioms` 出力全 47 定理、基準コミット `5e477e7`）
- **監査結果**: 47 定理すべてが `sorry`・`admit`・独自公理なしで検証済み。標準公理（`propext`, `Classical.choice`, `Quot.sound`）のみに依存し、非空虚性（仮定充足モデルの存在）を確認した。

---

## 1. PositionalAndHistory / NoMateStrategyGraph / HandDominance / Counterexamples（定理 1〜11）

| # | 定理名 | 主要仮定 | 結論 | 非空虚性確認 | 公理依存 | 実装契約 |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | `wpos_mono` | $d_1 \le d_2$, `WPos G d1 p` | `WPos G d2 p` | 任意有限 `Game` で充足 | なし | `SatBound` 深さ単調性 |
| 2 | `histB_implies_pos` | `WHistB G d p hist` | `WPos G d p` | `ceGame` 経路1で充足 | なし | 履歴勝利 $\implies$ 位置勝利 |
| 3 | `wpos_to_histB_inv` | `∀ q ∈ hist, ¬ WPos G d q`, `WPos G d p` | `WHistB G d p hist` | `hist = []` で充足 | 標準3公理 | TT 祖先非勝利不変条件 |
| 4 | `pos_implies_histB_empty` | `WPos G d p` | `WHistB G d p []` | `mate1Game` 等で充足 | 標準3公理 | 空初期履歴完全性 |
| 5 | `root_equiv_empty` | `G : Game Pos`, `d`, `p` | `WPos G d p ↔ WHistB G d p []` | `mate1Game` 等で充足 | 標準3公理 | **ルート同値性定理**（Stage 2B） |
| 6 | `thm_08_nomate_soundness` | `IsClosedDefenderSet G S`, `S p` | `¬ WPos G d p` | 自己ループ玉方1節点で充足 | なし | **不詰み戦略グラフ**（Stage 2E） |
| 7 | `thm_08_nomate_hist_soundness` | `IsClosedDefenderSet G S`, `S p` | `¬ WHistB G d p hist` | 同上 | なし | 履歴下不詰み健全性 |
| 8 | `thm_05_hand_dominance_pos` | `Dominates G le`, `le p p'`, `WPos G d p` | `WPos G d p'` | 恒等関係 `le := Eq` で充足 | なし | 位置ゲーム持駒優越単調性 |
| 9 | `thm_dag_01_counterexample` | なし（存在命題） | `PosInjective` 欠如で重複発生 | 具体リスト `[0..4]` 構成 | `propext`, `Quot.sound` | DAG 同一キー分離必須 |
| 10 | `thm_01_path1_wins` | なし（具体モデル） | `WHistB ceGame 3 4 [1,0]` | `ceGame` で具体構成 | 標準3公理 | 経路依存性（勝利側） |
| 11 | `thm_01_path2_loses` | `∀ d` | `¬ WHistB ceGame d 4 [3,2,0]` | `ceGame` で具体構成 | 標準3公理 | 経路依存性（敗北側） |

---

## 2. SatBoundThreshold（定理 12〜16）

| # | 定理名 | 主要仮定 | 結論 | 非空虚性確認 | 公理依存 | 実装契約 |
| --- | --- | --- | --- | --- | --- | --- |
| 12 | `thm_17_unchecked_bound_exhausted_unsound` | なし（存在命題） | `guard=false` で `lb≥1` かつ `WPos 1 0` | `mate1Game` で具体構成 | `propext`, `Quot.sound` | **`BOUND_EXHAUSTED` 非詰み検査必須** |
| 13 | `thm_17_guarded_lb_hist_soundness` | `ValidLBTree G true hist t`, `leOptNat d (lbVal t)` | `¬ WHistB G d t.pos hist` | `mate1Game` 非詰み葉で充足 | `propext`, `Quot.sound` | **案1 履歴付き健全性**（Stage 2D） |
| 14 | `thm_17_guarded_lb_root_soundness` | `ValidLBTree G true [] t`, `leOptNat d (lbVal t)` | `¬ WPos G d t.pos` | 同上 | 標準3公理 | **案1 ルート健全性**（`GMN-00` 裁定） |
| 15 | `thm_17_unguarded_lb_hist_requires_d_plus_1` | `ValidLBTree G false hist t`, `leOptNat (d+1) (lbVal t)` | `¬ WHistB G d t.pos hist` | 同上 | `propext`, `Quot.sound` | 案2 閾値差の理論根拠 |
| 16 | `thm_17_unguarded_lb_root_requires_d_plus_1` | `ValidLBTree G false [] t`, `leOptNat (d+1) (lbVal t)` | `¬ WPos G d t.pos` | 同上 | 標準3公理 | 案1 vs 案2 境界（+1） |

---

## 3. MudaaiTheory / MudaaiComposition / CompositionAndSakui（定理 17〜34）

| # | 定理名 | 主要仮定 | 結論 | 非空虚性確認 | 公理依存 | 実装契約 |
| --- | --- | --- | --- | --- | --- | --- |
| 17 | `thm_23_price_wins_mono` | `PriceWins G p1 h n1 s`, `n1≤n2`, `p2≤p1` | `PriceWins G p2 h n2 s` | `simGame` で充足 | `propext`, `Quot.sound` | コスト減少単調性（$V_T \le V_S$） |
| 18 | `thm_23_local_preservation_iff` | `B K v : Nat` | `max B (min K (2+v)) = max B (min K (1+v)) ↔ ...` | 任意自然数で充足 | 標準3公理 | 局所親値保存の必要十分条件 |
| 19 | `sim_unit_not_1` | なし | `∀ h, ¬ PriceWins simGame unitPrice h 1 0` | `simGame` 具体例 | `propext` | 同時縮約反例の基準値 2 |
| 20 | `sim_zero1_not_1` | なし | `∀ h, ¬ PriceWins simGame zero1Price h 1 0` | `simGame` 具体例 | `propext` | 片側縮約 (1) の保存 |
| 21 | `sim_zero2_not_1` | なし | `∀ h, ¬ PriceWins simGame zero2Price h 1 0` | `simGame` 具体例 | `propext` | 片側縮約 (2) の保存 |
| 22 | `sim_zeroBoth_wins_1` | なし | `PriceWins simGame zeroBothPrice 2 1 0` | `simGame` 具体例 | `propext`, `Quot.sound` | **同時縮約破綻反例** |
| 23 | `thm_23_s5_path_monotone_subset` | `hist1 ⊆ hist2`, `WHistB G d p hist2` | `WHistB G d p hist1` | `[] ⊆ hist2` で充足 | `propext` | **S5 ガード**（`P_now ⊆ P_proof`） |
| 24 | `price_wins_height_mono` | `h1 ≤ h2`, `PriceWins G price h1 n p` | `PriceWins G price h2 n p` | `simGame` で充足 | 標準3公理 | 戦略木高さ単調性 |
| 25 | `thm_27_local_subtree_sound` | `u` 以外の価格一致、局所勝利保存 | 全節点 `s` で勝利保存 | 単一節点置換で充足 | 標準3公理 | 局所置換の大域リフト |
| 26 | `thm_27_global_value_preservation` | `p2 ≤ p1`、`u` 以外一致、局所保存 | `∀ s b, Wins(p2) ↔ Wins(p1)` | 同上 | 標準3公理 | **単一ステップ大域保存** |
| 27 | `thm_27_seq_composition` | `ChainPreserves G p0 ps` | `lastPrice p0 ps` が全 `s, b` を保存 | `ps = []` / `simGame` | なし | **逐次再評価合成定理** |
| 28 | `thm_27_non_confluence` | なし | `unit, zero1, zero2` は値 2、`zeroBoth` は $\neq 2$ | `simGame` 具体例 | `propext`, `Quot.sound` | **非合流性・順序依存性** |
| 29 | `thm_33_exact_price_unique` | `ExactPrice G price p v1`, `v2` | `v1 = v2` | `sim_exact_2_unit` | なし | `ExactPrice` 一意性 |
| 30 | `thm_33_global_exact_preservation` | `thm_27` と同条件 | `∀ s v, ExactPrice p2 ↔ ExactPrice p1` | `simGame` で充足 | 標準3公理 | 単一ステップ `ExactPrice` 保存 |
| 31 | `thm_33_seq_exact_preservation` | `ChainPreserves G p0 ps` | `∀ s v, ExactPrice (lastPrice) ↔ ExactPrice p0` | 同上 | なし | **逐次 `ExactPrice` 保存**（`mudaai.v1`） |
| 32 | `thm_34_shortest_pos_unique` | `ShortestPos G p v1`, `v2` | `v1 = v2` | `mate1Game` で充足 | なし | 最短詰手数一意性 |
| 33 | `thm_34_cook_free_unique_move` | `CookFreeAt G p v m1`, `m2` | `m1 = m2` | `varCookGame` 節点0で充足 | 標準3公理 | **無余詰攻方手一意性** |
| 34 | `thm_34_order_independent_sakui_cert` | `pA, pB` が `p0` の `ExactPrice` を保存 | `ExactPrice pA ↔ ExactPrice pB` | `pA = pB = unitPrice` | なし | 縮約順序独立な作意値認証 |

---

## 4. ShogiBridge / Task46 / Task48 / Task49（定理 35〜47）

| # | 定理名 | 主要仮定 | 結論 | 非空虚性確認 | 公理依存 | 実装契約 |
| --- | --- | --- | --- | --- | --- | --- |
| 35 | `thm_40_bridge_mated_iff` | `B : ShogiRulesetBridge` | `isMated s ↔ turn=def ∧ check ∧ evasions=[]` | 任意 `B` で充足 | `propext` | `ASM-BRIDGE-02` 接続 |
| 36 | `thm_40_bridge_root_equiv` | `B : ShogiRulesetBridge` | `WPos B.toGame d s ↔ WHistB B.toGame d s []` | 同上 | 標準3公理 | 実将棋ルート同値（条件付き） |
| 37 | `thm_40_bridge_satbound_sound` | `ValidLBTree B.toGame true [] t`, `leOptNat` | `¬ WPos B.toGame d t.pos` | 同上 | 標準3公理 | 実将棋 `SatBound`（条件付き） |
| 38 | `thm_40_bridge_nomate_sound` | `IsClosedDefenderSet B.toGame S`, `S s` | `¬ WPos B.toGame d s` | 同上 | なし | 実将棋不詰み（条件付き） |
| 39 | `thm_40_bridge_hand_dominance_pos` | `ShogiHandDominates B le`, `le s s'` | `WPos B.toGame d s → WPos B.toGame d s'` | `le := Eq` で充足 | `propext`, `Quot.sound` | 位置ゲーム持駒優越（条件付き） |
| 40 | `thm_46_zero1_maximal` | なし | `IsMaximalSafeOn simGame simCands ... zero1Price` | `simGame` 具体構成 | 標準3公理 | 極大安全集合 (1) |
| 41 | `thm_46_zero2_maximal` | なし | `IsMaximalSafeOn simGame simCands ... zero2Price` | `simGame` 具体構成 | 標準3公理 | 極大安全集合 (2) |
| 42 | `thm_46_no_greatest_safe_set` | なし | `¬ ∃ p, IsGreatestSafeOn simGame simCands ...` | `simGame` 具体構成 | 標準3公理 | **最大安全集合の非存在** |
| 43 | `thm_46_order_indep_futility_preservation` | 非詰み玉方、非影響保護兄弟 `w0`、全 $p'$ 下支配 | 任意の $p' \le p_0$ 上で `(u, w)` 0化が保存 | DAG 上非合駒支配で充足 | 標準3公理 | **順序独立無駄合十分条件** |
| 44 | `thm_48_mainline_only_counterexample` | なし | 本線無余詰かつ変化3で全手余詰 | `varCookGame` 具体構成 | 標準3公理 | **本線認証＝全変化完全の反例** |
| 45 | `thm_48_sakui_bundle_soundness` | `ShortestPos G root (v+1)`, `CookFreeAt` | 最短手数一意 ∧ ルート最短手一意 | `varCookGame` 節点0で充足 | 標準3公理 | `sakui.cert.v1` 等級 A 健全性 |
| 46 | `thm_49_bridge_bisim_wpos` | `BridgeBisim B1 B2 R`, `R s1 s2` | `WPos B1.toGame d s1 ↔ WPos B2.toGame d s2` | `B1=B2, R=Eq` で充足 | `propext`, `Quot.sound` | 仕様〜実装の双模倣（深さ別） |
| 47 | `thm_49_bridge_bisim_root_hist` | `BridgeBisim B1 B2 R`, `R s1 s2` | `WHistB B1.toGame d s1 [] ↔ WHistB B2.toGame d s2 []` | 同上 | 標準3公理 | 仕様〜実装の空履歴同値 |
