# TT 再利用契約 最終健全性監査書（TT_REUSE_FINAL_AUDIT — TASK-14）

- **担当**: 独立数学研究担当（GMN-01）
- **対象**: `M1`〜`M8`（`MATE` / `UB`）、`N1`〜`N6`（`NO_MATE`）、`L1`〜`L6`（`LB`）
- **基本原則**: 以下のいずれかの契約述語が `false` または情報欠落により `UNKNOWN` となった場合、**当該 TT エントリを証明根拠として再利用することを全面禁止**し、安全なフォールバック（再探索・再構築・`UNKNOWN` 降格）へ移行する。

---

## 1. 共通原則：並列探索時の有効性と履歴依存情報欠落時の扱い

1. **並列探索（Lazy SMP / 複数スレッド共有 TT）時の有効性**:
   - **純粋位置的エントリ（`POS` / `PURE_BOUNDED`）および `path_dep == false` 確定エントリ**: 探索スレッドや探索経路に依存しない数学的真偽値（`THM-04`, `THM-05`, `THM-08`, `THM-10`）であるため、**ロックフリーまたはアトミック読み書き（tearing 防止・`ExactBoardKey` 一致確認必須）の下でスレッド間共有が健全**である。
   - **履歴依存エントリ（`M6`, `M7`, `N5`, `L5`）**: 他スレッドの探索スタック上の祖先履歴に依存するため、**`ReachSet` / `DepSet` / `start_count_ok` を伴わないスレッド間共有は不健全**（`THM-01`）。共有する場合はメタデータを含めた不変エントリとして公開し、参照側スレッドの現在履歴 $\rho'$ に対して述語を再評価すること。
   - **未確定・進行中エントリ**: 並列探索中に他スレッドが書き換え中のエントリや `bound` 更新途中のエントリは、整合チェック失敗時に即 `DENY` として扱う。
2. **履歴依存情報（`path_dep` / `ReachSet` / `DepSet`）欠落時の扱い**:
   - **`path_dep` フラグ自体が欠落**: 最悪ケース（`path_dep = true`）とみなし、`NO_MATE` / `LB` の格納および再利用を **`DENY`** とする。
   - **`ReachSet` 欠落（`M6`, `M7`）**: 位置証拠抽出（`M5`：後で非巡回 DAG 再構築を行う探索ヒント）としては利用可だが、現経路への直接連結（`M6`, `M7`）は **`UNKNOWN`（再利用不可）** とする。
   - **`DepSet` 欠落（`N5`, `L5`）**: `path_dep == false` が保証されない限り、TT 再利用および DAG 共有（`in-degree > 1`）を **`DENY`**（`L5` は木展開 `in-degree <= 1` のみ許可）とする。

---

## 2. `MATE` / `UB(U)` 契約監査表（`M1`〜`M8`）

| ID | 必要条件（NC）と十分条件（SC） | 根拠定理 | 正常例 / 境界例 / 反例 | 判定失敗時フォールバック | 並列探索有効性 | 履歴情報欠落時 |
|---|---|---|---|---|---|---|
| **`M1`** | **NC/SC**: `kind in {MATE, UB}` $\land$ 非打ち切り $\land$ `context in {POS, PURE_BOUNDED}` | `THM-04`, `THM-09` | 正常: 5手詰格納 / 境界: 玉方番0手 `UB(0)` / 反例: `NODE_LIMIT` で格納 | 格納せず破棄（TT未登録） | **有効**（位置的真値） | `context` 不明なら格納 `DENY` |
| **`M2`** | **NC/SC**: `e.key == p'` $\land$ (`MATE` $\lor$ `U_req >= e.bound`) | `THM-04`, `THM-09` | 正常: `UB(3)`を`U=5`で再利用 / 境界: `U=3`で再利用 / 反例: `UB(5)`を`U=3`で再利用 | 通常探索へフォールバック | **有効**（tearing 防止要） | 影響なし（位置的） |
| **`M3`** | **SC**: `context in {POS, PURE_BOUNDED}` $\land$ `dom(e.key, p')`（`PRE-03b` は $H_{\mathrm{def}}$ 逆不等式必須）$\land$ (`MATE` $\lor$ `U_req >= e.bound`)（NC ではない：別手順でより短く詰む場合あり） | `LEM-02`, `THM-05` | 正常: 歩持`UB(3)`を歩桂持で再利用 / 境界: $p=p'$ / 反例: `PRE-03b` で $H_{\mathrm{atk}}$ のみ比較（`REJ-04`） | 優越再利用を諦め通常探索 | **有効**（`PRE-03a`/`b` 整合要） | `context` 不明なら `DENY` |
| **`M4`** | **SC**: 履歴探索で非打ち切り `MATE`/`UB` 発見 $\implies$ `POS` として格納（NC ではない：履歴で詰まなくても位置的に詰む場合あり） | `THM-02`, `THM-03`(1c) | 正常: 履歴探索3手詰を `UB_POS(3)` 格納 / 境界: 空履歴ルート時 `L_hist == L_pos` / 反例: 打ち切り時格納 | 格納 `DENY` | **有効**（`POS` 昇格は常に真） | 影響なし（`MATE` は常に位置的真） |
| **`M5`** | **SC**: `e.key == p'` $\land$ `is_root_pos_extract` $\land$ (`MATE` $\lor$ `U_req >= e.bound`) | `THM-02`, `THM-03`(1c) | 正常: 位置解再構成のヒント参照 / 境界: 抽出時サイクル除去必須 / 反例: 再抽出せず現経路連結 | 厳密探索で DAG 再構築、不能なら `UNKNOWN` | **有効**（参照のみ、証明は独立検証） | `ReachSet` 欠落でもヒント可（再構築必須） |
| **`M6`** | **SC**: `e.key == p'` $\land$ `Disjoint(Rec_B(rho'), Reach)` $\land$ (`U_req >= e.bound`)（NC ではない：別詰み手順なら再利用不要） | `THM-01`, `THM-03`(1a) | 正常: `CE-SHOGI-01` $\rho_1$ / 境界: `Reach` 空集合 / 反例: $\rho_2$ で $c \in \mathrm{Rec}_B(\rho_2)$ | 現経路で再探索（`Reach` 非交差手順探索） | **条件付有効**（`Reach` 共有時のみ） | `Reach` 欠落時は **`DENY`/`UNKNOWN`** |
| **`M7`** | **SC**: `e.key == p'` $\land$ `Disjoint(Rec_A(rho'), Reach)` $\land$ `start_count_ok` $\land$ (`U_req >= e.bound`) | `THM-03`(1a), `THM-REP-01` | 正常: $\rho_1$（$P_{\mathrm{start}}$ 不在）/ 境界: $P_{\mathrm{start}}$ 1回出現 / 反例: 2回出現または $c \in \mathrm{Rec}_A(\rho_2)$ | 現経路で再探索 | **条件付有効**（`Reach`+`start_count` 共有要） | 欠落時は **`DENY`/`UNKNOWN`** |
| **`M8`** | **SC**: (`is_empty_history_root(rho')` $\lor$ 再検証済) $\land$ `dom(e.key, p')`（途中節点での無条件再利用は反例あり禁止） | `THM-06`, `THM-07`(1) | 正常: 空履歴ルートで優越参照 / 境界: 同一盤面 / 反例: 途中節点で直接流用（`CE-SHOGI-02`） | 途中節点では優越再利用 `DENY`、直接探索 | **空履歴ルートのみ有効** | 履歴情報欠落時は **`DENY`** |

---

## 3. `NO_MATE` 契約監査表（`N1`〜`N6`）

| ID | 必要条件（NC）と十分条件（SC） | 根拠定理 | 正常例 / 境界例 / 反例 | 判定失敗時フォールバック | 並列探索有効性 | 履歴情報欠落時 |
|---|---|---|---|---|---|---|
| **`N1`** | **NC/SC**: `context == POS` $\land$ `dep_ext == empty` $\land$ `e.key == p'` | `THM-08`, `THM-03`(2) | 正常: 閉戦略グラフ再利用 / 境界: `NO_CHECKS` 1頂点 / 反例: `BOUND_EXHAUSTED` 混入（`REJ-07`） | 通常探索 | **有効** | `dep_ext` 不明なら `DENY` |
| **`N2`** | **SC**: `context == POS` $\land$ `dom(p', e.key)`（逆向き $p' \preceq p$）（NC ではない） | `THM-05` 対偶 | 正常: 飛持の不詰みを歩持へ / 境界: $p'=p$ / 反例: 順方向 $p \preceq p'$ で流用 | 通常探索 | **有効** | `context` 不明なら `DENY` |
| **`N3`** | **SC**: `path_dep == false` $\land$ `dep_ext == empty`（外部祖先カットなし） | `THM-03`(2), `THM-08` | 正常: 千日手カットなし不詰格納 / 境界: 内部閉ループのみ / 反例: 外部祖先カット1回でも使用 | 局面キー TT へ格納しない（`DENY`） | **有効**（格納後は `POS` 同等） | `path_dep` 欠落時は `true` 扱い（格納 `DENY`） |
| **`N4`** | **禁止契約**: `path_dep == true` 時の局面キー TT 格納は **常に `DENY`** | `THM-01`, `CNT-01` | 正常: 格納せず破棄 / 境界: 祖先付キー表なら `N5` へ / 反例: 局面キー TT へ汚染格納 | 格納禁止（再探索コストのみ許容） | **格納禁止** | 同上（格納禁止） |
| **`N5`** | **SC**: `e.key == p'` $\land$ `dep_ext != None` $\land$ `Subset(dep_ext, Rec(rho'))` | `THM-03`(4) | 正常: $\mathrm{Dep}=\{c\} \subseteq \mathrm{Rec}(\rho_2)$ / 境界: `dep_ext == empty` / 反例: $c \notin \mathrm{Rec}(\rho_1)$ | 再利用 `DENY`、現経路で再探索 | **条件付有効**（`dep_ext` 比較必須） | `dep_ext` 欠落時は **`DENY`/`UNKNOWN`** |
| **`N6`** | **SC**: `dom(p', e.key)` $\land$ ($\mathrm{Dep}=\emptyset \lor \forall a \in \mathrm{Dep},\exists a' \in \mathrm{Anc}(\rho').\; a \preceq a'$)（`PRE-03b` は $H_{\mathrm{def}}$ 逆不等式要） | `THM-07`(2), `COR-02` | 正常: `PRE-03a` 空履歴ルート劣後カット / 境界: 全祖先一致 / 反例: `PRE-03b` 片側比較（`CNT-04`） | 証明書抽出時は `REPETITION` 変換禁止、厳密再構築または `UNKNOWN` | **条件付有効**（`PRE-03a` かつ空履歴） | 欠落時は `DENY` |

---

## 4. `LB(D)` 契約監査表（`L1`〜`L6`）

| ID | 必要条件（NC）と十分条件（SC） | 根拠定理 | 正常例 / 境界例 / 反例 | 判定失敗時フォールバック | 並列探索有効性 | 履歴情報欠落時 |
|---|---|---|---|---|---|---|
| **`L1`** | **NC/SC**: `context == PURE_BOUNDED` $\land$ 非打ち切り $\land$ `e.key == p'` $\land$ `D_req <= e.bound` | `THM-04`, `THM-10` | 正常: `LB(5)`を`D=3`で再利用 / 境界: `D=5` / 反例: `D=5 > e.bound=3` | 通常探索 | **有効** | `context` 不明なら `DENY` |
| **`L2`** | **SC**: `context == PURE_BOUNDED` $\land$ `dom(p', e.key)`（$p' \preceq p$）$\land$ `D_req <= e.bound` | `THM-05`, `THM-10` | 正常: 角持`LB(3)`を無持へ / 境界: $p'=p$ / 反例: 順方向流用 | 通常探索 | **有効** | `context` 不明なら `DENY` |
| **`L3`** | **SC**: `path_dep == false`（`REPETITION` 葉なし）$\land$ `e.key == p'` $\land$ `D_req <= e.bound` | `THM-03`(3), `THM-10` | 正常: 千日手葉なし `LB(3)` 再利用 / 境界: `NO_CHECKS` ($\mathrm{lb}=+\infty$) / 反例: `REPETITION` 葉1個混入 | 通常探索 | **有効** | `path_dep` 欠落時は **`DENY`** |
| **`L4`** | **禁止契約**: `REPETITION` 葉あり（`path_dep == true`）の局面キー TT 格納は **常に `DENY`** | `THM-01`, `THM-11` | 正常: 格納せず破棄 / 境界: `DepSet` 共有制御下なら `L5` / 反例: 局面キー TT 汚染格納 | 格納禁止（厳密再探索） | **格納禁止** | 同上（格納禁止） |
| **`L5`** | **SC**: `in_degree(v) <= 1` **または** `forall rho_i: Subset(Dep(v), Rec(rho_i))` | `THM-03`(4), `THM-11` | 正常: 木展開（`in-degree <= 1`） / 境界: 全合流経路が $c$ を共有 / 反例: 片経路欠落共有（`REJ-15`） | 共有禁止（ノード複製・木展開） | **有効**（ノード複製時は独立） | `Dep` 欠落時は **`in_degree <= 1` のみ許可** |
| **`L6`** | **NC/SC**: `is_empty_history(rho_0)` $\land$ `turn(p_0)==ATK` $\land$ `UB(n)` $\land$ `LB(n-2)`（$n=1$ 時は `UB(1)` のみ） | `THM-02`, `THM-12` | 正常: 空履歴3手 `UB(3)+LB(1)` / 境界: 1手 `UB(1)` / 反例: 非空履歴で位置 $L_{\mathrm{pos}}^*$ 主張（`REJ-06`） | `conditional_on_initial_history` のみ出力（位置的最短性主張を禁止） | **有効**（独立検証器が両方 `VALID` 確認後） | 初期履歴情報欠落時は **`DENY`** |
