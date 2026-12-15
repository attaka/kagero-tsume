# 千日手規則同値性定理報告書（REPETITION_EQUIVALENCE_THEOREM）
## 最小不動点とアトラクタ階数による位置ゲーム・ContractA・ContractB・r回再訪ゲームの厳密比較（TASK-01）

- **作成**: 独立数学研究担当（GMN-01）
- **提出先**: 主任エージェント（GMN-00）
- **対象モデル**: 無駄合排除なし基本詰将棋モデル $\mathcal{M}_0$（`PRE-01`, `PRE-05`）

---

## 1. 問題設定と厳密な区別

本報告書では、以下の 4 つのゲーム体系を比較する：
1. **純粋位置ゲーム $\mathcal{G}_{\mathrm{pos}}$**: 履歴を保持せず、無限プレイを玉方勝ちとする到達ゲーム。
2. **`ContractB` ゲーム $\mathcal{G}_{\mathrm{hist}}^{(B)}$**: 起点局面 $P_{\mathrm{start}}$ を含む祖先集合 $\mathrm{Rec}_B(\pi) = \{P_{\mathrm{start}}, P_1, \dots, P_{k-1}\}$ への初回再訪（2回目出現）で攻方敗北。
3. **`ContractA` ゲーム $\mathcal{G}_{\mathrm{hist}}^{(A)}$**: 起点局面 $P_{\mathrm{start}}$（ply 0）のみ記録から除外した祖先集合 $\mathrm{Rec}_A(\pi) = \{P_1, \dots, P_{k-1}\}$ への再訪で攻方敗北（$P_{\mathrm{start}}$ は ply $\ge 1$ で再出現した後に記録され、3回目出現で敗北）。
4. **$r$ 回出現（$r-1$ 回再訪）失敗ゲーム $\mathcal{G}_{\mathrm{hist}}^{(r)}$**（$r \ge 2$）: 同一局面が経路上で $r$ 回目に出現した時点で攻方敗北。

本解析では、以下の 2 つの概念を **厳密に区別** する：
- **経路単位の終端判定の同値性（Path-level termination equivalence）**: 任意のプレイ経路 $\pi$ が千日手で打ち切られるか否かが一致するか。
- **ルートにおけるゲーム価値の同値性（Root game-value equivalence）**: 空初期履歴 $\pi_0 = [p_0]$ から開始したときの勝敗および最短強制詰み手数が一致するか。

---

## 2. 最小不動点とアトラクタ階数（Attractor Rank）の定義

- **`DEF-REP-01`（単調作用素と最小不動点）**:
  整形式有限局面集合 $\mathcal{P}$（$|\mathcal{P}| < \infty$）に対し、OR 前像・AND 前像を
  $$\mathrm{Pre}_{\exists}(X) = \{p \in \mathcal{P}_{\mathrm{OR}} \mid \mathrm{Succ}(p) \cap X \neq \emptyset\}, \qquad \mathrm{Pre}_{\forall}(X) = \{p \in \mathcal{P}_{\mathrm{AND}} \mid \mathrm{Succ}(p) \subseteq X\}$$
  と定義する。単調作用素 $\Phi(X) = \mathcal{T}_{\mathrm{mate}} \cup \mathrm{Pre}_{\exists}(X) \cup \mathrm{Pre}_{\forall}(X)$ の反復列
  $$W_0^{\mathrm{pos}} = \mathcal{T}_{\mathrm{mate}}, \qquad W_{d+1}^{\mathrm{pos}} = \Phi(W_d^{\mathrm{pos}})$$
  は、$\mathcal{P}$ の有限性から高々 $|\mathcal{P}|$ ステップで最小不動点 $W^{\mathrm{pos}} = \mu X.\, \Phi(X) = W_{|\mathcal{P}|}^{\mathrm{pos}}$ に到達する。

- **`DEF-REP-02`（アトラクタ階数: Attractor Rank）**:
  各局面 $p \in \mathcal{P}$ のアトラクタ階数 $\alpha(p) \in \mathbb{N} \cup \{+\infty\}$ を次で定義する：
  $$\alpha(p) = \begin{cases} \min \{d \in \mathbb{N} \mid p \in W_d^{\mathrm{pos}}\} & (p \in W^{\mathrm{pos}}) \\ +\infty & (p \notin W^{\mathrm{pos}}) \end{cases}$$
  定義より、$\alpha(p) = L_{\mathrm{pos}}^*(p)$（純粋位置ゲームにおける最短強制詰み手数）である。

- **`LEM-REP-01`（アトラクタ戦略の階数厳密単調減少性） `[PROVEN]`**:
  - **適用前提**: `PRE-01`, `PRE-05`
  - **主張**:
    1. 任意の $p \in W^{\mathrm{pos}} \cap \mathcal{P}_{\mathrm{OR}}$（$\alpha(p) \ge 1$）に対し、$\alpha(q) = \alpha(p) - 1$ を満たす後継 $q \in \mathrm{Succ}(p)$ が少なくとも 1 つ存在する。そのような後継を 1 つ選ぶ記憶不要戦略を $\sigma^*$ とする。
    2. 任意の $p \in W^{\mathrm{pos}} \cap \mathcal{P}_{\mathrm{AND}}$（$\alpha(p) \ge 1$）に対し、**すべて**の後継 $q \in \mathrm{Succ}(p)$ は $\alpha(q) \le \alpha(p) - 1$ を満たす。
    3. したがって、$p_0 \in W^{\mathrm{pos}}$ から $\sigma^*$ に従ってプレイされる任意の軌道 $p_0 \to p_1 \to \dots \to p_m$ において、$\alpha(p_0) > \alpha(p_1) > \dots > \alpha(p_m) = 0$ が成り立ち、**同一局面は二度と出現しない**（$\forall i < j,\, p_i \neq p_j$）。
  - **証明**: $\alpha(p) = d \ge 1$ なら $p \in W_d^{\mathrm{pos}} \setminus W_{d-1}^{\mathrm{pos}}$。OR なら定義より $\exists q \in \mathrm{Succ}(p) \cap W_{d-1}^{\mathrm{pos}}$（最小性より $\alpha(q) = d - 1$）。AND なら $\mathrm{Succ}(p) \subseteq W_{d-1}^{\mathrm{pos}}$ ゆえ $\forall q,\, \alpha(q) \le d - 1$。よって軌道上で $\alpha$ は各手厳密に 1 以上減少し、非負整数値ゆえ同一局面に再び戻ることは不可能である。 $\blacksquare$

---

## 3. 経路単位の終端判定の非同値性（反例定理）

- **`THM-REP-01`（経路単位終端判定の非同値性） `[PROVEN]`**:
  - **適用前提**: `PRE-01`, `PRE-05`
  - **主張**: 経路 $\pi$ が千日手終端で敗北するか否かという **経路単位の終端述語** において、$\mathcal{G}_{\mathrm{pos}}$, $\mathcal{G}_{\mathrm{hist}}^{(A)}$, $\mathcal{G}_{\mathrm{hist}}^{(B)}$, $\mathcal{G}_{\mathrm{hist}}^{(r)}$ ($r \ge 3$) は **互いに非同値** である。生存許容経路集合には厳密な真包含関係が成り立つ：
    $$\Pi_{\mathrm{survive}}(\mathcal{G}_{\mathrm{hist}}^{(B)}) \subsetneq \Pi_{\mathrm{survive}}(\mathcal{G}_{\mathrm{hist}}^{(A)}) \subsetneq \Pi_{\mathrm{survive}}(\mathcal{G}_{\mathrm{hist}}^{(r)}) \subsetneq \Pi_{\mathrm{survive}}(\mathcal{G}_{\mathrm{pos}}) \quad (r \ge 3)$$
  - **反例（最小分離経路）**:
    1. **$\mathcal{G}_{\mathrm{hist}}^{(B)}$ vs $\mathcal{G}_{\mathrm{hist}}^{(A)}$**: 経路 $\pi = (P_0, P_1, P_0, P_2, T_{\mathrm{mate}})$（$P_0, P_1, P_2, T_{\mathrm{mate}}$ は相異なる）。ply 2 の $P_0$ 再訪時点で `ContractB` は即失敗（$P_0 \in \mathrm{Rec}_B$）だが、`ContractA` は $P_0 \notin \mathrm{Rec}_A = \{P_1\}$ のため生存し $T_{\mathrm{mate}}$ に到達する。
    2. **$\mathcal{G}_{\mathrm{hist}}^{(A)}$ vs $\mathcal{G}_{\mathrm{hist}}^{(4)}$**: 経路 $\pi = (P_0, P_1, P_0, P_2, P_1, T_{\mathrm{mate}})$ は ply 4 の $P_1$ 再訪時点で `ContractA`（$P_1 \in \mathrm{Rec}_A$）では失敗するが、$\mathcal{G}_{\mathrm{hist}}^{(4)}$ では $P_0, P_1$ とも 2 回出現に過ぎないため生存する。
    3. **$\mathcal{G}_{\mathrm{hist}}^{(r)}$ vs $\mathcal{G}_{\mathrm{pos}}$**: 同一局面を $r$ 回通過した後に $T_{\mathrm{mate}}$ へ至る経路は $\mathcal{G}_{\mathrm{hist}}^{(r)}$ で失敗するが $\mathcal{G}_{\mathrm{pos}}$ では成功する。 $\blacksquare$

---

## 4. 空初期履歴におけるルート同値性定理（勝敗＋最短手数）

- **`THM-REP-02`（空初期履歴ルートにおけるゲーム価値・最短詰み手数の完全同値性） `[PROVEN]`**
  - **適用前提**: `PRE-01`, `PRE-05`, **空初期履歴 $\pi_0 = [p_0]$**。
  - **主張**: 任意の整形式局面 $p_0 \in \mathcal{P}$ および任意の $r \ge 2$ に対して、以下がすべて成立する：
    1. **勝敗の同値性**:
       $$\mathsf{Mate}_{\mathrm{pos}}(p_0) \iff \mathsf{Mate}_{\mathrm{hist}}^{(B)}(p_0, [p_0]) \iff \mathsf{Mate}_{\mathrm{hist}}^{(A)}(p_0, [p_0]) \iff \mathsf{Mate}_{\mathrm{hist}}^{(r)}(p_0, [p_0])$$
    2. **最短強制詰み手数の同値性**:
       $$L_{\mathrm{pos}}^*(p_0) = \alpha(p_0) = L_{\mathrm{hist}}^{(B)}(p_0, [p_0]) = L_{\mathrm{hist}}^{(A)}(p_0, [p_0]) = L_{\mathrm{hist}}^{(r)}(p_0, [p_0])$$
  - **証明**:
    各ゲーム $\mathcal{X} \in \{\mathrm{pos}, r, A, B\}$ における深さ $d$ 以内必勝集合を $W_d^{\mathcal{X}}$ と書く（$\mathcal{X} \in \{r, A, B\}$ は空初期履歴 $[p_0]$ 上の射影）。
    1. **上界方向（$L_{\mathrm{hist}}^{(B)} \le L_{\mathrm{hist}}^{(A)} \le L_{\mathrm{hist}}^{(r)} \le \alpha(p_0)$、※$r \ge 2$ で $B$ は最厳格）**:
       $p_0 \notin W^{\mathrm{pos}}$ なら $\alpha(p_0) = +\infty$ ゆえ自明。$p_0 \in W^{\mathrm{pos}}$ ならば $\alpha(p_0) = d < \infty$。`LEM-REP-01` の戦略 $\sigma^*$ に従う任意のプレイは長さが $d$ 以下であり、かつ軌道上のすべての局面が相異なる。したがって `ContractB` の最厳格規則（$\mathrm{Rec}_B(\pi)$ への初回再訪禁止）すら一度も発火せず、必ず $d$ 手以内に $T_{\mathrm{mate}}$ に到達する。よって $L_{\mathrm{hist}}^{(B)}(p_0, [p_0]) \le \alpha(p_0)$。経路包含 `THM-REP-01` より $\mathcal{G}_{\mathrm{hist}}^{(B)}$ で勝てる戦略は $\mathcal{G}_{\mathrm{hist}}^{(A)}$ でも $\mathcal{G}_{\mathrm{hist}}^{(r)}$ でもそのまま勝つため、$L_{\mathrm{hist}}^{(r)} \le L_{\mathrm{hist}}^{(A)} \le L_{\mathrm{hist}}^{(B)} \le \alpha(p_0)$（なお $r=2$ のとき $L_{\mathrm{hist}}^{(2)} = L_{\mathrm{hist}}^{(B)}$）。
    2. **下界方向（$\alpha(p_0) \le L_{\mathrm{hist}}^{\mathcal{X}}(p_0, [p_0])$）**:
       任意の $\mathcal{X} \in \{B, A, r\}$ と任意の $d \in \mathbb{N}$ について、$(p, \pi) \in W_d^{\mathcal{X}} \implies p \in W_d^{\mathrm{pos}}$ を $d$ の帰納法で示す。$d=0$ では千日手終端でなく $\mathrm{IsMated}(p)$ ゆえ $p \in W_0^{\mathrm{pos}}$。$d \to d+1$ では OR/AND ともに千日手判定条件を落とせば $\Phi(W_d^{\mathrm{pos}}) = W_{d+1}^{\mathrm{pos}}$ の定義そのものである。したがって $L_{\mathrm{pos}}^*(p_0) = \alpha(p_0) \le L_{\mathrm{hist}}^{\mathcal{X}}(p_0, [p_0])$。
    以上より全 4 モデルの最短手数（および $+\infty$ を含む勝敗）が完全一致する。 $\blacksquare$

- **非空初期履歴における破綻（注意）**:
  `THM-REP-02` は **空初期履歴 $\pi_0 = [p_0]$** に本質的に依存する。非空初期履歴 $\pi_0 = [p_{\mathrm{start}}, \dots, p_0]$（$|\pi_0| \ge 2$）では、`THM-01` により $\mathcal{G}_{\mathrm{pos}}$ と $\mathcal{G}_{\mathrm{hist}}^{(B)}$ が乖離し、さらに `ContractA` と `ContractB` も $p_{\mathrm{start}}$ の再訪可否によりルート値が乖離する。

---

## 5. 実際の 4 回千日手規則（`PerpetualCheck(4)`）との対応に必要な仮定

実戦本将棋の「連続王手の千日手（同一局面 4 回出現で攻方反則負け）」を $\mathcal{G}_{\mathrm{real}}^{(4)}$ と書くとき、`ContractB` / `ContractA` との対応には以下の 4 つの明示的仮定が不可欠である：

| 仮定ID | 仮定内容 | 破られた場合に起きること |
|---|---|---|
| `ASM-REP-01` | **空初期履歴**（実戦上の前史として $P_0$ 周辺の局面が既出でない） | 前史に既に 1〜3 回出現していると、初回再訪規則と 4 回規則の残り許容回数が食い違う |
| `ASM-REP-02` | **連続王手不変条件**（$\mathcal{M}_0$ では攻方の全合法手が王手） | 王手でない手を含む場合、千日手は「反則負け」ではなく「引き分け（指し直し）」となりゲーム意味論が崩壊する |
| `ASM-REP-03` | **玉方の再現自由度**（玉方が同一局面で以前と同じ応手列を反復できる） | 位置ゲーム上の無記憶性から常に成立するが、ランダム・制限付き応手では 4 回まで粘れない場合がある |
| `ASM-REP-04` | **完全局面同値**（盤面・攻方持駒・玉方持駒・手番の完全一致） | Zobrist のみや $H_{\mathrm{def}}$ 省略では、実戦規則の「同一局面」と一致しない |

**`COR-REP-01`（実戦 4 回千日手とのルート同値性） `[PROVEN under ASM-REP-01..04]`**:
`ASM-REP-01`〜`ASM-REP-04` の下で、$\mathcal{G}_{\mathrm{real}}^{(4)}$ は $\mathcal{G}_{\mathrm{hist}}^{(4)}$ に一致するため、`THM-REP-02`（$r=4$）により空初期履歴のルートにおいて `ContractB`・`ContractA`・$\mathcal{G}_{\mathrm{pos}}$・$\mathcal{G}_{\mathrm{real}}^{(4)}$ は勝敗・最短手数ともに完全一致する。
ただし、`ContractA` は経路単位では $P_{\mathrm{start}}$ の 2 回目出現を許すため、`PerpetualCheck(4)` への帰着証明（1 回再訪 $\implies$ 玉方が反復して 4 回目強制）の前提である「初回再訪失敗」から外れた **`[SOLVER-ASSUMPTION]`（外部 RT 互換規約）** として扱うべきである。

---

## 6. 主任仕様への反映提案
1. `PROOF_MODEL.md` §1.2 に、「`ContractA` と `ContractB` は経路単位では非同値だが、空初期履歴ルートでは `LEM-REP-01`（アトラクタ階数単調減少）により勝敗・最短手数ともに `PerpetualCheck(4)` と同値になる（`THM-REP-02`）」ことを明記し、非空初期履歴時は同値性が成立しないことを注記すること。
2. `ContractA` の正当化から「初回再訪 $\iff$ 4回千日手」の記述を外し、空初期履歴時のルート同値性と外部互換規約（`ASM-02`）として整理すること。
