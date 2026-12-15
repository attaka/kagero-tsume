# 機械判定可能契約・DAG検証アルゴリズム確定報告書（MACHINE_CHECKABLE_CONTRACTS）
## TASK-08（DAG検証アルゴリズム確定）および TASK-09（TT契約の機械判定可能化）

- **作成**: 独立数学研究担当（GMN-01）
- **対象**: Kagero Phase 2 独立検証器（`ProofVerifier`）および探索器 TT（`DfPnSolver` / `BoundedSolver`）

---

## 第 I 部：DAG 検証アルゴリズムの確定（TASK-08）

### 1. 5述語の論理関係と必要性・十分性の厳密整理

`Mate` / `ValueUpperBound` の非巡回証明グラフ $G = (V, E, v_0, \lambda, \mu)$ と初期祖先集合 $A_0 = \mathrm{Rec}(\pi_0)$ に対し、5つの性質の厳密な含意関係は次の通りである（`LEM-DAG-01`, `THM-DAG-01`〜`04`）：

$$\text{PosInjective} \land \text{NodeAcyclic} \;\Longrightarrow\; \text{PosRanked} \;\Longrightarrow\; \text{InternalPathSimple} \;\Longrightarrow\; \text{NodeAcyclic}$$

- **逆向きはすべて不成立**:
  - `NodeAcyclic` $\not\Longrightarrow$ `InternalPathSimple`（反例: `CE-DAG-01` / `THM-DAG-01`）
  - `InternalPathSimple` $\not\Longrightarrow$ `PosRanked`（異なる分岐に局面を複製しつつ逆順で現れる場合、経路内重複はないが単一の局面ランク $\rho(\lambda(v))$ は存在しない）
  - `PosRanked` $\not\Longrightarrow$ `PosInjective`（ランクが一致する異なるノード ID $v_1 \neq v_2$ に同一局面 $\lambda(v_1)=\lambda(v_2)$ を置ける）

| 履歴条件・正規化 | 必要条件（NC） | 十分条件（SC） | 備考 |
|---|---|---|---|
| **一般 DAG（`ContractB`）** | `ExtDisjoint_B` $\land$ `InternalPathSimple` | `ExtDisjoint_B` $\land$ `InternalPathSimple` | `InternalPathSimple` が厳密 `AncUnion` を要求 |
| **一般 DAG（`ContractA`）** | `ExtDisjoint_A` $\land$ `InternalPathSimple_A` | `ExtDisjoint_A` $\land$ `InternalPathSimple_A` | $P_{\mathrm{start}}$ は 1 回目出現まで許容、2 回目出現で記録開始 |
| **単射正規化 DAG（`ContractB`）** | `ExtDisjoint_B` $\land$ `NodeAcyclic` $\land$ `PosInjective` | 同左（**必要十分**） | $O(\|V\| + \|E\| + \|A_0\|)$ 線形時間 |
| **ランク付 DAG（`ContractB`）** | `ExtDisjoint_B` $\land$ `PosRanked`（+ ランク一致） | `ExtDisjoint_B` $\land$ `PosRanked` | $O(\|V\| + \|E\| + \|A_0\|)$ 線形時間（単射性不要） |

### 2. 厳密 `AncUnion` の最悪時間・空間計算量と代替アルゴリズム比較

DAG の頂点数 $|V|$、辺数 $|E|$、ユニーク局面数 $M = |\lambda(V)| \le |V|$、初期祖先数 $|A_0|$、最大カット幅（トポロジカル走査中の最大同時生存ノード数）$W_{\mathrm{cut}} \le |V|$ とする。

| アルゴリズム | 適用条件 | 最悪時間計算量 | 最悪空間計算量 | 健全性 |
|---|---|---|---|---|
| **A1. 素朴 `AncUnion`（HashSet コピー）** | 一般 DAG | $O(\|E\| \cdot M)$ | $O(\|V\| \cdot M)$ | 健全・完全 |
| **A2. 稠密 ID Bitset + 参照カウント解放 (`ALG-DAG-01`)** | 一般 DAG | $O(\|V\| + \|E\| \cdot \lceil M / 64 \rceil)$ | $O(W_{\mathrm{cut}} \cdot \lceil M / 64 \rceil)$ | 健全・完全 |
| **A3. 単一親 Move + 参照カウント Bitset** | 木/疎合流 DAG | 木区間 $O(1)$、合流 $O(\lceil M / 64 \rceil)$ | $O(W_{\mathrm{cut}} \cdot \lceil M / 64 \rceil)$ | 健全・完全 |
| **A4. `PosInjective` 線形検証** | 1局面1ノード DAG | **$O(\|V\| + \|E\| + \|A_0\|)$** | **$O(\|V\| + \|A_0\|)$** | `PosInjective` 制約下で必要十分 |
| **A5. `PosRanked` 線形検証** | ランク付 DAG | **$O(\|V\| + \|E\| + \|A_0\|)$** | **$O(M + \|A_0\|)$** | `PosRanked` 付与時に健全 |
| **× `ExtDisjoint` + `NodeAcyclic` のみ** | — | $O(\|V\| + \|E\| + \|A_0\|)$ | $O(\|V\| + \|A_0\|)$ | **不健全（`THM-DAG-01` 反例あり・禁止）** |

- **導出根拠**: A1 で幅 $1$ の鎖の途中に $M/2$ 個の局面が合流するダイヤモンド列を構成すると各辺でサイズ $O(M)$ の集合和が生じるため $\Theta(|E| \cdot M)$。A2 では 64-bit ワード単位 OR 演算により定数倍 $1/64$ に圧縮され、出次数消費完了時に即時解放するため生存集合は $W_{\mathrm{cut}}$ 個に抑えられる。

### 3. 予算超過・メモリ枯渇と数学的反証の分離契約（`CNT-VERIFY-01`）

```text
VerifyResult ∈ { VALID, INVALID(reason), UNKNOWN(limit_kind) }
```
- **必須契約 `CNT-VERIFY-01`**:
  1. `VERIFY_MEMORY_LIMIT`（例: `AncUnion` ビットセット確保失敗、または設定上限超過）、`VERIFY_NODE_LIMIT`、`VERIFY_TIME_LIMIT` が発生した場合、検証器は **必ず `UNKNOWN(...)` を返さなければならず、決して `INVALID` を返してはならない**。
  2. 同様に、ソルバ側も `UNKNOWN` 判定を「不詰み」や「詰み否定」の数学的反証として記録・キャッシュ・昇格してはならない。
  3. **`INVALID` を返してよいのは、有限の決定論的検査により局所的・構造的違反（不正局面、違法手、状態不一致、循環、`HISTORY_REVISIT`、上界/下界未達、`Dep` 違反、到達不能ノード）が具体的に検出された場合のみ**である。

---

## 第 II 部：TT 契約の機械判定可能化（TASK-09）

### 4. 機械判定可能な TT エントリ構造と述語定義

TT エントリ $e$ は以下の機械可読メタデータを保持する：
- `e.key: ExactBoardKey`（盤面・$H_{\mathrm{atk}}$・$H_{\mathrm{def}}$・手番の完全一致キー）
- `e.kind: {MATE, NO_MATE, UB, LB}`
- `e.bound: Option<uint>`（`UB` 時の $U$、`LB` 時の $D$）
- `e.context: {POS, HIST_A, HIST_B, PURE_BOUNDED}`
- `e.path_dep: bool`（外部祖先千日手/劣後カットに依存したか）
- `e.reach_set: Option<Set<ExactBoardKey>>`（`MATE`/`UB` 部分証明の到達局面集合 $\mathrm{Reach}(\Pi_p)$）
- `e.dep_ext: Option<Set<ExactBoardKey>>`（外部依存祖先集合 $\mathrm{Dep}_{\mathrm{ext}}(\Pi_p)$）
- `e.start_count_ok: bool`（`ContractA` 時、$\Pi_p$ 内で $P_{\mathrm{start}}$ が高々 1 回出現か）

参照クエリ状態を $q = (p', \rho', U_{\mathrm{req}}, D_{\mathrm{req}}, \text{contract}, \text{is\_root\_pos\_extract})$ とし、**許可判定関数 $\mathrm{CanStore}(e) \to \{\mathrm{ALLOW}, \mathrm{DENY}\}$** および **$\mathrm{CanReuse}(e, q) \to \{\mathrm{ALLOW}, \mathrm{DENY}, \mathrm{UNKNOWN}\}$** を定義する（条件不足・情報欠落時は必ず `DENY` または `UNKNOWN` を返し、決して暗黙許可しない）。

#### 4.1 `MATE` / `UB(U)` 契約（`M1`〜`M8`）

| ID | 機械判定述語（`true` で許可、不足時は `DENY` / `UNKNOWN`） | 正常例 | 境界例 | 反例 / 拒絶条件 |
|---|---|---|---|---|
| `M1` | **Store(Pos/PureBounded)**: `e.kind in {MATE, UB}` $\land$ `not aborted_by_budget` $\land$ (`e.context == POS` $\lor$ `e.context == PURE_BOUNDED`) | 完全探索で 5 手詰み確定 $\to$ `UB(5)` 格納 | 0 手詰み（玉方番 `MATED`）$\to$ `UB(0)` 格納可 | `NODE_LIMIT` で未完了なのに `UB` 格納 $\to$ `DENY` |
| `M2` | **Reuse(Pos/PureBounded, Exact)**: `e.key == p'` $\land$ (`e.kind == MATE` $\lor$ `U_req >= e.bound`) | `UB(3)` を残余 $U_{\mathrm{req}}=5$ で再利用 | `UB(3)` を $U_{\mathrm{req}}=3$ で再利用（等号許可） | `UB(5)` を $U_{\mathrm{req}}=3$ で再利用 $\to$ `DENY` |
| `M3` | **Reuse(Pos/PureBounded, Dom)**: `e.context in {POS, PURE_BOUNDED}` $\land$ `dom(e.key, p')`（※`PRE-03b` は $H_{\mathrm{def}}$ 逆不等式必須）$\land$ (`e.kind == MATE` $\lor$ `U_req >= e.bound`) | $p$（持駒歩）の `UB(3)` を $p'$（歩桂）で再利用 | $p = p'$（自明優越） | `PRE-03b` で $H_{\mathrm{atk}}$ のみ比較し $H_{\mathrm{def}}$ 増加を見落とし $\to$ `DENY`（`REJ-04` 型） |
| `M4` | **Store(Hist $\to$ POS)**: `e.kind in {MATE, UB}` $\land$ `not aborted_by_budget` $\implies$ `StoreAsPos(e.key, e.kind, e.bound)` | 履歴付探索で見つけた 3 手詰みを `UB_POS(3)` で格納 | ルート空履歴時は `THM-02` で `L_hist == L_pos` | 打ち切り時の仮値格納 $\to$ `DENY` |
| `M5` | **Reuse(Hist, 位置証拠抽出のみ)**: `e.key == p'` $\land$ `q.is_root_pos_extract == true` $\land$ (`e.kind == MATE` $\lor$ `U_req >= e.bound`) | ルート位置解再構成のため参考に参照（後で非巡回DAG再抽出） | 再抽出時にサイクル除去が必要 | 再抽出せずそのまま現経路へ連結 $\to$ `DENY`（`THM-01`） |
| `M6` | **Reuse(Hist `ContractB`, 現経路連結)**: `e.key == p'` $\land$ `e.reach_set != None` $\land$ `Disjoint(Rec_B(rho'), e.reach_set)` $\land$ (`U_req >= e.bound`) | $\rho_1$（`CE-SHOGI-01`）で $c \notin \mathrm{Rec}_B(\rho_1)$ ゆえ再利用可 | `reach_set` 欠落時は判定不能のため `UNKNOWN`（再利用不可） | $\rho_2$ で $c \in \mathrm{Rec}_B(\rho_2) \cap \mathrm{Reach}(\Pi_p)$ $\to$ `DENY`（`CE-SHOGI-01`） |
| `M7` | **Reuse(Hist `ContractA`, 現経路連結)**: `e.key == p'` $\land$ `e.reach_set != None` $\land$ `Disjoint(Rec_A(rho'), e.reach_set)` $\land$ `e.start_count_ok` $\land$ (`U_req >= e.bound`) | $\rho_1$（$P_{\mathrm{start}}$ 不在）で再利用可 | $P_{\mathrm{start}}$ が $\Pi_p$ 内で 1 回だけ出現 | $P_{\mathrm{start}}$ が 2 回出現（`start_count_ok == false`）または $c \in \mathrm{Rec}_A(\rho_2)$ $\to$ `DENY` |
| `M8` | **Reuse(Hist 厳密千日手, Dom)**: `(is_empty_history_root(rho') or is_post_reverified)` $\land$ `dom(e.key, p')` | 空初期履歴ルート $p'$ で $p \preceq p'$ の詰みを参照 | 途中節点 $(p', \rho')$ での直接再利用は **無条件 `DENY`** | 途中節点で $p \preceq p'$ を直接流用し $c' \in \mathrm{Anc}(\rho')$ を踏む $\to$ `DENY`（`THM-06`） |

#### 4.2 `NO_MATE` 契約（`N1`〜`N6`）

| ID | 機械判定述語 | 正常例 | 境界例 | 反例 / 拒絶条件 |
|---|---|---|---|---|
| `N1` | **Store/Reuse(Pos StrategyGraph)**: `e.context == POS` $\land$ `e.dep_ext == empty` $\land$ `e.key == p'` | `DEF-07` 閉戦略グラフを任意経路で再利用 | `NO_CHECKS` 1頂点グラフの再利用 | グラフ内に `BOUND_EXHAUSTED` 混入 $\to$ `DENY`（`REJ-07`） |
| `N2` | **Reuse(Pos, Dom 逆向き)**: `e.context == POS` $\land$ `dom(p', e.key)`（$p' \preceq p$） | $p$（持駒飛）の不詰みを $p'$（持駒なし）で再利用 | $p' = p$ | 順方向 $p \preceq p'$ で不詰みを再利用（`p'` は詰む可能性） $\to$ `DENY` |
| `N3` | **Store(Hist, `path_dep=false`)**: `e.path_dep == false` $\land$ (`e.dep_ext == None or e.dep_ext == empty`) | 千日手カットなしの不詰みを `NO_MATE_POS` 格納 | 内部自己閉ループのみで閉じた場合も $\mathrm{Dep}_{\mathrm{ext}}=\emptyset$ なら格納可 | 外部祖先カットを 1 回でも使えば `DENY` |
| `N4` | **Store(Hist, `path_dep=true`)**: **常に `DENY`**（局面キーのみの TT への格納禁止） | （格納しない） | 祖先集合付キー専用テーブルなら `N5` へ | `path_dep == true` を局面キー TT に格納 $\to$ `THM-01` 汚染（`DENY`） |
| `N5` | **Reuse(Hist, 祖先付キー)**: `e.key == p'` $\land$ `e.dep_ext != None` $\land$ `Subset(e.dep_ext, Rec(rho'))` | $\mathrm{Dep}_{\mathrm{ext}}=\{c\}$ を $c \in \mathrm{Rec}(\rho_2)$ で再利用 | `e.dep_ext == None` なら判定不能 `UNKNOWN` | $c \notin \mathrm{Rec}(\rho_1)$ なのに再利用 $\to$ `DENY`（`CE-SHOGI-01`） |
| `N6` | **Reuse(DomLoop `PRE-06c`)**: `dom(p', e.key)` $\land$ (`e.dep_ext == empty` $\lor$ `forall a in e.dep_ext: exists a' in Anc(rho'): dom(a, a')`) | `PRE-03a` 空履歴ルートでの劣後ループ不詰み | `PRE-03b` では全比較で $H_{\mathrm{def}}$ 逆不等式必須 | `PRE-03b` で $H_{\mathrm{atk}}$ のみ比較 $\to$ `DENY`（`CNT-04`） |

#### 4.3 `LB(D)` 契約（`L1`〜`L6`）

| ID | 機械判定述語 | 正常例 | 境界例 | 反例 / 拒絶条件 |
|---|---|---|---|---|
| `L1` | **Store/Reuse(PureBounded)**: `e.context == PURE_BOUNDED` $\land$ `not aborted_by_budget` $\land$ `e.key == p'` $\land$ `D_req <= e.bound` | 深さ 5 完全不詰みを $D_{\mathrm{req}}=3$ で再利用 | $D_{\mathrm{req}} == e.\mathrm{bound}$ | $D_{\mathrm{req}} = 5 > e.\mathrm{bound} = 3$ $\to$ `DENY` |
| `L2` | **Reuse(PureBounded, Dom 逆向き)**: `e.context == PURE_BOUNDED` $\land$ `dom(p', e.key)` $\land$ `D_req <= e.bound` | $p$（持駒角）の `LB(3)` を $p'$（持駒なし）で再利用 | $p' = p$ | 順方向 $p \preceq p'$ で `LB` 流用 $\to$ `DENY` |
| `L3` | **Reuse(Hist, `REPETITION`なし)**: `e.path_dep == false` $\land$ `e.key == p'` $\land$ `D_req <= e.bound` | 千日手葉なしの `LB(3)` を別経路で再利用 | `NO_CHECKS` により $\mathrm{lb}=+\infty$ となった節点 | `REPETITION` 葉を 1 つでも含むなら `DENY` |
| `L4` | **Store(Hist, `REPETITION`あり)**: **局面キーのみの TT への格納は常に `DENY`** | （格納しない） | `DepSet` 付エントリなら `L5` の共有規則に従う | `path_dep == true` の `LB` を局面キー TT へ格納 $\to$ `DENY` |
| `L5` | **ProofDag 共有(`Dep(v)!=empty`)**: `in_degree(v) <= 1` **または** `forall incoming rho_i: Subset(e.dep_ext, Rec(rho_i))` | 木展開（`in_degree <= 1`）または全流入経路が共通祖先 $c$ を含む場合 | `e.dep_ext == None` の場合は `in_degree <= 1` のみ許可 | 合流経路片方が $c$ を欠くのに共有（`REJ-15`）$\to$ `DENY` |
| `L6` | **位置 $L_{\mathrm{pos}}^*$ 最短性昇格**: `is_empty_history(rho_0)` $\land$ `turn(p_0) == ATK` $\land$ `UB(n)` $\land$ `LB(n-2)` | 空履歴で 3 手詰み `UB(3)` + `LB(1)` $\to L_{\mathrm{pos}}^* = 3$ | $n=1$ 時は `UB(1)` のみで $L_{\mathrm{pos}}^* = 1$ | 非空 `initial_history_moves` で位置的 $L_{\mathrm{pos}}^*$ を主張（`REJ-06`）$\to$ `DENY` |

### 5. `bool path_dep` 方式 vs 拡張依存情報方式の比較

| 比較項目 | `bool path_dep`（1 bit 近似） | 拡張依存情報（`DepSet` / `ReachSet`） |
|---|---|---|
| **メモリ・計算オーバーヘッド** | **最小**（1 bit / ノード、伝播は OR 演算 $O(1)$） | 中〜大（集合表現：`Bitset` で $\lceil M/64 \rceil$ ワード） |
| **健全性（Soundness）** | 外部依存ありを全て `path_dep=true` として格納・共有禁止する限り **健全** | 集合包含/非交差を厳密検査するため **健全** |
| **TT ヒット率 / DAG 共有率** | **低い（保守的）**: 共通祖先を共有する健全な再利用や `MATE` の非交差連結を拒否 | **高い**: `M6`/`M7` の経路連結、`N5`/`L5` の共通祖先共有を精密許可 |
| **推奨設計（役割分担）** | ソルバ探索中 TT の軽量フラグ（`path_dep == true` は局面キー TT 格納禁止）として採用 | 独立検証器（`ProofVerifier`）および証明 DAG 圧縮では `Dep(v)` / `AncUnion` を精密計算 |
