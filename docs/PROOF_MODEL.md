# Kagero-Tsume Phase 2 数学的証明モデル（PROOF_MODEL）

本書は、Kagero-Tsume Phase 2（証明基盤の整備）における**探索器非依存・TT非依存の数学的証明モデル**を厳密に定義する。

Phase 2 の対象は**無駄合排除を導入しない基本モデル**（全合法着手を 1 手として計数する厳密強制詰みモデル）とする。無駄合除外・作意導出は Phase 3 の責務であり、本モデルの証明規則へ混入させない。

---

## 1. 探索状態（局面と経路履歴）

### 1.1 局面 $P$ と初期正当性条件
局面 $P = (B, H_{\text{atk}}, H_{\text{def}}, \text{turn}, R)$ は以下の組で定義される。
- $B$: 9×9 盤面上の駒配置（先手・後手の区別、成・不成を含む）。
- $H_{\text{atk}}, H_{\text{def}}$: 攻方（通常は先手 `BLACK`）・玉方（通常は後手 `WHITE`）の持駒多重集合。各駒種の総枚数は標準将棋の総駒数 $T(\text{pt})$ 以下とし、単玉詰将棋では残余駒を $H_{\text{def}}$ へ補完した状態を正規局面とする。
- $\text{turn} \in \{\text{ATK}, \text{DEF}\}$: 手番。
- $R$: 適用ルールセット（単玉／双玉、打ち歩詰め禁止、二歩・行き所のない駒禁止、連続王手の千日手規則、履歴契約 $\mathcal{C}_{\text{hist}}$）。

局面の同値性 $P_1 \equiv P_2$ は $(B, H_{\text{atk}}, H_{\text{def}}, \text{turn})$ の**完全一致**（`ExactBoardKey`）で定義する。Zobrist ハッシュ一致のみによる同値判定は独立検証器では禁止する。

#### 証明ルート局面 $P_0$ の初期正当性条件（Phase 2 対象契約）
- ルート局面 $P_0$ は **攻方手番**（$\text{turn}(P_0) = \text{ATK}$）であること。
- 玉方玉が存在し、かつ手番側（攻方）のターン開始時点で玉方玉が既に王手状態ではないこと（非手番側の王手放置局面は不正）。
- 単玉モードでは攻方玉が存在せず、双玉モードでは双方の玉が存在すること。
- これらに違反する初期局面は、証明書の種別を問わず `INVALID (MALFORMED_HEADER_OR_SFEN)` として拒否する。

### 1.2 経路履歴を含む探索状態 $S$ と履歴契約
履歴の起点局面を $P_{\text{start}}$ とし、前提着手列 $m_1, \dots, m_r$（$r \ge 0$、`initial_history_moves`）を $P_{\text{start}}$ から**順方向に全手合法検証しながら適用**して到達した局面を証明ルート局面 $P_0 = P_r$ とする（$r = 0$ のとき $P_0 = P_{\text{start}}$）。

証明中の任意の状態は
$$S = (P, \pi)$$
で定義する。ここで $\pi = [P_{\text{start}}, P_1, \dots, P_r (= P_0), \dots, P_k]$（$P_k = P$、$k \ge r$）は $P_{\text{start}}$ から現局面 $P$ へ至る完全局面列である。

履歴契約 $\mathcal{C}_{\text{hist}}$ による記録済み祖先集合 $\text{Rec}(\pi)$（現局面 $P_k$ 自身を含まない真の祖先集合）を次の 2 契約で一意に定義する（`rust-tsume` `proof_history.rs` の `HistoryContract` と整合）：
- **ContractB（標準既定）**:
  $$\text{Rec}_B(\pi) = \{P_{\text{start}}, P_1, \dots, P_{k-1}\}$$
  起点局面 $P_{\text{start}}$ を含むすべての既出祖先局面への再到達を千日手（反復）とみなす。
- **ContractA**:
  $$\text{Rec}_A(\pi) = \{P_1, \dots, P_{k-1}\}$$
  インデックス 0 の起点局面 $P_{\text{start}}$ のみを記録から除外し、$i \ge 1$ の既出祖先局面への再到達を千日手とみなす。

#### 2 回再到達規約と実将棋 4 回千日手との関係
実将棋の連続王手の千日手は同一局面 4 回出現で成立するが、詰将棋において攻方が連続王手で同一局面へ 1 回再到達（2 回目出現）した場合、玉方は同一手順を繰り返すことで 4 回出現（攻方反則負け）を強制できる。したがって本モデル（および `rust-tsume` `proof_history.rs`）では、**記録済み祖先集合への最初の再到達（$P_k \in \text{Rec}(\pi)$）をもって千日手終端（攻方不詰み／玉方逃れ）**と定義する。

---

## 2. 合法手集合と終端条件

局面 $P$ における合法手集合 $\text{Legal}(P)$ は手番に応じて以下で定義される。

- **攻方手番 ($\text{turn} = \text{ATK}$)**:
  $$\text{Legal}_{\text{atk}}(P) = \{\, m \mid m \text{ は将棋規則上合法かつ } P \xrightarrow{m} P' \text{ で玉方玉が王手状態、かつ打ち歩詰め・二歩・行き所のない駒・自玉王手放置でない}\,\}$$
- **玉方手番 ($\text{turn} = \text{DEF}$、前提: $\text{InCheck}(P)$)**:
  $$\text{Legal}_{\text{def}}(P) = \{\, m \mid m \text{ は将棋規則上合法かつ } P \xrightarrow{m} P' \text{ で玉方玉の王手が解除される（玉移動・王手駒捕獲・合法合駒）}\,\}$$

> **注**: 攻方の全合法手 $\text{Legal}_{\text{atk}}(P)$ は玉方玉へ王手をかける手のみから成るため、正当なルート $P_0$ から到達可能なすべての玉方手番局面では必ず $\text{InCheck}(P)$ が成り立つ。もし $\text{turn}(P) = \text{DEF} \land \neg\text{InCheck}(P)$ が生じた場合、前提遷移が不正であるため `INVALID` とする。

### 終端条件
1. **詰み終端 (`MATED`)**: $\text{turn}(P) = \text{DEF} \land \text{InCheck}(P) \land \text{Legal}_{\text{def}}(P) = \emptyset \land P \notin \text{Rec}(\pi)$。
   - *優先順位注記*: 正当な経路上の既出玉方手番局面は少なくとも 1 手の合法応手を持って次へ進んだため、詰み局面（$\text{Legal}_{\text{def}}(P) = \emptyset$）が経路上の過去局面と一致することはない。形式上は $P \notin \text{Rec}(\pi)$ を明示条件とする。
2. **王手なし終端 (`NO_CHECKS`)**: $\text{turn}(P) = \text{ATK} \land \text{Legal}_{\text{atk}}(P) = \emptyset$（不詰み）。
3. **千日手終端 (`REPETITION`)**: 履歴契約 $\mathcal{C}_{\text{hist}}$ の下で $P \in \text{Rec}(\pi)$（攻方反則＝不詰み／玉方逃れ）。
4. **有界手数上限終端 (`BOUND_EXHAUSTED`)**: 残り許容手数 $d = 0$ において、$\text{turn}(P) = \text{ATK}$ であるか、または $\text{turn}(P) = \text{DEF} \land \text{InCheck}(P) \land \text{Legal}_{\text{def}}(P) \neq \emptyset$（**「$d$ 手以内では詰まない」という有界反証のみが成立し、無制限不詰みとは厳密に区別する**）。

---

## 3. 攻方 OR・玉方 AND の証明規則

### 3.1 強制詰み（無制限）判定 $\text{Mate}(P, \pi)$
- **(M-Leaf)** $\text{turn}(P)=\text{DEF} \land \text{InCheck}(P) \land \text{Legal}_{\text{def}}(P)=\emptyset \land P \notin \text{Rec}(\pi) \implies \text{Mate}(P, \pi)$。
- **(M-OR)** $\text{turn}(P)=\text{ATK} \land P \notin \text{Rec}(\pi) \land \exists m \in \text{Legal}_{\text{atk}}(P).\; \text{Mate}(P \cdot m, \pi \cdot (P\cdot m)) \implies \text{Mate}(P, \pi)$。
- **(M-AND)** $\text{turn}(P)=\text{DEF} \land \text{InCheck}(P) \land P \notin \text{Rec}(\pi) \land \text{Legal}_{\text{def}}(P) \neq \emptyset \land \forall m \in \text{Legal}_{\text{def}}(P).\; \text{Mate}(P \cdot m, \pi \cdot (P\cdot m)) \implies \text{Mate}(P, \pi)$。

詰み証明は**有限の高さを持つ無閉路グラフ（DAG）かつ全根葉経路で履歴再到達なし**でなければならない。循環参照（サイクル）を含む詰み証明は常に `INVALID` とする。

### 3.2 有界詰み（手数上界）判定 $\text{Mate}_{\le U}(P, \pi)$
非負整数 $U$（攻方手番ルート $P_0$ では奇数 $U \ge 1$）に対し、高々 $U$ 手以内に強制詰みが成立することを以下で帰納定義する。
- **(UB-Leaf)** $U \ge 0 \land \text{turn}(P)=\text{DEF} \land \text{InCheck}(P) \land \text{Legal}_{\text{def}}(P)=\emptyset \land P \notin \text{Rec}(\pi) \implies \text{Mate}_{\le U}(P, \pi)$。
- **(UB-OR)** $U \ge 1 \land \text{turn}(P)=\text{ATK} \land P \notin \text{Rec}(\pi) \land \exists m \in \text{Legal}_{\text{atk}}(P).\; \text{Mate}_{\le U-1}(P \cdot m, \pi') \implies \text{Mate}_{\le U}(P, \pi)$。
- **(UB-AND)** $U \ge 1 \land \text{turn}(P)=\text{DEF} \land \text{InCheck}(P) \land P \notin \text{Rec}(\pi) \land \text{Legal}_{\text{def}}(P) \neq \emptyset \land \forall m \in \text{Legal}_{\text{def}}(P).\; \text{Mate}_{\le U-1}(P \cdot m, \pi') \implies \text{Mate}_{\le U}(P, \pi)$。

任意の有限詰み証明 DAG の最長根葉パス長 $h(\text{root})$ は $\text{Mate}_{\le h(\text{root})}(P_0, \pi_0)$ を与える。

### 3.3 有界不詰み（手数下界）判定 $\text{NoMate}_{\le d}(P, \pi)$
非負整数 $d$ に対し「$d$ 手以内には詰まない」ことを以下で帰納定義する。
- **(LB-Zero)** $d = 0 \land (\text{turn}(P)=\text{ATK} \lor (\text{turn}(P)=\text{DEF} \land \text{InCheck}(P) \land \text{Legal}_{\text{def}}(P) \neq \emptyset)) \implies \text{NoMate}_{\le 0}(P, \pi)$。
- **(LB-Rep)** $P \in \text{Rec}(\pi) \implies \text{NoMate}_{\le d}(P, \pi)$。
- **(LB-NoCheck)** $\text{turn}(P)=\text{ATK} \land \text{Legal}_{\text{atk}}(P) = \emptyset \implies \text{NoMate}_{\le d}(P, \pi)$。
- **(LB-OR)** $d \ge 1 \land \text{turn}(P)=\text{ATK} \land \forall m \in \text{Legal}_{\text{atk}}(P).\; \text{NoMate}_{\le d-1}(P \cdot m, \pi') \implies \text{NoMate}_{\le d}(P, \pi)$。
- **(LB-AND)** $d \ge 1 \land \text{turn}(P)=\text{DEF} \land \text{InCheck}(P) \land \exists m \in \text{Legal}_{\text{def}}(P).\; \text{NoMate}_{\le d-1}(P \cdot m, \pi') \implies \text{NoMate}_{\le d}(P, \pi)$。

攻方手番の初期局面 $P_0$ において、奇数 $d$（例: $d = n - 2$）に対し $\text{NoMate}_{\le d}(P_0, \pi_0)$ が証明されれば、基本モデルにおける最短詰み手数 $L^*(P_0)$ について
$$L^*(P_0) \ge d + 2$$
が成立する（偶数 $d$ の場合は $L^*(P_0) \ge d + 1$）。

### 3.4 無制限不詰み判定 $\text{NoMate}(P_0)$（位置不変・玉方不変戦略）
無制限不詰みは有界不詰みと**本質的に異なる**。有界不詰みが「残り手数 0 到達 (`BOUND_EXHAUSTED`)」を葉として許容するのに対し、無制限不詰みは**玉方が無限に詰みを回避できる閉じた位置不変戦略（Defender Invariant Strategy）**の存在によって証明される。

有限局面集合 $W = W_{\text{OR}} \cup W_{\text{AND}}$ と玉方選択写像 $\sigma: W_{\text{AND}} \to \text{Move}$ が以下をすべて満たすとき、$P_0 \in W_{\text{OR}}$ に対して $\text{NoMate}(P_0)$ が成立する：
1. **初期包含**: $P_0 \in W_{\text{OR}}$。
2. **OR 閉包（全攻方王手の網羅）**: 任意の $P \in W_{\text{OR}}$ について、$\text{Legal}_{\text{atk}}(P) = \emptyset$（`NO_CHECKS` 終端）であるか、または任意の $m \in \text{Legal}_{\text{atk}}(P)$ に対し $P \cdot m \in W_{\text{AND}}$ である。
3. **AND 存在（合法逃れ手の選択）**: 任意の $P \in W_{\text{AND}}$ に対し、$\text{InCheck}(P)$ かつ $\sigma(P) \in \text{Legal}_{\text{def}}(P)$ が存在し、遷移先 $P \cdot \sigma(P) \in W_{\text{OR}}$ である。
4. **詰み不在**: $W_{\text{AND}}$ のどの状態も詰み終端（$\text{Legal}_{\text{def}}(P) = \emptyset$）ではない。

> **重要（サイクルと `REPETITION` 葉の分離）**: 位置不変戦略グラフ $W$ では、千日手を含む無限逃れはすべて**既存の戦略ノードへの閉じた遷移（バックエッジ／合流エッジ）**として表現される。合流・サイクルを含む一般有向グラフで `REPETITION` 葉を許容すると「別経路では祖先が存在しないのに誤受理する」危険があるため、**`NoMateCertificate` では `BOUND_EXHAUSTED` に加え `REPETITION` 葉も全面禁止**とし、閉包遷移のみを受理する。

---

## 4. 最短手数の確定条件

初期局面 $P_0$（攻方手番）における厳密最短手数 $L^*(P_0) = n$（$n \ge 1$、奇数）が数学的に確定するための必要十分条件は、以下の双方を独立検証器が受理（`VALID`）することである：
1. **手数上界証明**: `ValueUpperBoundCertificate`（または `MateCertificate`）により $\text{Mate}_{\le n}(P_0, \pi_0)$ が検証済み（$L^*(P_0) \le n$）。
2. **手数下界証明**:
   - $n = 1$ の場合: 1 手詰みより短い詰みは存在しないため自明に $L^*(P_0) \ge 1$。
   - $n \ge 3$ の場合: `ValueLowerBoundCertificate`（`bound_plies = n - 2`）により $\text{NoMate}_{\le n-2}(P_0, \pi_0)$ が検証済み（$L^*(P_0) \ge n$）。

> **表記の統一**: `ValueUpperBoundCertificate` の `bound_plies = n` と `ValueLowerBoundCertificate` の `bound_plies = n - 2` は 2 手の差がある。最短確定条件は常に「**上界 $\text{Mate}_{\le n}$ と下界 $\text{NoMate}_{\le n-2}$（または $n=1$）の双方 `VALID`**」として表現する。片方のみ検証済みの場合は最短確定（`strict_mate_exact`）として扱ってはならない。

---

## 5. 千日手・経路依存性と DAG 共有の許容条件（ゼロトラスト検証アルゴリズム）

DAG 共有は証明書サイズ削減に不可欠だが、**局面一致（$P_1 \equiv P_2$）や生成器の自己申告フラグ（`path_dependent`）を信頼すると誤証明・誤反証を生む**。独立検証器はフラグを信頼せず、以下の検証規則を自ら計算して強制する。

### 5.1 全証明書共通のグラフ健全性
- **到達可能性（孤立ノード禁止）**: `nodes[0..N-1]` のすべてのノードが `root` から到達可能であること。未到達ノードにサイクルや不正ノード種別を隠蔽できないよう、未到達ノードが存在する証明書は `INVALID (UNREACHABLE_NODE)` とする。
- **状態一致（`STATE_MISMATCH`）**: 各ノード $v$ は初回到達時の `ExactBoardKey(P)` を `node_state[v]` として束縛し、2 回目以降のすべての流入エッジの遷移後局面が `node_state[v]` と完全一致することを検証する（不一致は `INVALID (STATE_MISMATCH)`）。

### 5.2 詰み証明 DAG（`MateCertificate` / `ValueUpperBoundCertificate`）の共有条件と検証
1. **位置妥当性と非循環性（ボトムアップ 1 パス）**:
   - サイクル検出（灰・黒マーキング）でサイクルがあれば即 `INVALID (CYCLE_DETECTED)`。
   - 各ノード $v$ の最長パス長 $h(v)$（`MATED` $= 0$、`ATTACK_OR` $= 1 + h(c)$、`DEFEND_AND` $= 1 + \max_c h(c)$）と、部分 DAG 内の到達可能局面集合 $\text{Reach}(v) = \{\text{node\_state}[v]\} \cup \bigcup_c \text{Reach}(c)$ をボトムアップで算出する。
   - `ValueUpperBoundCertificate` では $h(\text{root}) \le U$ を検査する（超過は `INVALID (BOUND_VIOLATION)`）。
2. **履歴非再到達（全経路健全性の保証）**:
   - ルートから履歴集合 $\text{Rec}(\pi)$ を維持して走査し、各ノード $v$ 到達時に
     $$\text{Rec}(\pi) \cap \text{Reach}(v) = \emptyset$$
     を検証する。交差が存在する場合、$v$ 配下に祖先局面への再到達パスが存在するため即 `INVALID (HISTORY_REVISIT)` とする。
   - $\text{Reach}(v)$ 構築または経路検査が `VerifyBudget`（メモリ上限・ノード上限・時間上限・外部停止）を超過した場合は `INVALID` ではなく **`UNKNOWN (VERIFY_*_LIMIT)`** を返す。

### 5.3 有界不詰み DAG（`ValueLowerBoundCertificate`）の共有条件と検証
1. **ボトムアップ厳密下界 `proven_lb(v)` と依存祖先集合 `Dep(v)` の算出**:
   - サイクル検出（違反は `INVALID (CYCLE_DETECTED)`）。
   - 各ノード $v$ について、検証器自身がボトムアップで以下を計算する：
     - `proven_lb(v)`: `BOUND_EXHAUSTED` $= 0$、`NO_CHECKS` / `REPETITION` $= +\infty$、`ATTACK_ALL` $= 1 + \min_c \text{proven\_lb}(c)$、`DEFEND_CHOICE` $= 1 + \text{proven\_lb}(c)$。
     - `Dep(v)`: `REPETITION` 葉なら $\{\text{node\_state}[v]\}$、それ以外の葉なら $\emptyset$、内部ノードなら $\bigcup_c \text{Dep}(c)$。
2. **共有と `path_dependent` フラグのゼロトラスト検証**:
   - 宣言フラグと実体の整合検査：`path_dependent == false` なのに $\text{Dep}(v) \neq \emptyset$ であるノードは偽装として即 `INVALID (PATH_DEPENDENT_SHARING)`。
   - 経路依存ノードの共有禁止：$\text{Dep}(v) \neq \emptyset$（または `path_dependent == true`）のノードは到達可能グラフ内の入次数が $\le 1$ でなければならず、違反時は `INVALID (PATH_DEPENDENT_SHARING)`。
   - すべての到達経路において $\text{Dep}(v) \subseteq \text{Rec}(\pi)$ が成立すること（`REPETITION` 葉到達時に $P \in \text{Rec}(\pi)$ を直接検査）。
   - 異なる残り要求手数 $d_{\text{req}}$ からの共有（純粋ノード $\text{Dep}(v) = \emptyset$）：各親からの要求 $d_{\text{req}}$ に対し `proven_lb(v) >= d_req` を検証するため、小さい $d_1$ でのメモ化が大きい $d_2$ の検証をスキップする誤りは構造上発生しない。ルートで `proven_lb(root) >= bound_plies` を検証する。

### 5.4 無制限不詰み戦略（`NoMateCertificate`）の共有条件
- 位置不変戦略グラフ（`ATTACK_ALL`, `DEFEND_CHOICE`, `NO_CHECKS` のみ）において、全ノードの `node_state[v]` 一致、OR 全合法王手網羅、AND 合法逃れ手存在、および `MATED` / `BOUND_EXHAUSTED` / `REPETITION` 不在を検証すれば、任意のサイクル・合流が数学的に健全な無限逃れ戦略となる（`rust-tsume` `DisproofCertificate` と同一原理）。

---

## 6. 検証中断と証明不成立の区別

独立検証器の返却状態 `VerificationStatus` は 3 値とする：
- **`VALID`**: すべての規則・合法手網羅性・手数境界・履歴条件・非循環性・状態一致を完全に検証し通過した。
- **`INVALID`**: 構造破損、非合法手、分岐欠落・重複、不正終端、不正サイクル、手数境界違反、履歴再到達違反、経路依存共有違反、状態不一致、孤立ノードなど、**証明の誤りを確定的に検出した**。
- **`UNKNOWN`**: 検証時のノード上限・時間上限・メモリ上限・外部停止フラグ・内部容量超過により、検証が完了する前に中断した。

**禁止事項**: リソース不足（タイムアウト・メモリ上限・ノード上限・外部停止）を `INVALID` として報告してはならない。また、`UNKNOWN` や `INVALID` の結果を「証明済み」として公開してはならない。
