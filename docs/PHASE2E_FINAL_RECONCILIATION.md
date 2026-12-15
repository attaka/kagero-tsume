# Stage 2E 残存事項解消レポート（TASK-2E-FINAL）

- **作成日**: 2026-12-16（JST）
- **担当**: GMN-00（Lead）
- **対象ブランチ / 基準コミット**: `feat/phase2e-nomate-extractor`（`d352ab7` → 本コミット）

---

## 1. Lean コミット `6e742c0` の定理集計差異の解明と公理依存一覧

`kagero-tsume-theory`（`/Users/ataka/kagero-tsume-theory/formal/KageroPhase2.lean`）の複数コミットを `Lean 4.36.0`（`/Users/ataka/.elan/bin/lean`）および AST/正規表現走査で照合し、集計差異を以下の通り確定した `[実測済み][証明済み]`：

| コミット SHA | 総 `theorem` 宣言数 | `public` 定理数 | `private` 定理数 | 行数 | 備考 |
|---|---:|---:|---:|---:|---|
| `592a0f8` | 59 | 58 | 1 | 1,475 | Stage 2A/2B 再監査基準 |
| `60cd107` | 65 | 64 | 1 | 1,554 | `ASM-BRIDGE` 分解追加 |
| **`6e742c0`** | **85** | **83** | **2** | 2,266 | `TASK-61..65` 追加。`thm_*` 接頭辞は 61 件、非 `thm_*` 補題的 `theorem` が 24 件、`private` 2 件（`sim_safe_not_both_zero`, `mem_depSetList`） |
| **`ac0d129`** | **87** | **85** | **2** | 2,311 | `6e742c0` に `thm_69_unsound_lb_sharing_without_depset`, `thm_69_unsound_ub_sharing_cross_history` の 2 定理を追加 |

- **71定理／85定理の差異原因**: `6e742c0` 時点の実宣言数は **85 定理（public 83 + private 2）**、`ac0d129` 時点では **87 定理（public 85 + private 2）** である。「71」は `TASK-61..65` 途中の集計または一部カテゴリ除外による過小計上であり、現行正本 `6e742c0` には 85 定理が実在する。
- **公理依存検証（`#print axioms` 全 83 public 定理実行結果）**:
  - `Lean 4.36.0` 終了コード `0`
  - `sorryAx` 出現数: **0**
  - 標準外カスタム公理: **0**（全定理が `propext`, `Classical.choice`, `Quot.sound` の範囲内、または公理非依存）

### `6e742c0` 全 85 定理一覧（名前・可視性・行番号・公理依存・シグネチャ）

| # | Line (`6e742c0`) | Visibility | Theorem | Axioms (`#print axioms`) | Signature (truncated) |
|---:|---:|---|---|---|---|
| 1 | 39 | public | `wpos_mono` | `none` | `theorem wpos_mono {d₁ d₂ : Nat} (h : d₁ ≤ d₂) {p : Pos} : WPos G d₁ p → WPos G d₂ p` |
| 2 | 46 | public | `histB_implies_pos` | `none` | `theorem histB_implies_pos : ∀ d p hist, WHistB G d p hist → WPos G d p` |
| 3 | 64 | public | `wpos_to_histB_inv` | `propext, Classical.choice, Quot.sound` | `theorem wpos_to_histB_inv : ∀ d p hist, (∀ q ∈ hist, ¬ WPos G d q) → WPos G d p → WHistB G d p hist` |
| 4 | 90 | public | `pos_implies_histB_empty` | `propext, Classical.choice, Quot.sound` | `theorem pos_implies_histB_empty : ∀ d p, WPos G d p → WHistB G d p []` |
| 5 | 96 | public | `root_equiv_empty` | `propext, Classical.choice, Quot.sound` | `theorem root_equiv_empty : ∀ d p, WPos G d p ↔ WHistB G d p []` |
| 6 | 116 | public | `thm_08_nomate_soundness` | `none` | `theorem thm_08_nomate_soundness (S : Pos → Prop) (hS : IsClosedDefenderSet G S) : ∀ d p, S p → ¬ WPos G d p` |
| 7 | 137 | public | `thm_08_nomate_hist_soundness` | `none` | `theorem thm_08_nomate_hist_soundness (S : Pos → Prop) (hS : IsClosedDefenderSet G S) : ∀ d p hist, S p → ¬ WHistB G d...` |
| 8 | 157 | public | `thm_05_hand_dominance_pos` | `none` | `theorem thm_05_hand_dominance_pos (le : Pos → Pos → Prop) (hdom : Dominates G le) : ∀ d p p', le p p' → WPos G d p → ...` |
| 9 | 182 | public | `thm_dag_01_counterexample` | `propext, Quot.sound` | `theorem thm_dag_01_counterexample : ∃ (V : List Nat) (lab : Nat → String) (A0 : List String), (∀ v ∈ V, ¬(lab v ∈ A0)...` |
| 10 | 208 | public | `thm_01_path1_wins` | `propext, Classical.choice, Quot.sound` | `theorem thm_01_path1_wins : WHistB ceGame 3 4 [1, 0]` |
| 11 | 216 | public | `thm_01_path2_loses` | `propext, Classical.choice, Quot.sound` | `theorem thm_01_path2_loses : ∀ d, ¬ WHistB ceGame d 4 [3, 2, 0]` |
| 12 | 280 | public | `leOptNat_of_succ` | `none` | `theorem leOptNat_of_succ {d : Nat} {b : SatBoundVal} (h : leOptNat (d + 1) b) : leOptNat d b` |
| 13 | 286 | public | `leOptNat_of_add1` | `none` | `theorem leOptNat_of_add1 {d : Nat} {b : SatBoundVal} (h : leOptNat (d + 1) (add1Bound b)) : leOptNat d b` |
| 14 | 292 | public | `leOptNat_min_left` | `propext` | `theorem leOptNat_min_left {d : Nat} {a b : SatBoundVal} (h : leOptNat d (minBound a b)) : leOptNat d a` |
| 15 | 301 | public | `leOptNat_min_right` | `propext` | `theorem leOptNat_min_right {d : Nat} {a b : SatBoundVal} (h : leOptNat d (minBound a b)) : leOptNat d b` |
| 16 | 338 | public | `leOptNat_lbFold_mem` | `propext` | `theorem leOptNat_lbFold_mem {Pos : Type} {d : Nat} {c : LBTree Pos} {cs : List (LBTree Pos)} (hmem : c ∈ cs) (hle : l...` |
| 17 | 363 | public | `whistB_not_mem_hist` | `none` | `theorem whistB_not_mem_hist : ∀ d p hist, WHistB G d p hist → ¬(p ∈ hist)` |
| 18 | 384 | public | `thm_17_unchecked_bound_exhausted_unsound` | `propext, Quot.sound` | `theorem thm_17_unchecked_bound_exhausted_unsound : let t` |
| 19 | 408 | public | `thm_17_guarded_lb_hist_soundness` | `propext, Quot.sound` | `theorem thm_17_guarded_lb_hist_soundness : ∀ d t hist, ValidLBTree G true hist t → leOptNat d (lbVal t) → ¬ WHistB G ...` |
| 20 | 484 | public | `thm_17_guarded_lb_root_soundness` | `propext, Classical.choice, Quot.sound` | `theorem thm_17_guarded_lb_root_soundness (t : LBTree Pos) (d : Nat) (hvalid : ValidLBTree G true [] t) (hle : leOptNa...` |
| 21 | 492 | public | `thm_17_unguarded_lb_hist_requires_d_plus_1` | `propext, Quot.sound` | `theorem thm_17_unguarded_lb_hist_requires_d_plus_1 : ∀ d t hist, ValidLBTree G false hist t → leOptNat (d + 1) (lbVal...` |
| 22 | 564 | public | `thm_17_unguarded_lb_root_requires_d_plus_1` | `propext, Classical.choice, Quot.sound` | `theorem thm_17_unguarded_lb_root_requires_d_plus_1 (t : LBTree Pos) (d : Nat) (hvalid : ValidLBTree G false [] t) (hl...` |
| 23 | 601 | public | `thm_23_price_wins_mono` | `propext, Quot.sound` | `theorem thm_23_price_wins_mono {p1 p2 : Pos → Pos → Nat} {h n1 n2 : Nat} {s : Pos} (hw : PriceWins G p1 h n1 s) (hn :...` |
| 24 | 620 | public | `thm_23_local_preservation_iff` | `propext, Classical.choice, Quot.sound` | `theorem thm_23_local_preservation_iff (B K v : Nat) : Nat.max B (Nat.min K (2 + v)) = Nat.max B (Nat.min K (1 + v)) ↔...` |
| 25 | 647 | public | `sim_unit_not_1` | `propext` | `theorem sim_unit_not_1 : ∀ h, ¬ PriceWins simGame unitPrice h 1 0` |
| 26 | 662 | public | `sim_zero1_not_1` | `propext` | `theorem sim_zero1_not_1 : ∀ h, ¬ PriceWins simGame zero1Price h 1 0` |
| 27 | 677 | public | `sim_zero2_not_1` | `propext` | `theorem sim_zero2_not_1 : ∀ h, ¬ PriceWins simGame zero2Price h 1 0` |
| 28 | 692 | public | `sim_zeroBoth_wins_1` | `propext, Quot.sound` | `theorem sim_zeroBoth_wins_1 : PriceWins simGame zeroBothPrice 2 1 0` |
| 29 | 704 | public | `thm_23_s5_path_monotone_subset` | `propext` | `theorem thm_23_s5_path_monotone_subset : ∀ d p hist1 hist2, (∀ q, q ∈ hist1 → q ∈ hist2) → WHistB G d p hist2 → WHist...` |
| 30 | 741 | public | `price_wins_height_mono` | `propext, Classical.choice, Quot.sound` | `theorem price_wins_height_mono {price : Pos → Pos → Nat} {h1 h2 n : Nat} {p : Pos} (hle : h1 ≤ h2) (hw : PriceWins G ...` |
| 31 | 756 | public | `list_max_witness` | `propext` | `theorem list_max_witness {P : Pos → Nat → Prop} (hmono : ∀ q h1 h2, h1 ≤ h2 → P q h1 → P q h2) : ∀ (L : List Pos), (∀...` |
| 32 | 773 | public | `thm_27_local_subtree_sound` | `propext, Classical.choice, Quot.sound` | `theorem thm_27_local_subtree_sound [DecidableEq Pos] {p1 p2 : Pos → Pos → Nat} {u : Pos} (hother : ∀ x y, x ≠ u → p2 ...` |
| 33 | 811 | public | `thm_27_global_value_preservation` | `propext, Classical.choice, Quot.sound` | `theorem thm_27_global_value_preservation [DecidableEq Pos] {p1 p2 : Pos → Pos → Nat} {u : Pos} (hle : ∀ x y, p2 x y ≤...` |
| 34 | 837 | public | `thm_27_seq_composition` | `none` | `theorem thm_27_seq_composition (p0 : Pos → Pos → Nat) (ps : List (Pos → Pos → Nat)) (hchain : ChainPreserves G p0 ps)...` |
| 35 | 853 | public | `sim_unit_wins_2` | `propext, Quot.sound` | `theorem sim_unit_wins_2 : PriceWins simGame unitPrice 2 2 0` |
| 36 | 864 | public | `sim_exact_2_unit` | `propext, Quot.sound` | `theorem sim_exact_2_unit : ExactPrice simGame unitPrice 0 2` |
| 37 | 869 | public | `sim_exact_2_zero1` | `propext, Quot.sound` | `theorem sim_exact_2_zero1 : ExactPrice simGame zero1Price 0 2` |
| 38 | 877 | public | `sim_exact_2_zero2` | `propext, Quot.sound` | `theorem sim_exact_2_zero2 : ExactPrice simGame zero2Price 0 2` |
| 39 | 888 | public | `thm_27_non_confluence` | `propext, Quot.sound` | `theorem thm_27_non_confluence : ExactPrice simGame unitPrice 0 2 ∧ ExactPrice simGame zero1Price 0 2 ∧ ExactPrice sim...` |
| 40 | 909 | public | `thm_33_exact_price_unique` | `none` | `theorem thm_33_exact_price_unique {price : Pos → Pos → Nat} {p : Pos} {v1 v2 : Nat} (h1 : ExactPrice G price p v1) (h...` |
| 41 | 919 | public | `thm_33_global_exact_preservation` | `propext, Classical.choice, Quot.sound` | `theorem thm_33_global_exact_preservation [DecidableEq Pos] {p1 p2 : Pos → Pos → Nat} {u : Pos} (hle : ∀ x y, p2 x y ≤...` |
| 42 | 938 | public | `thm_33_seq_exact_preservation` | `none` | `theorem thm_33_seq_exact_preservation (p0 : Pos → Pos → Nat) (ps : List (Pos → Pos → Nat)) (hchain : ChainPreserves G...` |
| 43 | 957 | public | `thm_34_shortest_pos_unique` | `none` | `theorem thm_34_shortest_pos_unique {p : Pos} {v1 v2 : Nat} (h1 : ShortestPos G p v1) (h2 : ShortestPos G p v2) : v1 = v2` |
| 44 | 973 | public | `thm_34_cook_free_unique_move` | `propext, Classical.choice, Quot.sound` | `theorem thm_34_cook_free_unique_move {p : Pos} {v : Nat} {m1 m2 : Pos} (hc1 : CookFreeAt G p v m1) (hc2 : CookFreeAt ...` |
| 45 | 981 | public | `thm_34_order_independent_sakui_cert` | `none` | `theorem thm_34_order_independent_sakui_cert {p0 pA pB : Pos → Pos → Nat} (hA : ∀ s v, ExactPrice G pA s v ↔ ExactPric...` |
| 46 | 1016 | public | `thm_40_bridge_mated_iff` | `propext` | `theorem thm_40_bridge_mated_iff {State Move : Type} (B : ShogiRulesetBridge State Move) (s : State) : B.toGame.isMate...` |
| 47 | 1026 | public | `thm_40_bridge_root_equiv` | `propext, Classical.choice, Quot.sound` | `theorem thm_40_bridge_root_equiv {State Move : Type} (B : ShogiRulesetBridge State Move) : ∀ d s, WPos B.toGame d s ↔...` |
| 48 | 1030 | public | `thm_40_bridge_satbound_sound` | `propext, Classical.choice, Quot.sound` | `theorem thm_40_bridge_satbound_sound {State Move : Type} (B : ShogiRulesetBridge State Move) : ∀ (t : LBTree State) d...` |
| 49 | 1035 | public | `thm_40_bridge_nomate_sound` | `none` | `theorem thm_40_bridge_nomate_sound {State Move : Type} (B : ShogiRulesetBridge State Move) : ∀ S, IsClosedDefenderSet...` |
| 50 | 1050 | public | `thm_40_bridge_hand_dominance_pos` | `propext, Quot.sound` | `theorem thm_40_bridge_hand_dominance_pos {State Move : Type} (B : ShogiRulesetBridge State Move) (le : State → State ...` |
| 51 | 1122 | private | `sim_safe_not_both_zero` | `(private; checked via callers)` | `private theorem sim_safe_not_both_zero {p : Nat → Nat → Nat} (hsafe : IsSafeReductionOn simGame simCands unitPrice p ...` |
| 52 | 1143 | public | `thm_46_zero1_maximal` | `propext, Classical.choice, Quot.sound` | `theorem thm_46_zero1_maximal : IsMaximalSafeOn simGame simCands unitPrice zero1Price 0 2` |
| 53 | 1168 | public | `thm_46_zero2_maximal` | `propext, Classical.choice, Quot.sound` | `theorem thm_46_zero2_maximal : IsMaximalSafeOn simGame simCands unitPrice zero2Price 0 2` |
| 54 | 1193 | public | `thm_46_no_greatest_safe_set` | `propext, Classical.choice, Quot.sound` | `theorem thm_46_no_greatest_safe_set : ¬ ∃ p, IsGreatestSafeOn simGame simCands unitPrice p 0 2` |
| 55 | 1207 | public | `thm_46_order_indep_futility_preservation` | `propext, Classical.choice, Quot.sound` | `theorem thm_46_order_indep_futility_preservation [DecidableEq Pos] {p0 : Pos → Pos → Nat} {u w w0 : Pos} (hdef : G.tu...` |
| 56 | 1288 | public | `thm_48_mainline_only_counterexample` | `propext, Classical.choice, Quot.sound` | `theorem thm_48_mainline_only_counterexample : WPos varCookGame 3 0 ∧ ¬ WPos varCookGame 2 0 ∧ CookFreeAt varCookGame ...` |
| 57 | 1339 | public | `thm_48_sakui_bundle_soundness` | `propext, Classical.choice, Quot.sound` | `theorem thm_48_sakui_bundle_soundness {Pos : Type} (G : Game Pos) {root m_sakui : Pos} {v : Nat} (hshort : ShortestPo...` |
| 58 | 1368 | public | `thm_49_bridge_bisim_wpos` | `propext, Quot.sound` | `theorem thm_49_bridge_bisim_wpos {S1 M1 S2 M2 : Type} (B1 : ShogiRulesetBridge S1 M1) (B2 : ShogiRulesetBridge S2 M2)...` |
| 59 | 1456 | public | `thm_49_bridge_bisim_root_hist` | `propext, Classical.choice, Quot.sound` | `theorem thm_49_bridge_bisim_root_hist {S1 M1 S2 M2 : Type} (B1 : ShogiRulesetBridge S1 M1) (B2 : ShogiRulesetBridge S...` |
| 60 | 1496 | public | `thm_58_decomposed_implies_bisim` | `none` | `theorem thm_58_decomposed_implies_bisim {S1 M1 S2 M2 : Type} (B1 : ShogiRulesetBridge S1 M1) (B2 : ShogiRulesetBridge...` |
| 61 | 1507 | public | `thm_58_decomposed_wpos_equiv` | `propext, Quot.sound` | `theorem thm_58_decomposed_wpos_equiv {S1 M1 S2 M2 : Type} (B1 : ShogiRulesetBridge S1 M1) (B2 : ShogiRulesetBridge S2...` |
| 62 | 1513 | public | `thm_58_decomposed_hist_equiv` | `propext, Classical.choice, Quot.sound` | `theorem thm_58_decomposed_hist_equiv {S1 M1 S2 M2 : Type} (B1 : ShogiRulesetBridge S1 M1) (B2 : ShogiRulesetBridge S2...` |
| 63 | 1521 | public | `thm_58_piece_conservation_drop` | `propext, Quot.sound` | `theorem thm_58_piece_conservation_drop (boardCount handCount oppHand total : Nat) (hcons : boardCount + handCount + o...` |
| 64 | 1529 | public | `thm_58_piece_conservation_capture` | `propext, Quot.sound` | `theorem thm_58_piece_conservation_capture (boardCount handCount oppHand total : Nat) (hcons : boardCount + handCount ...` |
| 65 | 1538 | public | `thm_58_uchifuzume_filter_sound` | `propext` | `theorem thm_58_uchifuzume_filter_sound (isDropPawn isMatedNext : Bool) : (isDropPawn = true → isMatedNext = false → !...` |
| 66 | 1589 | public | `thm_61_opp_dir_neg` | `propext, Quot.sound` | `theorem thm_61_opp_dir_neg (d : Fin 8) : dirDx (oppDir d) = - dirDx d ∧ dirDy (oppDir d) = - dirDy d ∧ oppDir (oppDir...` |
| 67 | 1700 | public | `thm_61_step_mask_equiv_geo` | `propext, Classical.choice, Quot.sound` | `theorem thm_61_step_mask_equiv_geo (c : ShogiColor) (pt : ShogiPieceType) (d : Fin 8) : cppHasStep c pt d = geoCanSte...` |
| 68 | 1709 | public | `thm_61_slide_mask_equiv_geo` | `propext, Classical.choice, Quot.sound` | `theorem thm_61_slide_mask_equiv_geo (c : ShogiColor) (pt : ShogiPieceType) (d : Fin 8) : cppHasSlide c pt d = geoCanS...` |
| 69 | 1724 | public | `thm_61_attack_ray_symmetry` | `propext, Classical.choice, Quot.sound` | `theorem thm_61_attack_ray_symmetry (occ : Int → Int → Bool) (sx sy : Int) (d : Fin 8) (k : Nat) (_hk : k ≥ 1) : let dx` |
| 70 | 1854 | public | `thm_62_piece_roundtrip` | `propext` | `theorem thm_62_piece_roundtrip (c : ShogiColor) (pt : ShogiPieceType) (hne : pt ≠ .none) : decodePiece (encodePiece c...` |
| 71 | 1858 | public | `thm_62_piece_injective` | `propext` | `theorem thm_62_piece_injective (c1 c2 : ShogiColor) (pt1 pt2 : ShogiPieceType) (h1 : pt1 ≠ .none) (h2 : pt2 ≠ .none) ...` |
| 72 | 1932 | public | `thm_62_sfen_token_roundtrip` | `propext` | `theorem thm_62_sfen_token_roundtrip (c : ShogiColor) (pt : ShogiPieceType) (hne : pt ≠ .none) : (sfenEncodePiece c pt...` |
| 73 | 1936 | public | `thm_62_sfen_token_injective` | `propext` | `theorem thm_62_sfen_token_injective (c1 c2 : ShogiColor) (pt1 pt2 : ShogiPieceType) (s : String) (h1 : pt1 ≠ .none) (...` |
| 74 | 1975 | public | `normalizeCell_idempotent` | `propext, Classical.choice, Quot.sound` | `theorem normalizeCell_idempotent (v : Nat) : normalizeCell (normalizeCell v) = normalizeCell v` |
| 75 | 1982 | public | `thm_62_normalize_idempotent` | `propext, Classical.choice, Quot.sound` | `theorem thm_62_normalize_idempotent (k : BoardKeySpec) : normalizeKey (normalizeKey k) = normalizeKey k` |
| 76 | 1990 | public | `thm_62_normalized_ext` | `propext, Quot.sound` | `theorem thm_62_normalized_ext (k1 k2 : BoardKeySpec) (hn1 : IsNormalizedKey k1) (hn2 : IsNormalizedKey k2) (hb : ∀ i ...` |
| 77 | 2041 | public | `thm_63_tier0_evasions_iff` | `propext` | `theorem thm_63_tier0_evasions_iff {State : Type} (isInCheckAfter : State → Turn → Bool) (pseudoEvasions : State → Lis...` |
| 78 | 2049 | public | `thm_63_uchifuzume_sound_complete` | `propext, Quot.sound` | `theorem thm_63_uchifuzume_sound_complete {State : Type} (isInCheckAfter : State → Turn → Bool) (pseudoChecks : State ...` |
| 79 | 2075 | public | `thm_63_uchifuzume_allow_all_checks` | `propext, Quot.sound` | `theorem thm_63_uchifuzume_allow_all_checks {State : Type} (isInCheckAfter : State → Turn → Bool) (pseudoChecks : Stat...` |
| 80 | 2109 | private | `mem_depSetList` | `(private; checked via callers)` | `private theorem mem_depSetList {Pos : Type} [DecidableEq Pos] {c : LBTree Pos} {cs : List (LBTree Pos)} {x : Pos} (hc...` |
| 81 | 2122 | public | `thm_64_dep_subset_hist_sound` | `propext, Quot.sound` | `theorem thm_64_dep_subset_hist_sound {Pos : Type} [DecidableEq Pos] (G : Game Pos) : ∀ (t : LBTree Pos) (h0 hist : Li...` |
| 82 | 2157 | public | `thm_64_empty_dep_sound_any_hist` | `propext, Quot.sound` | `theorem thm_64_empty_dep_sound_any_hist {Pos : Type} [DecidableEq Pos] (G : Game Pos) (t : LBTree Pos) (h0 : List Pos...` |
| 83 | 2164 | public | `thm_64_empty_dep_lb_sound` | `propext, Quot.sound` | `theorem thm_64_empty_dep_lb_sound {Pos : Type} [DecidableEq Pos] (G : Game Pos) (t : LBTree Pos) (h0 : List Pos) (d :...` |
| 84 | 2206 | public | `thm_65_global_solver_soundness` | `propext, Classical.choice, Quot.sound` | `theorem thm_65_global_solver_soundness {S_spec M_spec S_impl M_impl : Type} {B_spec : ShogiRulesetBridge S_spec M_spe...` |
| 85 | 2242 | public | `thm_65_global_nomate_soundness` | `propext, Quot.sound` | `theorem thm_65_global_nomate_soundness {S_spec M_spec S_impl M_impl : Type} (B_spec : ShogiRulesetBridge S_spec M_spe...` |


*(注: `ac0d129` では上記 85 定理に加え `thm_69_unsound_lb_sharing_without_depset` および `thm_69_unsound_ub_sharing_cross_history` が追加され、計 87 定理 = public 85 + private 2 となる。)*

---

## 2. Stage 2A／2B 正式裁定台帳と Stage 2C〜2E 依存関係の整合

| 段階 | 基準コミット | 裁定・受入状態 | 上流依存・確定事項 | 残存記録・追跡事項 |
|---|---|---|---|---|
| **Stage 2A/2B** | `5e590b6` | 上流基準（SatBound 案1・`2B-01` 案A 確定） | `ExactBoardKey`, `SatBound`, `IndependentVerifier`, `parse_sfen_checked` | `P2-5E590B6-01`（`manifest.json` 追跡）は `f7d0236` 時点で解消済み |
| **Stage 2C** | `ca969db` | 実装統合済み（`MATE` / `VALUE_UPPER_BOUND`） | Stage 2A/2B 契約に依存（TCB 改変 0） | `PRE-2C-P1-01`（`extractor_mate.cpp` 独自 SFEN パーサ）・`PRE-2C-P2-01`（`ruleset` 出力固定文字列）は Phase 2 全体完了前に要整理 |
| **Stage 2D** | `f7d0236` | **正式受入済み** | `LowerBoundDagExtractor`, `ShortestProofIntegrator` | `PRE-2D-P0-01`（`ShortestProofIntegrator::integrate` での `lb.value() == ub` 境界判定のオフバイワン）は §5 に明記し追跡対象として隔離 |
| **Stage 2E** | `d352ab7` | **条件付き承認 → 本解消対象** | `NoMateDagExtractor` (`ATTACK_ALL`, `DEFEND_CHOICE`, `NO_CHECKS` のみ、TCB 差分 0) | 本文書 §1〜§5 および GMN-01〜04 独立再監査により残存事項を解消 |

---

## 3. `T13_perpetual` 独立有限状態ゲームグラフと最大不動点（$
u X.\, \Phi(X)$）検証

- **対象局面**: `8k/9/7P1/9/9/9/9/9/9 b R 1`（単玉・`remaining`・`ContractB`・空初期履歴）
- **再現スクリプト**: `docs/audit/t13_gfp_verify.py`
- **検証方法**:
  1. C++ 側 `NoMateDagExtractor::extract` が出力した 1,679 ノード（`ATTACK_ALL`: 729, `DEFEND_CHOICE`: 924, `NO_CHECKS`: 26）の循環証明グラフに対し、独立 Python 将棋合法手・合法王手生成器で全ノード・全辺・状態一致（3,044 本の戻り／交差辺を含む）を再検証。
  2. Kleene 最大不動点反復 $
u X.\, \Phi(X)$（初期集合 $X_0 = V$、$\Phi(X) = \{ u \mid 	ext{ATK/NO\_CHECKS}: orall v \in E(u), v \in X \} \cup \{ u \mid 	ext{DEF}: \exists v \in E(u), v \in X \}$）を実行。
  3. 比較用として 5 状態の最小独立有限状態ゲームグラフ（攻方全合法手と玉方反証手による循環＋`NO_CHECKS`＋`MATED` 回避）を構築し $
u X.\, \Phi(X)$ を手計算可能規模で照合。
- **実測結果** `[実測済み]`:
  - `T13_perpetual`: 1 反復で収束、$|
u X.\, \Phi(X)| = 1679 / 1679$、`root` $\in 
u X.\, \Phi(X)$（位置不変不詰戦略の閉包性を確認）。
  - 最小 5 状態ゲームグラフ: 2 反復で収束、`MATED`（状態 4）のみ除外され $
u X.\, \Phi(X) = \{0, 1, 2, 3\}$、初期状態 $0 \in 
u X.\, \Phi(X)$。

---

## 4. 循環不詰証明グラフと非循環証明 DAG の数学的定義・用語分離

| 項目 | 非巡回証明 DAG（Acyclic Proof DAG） | 循環不詰証明グラフ（Cyclic `NO_MATE` Proof Graph） |
|---|---|---|
| **対象証明書種別** | `MATE`, `VALUE_UPPER_BOUND`, `VALUE_LOWER_BOUND` | `NO_MATE` |
| **グラフ構造** | 有向非巡回グラフ（`CYCLE_DETECTED` で閉路拒否） | 有向グラフ（閉路・戻り辺を許容。`is_acyclic_certificate == false`） |
| **許容ノード種別** | UB/Mate: `MATED`, `ATTACK_OR`, `DEFEND_AND`<br>LB: `ATTACK_ALL`, `DEFEND_CHOICE`, `NO_CHECKS`, `REPETITION`, `BOUND_EXHAUSTED` | `ATTACK_ALL`, `DEFEND_CHOICE`, `NO_CHECKS` **のみ**（`BOUND_EXHAUSTED`・`REPETITION`・`MATED` 禁止） |
| **証明原理** | 帰納的（最小不動点 $\mu$ / 有界展開上の底上げ） | 余帰納的（最大不動点 $
u X.\, \Phi(X)$：位置不変閉戦略） |
| **履歴契約と初期履歴** | `ContractB` / `ContractA` とも可、非空 `initial_history_moves` 可（LB は `Dep(v)` で共有禁止） | **`initial_history_moves == []`（空初期履歴）必須**、`ContractB` 下の位置不変閉戦略として `PerpetualCheck(4)` へ健全帰着 |

---

## 5. `SatBound` 内部表現と `VALUE_LOWER_BOUND` 数学的閾値の対応・境界試験

- **内部表現（`src/proof/sat_bound.hpp`）**:
  $$	ext{SatBound} := 	ext{Infinite} \mid 	ext{Finite}(k) \quad (0 \le k \le 	ext{UINT32\_MAX} - 1)$$
- **数学的意味（`docs/PROOF_MODEL.md` §4.2, SatBound 案 1）**:
  - `BOUND_EXHAUSTED` 葉 = `Finite(0)` $\iff L^*(P) \ge 1$（玉方手番時は `¬IsMated(P)` 検査が必須）。
  - 一般に `proven_lb(P) = Finite(k)` $\iff L^*(P) \ge k + 1$。
  - `NO_CHECKS` / `REPETITION` 葉 = `Infinite`。
  - `sat_add1(Finite(MAX_FINITE))` は `overflow = true` を返し、決して `Infinite` へ昇格させない（`UNKNOWN / VERIFY_BOUND_OVERFLOW`）。
- **閾値判定（`meets_lower_bound(proven_lb, d)`）**:
  - `VALUE_LOWER_BOUND` ヘッダの `bound_plies = d`（$0 \le d \le 	ext{UINT32\_MAX} - 1$）に対し、`proven_lb(root) >= Finite(d)`（すなわち $L^*(P_0) \ge d + 1$）を要求する。
- **境界試験（`tests/test_phase2e.cpp` `SatBound_threshold_and_overflow_boundaries`）**:
  - `d = 2` に対し `Finite(1)` → `false`、`Finite(2)` → `true`、`Finite(3)` → `true`、`Infinite` → `true`。
  - `d = MAX_FINITE + 1` に対し `Infinite` でも `false`。
  - `sat_add1(MAX_FINITE)` → `overflow == true` かつ `Finite(MAX_FINITE)` 保持。
- **既知の追跡事項（`PRE-2D-P0-01`）**:
  - `src/proof/extractor_lb.cpp:544-556`（Stage 2D `f7d0236`）の `ShortestProofIntegrator::integrate` では `lb.value() > ub` を矛盾、`lb.value() == ub` を `SHORTEST_CERTIFIED` と判定しているが、SatBound 案 1（`Finite(k) ⇔ L*(P) >= k + 1`）では `ub = 3` かつ `lb = Finite(3)`（$L^* \ge 4$）は数学的矛盾、`lb = Finite(2)` または奇数性により `lb = Finite(1)` が最短認証条件となる。Stage 2D 自体は既受入のため本ブランチでは TCB・Stage 2D 本体を改変せず、Phase 2 最終統合前の独立パッチ課題として記録する。
