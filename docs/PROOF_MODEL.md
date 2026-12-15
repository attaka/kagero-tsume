# Kagero-Tsume Phase 2 数学的証明モデル（PROOF_MODEL）

本書は、Kagero-Tsume Phase 2（証明基盤の整備）における**探索器非依存・TT非依存の数学的証明モデル**を厳密に定義する。

Phase 2 の対象は**無駄合排除を導入しない基本モデル**（全合法着手を 1 手として計数する厳密強制詰みモデル）とする。無駄合除外・作意導出は Phase 3 の責務であり、本モデルの証明規則へ混入させない。

---

## 1. 探索状態（局面と経路履歴）

### 1.1 局面 $P$
局面 $P = (B, H_{\text{atk}}, H_{\text{def}}, \text{turn}, R)$ は以下の組で定義される。
- $B$: 9×9 盤面上の駒配置（先手・後手の区別、成・不成を含む）。
- $H_{\text{atk}}, H_{\text{def}}$: 攻方（通常は先手 `BLACK`）・玉方（通常は後手 `WHITE`）の持駒多重集合。各駒種の総枚数は標準将棋の総駒数 $T(\text{pt})$ 以下とし、単玉詰将棋では残余駒を $H_{\text{def}}$ へ補完した状態を正規局面とする。
- $\text{turn} \in \{\text{ATK}, \text{DEF}\}$: 手番。
- $R$: 適用ルールセット（単玉／双玉、打ち歩詰め禁止、二歩・行き所のない駒禁止、連続王手の千日手規則、履歴契約 $\mathcal{C}_{\text{hist}}$）。

局面の同値性 $P_1 \equiv P_2$ は $(B, H_{\text{atk}}, H_{\text{def}}, \text{turn})$ の**完全一致**（ExactBoardKey）で定義する。Zobrist ハッシュ一致のみによる同値判定は独立検証器では禁止する。

### 1.2 経路履歴を含む探索状態 $S$
経路履歴を含む状態は
$$S = (P, \pi)$$
で定義する。ここで $\pi = [P_0, P_1, \dots, P_k]$（$P_k = P$）は初期局面 $P_0$ から現局面 $P$ へ至る局面列（または着手列 $m_1, \dots, m_k$ により一意復元される履歴）である。

履歴契約 $\mathcal{C}_{\text{hist}}$ には次の 2 契約を明示的に区別する（`rust-tsume` `proof_history.rs` の `HistoryContract` と整合）：
- **ContractA**（初期記録集合 $\emptyset$）: 初期局面 $P_0$ の手数 0 での出現を記録せず、$i \ge 1$ の局面を記録対象とする。
- **ContractB**（初期記録集合 $\{P_0\}$、標準既定）: $P_0$ を含め、経路上の既出局面 $P_i \in \{P_0, \dots, P_{k-1}\}$ への再到達を千日手（反復）とみなす。

> **注**: 詰将棋では攻方は毎手王手をかけるため、経路上の同一局面再到達は常に連続王手の千日手となり、攻方の反則負け（＝玉方の逃れ成立）として扱う。

---

## 2. 合法手集合と終端条件

局面 $P$ における合法手集合 $\text{Legal}(P)$ は手番に応じて以下で定義される。

- **攻方手番 ($\text{turn} = \text{ATK}$)**:
  $$\text{Legal}_{\text{atk}}(P) = \{\, m \mid m \text{ は将棋規則上合法かつ } P \xrightarrow{m} P' \text{ で玉方玉が王手状態、かつ打ち歩詰め・二歩・自玉王手放置でない}\,\}$$
- **玉方手番 ($\text{turn} = \text{DEF}$)**:
  $$\text{Legal}_{\text{def}}(P) = \{\, m \mid m \text{ は将棋規則上合法かつ } P \xrightarrow{m} P' \text{ で玉方玉の王手が解除される（玉移動・王手駒捕獲・合法合駒）}\,\}$$

### 終端条件
1. **詰み終端 (`MATED`)**: $\text{turn} = \text{DEF}$、玉方玉が王手状態、かつ $\text{Legal}_{\text{def}}(P) = \emptyset$。
2. **王手なし終端 (`NO_CHECKS`)**: $\text{turn} = \text{ATK}$ かつ $\text{Legal}_{\text{atk}}(P) = \emptyset$（不詰み）。
3. **千日手終端 (`REPETITION`)**: 履歴契約 $\mathcal{C}_{\text{hist}}$ の下で $P$ が記録済み履歴 $\text{Rec}(\pi)$ に含まれる（攻方反則＝不詰み／玉方逃れ）。
4. **有界手数上限終端 (`BOUND_EXHAUSTED`)**: 残り許容手数 $d = 0$ において、$\text{turn} = \text{ATK}$ であるか、または $\text{turn} = \text{DEF}$ かつ $\text{Legal}_{\text{def}}(P) \neq \emptyset$（**「$d$ 手以内では詰まない」という有界反証のみが成立し、無制限不詰みとは厳密に区別する**）。

---

## 3. 攻方 OR・玉方 AND の証明規則

### 3.1 強制詰み（無制限）判定 $\text{Mate}(P, \pi)$
- **(M-Leaf)** $\text{turn}(P)=\text{DEF} \land \text{InCheck}(P) \land \text{Legal}_{\text{def}}(P)=\emptyset \land P \notin \text{Rec}(\pi) \implies \text{Mate}(P, \pi)$。
- **(M-OR)** $\text{turn}(P)=\text{ATK} \land P \notin \text{Rec}(\pi) \land \exists m \in \text{Legal}_{\text{atk}}(P).\; \text{Mate}(P \cdot m, \pi \cdot (P\cdot m)) \implies \text{Mate}(P, \pi)$。
- **(M-AND)** $\text{turn}(P)=\text{DEF} \land P \notin \text{Rec}(\pi) \land \text{Legal}_{\text{def}}(P) \neq \emptyset \land \forall m \in \text{Legal}_{\text{def}}(P).\; \text{Mate}(P \cdot m, \pi \cdot (P\cdot m)) \implies \text{Mate}(P, \pi)$。

詰み証明は**有限の高さを持つ無閉路木（または履歴再到達を含まない DAG）**でなければならない。循環参照（サイクル）を含む詰み証明は常に不正（`INVALID`）とする。

### 3.2 有界詰み（手数上界）判定 $\text{Mate}_{\le d}(P, \pi)$
非負整数 $d$（攻方手番は奇数、玉方手番は偶数が基本）に対し、高々 $d$ 手以内に強制詰みが成立することを以下で帰納定義する。
- **(UB-Leaf)** $d \ge 0 \land \text{turn}(P)=\text{DEF} \land \text{InCheck}(P) \land \text{Legal}_{\text{def}}(P)=\emptyset \land P \notin \text{Rec}(\pi) \implies \text{Mate}_{\le d}(P, \pi)$。
- **(UB-OR)** $d \ge 1 \land \text{turn}(P)=\text{ATK} \land P \notin \text{Rec}(\pi) \land \exists m \in \text{Legal}_{\text{atk}}(P).\; \text{Mate}_{\le d-1}(P \cdot m, \pi') \implies \text{Mate}_{\le d}(P, \pi)$。
- **(UB-AND)** $d \ge 1 \land \text{turn}(P)=\text{DEF} \land P \notin \text{Rec}(\pi) \land \text{Legal}_{\text{def}}(P) \neq \emptyset \land \forall m \in \text{Legal}_{\text{def}}(P).\; \text{Mate}_{\le d-1}(P \cdot m, \pi') \implies \text{Mate}_{\le d}(P, \pi)$。

任意の有限詰み証明木 $T$ の最長根葉パス長 $U(T)$ は自動的に $\text{Mate}_{\le U(T)}(P_0, \pi_0)$ を与える（**手数上界証明**）。

### 3.3 有界不詰み（手数下界）判定 $\text{NoMate}_{\le d}(P, \pi)$
「$d$ 手以内には詰まない」こと（すなわち、詰むとしても最短手数 $L^* > d$ であること）を以下で帰納定義する。
- **(LB-Zero)** $d = 0 \land (\text{turn}(P)=\text{ATK} \lor \text{Legal}_{\text{def}}(P) \neq \emptyset) \implies \text{NoMate}_{\le 0}(P, \pi)$。
- **(LB-Rep)** $P \in \text{Rec}(\pi) \implies \text{NoMate}_{\le d}(P, \pi)$。
- **(LB-NoCheck)** $\text{turn}(P)=\text{ATK} \land \text{Legal}_{\text{atk}}(P) = \emptyset \implies \text{NoMate}_{\le d}(P, \pi)$。
- **(LB-OR)** $d \ge 1 \land \text{turn}(P)=\text{ATK} \land \forall m \in \text{Legal}_{\text{atk}}(P).\; \text{NoMate}_{\le d-1}(P \cdot m, \pi') \implies \text{NoMate}_{\le d}(P, \pi)$。
- **(LB-AND)** $d \ge 1 \land \text{turn}(P)=\text{DEF} \land \exists m \in \text{Legal}_{\text{def}}(P).\; \text{NoMate}_{\le d-1}(P \cdot m, \pi') \implies \text{NoMate}_{\le d}(P, \pi)$。

攻方手番の初期局面 $P_0$ において、偶数 $b$（または奇数 $d = b-1$ に対し $\text{NoMate}_{\le d}(P_0, \pi_0)$）が証明されれば、基本モデルにおける最短詰み手数 $L^*(P_0)$ について
$$L^*(P_0) \ge d + 2 \quad (\text{攻方手番で } d \text{ が奇数の場合})$$
という**厳密な手数下界証明**が成立する。

### 3.4 無制限不詰み判定 $\text{NoMate}(P_0, \pi_0)$（玉方不変戦略）
無制限不詰みは有界不詰みと**本質的に異なる**。有界不詰みが「残り手数 0 到達」を葉として許容するのに対し、無制限不詰みは**玉方が無限に詰みを回避できる閉じた不変戦略（Defender Invariant Strategy）**の存在によって証明される。

局面集合 $W = W_{\text{OR}} \cup W_{\text{AND}}$（または経路履歴拡張状態集合 $\widetilde{W}$）と玉方選択写像 $\sigma: W_{\text{AND}} \to \text{Move}$ が以下をすべて満たすとき、$P_0 \in W_{\text{OR}}$ に対して $\text{NoMate}(P_0)$ が成立する：
1. **初期包含**: 初期状態 $s_0 \in W_{\text{OR}}$。
2. **OR 閉包（全攻方王手の網羅）**: 任意の $s = (P, \dots) \in W_{\text{OR}}$ と任意の $m \in \text{Legal}_{\text{atk}}(P)$ に対し、遷移先 $s' = s \cdot m$ は $W_{\text{AND}}$ に属するか、または履歴契約 $\mathcal{C}_{\text{hist}}$ 下の千日手終端（反復）である。
3. **AND 存在（合法逃れ手の選択）**: 任意の $s = (P, \dots) \in W_{\text{AND}}$ に対し、$\sigma(s) \in \text{Legal}_{\text{def}}(P)$ が存在し、遷移先 $s' = s \cdot \sigma(s)$ は $W_{\text{OR}}$ に属するか、または千日手終端である。
4. **詰み不在**: $W_{\text{AND}}$ のどの状態も詰み終端（$\text{Legal}_{\text{def}}(P) = \emptyset$）ではない。

> **重要**: 無制限不詰み戦略グラフでは**サイクル（千日手ループ）は正当な逃れ根拠**となるが、有界上限到達（`BOUND_EXHAUSTED`）や探索打ち切りを葉に含めることは**絶対に禁止**する。

---

## 4. 最短手数の確定条件

初期局面 $P_0$（攻方手番）における厳密最短手数 $L^*(P_0) = n$（$n \ge 1$、奇数）が数学的に確定するための必要十分条件は、以下の双方を独立検証器が受理（`VALID`）することである：
1. **手数上界証明**: `ValueUpperBoundCertificate`（または `MateCertificate`）により $\text{Mate}_{\le n}(P_0, \pi_0)$ が検証済み（$L^*(P_0) \le n$）。
2. **手数下界証明**:
   - $n = 1$ の場合: 1 手詰みより短い詰みは存在しないため自明に $L^*(P_0) \ge 1$。
   - $n \ge 3$ の場合: `ValueLowerBoundCertificate` により $\text{NoMate}_{\le n-2}(P_0, \pi_0)$ が検証済み（$L^*(P_0) \ge n$）。

片方のみ検証済みの場合、上界のみなら `strict_mate_upper_bound`（`[?, n]`）、下界のみなら未確定（`[lb, ?]`）とし、最短手数確定（`strict_mate_exact`）として扱ってはならない。

---

## 5. 千日手・経路依存性と DAG 共有の許容条件

DAG 共有は証明書サイズ削減に不可欠だが、**局面一致（$P_1 \equiv P_2$）だけを根拠に経路依存ノードを共有すると誤証明・誤反証を生む**。以下の規則を厳守する。

### 5.1 詰み証明 DAG（`MateCertificate` / `ValueUpperBoundCertificate`）の共有条件
1. **位置妥当性（Positional Validity）**: 共有ノード $v$ の部分 DAG は局面 $P(v)$ に対して全合法応手を網羅し、自身の内部にサイクルを含まないこと。
2. **手数上界の整合性**: $v$ の部分 DAG の最長パス長 $h(v)$ が、参照元の残り許容手数 $d_{\text{rem}}$ に対して $h(v) \le d_{\text{rem}}$ を満たすこと（共有ノードは異なる深さから参照され得るため、参照ごとに $d_{\text{rem}}$ を検査する）。
3. **履歴非再到達（History-Free Guarantee）**: 履歴契約 $\mathcal{C}_{\text{hist}}$ の下では、**根から葉へのすべての経路において既出局面への再到達がないこと**を保証しなければならない。
   - 位置妥当な DAG であっても、ある経路 $\pi_1$ では無反復だが別経路 $\pi_2$ では $v$ の配下に $\pi_2$ 中の祖先局面が現れる場合、その共有は履歴意味論上**不成立**である。
   - したがって独立検証器は、DAG 共有ノード $v$ の展開において「経路上の祖先集合 $\text{Rec}(\pi)$ に $v$ 以下の到達可能局面集合 $\text{Reach}(v)$ が交わらない」ことを検査する（または `proof_history` 検査として根からの全経路非再到達を検証する）。交差する場合は共有を拒否（`INVALID: HISTORY_REVISIT`）し、証明書生成側ではノードを複製・別経路へ展開する。

### 5.2 有界不詰み DAG（`ValueLowerBoundCertificate`）の共有条件
1. **残り手数 $d$ の包含**: 共有ノード $v$ が $\text{NoMate}_{\le d_v}(P)$ を証明しているとき、参照元の要求手数 $d_{\text{req}}$ に対して $d_{\text{req}} \le d_v$ であること。
2. **経路依存ノードの共有禁止**: 共有ノード $v$ の反証が `LB-Rep`（経路上の祖先局面 $P_{\text{anc}}$ への千日手再到達）に依存している場合、**$P_{\text{anc}}$ を履歴に含まない別経路から $v$ を共有してはならない**。
   - 形式的には、各ノード $v$ に依存祖先集合 $\text{Dep}(v)$（純粋反証なら $\emptyset$）を持たせ、共有参照は $\text{Dep}(v) \subseteq \text{Rec}(\pi)$ のときのみ許容する。$\text{Dep}(v) \neq \emptyset$ を追跡しない単純形式では、経路依存ノードは**共有禁止（木展開のみ）**とする。

### 5.3 無制限不詰み戦略（`NoMateCertificate`）の共有条件
- 状態キーが純粋局面 $P$（位置不変戦略）である場合、OR 閉包と AND 存在が全状態で成立していれば、任意のサイクルは玉方の正当な逃れとなるため局面単位での共有が数学的に健全である（`rust-tsume` `DisproofCertificate` と同一原理）。
- 履歴依存の戦略を使う場合は、状態キーを $(P, \text{history\_tag})$ に拡張し、閉包条件をその拡張状態空間上で検査する。

---

## 6. 検証中断と証明不成立の区別

独立検証器の返却状態 `VerificationStatus` は 3 値とする：
- **`VALID`**: すべての規則・合法手網羅性・手数境界・履歴条件・非循環性を完全に検証し通過した。
- **`INVALID`**: 構造破損、非合法手、玉方応手（または攻方王手）の欠落、不正終端、不正サイクル、手数境界違反、履歴再到達違反など、**証明の誤りを確定的に検出した**。
- **`UNKNOWN`**: 検証時のノード上限・時間上限・メモリ上限・外部停止フラグにより、検証が完了する前に中断した。

**禁止事項**: リソース不足（タイムアウト・メモリ上限・ノード上限・外部停止）を `INVALID` として報告してはならない。また、`UNKNOWN` や `INVALID` の結果を「証明済み」として公開してはならない。
