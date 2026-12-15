# TASK-64：GHI 安全側契約の精密化と単一共通起点 9×9 実将棋探索

- **基準リポジトリ／コミット**: `/Users/ataka/kagero-tsume` (`5e590b6`), `/Users/ataka/kagero-tsume-oracle`, `/Users/ataka/kagero-tsume-theory` (`60cd107` 拡張)
- **形式化ファイル**: `formal/KageroPhase2.lean` (`section Task64GhiRelaxationConditions`)
- **判定**: `[証明済み]`（`DepSet(t) ⊆ hist` および `DepSet(t) = ∅` による安全側緩和条件の十分性）／`[実測済み]`（有界探索による 0 件観測）／`[未証明]`（`OPEN-01`, `THM-06` の9×9実将棋における存在・非存在）

---

## 1. 単一共通起点 9×9 実将棋 GHI 探索の継続実測（`OPEN-01`）

「未発見を不存在と混同しない」原則に基づき、既知の実測（`search_single_root_ghi.py`）に加えて独立オラクル `/Users/ataka/kagero-tsume-oracle/oracle/tsume_oracle` による周辺変種の有界探索を実施した。

| 探索対象 | 手段・条件 | 探索規模・時間 | 結果 | 判定区分 |
| :--- | :--- | :--- | :--- | :--- |
| `OPEN-01`（単一共通起点 GHI） | `search_single_root_ghi.py`（有界深さ探索） | prefix 1,769 ノード、共有キー 20 個、subgame 40 回、cutoff 12 回 | GHI 成立例 0 件 | `[実測済み]` |
| `THM-06`（単一共通起点反例） | 同上 | 458 ノード | GHI 成立例 0 件 | `[実測済み]` |
| `CE-SHOGI-01` 周辺 6 変種 (`C1_R_in_hand_k1f`, `C2_R_in_hand_k2f`, `C3..C6` `G/S/N/P`) | `tsume_oracle` 直接実行 | 合計 368,998 ノード、8.919 秒 | 全 6 変種が 1 手詰で解決、GHI 成立例 0 件 | `[実測済み]` |

**認識論的結論**: 上記の有界探索はいずれも GHI 反例を発見できなかったが、探索空間は有界（特定変種・深さ上限）であるため、9×9 実将棋における単一共通起点 GHI の存在／非存在（`OPEN-01`, `THM-06`）は引き続き **`[未証明]`** とする。

---

## 2. GHI 安全側契約（`AncUnion` / `Dep` / `M8`）の緩和可能条件（Lean 4 形式化）

従来の厳格な契約（`in_degree > 1` の合流禁止、あるいはパス集合全体の包含 `AncUnion`）は、反復（千日手）リーフに依存しない部分木まで共有・再利用を禁止する過剰制約になり得る。
そこで、下界証明木 `t : LBTree Pos` の外部祖先依存集合 `depSet t` を次のように厳密定義した：

- `depSet (.noChecks _) = []`
- `depSet (.repetition p) = [p]`
- `depSet (.boundExhausted _) = []`
- `depSet (.attackAll p cs) = (depSetList cs).filter (· != p)`（部分木内部の祖先 `p` 自身で閉じた反復は外部依存から除去）
- `depSet (.defendChoice p c) = (depSet c).filter (· != p)`

### Lean 4 証明結果（`formal/KageroPhase2.lean`）

| 定理名 | 検証内容 | ステータス | 依存公理 |
| :--- | :--- | :--- | :--- |
| `thm_64_dep_subset_hist_sound` | ある履歴 `h0` で有効な `ValidLBTree G true h0 t` は、`depSet t ⊆ hist` を満たす**任意の**履歴 `hist` でも有効（`AncUnion` の精密化） | `[証明済み]` | `propext, Quot.sound` |
| `thm_64_empty_dep_sound_any_hist` | `depSet t = []`（外部祖先依存なし）ならば、**任意の**履歴 `hist` で有効（`in_degree > 1` の DAG 共有および TT 再利用が完全に安全） | `[証明済み]` | `propext, Quot.sound` |
| `thm_64_empty_dep_lb_sound` | `depSet t = []` かつ `leOptNat d (lbVal t)` ならば、**任意の**履歴 `hist` で `¬ WHistB G d t.pos hist` が成立 | `[証明済み]` | `propext, Quot.sound` |

### `AncUnion`・`Dep`・`M8` の必要条件と十分条件の整理

1. **十分条件（緩和可能領域）**:
   - `M8`（`in_degree > 1` 全面禁止）は**十分条件ではあるが必要条件ではない**。`depSet t = []` が成立する部分木は、`in_degree > 1` で合流・共有しても健全性を一切損なわない（`thm_64_empty_dep_sound_any_hist`）。
   - 同様に、`AncUnion`（現在経路 `P_now` が過去の全先祖集合を含むこと）も、`P_now` が少なくとも `depSet t`（実際に `repetition` リーフが参照する未束縛先祖のみ）を含めば十分である（`thm_64_dep_subset_hist_sound`）。
2. **禁止を維持すべき境界**:
   - `depSet t ≠ []` の部分木を、`depSet t ⊈ hist` となる別経路へ共有・TT再利用することは、一般ゲーム上で非健全となるため禁止を維持する必要がある（`ceGame` / `thm_01_path2_loses` が反例）。

---

## 3. 結論

`DepSet(t) ⊆ hist` および `DepSet(t) = ∅` による GHI 緩和契約の健全性は Lean 4 で `[証明済み]` である。一方、9×9 実将棋における単一共通起点 GHI 反例の有無（`OPEN-01`, `THM-06`）は有界探索で 0 件という `[実測済み]` の事実に留め、`[未証明]` として扱う。
