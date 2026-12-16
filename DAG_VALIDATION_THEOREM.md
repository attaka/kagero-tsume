# DAG線形検証定理とGAP-04再監査報告書（DAG_VALIDATION_THEOREM）
## 初期祖先集合検査・DAG内部再訪検査・Injective正規化および計算量最適化（TASK-02）

- **作成**: 独立数学研究担当（GMN-01）
- **提出先**: 主任エージェント（GMN-00）
- **目的**: `PHASE2_THEORY_REPORT.md` v2 `GAP-04` における「$\lambda(v) \notin A_0$ のみによる $O(|V|)$ 検証簡約」の健全性を再監査し、厳密な成立条件と反例、および非単射 DAG に対する計算量改善策を定理化する。

---

## 1. 監査結論（先に要旨）

v2 `GAP-04` で提案した「固定集合 $A_0 = \mathrm{Anc}(\pi_0)$ に対して全頂点 $v \in V$ の $\lambda(v) \notin A_0$ を検査する」簡約は、**ノードIDの非循環性（`NodeAcyclic`）だけでは DAG 内部の局面再訪を排除できない**。
異なるノード ID $v_1 \neq v_2 \in V$ が同一の完全局面 $\lambda(v_1) = \lambda(v_2) = q \notin A_0$ を表す場合、ノード ID 上では非循環でも、経路上の局面は再訪される。

したがって：
- $O(|V| + |E|)$ の線形時間検証が健全かつ完全に成立するための明示的十分条件（`ContractB` 下では必要十分条件）は、**「完全局面キーの一意性（単射性 $\lambda : V \hookrightarrow \mathcal{P}$）」を追加すること** である（`THM-DAG-02`）。
- 単射性を課さない一般の DAG を受理する場合、`AncUnion` による厳密検査を維持しつつ、稠密局面 ID への写像と **Bitset / Roaring Bitmap / トポロジカル順次破棄** を用いることで実用的な計算量・メモリ削減を行うべきである。

---

## 2. 6 つの検証概念の厳密な分離（`DEF-DAG-01`）

`Mate` / `ValueUpperBound` の検証対象 DAG $G = (V, E, v_0, \lambda, \mu)$ と初期履歴 $\pi_0 = (P_{\mathrm{start}}, P_1, \dots, P_r = P_0)$ に対し、以下の 6 概念を厳密に区別する：

| 概念 | 形式的定義 | 検査計算量 |
|---|---|---|
| **1. 外部祖先との交差検査 (`ExtDisjoint`)** | $\forall v \in V,\; \lambda(v) \notin A_0$（ただし $A_0 = \mathrm{Rec}(\pi_0)$） | $O(\|V\| + \|A_0\|)$ |
| **2. DAG 内部の局面再訪検査 (`InternalPathSimple`)** | すべての根–葉経路 $v_0 \to v_1 \to \dots \to v_m$ において $\forall 0 \le i < j \le m,\; \lambda(v_i) \neq \lambda(v_j)$ | 一般には $O(\|V\| \cdot M)$（`AncUnion`） |
| **3. ノード ID による非循環性検査 (`NodeAcyclic`)** | $G$ の頂点集合 $V$ 上に有向閉路が存在しない | $O(\|V\| + \|E\|)$ |
| **4. 完全局面キーの一意性 (`PosInjective`)** | $\lambda : V \to \mathcal{P}$ が単射（$\forall u \neq v \in V,\; \lambda(u) \neq \lambda(v)$） | $O(\|V\|)$ |
| **5. 完全局面上のランク関数 (`PosRanked`)** | $\exists \rho : \lambda(V) \to \mathbb{N}$ s.t. $\forall (u,v) \in E,\; \rho(\lambda(u)) < \rho(\lambda(v))$ | ランク値が与えられるなら $O(\|E\|)$ |
| **6. `ContractA` / `ContractB` の記録対象差異** | `ContractB`: $A_0 = \{P_{\mathrm{start}}, P_1, \dots, P_{r-1}\}$<br>`ContractA`: $A_0 = \{P_1, \dots, P_{r-1}\}$（$P_{\mathrm{start}}$ を ply 0 から除外） | $A_0$ 構築時に 1 要素差 |

---

## 3. 反例：`ExtDisjoint` + `NodeAcyclic` が `InternalPathSimple` を代替できないケース

- **`THM-DAG-01`（非単射非循環 DAG における $A_0$ 単独検査の不健全性：反例定理） `[PROVEN]`**
  - **適用前提**: `PosInjective` を仮定しない一般のノード ID 非循環 DAG。
  - **主張**: `ExtDisjoint` $\land$ `NodeAcyclic` は、全根葉経路での履歴非再訪（`HISTORY_REVISIT` 不在）を保証 **しない**。
  - **反例構成**:
    初期履歴が空（$A_0 = \emptyset$）とし、以下の 5 頂点 DAG を考える：
    - $v_0$ (`ATTACK_CHOICE`, $\lambda(v_0) = p_0$) $\to v_1$ (`DEFEND_ALL`, $\lambda(v_1) = q$)
    - $v_1 \to v_2$ (`ATTACK_CHOICE`, $\lambda(v_2) = q'$) $\to v_3$ (`DEFEND_ALL`, $\lambda(v_3) = q$) $\to v_4$ (`MATED`, $\lambda(v_4) = t$)
    - ここで $v_1 \neq v_3$ は **異なるノード ID** だが $\lambda(v_1) = \lambda(v_3) = q$（同一の `ExactBoardKey`、例: 王手往復で元に戻った後の詰み）。
    - **検査結果**:
      - `NodeAcyclic`: $v_0 \to v_1 \to v_2 \to v_3 \to v_4$ はノード ID 上で完全な非循環（`VALID` 扱い）。
      - `ExtDisjoint`: $A_0 = \emptyset$ ゆえ $\lambda(v) \notin A_0$ は自明に成立（`VALID` 扱い）。
      - **真実**: 経路 $v_0 \to v_1 \to v_2 \to v_3 \to v_4$ 上で局面 $q$ が 2 回出現しており、`ContractA` / `ContractB` いずれでも **`HISTORY_REVISIT`（`INVALID`）** である！
  - **教訓**: `GAP-04` における $O(|V|)$ 簡約は、**ノード ID 非循環性だけでは不健全**であり、`PosInjective`（または `PosRanked`）が必須である。 $\blacksquare$

---

## 4. 線形時間検証定理（`THM-DAG-02`, `THM-DAG-03`）

- **`LEM-DAG-01`（単射性・ランク性と経路上局面非重複の同値関係） `[PROVEN]`**
  1. `PosInjective` $\land$ `NodeAcyclic` $\implies$ `PosRanked`（トポロジカル順序を $\lambda(v)$ に割り当てればよい）。
  2. `PosRanked` $\implies$ `InternalPathSimple`（任意の経路に沿ってランク $\rho(\lambda(v_i))$ が厳密増加するため同一局面は二度と現れない）。
  3. 逆に `InternalPathSimple` であっても `PosInjective` は成立するとは限らない（異なる分岐に同じ局面を複製した木は `InternalPathSimple` だが非単射）。

- **`THM-DAG-02`（`ContractB` における線形時間検証の十分条件） `[PROVEN]`**
  - **適用前提**: `ContractB`、`Mate` / `ValueUpperBound` の非巡回 DAG $G$。
  - **主張**:
    $$\text{ExtDisjoint}_B(G) \;\land\; \text{NodeAcyclic}(G) \;\land\; \text{PosInjective}(G)$$
    が成立するならば、$G$ 内のすべての根葉経路に履歴再訪は一切存在せず、検証は **$O(|V| + |E| + |A_0|)$ 時間・$O(|V| + |A_0|)$ 空間** で完結する。
    さらに、**「各 `ExactBoardKey` につき最大 1 ノードに正規化された DAG」という形式制約の下では、これは必要十分条件**である。
  - **証明**: `LEM-DAG-01` より `NodeAcyclic` $\land$ `PosInjective` $\implies$ `InternalPathSimple`（DAG 内部の経路に同一局面の重複なし）。また `ExtDisjoint_B` より全頂点が $A_0 = \mathrm{Rec}_B(\pi_0)$ と交わらない。ゆえに任意の根葉経路に外部・内部いずれの再訪も生じない。計算量は `ExactBoardKey` のハッシュ集合 1 本で全頂点の一意性と $A_0$ 非交差を各辺・各頂点 $O(1)$ で検査できるため $O(|V| + |E| + |A_0|)$。 $\blacksquare$

- **`THM-DAG-03`（`ContractA` における $P_{\mathrm{start}}$ の特殊扱いと線形検証） `[PROVEN]`**
  - **適用前提**: `ContractA`、非空または空初期履歴 $\pi_0 = (P_{\mathrm{start}}, P_1, \dots, P_r = P_0)$。
  - **主張**:
    1. `ContractA` では $A_0 = \{P_1, \dots, P_{r-1}\}$ であり、$P_{\mathrm{start}}$ が $P_1, \dots, P_{r-1}$ に含まれない限り、$P_{\mathrm{start}}$ は $A_0$ から除外される。
    2. もし `PosInjective(G)` が成立すれば、$P_{\mathrm{start}}$ は $V$ 全体の中で **高々 1 回** しか出現できないため、`ExtDisjoint_A(G)` $\land$ `NodeAcyclic(G)` $\land$ `PosInjective(G)` によって $O(|V| + |E| + |A_0|)$ で健全に検証できる（もし $P_{\mathrm{start}} = P_0$ がルートなら、ルート自身への再訪がないことが `PosInjective` で保証される；もし途中の 1 ノード $v^*$ で $P_{\mathrm{start}}$ を初めて踏んでも、それが 2 回目出現で許容され、3 回目出現は `PosInjective` によりあり得ない）。
    3. 逆に `PosInjective` を課さない場合、$P_{\mathrm{start}}$ を 1 回通過した後の子孫で再び $P_{\mathrm{start}}$ を踏む（3 回目出現）のを防ぐため、$P_{\mathrm{start}}$ に到達した辺以降は $P_{\mathrm{start}}$ を記録集合に追加する厳密 `AncUnion` 追跡が必要となる。 $\blacksquare$

- **`THM-DAG-04`（完全局面ランク証明書による非単射DAGの線形検証） `[PROVEN]`**
  もし `PosInjective` を強制せず異なるノード ID での局面複製を許す場合でも、各局面（または各頂点）に **完全局面上のランク** $\rho(\lambda(v))$（例：その局面から最長残余距離や探索時確定順位）が付与されていれば、全辺 $(u,v) \in E$ で $\rho(\lambda(u)) < \rho(\lambda(v))$ かつ「同一 `ExactBoardKey` の $\rho$ が一致する」ことをハッシュ表で検査するだけで、`PosRanked` が $O(|V| + |E|)$ で検証でき、`ExtDisjoint` と合わせて線形時間検証が成立する（ただし `ContractA` の $P_{\mathrm{start}}$ 許容 1 回のみ例外処理が必要）。

---

## 5. 一般非単射 DAG における `AncUnion` の厳密計算量改善

もし将来「異なるノード ID が同一 `ExactBoardKey` を共有する（例: 分岐ごとの履歴差異を避けるための部分複製）」を許す場合、`AncUnion` の厳密検証（$\forall u \in V,\; \lambda(u) \notin \mathrm{AncUnion}(u)$）が必要となる。単純なハッシュ集合コピーは $O(|V|^2)$ となるが、以下の実装最適化が数学的等価性を保ったまま有効である：

1. **稠密局面 ID（Dense Position Index `0..M-1`）＋ 固定長 Bitset**:
   ユニークな `ExactBoardKey` に `0..M-1`（$M = |\lambda(V)| \le |V|$）を割り当て、`AncUnion[u]` を $\lceil M/64 \rceil$ ワードのビット配列で表現する。辺の合流は 64bit OR 演算で行えるため、定数倍が約 1/64〜1/256 に圧縮される。
2. **トポロジカル走査中の参照カウント解放（Reference-Counted Liveness）**:
   DAG のトポロジカル順処理において、あるノード $u$ の全出力辺を処理し終えた時点で `AncUnion[u]` のメモリを即座に解放できる。これによりピーク空間計算量は $O(|V| \cdot M / 64)$ ではなく **カット幅（最大同時生存ノード数 $W_{\mathrm{cut}}$）$\times M/64$** に削減される。
3. **1 親ノードのポインタ共有（Move / Copy-on-Write）**:
   木状部分（`in-degree(v) == 1`）では親のビットセットまたは永続セットをコピーせずインプレース更新（または差分ビット追加）することで、分岐が少ない区間の空間・時間を $O(1)$ に近づけられる。
4. **それでも残る推奨**:
   `Mate` / `ValueUpperBound` の証明では、`THM-REP-02` より空初期履歴での最適戦略は常に単射DAG（1局面1ノード）として表現可能であるため、**原則として `PosInjective`（重複局面ノード禁止または正規化）を推奨し、$O(|V| + |E|)$ 検証を標準とする**のが最も堅牢である。

---

## 6. 主任仕様への反映提案
1. `PHASE2_THEORY_REPORT.md` v2 の `GAP-04` 記述を本報告書の `THM-DAG-01`〜`THM-DAG-03` に基づいて修正する（$A_0$ 非交差のみでは不十分であり、`PosInjective` が必須条件であることを明記）。
2. `PROOF_MODEL.md` §5.2 に対し、(a) もし重複局面ノードを許容するなら現行の `AncUnion` / `Reach`（＋ビットセット・参照カウント解放最適化）を維持し、(b) `PosInjective` をフォーマット規約として採用するなら $O(|V|+|E|)$ 線形検証へ簡約可能であることを提案する。
3. `PHASE2_TEST_PLAN.md` Category B に、`THM-DAG-01` の反例（異なるノード ID で同一局面を 2 回踏む非循環 DAG）を必ず `HISTORY_REVISIT` で拒絶するテストを追加すること。
