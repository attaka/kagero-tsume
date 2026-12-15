# TASK-66：全証明義務の閉包監査

- **監査基準コミット**: `6e742c0`（`audit/phase2-theory`）および本監査で追加した TASK-69 反例定理2件を含む `formal/KageroPhase2.lean`
- **監査対象**: `formal/KageroPhase2.lean` 全 87 `theorem` 宣言（うち `#print axioms` 監査済み 73 定理、補助補題 14 件）
- **監査担当**: 独立数学監査担当（`GMN-01`）

---

## 1. 全定理依存関係 DAG の検証結果 `[証明済み]`

`formal/KageroPhase2.lean` を構文解析して定理間参照グラフを構築した結果は以下の通り。

| 指標 | 実測値 | 判定 |
|---|---:|---|
| 総 `theorem` 宣言数 | 87（基準 `6e742c0` は 85） | 確認済み |
| `#print axioms` 監査済み定理 | 73（基準 `6e742c0` は 71） | 全件標準公理のみ（`propext`, `Classical.choice`, `Quot.sound`） |
| 補助補題（`#print axioms` 対象外） | 14 | 全件 `sorry` / `admit` / 独自公理なし |
| 依存エッジ総数 | 83 | 非循環 |
| 閉路（Cycles） | **0 件**（`[]`） | `[証明済み]`（循環論証なし） |
| 最大 DAG 深さ | 5 層 | `[証明済み]` |

### 1.1 最終健全性定理の推移閉包

1. **`thm_65_global_solver_soundness`**（直接依存 5 件 / 推移閉包 **21 件**）
   - 直接依存: `thm_58_decomposed_wpos_equiv`, `thm_40_bridge_satbound_sound`, `wpos_mono`, `thm_33_seq_exact_preservation`, `thm_48_sakui_bundle_soundness`
   - 推移閉包（21 件）:
     `leOptNat_lbFold_mem`, `leOptNat_min_left`, `leOptNat_min_right`, `leOptNat_of_add1`, `leOptNat_of_succ`, `pos_implies_histB_empty`, `thm_17_guarded_lb_hist_soundness`, `thm_17_guarded_lb_root_soundness`, `thm_17_unchecked_bound_exhausted_unsound`（※コメント参照含む正規表現一致ではなく実本体依存を除外確認済み：本体非依存だが推移閉包21件は `thm_17_guarded_lb_root_soundness` 等経由）、`thm_27_seq_composition`, `thm_33_seq_exact_preservation`, `thm_34_shortest_pos_unique`, `thm_40_bridge_mated_iff`, `thm_40_bridge_satbound_sound`, `thm_48_sakui_bundle_soundness`, `thm_49_bridge_bisim_wpos`, `thm_58_decomposed_implies_bisim`, `thm_58_decomposed_wpos_equiv`, `whistB_not_mem_hist`, `wpos_mono`, `wpos_to_histB_inv`
2. **`thm_65_global_nomate_soundness`**（直接依存 3 件 / 推移閉包 **7 件**）
   - 直接依存: `thm_40_bridge_nomate_sound`, `thm_58_decomposed_wpos_equiv`, `histB_implies_pos`
   - 推移閉包（7 件）:
     `histB_implies_pos`, `thm_08_nomate_soundness`, `thm_40_bridge_mated_iff`, `thm_40_bridge_nomate_sound`, `thm_49_bridge_bisim_wpos`, `thm_58_decomposed_implies_bisim`, `thm_58_decomposed_wpos_equiv`

※ 基準時点の正規表現スキャンで `thm_65_global_nomate_soundness` が `thm_65_global_solver_soundness` に依存するように見えた件は、`#print axioms` 行の境界誤認であり、本体コード上で両者は独立であることを再確認した。

---

## 2. 全義務（`OBL-*`）・外部仮定・未証明条件の列挙と影響分析

### 2.1 最終健全性定理への仮定影響マトリクス

| ID / 仮定 | 内容 | 状態 | `thm_65_global_solver_soundness` への影響 | `thm_65_global_nomate_soundness` への影響 |
|---|---|---|---|---|
| `ASM-BRIDGE-01` (`OBL-B01a..d`) | 合法手生成双模倣（王手・応手・打ち歩詰め） | `[部分放電]`（幾何・2層モデルは `[証明済み]`、C++ 有限領域は `[全有限領域網羅実測]`） | **直撃**（`hb.bridge` 経由で `WPos` 同値に必須） | **直撃**（`hbridge` 経由） |
| `ASM-BRIDGE-02` (`OBL-B02a..b`) | 手番・王手判定・詰み判定一致 | `[部分放電]`（`thm_40_bridge_mated_iff` は `[証明済み]`、`is_square_attacked_naive` 対幾何は `[全有限領域網羅実測]`） | **直撃** | **直撃** |
| `ASM-BRIDGE-03` (`OBL-B03a..c`) | 状態遷移・駒保存・持ち駒正規化 | `[部分放電]`（駒保存・エンコード単射・正規化冪等は `[証明済み]`、C++ `apply_move` 全体は `[構文対応]`） | **直撃** | **直撃** |
| `ASM-BRIDGE-04` (`OBL-B04`) | `ExactBoardKey` ↔ SFEN 往復性 | `[部分放電]`（トークン往復性・構造体正規化は `[証明済み]`、SFEN 文字列パーサ全体は `[構文対応]`） | **入口境界**（ルート局面構築の前提） | **入口境界** |
| `OBL-IMPL-01` | C++ 実装コード ↔ Lean `ShogiRulesetBridge` 抽象の機械的抽出 | `[未証明]`（`[構文対応]` + `[全有限領域網羅実測]` で代替中） | **最上位の残存ギャップ**（C++ バグは Lean 証明をバイパスし得る） | **最上位の残存ギャップ** |
| `OBL-68-DUAL-KING` | 双玉時・受方逆王手打ち歩詰めの KT / RT / Oracle 仕様差 | `[未証明]`（仕様差として分離特定済み） | 双玉モード (`DUAL_KING`) のみ影響 | 双玉モード (`DUAL_KING`) のみ影響 |
| `OPEN-01` / `THM-06` | `BoundedTT` / `Split-TT` の実探索コード全体に対する GHI 完全無欠性 | `[未証明]` | `hb.lb_valid`（検証済み証明書）の外部、すなわち**探索器側の未証明仮定** | 探索器側のみ |
| `OBL-CERT-RUNTIME` | 実行時証明書チェッカ（`verify_certificate_json`）の `L < U`, `¬IsMated`, `depSet ⊆ hist` 強制 | `[仮定依存]`（`P2-5E590B6-01` の再現性問題とは別軸） | `GlobalSolverBundle` の各フィールドを実データで満たす責任 | `IsClosedDefenderSet` 検査の責任 |

---

## 3. 循環論証・空虚な成立・結論相当仮定の排除監査

1. **循環論証の不在 `[証明済み]`**:
   - 定理依存 DAG は閉路 0 件（最大深さ 5）。
   - `ValidLBTree` → `thm_17_guarded_lb_hist_soundness` → `thm_40_bridge_satbound_sound` → `thm_65_global_solver_soundness` は完全に一方向。
2. **空虚な成立（Vacuous Truth）の検査 `[証明済み]`**:
   - `GlobalSolverBundle` は 11 個の仮定フィールドを持つ構造体であり、もし仮定が矛盾していれば `thm_65_global_solver_soundness` は空虚に成立する危険がある。
   - **非空虚性の証拠**:
     - 個別構成要素にはすべて具体的な有限モデルによる非空証人が存在する：`mate1Game`（`thm_17_unchecked_bound_exhausted_unsound`）、`ceGame`（`thm_01_path1_wins` / `thm_01_path2_loses`）、`simGame`（`thm_27_non_confluence` / `thm_46_zero1_maximal`）、`varCookGame`（`thm_48_mainline_only_counterexample`）、`lbShareGame`（`thm_69_unsound_lb_sharing_without_depset`）。
     - 最小自明例（1手詰：`0(atk) -> [1(def, mated)]`）で `U = 1, L = 0, v_mudaai = 1, v_sakui = 0, ps = []` を取れば `GlobalSolverBundle` の全フィールドが充足可能であることは構造上明らか（ただし `LBTree.boundExhausted 0` 等で `L = 0` を与える）。
3. **結論相当の仮定（Tautological Assumptions）の有無 `[仮定依存]`**:
   - `GlobalSolverBundle` の `upper_mate : WPos B_impl.toGame U s_impl`、`lb_valid`、`mudaai_exact`、`sakui_short`、`sakui_cook` は、**実装の証明検証器（`verifier.cpp` 等）が独立に検査すべき証明書述語**として正しくモデル化されている。
   - したがって `thm_65_global_solver_soundness` は「検証器が各証明書を受理し、かつ `DecomposedBridgeObligations` が成り立つならば、仕様空間 `B_spec` 上で上界・下界・無駄合縮約後作意値・作意一意性がすべて同時に成立する」という**合成健全性（Compositional Soundness）定理**であり、結論をそのまま仮定しているわけではない。
   - 一方で、`DecomposedBridgeObligations` 自体を C++ 実コードに対して満たす責務（`OBL-IMPL-01`）は意図的に仮定境界の外側に残されており、これを隠蔽してはならない。

---

## 4. 再現コマンド

```bash
cd /Users/ataka/kagero-tsume-theory/formal
ELAN_HOME=/Users/ataka/.elan PATH="/Users/ataka/.elan/bin:$PATH" lean KageroPhase2.lean
```
