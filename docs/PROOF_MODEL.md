# Kagero-Tsume Phase 2 数学的証明モデル（PROOF_MODEL — 改訂候補）

本書は、Kagero-Tsume Phase 2（証明基盤の整備）における**探索器非依存・TT非依存の数学的証明モデル**を定義する。
Phase 2 の対象は**無駄合排除を導入しない基本モデル $\mathcal{M}_0$**（全合法着手を 1 手として計数する厳密強制詰みモデル）であり、無駄合除外・作意導出は Phase 3 の責務として本モデルの証明規則へ混入させない。

---

## 1. 探索状態・プロファイル・初期正当性

### 1.1 局面 $P$、プロファイル、持駒解釈と矛盾検出
局面 $P = (B, H_{\text{atk}}, H_{\text{def}}, \text{turn}, R)$ は以下の組で定義される。
- $B$: 9×9 盤面上の駒配置（先手・後手の区別、成・不成を含む）。
- $H_{\text{atk}}, H_{\text{def}}$: 攻方・玉方の持駒多重集合。各駒種 $\text{pt}$ の標準総枚数上限 $T(\text{pt})$ は（歩 18、香・桂・銀・金 4、角・飛 2、玉は各軍最大 1）とする。
- $\text{turn} \in \{\text{ATK}, \text{DEF}\}$: 手番。
- $R$: 適用ルールセット（`king_mode`, `defender_hand_mode`, `history_contract`, `mudaai_mode`, `uchifuzume`）。

局面の同値性 $P_1 \equiv P_2$ は $(B, H_{\text{atk}}, H_{\text{def}}, \text{turn})$ の**完全一致（`ExactBoardKey`）**で定義する。Zobrist ハッシュ一致のみによる同値判定は独立検証器では禁止する。

#### 共通 Core (`core.v1`) と Kagero 内部対応範囲の分離（`BLK-03`）
| 項目 | 外部共通プロファイル `core.v1` | Kagero Phase 2 内部対応範囲 | 非対応時の判定 |
| --- | --- | --- | --- |
| `king_mode` | **`single_king` のみ** | `single_king` および `dual_king` | `core.v1` 側で `dual_king` は `UNKNOWN (UNSUPPORTED_PROFILE)` |
| `defender_hand_mode` | **`remaining` のみ** | `remaining` のみ | `explicit` は `UNKNOWN (UNSUPPORTED_PROFILE)` |
| `history_contract` | **`contract_b` のみ** | `contract_b`（既定）および `contract_a`（比較検証用） | 未知契約は `UNKNOWN (UNSUPPORTED_PROFILE)` |
| `mudaai_mode` | `none_base_model` | `none_base_model` | Phase 3 以降は `UNKNOWN (UNSUPPORTED_PROFILE)` |
| `uchifuzume` | `forbidden` | `forbidden` | — |

#### 単玉・双玉の不変条件および `remaining` / `explicit` 持駒解釈
1. **`single_king` 不変条件**: 盤上に玉方玉が正確に 1 枚存在し、攻方玉は存在しない（0 枚）。
2. **`dual_king` 不変条件**: 盤上に攻方玉・玉方玉がそれぞれ正確に 1 枚ずつ存在する。
   - **駒保存則（`PRE-03a` vs `PRE-03b` の選択根拠）**: 単玉時は全残余駒を $H_{\text{def}}$ に補完するため、`PRE-03a`（全経路上で盤上＋持駒総和が一定）が常に成立する。双玉時において逆王手を含む応手では `PRE-03a`（実戦型駒保存）が自然だが、`PRE-03b`（`single_king` 相当の片側優越）との混在は双方向不等式破綻（`CNT-04`）を招く。よって Kagero 内部でも **`dual_king` 時は `PRE-03a`（全駒総和保存＋持駒優越無効／厳密一致のみ）** を採用し、`remaining` 補完時は SFEN 記載の玉方持駒との総和が $T(\text{pt})$ を超えない範囲で残余を玉方へ補完する。
3. **`remaining` vs `explicit` 持駒解釈と矛盾検出**:
   - `remaining`: 盤上駒と SFEN 明記持駒の合計 $S(\text{pt})$ に対し、$S(\text{pt}) > T(\text{pt})$ なら**不正局面（`INVALID: MALFORMED_HEADER_OR_SFEN`）**として拒否する。$S(\text{pt}) \le T(\text{pt})$ なら残余 $T(\text{pt}) - S(\text{pt})$ を玉方持駒へ補完する。**注**: SFEN に玉方持駒が明記されている場合、その明記枚数を含めて $S(\text{pt}) \le T(\text{pt})$ を検査した上で残余を加算する（明記枚数が負や総数超過の場合は不正局面）。
   - `explicit`: SFEN 明記の持駒のみをそのまま用い、残余補完を行わない（RT 初期パーサの挙動）。Kagero Phase 2 検証器は `explicit` プロファイルを受理せず、不正局面（`INVALID`）と区別して **`UNKNOWN (UNSUPPORTED_PROFILE)`** を返す。
4. **ルート局面 $P_0$ の初期正当性条件**:
   - $\text{turn}(P_0) = \text{ATK}$ であること。
   - 非手番側（玉方玉）が $P_0$ 開始時点で既に王手状態ではないこと。
   - 違反はプロファイル問題ではなく**不正局面（`INVALID: MALFORMED_HEADER_OR_SFEN`）**とする。
5. **後方互換性**: 既存 Phase 1 CLI（`--self-test`, `--sakui-mode`, 既存 `kagero_tsume` 単体実行）は引き続き `single_king` / `dual_king` + `remaining` で動作し、Phase 2 検証境界は `core.v1` 外部入出力と内部証明書検証を分離して後方互換性を維持する。

---

### 1.2 経路履歴を含む探索状態・初期履歴・千日手規則の分離（`BLK-01`, `BLK-02`）

#### 初期履歴（`initial_history_moves`）の合法性・再生・終端規定
履歴の起点局面を $P_{\text{start}}$ とし、`initial_history_moves` $= [m_1, \dots, m_r]$（$r \ge 0$）を $P_{\text{start}}$ から順方向に適用して局面列 $\pi_0 = [Q_0, Q_1, \dots, Q_r]$（$Q_0 = P_{\text{start}}$, $Q_r = P_0$）を得る。以下をすべて満たさない場合、証明書は **`INVALID (MALFORMED_HEADER_OR_SFEN / HISTORY_REVISIT)`** とする：
1. **合法性・再生可能性**: 各 $m_i$（$1 \le i \le r$）は一般将棋の合法手集合 $L_{\text{shogi}}(Q_{i-1})$ に属し（非王手手も許容）、$Q_i = Q_{i-1} \cdot m_i$ が一意に再生可能であること。
2. **現在局面との一致**: 再生終端 $Q_r$ が証明ルート局面 $P_0$ と `ExactBoardKey` で一致し、かつ $P_0$ が 1.1 の初期正当性条件を満たすこと。
3. **接頭辞内の終端・千日手発生済み履歴の扱い**: 接頭辞 $Q_0, \dots, Q_{r-1}$ の途中で詰み・ステイルメイト等の終端状態に達していてはならない。また、履歴契約 $\mathcal{C}_{\text{hist}}$ 下で $\pi_0$ 自身が既に千日手を発生させている場合（例：`ContractB` で $\exists 0 \le i < j \le r.\; Q_i \equiv Q_j$、または実将棋 4 回千日手が既に成立済み）、`P_0` 上の詰み証明は **`INVALID (HISTORY_REVISIT)`** とし、有界不詰みでは `REPETITION` 条件との整合のみ許容する。

#### 4 つの規則・判定の厳格分離（`BLK-02`）
| 規則・機構 | 状態空間 | 終端（敗北／反則）条件 | 適用範囲 | 他規則との同値性・関係 |
| --- | --- | --- | --- | --- |
| **`ContractB`**（標準既定） | $(P, \pi)$ | $P_k \in \text{Rec}_B(\pi) = \{Q_0, \dots, Q_{k-1}\}$ | 履歴付き詰将棋ゲーム $\mathcal{G}_{\mathrm{hist}}^{(B)}$ | 空初期履歴＋連続王手下で `PerpetualCheck(4)` への**健全帰着（十分条件）** |
| **`ContractA`** | $(P, \pi)$ | $P_k \in \text{Rec}_A(\pi) = \{Q_1, \dots, Q_{k-1}\}$ | RT 互換比較用 | **`PerpetualCheck(4)` とは非同値**（`TV-09` / `ADV-05A`）。詰みでは `ContractB ⇒ ContractA` だが逆は偽 |
| **`PerpetualCheck(4)`** | $(P, \pi)$（出現回数写像） | 連続王手中の同一局面 4 回出現 | 実将棋規則 | 規則自体としては初回再到達と非同値（非空初期履歴・非王手手・`ContractA` で乖離） |
| **探索上の閉路除去**（`hand_ge` 等） | 探索スタック $(P, H)$ | `anc.black_hand >= cur.black_hand` 等 | `DfPnSolver` 内部探索のみ | **千日手終端規則ではない**（`ADV-06C` / `CNT-01`）。`REPETITION` 葉への変換禁止 |

#### 初回再到達を攻方失敗と扱える条件の再証明（`[PROVEN]`）
定理（連続王手環境での初回再到達の健全帰着）：
前提条件 **(a)** `history_contract == ContractB`、**(b)** `initial_history_moves == []`（空初期履歴、したがって $\pi_0 = [P_0]$ に重複なし）、**(c)** すべての攻方着手は王手である（連続王手環境）、**(d)** 玉方の各局面での選択が固定された戦略 $\sigma$（あるいは有限記憶戦略）に従う、の 4 条件が満たされるとする。このとき、探索木上の経路 $\pi$ で初めて $P_k \in \text{Rec}_B(\pi)$（ある $j < k$ で $P_k \equiv P_j$）が生じたならば、玉方は $j \to k$ の応手列 $\sigma(P_{j+1}), \sigma(P_{j+3}), \dots$ をそのまま反復適用する履歴依存戦略（あるいは $P_j \dots P_k$ 区間が同一局面周期であるため位置不変部分戦略）により、攻方に同一局面を 4 回出現させて `PerpetualCheck(4)` による攻方反則負けを強制できる。
- **非空初期履歴で崩れる理由**: $r > 0$ で初期履歴に既に重複や非王手手が含まれる場合、$j < r$ への初回再到達は必ずしも「連続王手のみによる 4 回出現」を意味しない。
- **戦略の履歴依存性に関する注記**: もし玉方が位置不変戦略 $\sigma$ ではなく経路依存的に異なる応手を選んでいた場合でも、$P_j$ 以降で同じ履歴サフィックスを繰り返す戦略をとれば 4 回出現を強制できる。ただしこれを位置不変戦略グラフ（`NoMateCertificate`）へ圧縮するには閉じた位置不変構造が必要となる。
- **実装契約の境界**: 上記以外の未証明の同値性（特に `ContractA ⇔ PerpetualCheck(4)` や `hand_ge ⇔ REPETITION`）は実装契約に一切含めない。

---

## 2. 合法手集合と終端条件

局面 $P$ における合法手集合 $\text{Legal}(P)$ は手番に応じて以下で定義される。
- **攻方手番 ($\text{turn} = \text{ATK}$)**:
  $$\text{Legal}_{\text{atk}}(P) = \{\, m \mid m \in L_{\text{shogi}}(P) \land \text{InCheck}(P \cdot m) \,\}$$
  （打ち歩詰め・二歩・行き所のない駒・自玉王手放置は $L_{\text{shogi}}(P)$ で除外済み）。
- **玉方手番 ($\text{turn} = \text{DEF}$、前提: $\text{InCheck}(P)$)**:
  $$\text{Legal}_{\text{def}}(P) = \{\, m \mid m \in L_{\text{shogi}}(P) \land \neg\text{InCheck}(P \cdot m) \,\}$$

### 終端条件
1. **詰み終端 (`MATED`)**: $\text{turn}(P) = \text{DEF} \land \text{InCheck}(P) \land \text{Legal}_{\text{def}}(P) = \emptyset \land P \notin \text{Rec}(\pi)$。
2. **王手なし終端 (`NO_CHECKS`)**: $\text{turn}(P) = \text{ATK} \land \text{Legal}_{\text{atk}}(P) = \emptyset$。
3. **千日手終端 (`REPETITION`)**: 履歴契約 $\mathcal{C}_{\text{hist}}$ の下で $P \in \text{Rec}(\pi)$。
4. **有界手数上限終端 (`BOUND_EXHAUSTED`)**: 残り許容手数 $d = 0$ かつ詰み終端でない状態（$\text{turn}(P) = \text{ATK}$、または $\text{turn}(P) = \text{DEF} \land \text{InCheck}(P) \land \text{Legal}_{\text{def}}(P) \neq \emptyset$）。

---

## 3. 6 種の命題の数学的定義と区別（`BLK-01`）

| # | 命題 | 記号 | 数学的意味 | 証明規則・必要条件 |
| :---: | --- | --- | --- | --- |
| **1** | **位置ゲーム強制詰み** | $\mathsf{Mate}_{\mathrm{pos}}(P_0)$ | 履歴反復を禁止しない位置ゲーム $\mathcal{G}_{\mathrm{pos}}(P_0)$ で攻方が有限手数内に勝利 | 空初期履歴かつ履歴再到達なしの詰み DAG なら $\mathsf{Mate}_{\mathrm{hist}} \implies \mathsf{Mate}_{\mathrm{pos}}$（逆は偽：`CE-01`） |
| **2** | **履歴付きゲーム強制詰み** | $\mathsf{Mate}_{\mathrm{hist}}(P_0, \pi_0)$ | 初期履歴 $\pi_0$ の下で $\text{Rec}(\pi)$ 再到達を避けつつ攻方が有限手数内に勝利 | `(M-Leaf)`, `(M-OR)`, `(M-AND)`（`Legal_def != ∅`）＋全経路無再到達 DAG |
| **3** | **位置不変戦略による不詰み** | $\mathsf{NoMate}_{\mathrm{pos}}(P_0)$ | 閉じた位置不変戦略 $(W_{\mathrm{OR}} \cup W_{\mathrm{AND}}, \sigma)$ が存在し、手数上限なく詰まない | `ATTACK_ALL`（`Legal_atk != ∅`）, `DEFEND_CHOICE`, `NO_CHECKS` のみ（`REPETITION`/`BOUND_EXHAUSTED` 禁止）。**`initial_history_moves == []` 前提** |
| **4** | **履歴条件付き不詰み** | $\mathsf{NoMate}_{\mathrm{hist}}(P_0, \pi_0)$ | 初期履歴 $\pi_0$ に条件付けられたゲーム $\mathcal{G}_{\mathrm{hist}}(P_0, \pi_0)$ での不詰み | 一般に位置不変戦略へ還元不能（`THM-01`, `ADV-05D`）。Phase 2 の `NoMateCertificate` 対象外（`UNKNOWN` 扱い） |
| **5** | **有界手数内の不詰み** | $\mathsf{NoMate}_{\le d}(P_0, \pi_0)$ | 履歴 $\pi_0$ の下で $d$ 手以内には詰まない | `(LB-Zero)`, `(LB-Rep)`, `(LB-NoCheck)`, `(LB-OR)`（**`Legal_atk != ∅` 必須**）, `(LB-AND)` |
| **6** | **最短性の証明** | $L^*_{\mathrm{pos}}(P_0) = n$ vs $L^*_{\mathrm{hist}}(P_0, \pi_0) = n$ | 最小詰み手数が $n$（奇数）であることの確定 | **(a)** `Mate_<=n(P_0, pi_0)` が `VALID` かつ **(b)** $n=1$ または `NoMate_<=(n-2)(P_0, pi_0)` が `VALID`。<br>**`strict_mate_exact`（位置的最短 $L^*_{\mathrm{pos}}$）は `initial_history_moves == []` の場合のみ確定可**。非空時は `conditional_on_initial_history` として区別する。 |

### 非空初期履歴におけるルート同値性の正確な表現
- **`THM-02`（空初期履歴のルート同値性）**: $\pi_0 = [P_0]$（`initial_history_moves == []`）かつ `ContractB` のとき、$\mathcal{G}_{\mathrm{pos}}(P_0)$ と $\mathcal{G}_{\mathrm{hist}}(P_0, [P_0])$ の最短強制詰み手数 $L^*$ は一致する（`[PROVEN]`）。
- **非空初期履歴の非同値性**: $\pi_0$ が非空（$r \ge 1$）のとき、ルート同値性が成立しない場合が**存在する**（$\exists (P_0, \pi_0).\; L^*_{\mathrm{hist}}(P_0, \pi_0) \neq L^*_{\mathrm{pos}}(P_0)$、`THM-01` / `ADV-05D`）。（「常に成立しない」のではなく「一般には成立が保証されない」ため、無条件昇格を禁止する。）

---

## 4. 有界不詰み DAG の空虚真排除と飽和算術（`BLK-05`）

### 4.1 `ATTACK_ALL` の空虚真排除
- 攻方手番で $\text{Legal}_{\text{atk}}(P) = \emptyset$ の局面を `ATTACK_ALL`（辺 0 本）として表現し、`min_{c ∈ ∅} proven_lb(c)` の空虚真により不正通過させることを禁止する。
- 仕様規則: **`ATTACK_ALL` は $\text{Legal}_{\text{atk}}(P) \neq \emptyset$（`edges.size() >= 1`）を必須条件**とし、$\text{Legal}_{\text{atk}}(P) = \emptyset$ の終端は必ず専用ノード種別 **`NO_CHECKS`** で処理しなければならない（違反は `INVALID: MISSING_BRANCH` / `INVALID_TERMINAL`）。

### 4.2 飽和算術（`SatBound`）の厳密定義
`proven_lb(v)` の計算において、`UINT32_MAX` をそのまま「無限大」とみなすと、`bound_plies = UINT32_MAX` の検査時に有限上限との区別が失われる危険がある（`ADV-08D`）。よって検証器内部では以下の直和型 `SatBound` を用いる：
```
SatBound := Infinite | Finite(uint32_t value)   // ただし Finite の値域は 0 ..= UINT32_MAX - 1
```
- **定数**: `BOUND_EXHAUSTED` $\mapsto \text{Finite}(0)$、`NO_CHECKS` / `REPETITION` $\mapsto \text{Infinite}$。
- **加算 `sat_add1(b)`**: `Infinite` $\mapsto$ `Infinite`; `Finite(x)` で $x < \text{UINT32\_MAX} - 1$ なら `Finite(x + 1)`、$x = \text{UINT32\_MAX} - 1$ なら検証予算超過・表現上限として `UNKNOWN (VERIFY_MEMORY_LIMIT / BOUND_OVERFLOW)`（決して `Infinite` へ昇格させない）。
- **集約**: `ATTACK_ALL` は $\min_c \text{proven\_lb}(c)$ に対して `sat_add1`、`DEFEND_CHOICE` は唯一子に対して `sat_add1`（`Infinite` は `Finite(_)` より常に大）。
- **閾値判定**: `bound_plies` $d$ は `0 <= d <= UINT32_MAX - 1` に制限する（超過ヘッダは `MALFORMED_HEADER_OR_SFEN`）。比較 `proven_lb(v) >= Finite(d)` は `Infinite` なら常に真、`Finite(x)` なら `x >= d`。これにより `Finite` の飽和が無限大に化ける誤判定を完全に排除する。

---

## 5. DAG 検証アルゴリズムと計算量解析（`BLK-05`）

### 5.1 詰み DAG の `AncUnion` と `Reach` による検証条件
固定された非巡回 DAG $G = (V, E, \text{root})$ と各ノード $v \in V$ の束縛状態 $\lambda(v) = \text{node\_state}[v]$（`ExactBoardKey`）に対し、
- $\text{AncUnion}(v)$: $\text{root}$ から $v$ へ至る**すべての有向パス**上の真の祖先（初期履歴の記録済み集合 $\text{Rec}(\pi_0)$ を含む）に現れる `ExactBoardKey` の和集合。
- $\text{Reach}(v)$: $\{\lambda(v)\} \cup \bigcup_{(v, w) \in E} \text{Reach}(w)$（$v$ から到達可能な全子孫の `ExactBoardKey` 集合）。

**必要十分条件定理（`DAG_VALIDATION_THEOREM`、`[PROVEN]`）**:
> 任意の DAG において、すべての根葉パスが履歴再到達を持たないことと、すべてのノード $v \in V$ で $\text{AncUnion}(v) \cap \text{Reach}(v) = \emptyset$（等価的に、すべての $v \in V$ で $\lambda(v) \notin \text{AncUnion}(v)$）が成り立つことは**必要十分**である。

### 5.2 正規化によって保存される性質と適用範囲
- **単一局面正規化（1 `ExactBoardKey` $\leftrightarrow$ 1 `NodeId`）**: 詰み DAG において同一 `ExactBoardKey` を複数ノードへ分裂させない正規化を行うと、任意の有向パス上のノード列は相異なる `ExactBoardKey` を持つ。したがって、非巡回性と空初期履歴（$\text{Rec}(\pi_0) = \emptyset$）の下では**DAG 内部の祖先重複は非巡回性のみから構造上不可能**となる。
- **複数履歴合流・非空初期履歴の扱い**: 複数経路から共有ノード $v$ へ合流する場合、ある経路でのみ再到達するケースを逃さないため、検証器は（正規化の有無を信頼せず）以下の手順を明示実行する：
  1. `initial_history_moves == []` かつ全ノードが相異なる `ExactBoardKey`（単一局面正規化済み）であることを線形マップで確認できた場合: 非巡回性検査のみで全経路無再到達が確定する。
  2. 非単一正規化または `initial_history_moves != []` の場合:
     - 初期履歴 $\text{Rec}(\pi_0)$ に含まれる局面が DAG 内の任意ノード $\lambda(v)$ に現れないこと（$\forall v \in V.\; \lambda(v) \notin \text{Rec}(\pi_0)$）を検査し、さらにトポロジカル順で $\text{AncUnion}(v)$ を伝播して $\lambda(v) \notin \text{AncUnion}(v)$ を検査する（`VerifyBudget` 超過時は `UNKNOWN`）。

### 5.3 計算量解析（正確な上界の明示）
1 `ExactBoardKey` の比較・ハッシュコストを $|K| = O(1)$（固定長 9×9 盤面＋持駒）、頂点数を $|V|$、辺数を $|E|$、初期履歴長を $r = |\pi_0|$ とする。
- **一般 DAG（集合伝播）**: 各ノードが最大 $|V| + r$ 要素の集合を持つため、最悪時間計算量は $O((|V| + |E|) \cdot (|V| + r) \cdot |K|)$、補助記憶量は $O(|V| \cdot (|V| + r) \cdot |K|)$ となる（**無条件 $O(|V|)$ ではない**）。
- **単一局面正規化＋空初期履歴時（`r = 0`）**: 状態マップで各 $\lambda(v)$ の一意性を検査し非巡回 DFS を行うのみで済むため、**時間 $O((|V| + |E|) \cdot |K|)$、補助記憶 $O(|V| \cdot |K|)$** となる。
- **非空初期履歴＋単一局面正規化時**: $\text{Rec}(\pi_0)$ との照合 $O((|V| + r) \cdot |K|)$ を加え、**時間 $O((|V| + |E| + r) \cdot |K|)$** となる。
- したがって仕様上、一般非正規化 DAG では集合伝播の上界 $O((|V| + |E|)(|V| + r)|K|)$ を認め、メモリ・時間超過時は `VerifyBudget` により確実に `UNKNOWN` を返す設計とする。

### 5.4 有界不詰み DAG の `REPETITION` 文脈依存性と `Dep(v)` 検証
- `REPETITION` 葉は「その葉へ到達した経路の真の祖先 $\text{Rec}(\pi)$ に $\lambda(v)$ が含まれる」という**経路文脈依存**の規則である。
- したがって `ValueLowerBoundCertificate` では、検証器がボトムアップで $\text{Dep}(v)$（`REPETITION` 葉なら $\{\lambda(v)\}$、その他葉なら $\emptyset$、内部ノードなら $\bigcup_c \text{Dep}(c)$）と `proven_lb(v)`（`SatBound`）を算出し、
  1. `path_dependent == false` なのに $\text{Dep}(v) \neq \emptyset$ である偽装を拒否（`INVALID: PATH_DEPENDENT_SHARING`）。
  2. $\text{Dep}(v) \neq \emptyset$ のノードの入次数 $> 1$ の共有を拒否（`INVALID: PATH_DEPENDENT_SHARING`）。
  3. 実際の DFS 到達時に `REPETITION` 葉で $\lambda(v) \in \text{Rec}(\pi)$ を直接確認する。
- 一方、`NoMateCertificate` では `REPETITION` 葉および `BOUND_EXHAUSTED` 葉を全面禁止し、閉じた位置不変戦略のみを受理する。

---

## 6. 検証中断と証明不成立の区別

独立検証器の返却状態 `VerificationStatus` は 3 値とする：
- **`VALID`**: すべての規則・合法手網羅性・手数境界・履歴条件・非循環性・状態一致を予算内で通過した。
- **`INVALID`**: 構造破損、非合法手、分岐欠落・重複、不正終端、不正サイクル、境界違反、履歴再到達違反、経路依存共有違反、状態不一致、孤立ノードなど、証明の誤りを確定的に検出した。
- **`UNKNOWN`**: 検証時のノード上限・時間上限・メモリ上限・外部停止フラグ・内部表現上限、または未対応プロファイル／規則により検証を完了できなかった。
