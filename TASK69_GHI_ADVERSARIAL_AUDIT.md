# TASK-69：GHI 緩和条件の敵対的検証

- **監査対象**:
  - `formal/KageroPhase2.lean` Section `Task64GhiRelaxationConditions`, `Task69GhiAdversarial`
  - `TASK64` 緩和条件（`depSet t ⊆ hist`、`depSet t = []` による TT/DAG 共有）
  - 既存の `OPEN-01` / `THM-06`（実探索器 TT の GHI 無欠性）

---

## 1. `depSet` 抽出の完全性・順序依存性・重複度・連続王手情報の監査

### 1.1 `depSet` 定義と完全性 `[証明済み]`

`LBTree Pos` に対する `depSet t` は、木 `t` 内の `repetition p` 葉のうち、`t` 自身の内部先祖ノードで束縛されていない位置 `p` のリストとして帰納的に定義される。
- `thm_64_dep_subset_hist_sound`: `ValidLBTree G true h0 t` かつ `∀ x ∈ depSet t, x ∈ hist` ならば、`ValidLBTree G true hist t` が成立する。
- `thm_64_empty_dep_sound_any_hist`: `depSet t = []` ならば、任意の `hist` に対して `ValidLBTree G true hist t` が成立し、`thm_64_empty_dep_lb_sound` により `¬ WHistB G d t.pos hist` が保証される。

### 1.2 履歴順序と重複度（Multiplicity）への依存性 `[証明済み]` + `[仮定依存]`

敵対的監査の結果、**モデルの意味論によって結論が二分する**ことを明確に分離する：

1. **ContractB（1回目の重複即禁止：`¬(p ∈ hist)`）の下**:
   - `ValidLBTree` と `WHistB` は `hist` の集合包含関係（`∀ x ∈ depSet t, x ∈ hist`）のみに依存する（`thm_64_dep_subset_hist_sound`）。
   - したがって、**履歴の順序（permutation）にも重複回数（multiplicity ≥ 1）にも依存しない** `[証明済み]`。
2. **実将棋の連続王手千日手（4回目同一局面禁止）の下 `[仮定依存]`**:
   - もし探索器や検証器が 1 回目の再訪を禁止せず「同一局面 4 回目出現（かつ途中の全攻方手が王手）」のみを千日手反則とする場合、**単なる集合 `depSet t ⊆ hist` では不健全**になる。
   - 理由：ある祖先 `p` が履歴中に 3 回出現している経路（4回目で千日手成立）から抽出した `LBTree` の `repetition p` を、`p` が 1 回しか出現していない経路（あと 2 回循環可能で、その間に異なる合駒・別変化で詰み得る）へ共有すると偽の下界となるため。
   - **実装への帰結**: 実探索・証明書で `depSet t ⊆ hist` 緩和を健全に使うには、**下界証拠木における `repetition` 葉を「ContractB 型の1回目再訪禁止」ではなく「パス内祖先に対する強制的非優越ループ（または実将棋では攻方が同一局面に2回入れば任意回反復可能＝受方が逃れられない千日手のみ `repetition` とみなす）」として検査する**か、あるいは `ContractB` を維持して `depSet` を集合として扱う必要がある。なお、攻方手番で同じ局面に2度到達したとき、**攻方が別の手を選ぶ余地がなければ**千日手だが、**1回目禁止は下界（`SatBound`）には安全でも上界（`Mate`）には path-dependent（`ceGame`）となる**点に注意が必要。

---

## 2. 敵対的反例（Unsound Cross-History Sharing）`[証明済み]`

今回 `formal/KageroPhase2.lean` に 2 件の具体的な反例定理を追加し、Lean 4 で形式証明した（`sorry` なし、標準公理のみ）。

### 2.1 反例1：`depSet t ⊈ hist` なのに下界証明書を再利用した場合の不健全性

- **定理**: `thm_69_unsound_lb_sharing_without_depset`
- **反例ゲーム `lbShareGame`**:
  - ノード: `0`（攻方）→ `[1, 2]`、`1`（受方）→ `[0]`、`2`（受方・詰み）→ `[]`。
  - 下界木 `t = LBTree.defendChoice 1 (LBTree.repetition 0)`。
- **何が起きるか**:
  - 履歴 `hist = [0]` の下では、`1 -> 0` が `0 ∈ [1, 0]` により千日手葉となり、`ValidLBTree lbShareGame true [0] t` かつ `lbVal t = infinite ≥ 2` が成立する。
  - しかし `depSet t = [0]` であり、`hist = []`（`0 ∉ hist`）で `t` を再利用すると、実際には `1 -> 0 -> 2` で 2 手詰み（`WHistB lbShareGame 2 1 []`）が成立するため、**下界共有が破綻する**。

### 2.2 反例2：`P_now ⊈ P_proof` で上界（`Mate`）を再利用した場合の不健全性

- **定理**: `thm_69_unsound_ub_sharing_cross_history`
- **反例ゲーム `ceGame`**（`thm_01_path1_wins` / `thm_01_path2_loses` の系）:
  - `hist1 = [1, 0]` では `WHistB ceGame 3 4 [1, 0]`（3手で詰み）が成立する。
  - `hist2 = [3, 2, 0]` では `¬ WHistB ceGame 3 4 [3, 2, 0]`（実際は任意の `d` で不詰み）であり、`[3, 2, 0] ⊈ [1, 0]` の下で上界証明書を共有すると**偽の詰み判定（不健全）**となる。

---

## 3. 種別ごとの安全再利用条件まとめ

| 証明種別 | 安全な履歴共有条件 | Lean 根拠定理 | 失敗時の反例 |
|---|---|---|---|
| **Upper Bound (`WPos` / `Mate`)** | `P_now ⊆ P_proof`（S5 ガード）、または `P_proof` 中に再訪依存なし（`WPos` 昇格） | `thm_23_s5_path_monotone_subset`, `histB_implies_pos` | `thm_69_unsound_ub_sharing_cross_history` |
| **Lower Bound (`SatBound`)** | `depSet t ⊆ hist`（`depSet t = []` なら任意履歴で無条件共有可） | `thm_64_dep_subset_hist_sound`, `thm_64_empty_dep_sound_any_hist` | `thm_69_unsound_lb_sharing_without_depset` |
| **`NoMate` (`IsClosedDefenderSet`)** | 履歴非依存（閉集合 `S` 全体が `∀ d p hist, S p → ¬ WHistB G d p hist` を満たす） | `thm_08_nomate_soundness`, `thm_08_nomate_hist_soundness` | —（`S` が閉じていれば無条件安全） |

---

## 4. `OPEN-01` / `THM-06` の位置づけ `[未証明]`

- `thm_64_*` および `thm_69_*` が保証するのは**「抽出・検査された証明木（`LBTree`）および S5 ガード付き履歴に関する再利用条件」**である。
- 実探索エンジン（`BoundedTT` / `Split-TT`）のハッシュ置換表が実行時探索全体として GHI を一切起こさないという命題（**`OPEN-01` / `THM-06`**）は、探索器の置換表エントリ格納・上書き・深さ置換・持駒優越判定を含む全ロジックに依存するため、**依然として `[未証明]` として維持する**。
- したがって、最終的な健全性は「探索器が TT をどう使っても、出力された証明書を独立検証器が `depSet ⊆ hist`・`P_now ⊆ P_proof`・`¬IsMated` で検証し切る（Fail-Closed）」アーキテクチャによって担保する。
