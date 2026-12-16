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
   - **駒保存則（`PRE-03a` vs `PRE-03b` の選択根拠）**: 単玉時は全残余駒を $H_{\text{def}}$ に補完するため、`PRE-03a`（全経路上で盤上＋持駒総和が一定）が常に成立する。双玉時において逆王手を含む応手では `PRE-03a`（実戦型駒保存）が自然だが、`PRE-03b`（`single_king` 相当の片側優越）との混在は双方向不等式破綻（`CNT-04`）を招く。よって Kagero 内部でも **`dual_king` 時は `PRE-03a`（全駒総和保存＋持駒優越無効／厳密一致のみ）** を採用し、`remaining` 補完時は SFEN 記載の玉方持駒との総和が $T(\text{pt})$ を超えない範囲で残余を玉方へ補完する。独立参照オラクル側でも `dual_king`（`PRE-03a`）比較時は S3=`exact`（厳密一致）かつ S5=`forbid`（持駒優越禁止）に固定する。
3. **`remaining` vs `explicit` 持駒解釈と矛盾検出**:
   - `remaining`: 玉（`King`）を除く各駒種 $\text{pt} \in \{\text{P, L, N, S, G, B, R}\}$ について、盤上駒と SFEN 明記持駒の合計 $S(\text{pt})$ に対し、$S(\text{pt}) > T(\text{pt})$ なら**不正局面（`INVALID: MALFORMED_HEADER_OR_SFEN`）**として拒否する。$S(\text{pt}) \le T(\text{pt})$ なら残余 $T(\text{pt}) - S(\text{pt})$ を玉方持駒へ補完する（玉は持駒に存在せず `single_king`/`dual_king` 不変条件で管理されるため補完対象外）。**注**: SFEN に玉方持駒が明記されている場合、その明記枚数を含めて $S(\text{pt}) \le T(\text{pt})$ を検査した上で残余を加算する（明記枚数が負や総数超過、または玉の持駒指定がある場合は不正局面）。
   - `explicit`: SFEN 明記の持駒のみをそのまま用い、残余補完を行わない（RT 初期パーサの挙動）。Kagero Phase 2 検証器は `explicit` プロファイルを受理せず、不正局面（`INVALID`）と区別して **`UNKNOWN (UNSUPPORTED_PROFILE)`** を返す。
4. **ルート局面 $P_0$ の初期正当性条件**:
   - $\text{turn}(P_0) = \text{ATK}$ であること。
   - 非手番側（玉方玉）が $P_0$ 開始時点で既に王手状態ではないこと。
   - 違反はプロファイル問題ではなく**不正局面（`INVALID: MALFORMED_HEADER_OR_SFEN`）**とする。
5. **後方互換性**: 既存 Phase 1 CLI（`--self-test`, `--sakui-mode`, 既存 `kagero_tsume` 単体実行）は引き続き `single_king` / `dual_king` + `remaining` で動作し、Phase 2 検証境界は `core.v1` 外部入出力と内部証明書検証を分離して後方互換性を維持する。

---

## 1.2 経路履歴を含む探索状態・初期履歴・千日手規則の分離（`BLK-01`, `BLK-02`）

#### 初期履歴（`initial_history_moves`）の合法性・再生・終端規定（5 条件）
履歴の起点局面を $P_{\text{start}}$ とし、`initial_history_moves` $= [m_1, \dots, m_r]$（$r \ge 0$）を $P_{\text{start}}$ から順方向に適用して局面列 $\pi_0 = [Q_0, Q_1, \dots, Q_r]$（$Q_0 = P_{\text{start}}$, $Q_r = P_0$）を得る。以下をすべて満たさない場合、証明書は **`INVALID (MALFORMED_HEADER_OR_SFEN / HISTORY_REVISIT)`** とする（独立参照オラクル `tsume_oracle` も同一の 5 条件を事前検査する）：
1. **合法性・再生可能性**: 各 $m_i$（$1 \le i \le r$）は一般将棋の合法手集合 $L_{\text{shogi}}(Q_{i-1}; R)$ に属し（非王手手も許容）、$Q_i = Q_{i-1} \cdot m_i$ が一意に再生可能であること。
2. **現在局面との一致**: 再生終端 $Q_r$ が証明ルート局面 $P_0$ と `ExactBoardKey` で一致し、かつ $P_0$ が 1.1 の初期正当性条件を満たすこと。
3. **接頭辞内の非終端性**: 接頭辞 $Q_0, \dots, Q_{r-1}$ の途中で詰み・ステイルメイト等の終端状態に達していてはならない。
4. **接頭辞内の既発千日手の禁止**: 履歴契約 $\mathcal{C}_{\text{hist}}$ 下で接頭辞内部に既に千日手が発生している場合（`ContractB` で $\exists 0 \le i < j < r.\; Q_i \equiv Q_j$、`ContractA` で $\exists 1 \le i < j < r.\; Q_i \equiv Q_j$、または実将棋 4 回千日手が接頭辞内で既に成立済み）は、詰み証明・有界不詰み証明（`ValueLowerBound`）・不詰み証明のいずれであっても **`INVALID (HISTORY_REVISIT)`** とする。
5. **終端 $Q_r = P_0$ での初回重複の扱い**: 重複が終端 $Q_r = P_0$ で初めて発生する場合（例: `ContractB` で $\exists 0 \le i < r.\; Q_i \equiv Q_r$、または `ContractA` で $\exists 1 \le i < r.\; Q_i \equiv Q_r$）に限り、詰み証明では **`INVALID (HISTORY_REVISIT)`**、有界不詰み証明ではルートノードが `REPETITION` 葉である場合のみ合法とする。

#### 4 つの規則・判定の厳格分離（`BLK-02`）
| 規則・機構 | 状態空間 | 終端（敗北／反則）条件 | 適用範囲 | 他規則との同値性・関係 |
| --- | --- | --- | --- | --- |
| **`ContractB`**（標準既定） | $(P, \pi)$ | $P_k \in \text{Rec}_B(\pi) = \{Q_0, \dots, Q_{k-1}\}$ | 履歴付き詰将棋ゲーム $\mathcal{G}_{\mathrm{hist}}^{(B)}$ | 空初期履歴＋連続王手下で `PerpetualCheck(4)` への**健全帰着（十分条件）** |
| **`ContractA`** | $(P, \pi)$ | $P_k \in \text{Rec}_A(\pi) = \{Q_1, \dots, Q_{k-1}\}$ | RT 互換比較用 | **`PerpetualCheck(4)` とは非同値**（`TV-09` / `ADV-05A`）。詰みでは `ContractB ⇒ ContractA` だが逆は偽 |
| **`PerpetualCheck(4)`** | $(P, \pi)$（出現回数写像） | 連続王手中の同一局面 4 回出現 | 実将棋規則（オラクル S2=4 相当） | 規則自体としては初回再到達と非同値（非空初期履歴・非王手手・`ContractA` で乖離）。オラクル S2=4 は連続王手要件を含む点で `contract_a` と区別される |
| **探索上の閉路除去**（`hand_ge` 等） | 探索スタック $(P, H)$ | `anc.black_hand >= cur.black_hand` 等 | `DfPnSolver` 内部探索のみ | **千日手終端規則ではない**（`ADV-06C` / `CNT-01`）。`REPETITION` 葉への変換禁止 |

#### 初回再到達を攻方失敗と扱える条件の再証明（`[PROVEN]`）
定理（連続王手環境での初回再到達の健全帰着）：
前提条件 **(a)** `history_contract == ContractB`、**(b)** `initial_history_moves == []`（空初期履歴、したがって $\pi_0 = [P_0]$ に重複なし）、**(c)** すべての攻方着手は王手である（連続王手環境）の下で、以下のいずれかが成立する場合を考える。
- **Case 1（玉方が閉じた位置不変の逃れ戦略 $\sigma$ に従う場合）**: 玉方が全攻方着手に対して詰みを許さず `ExactBoardKey` のみに依存する位置不変戦略 $\sigma$（`NoMateCertificate` が与える閉じた戦略グラフ）に従うならば、有限状態空間 $S$ 上で詰みを回避し続ける任意の攻方（履歴依存戦略を含む）は、鳩の巣原理により高々 $3|S| + 1$ プライ以内にいずれかの局面を 4 回出現させざるを得ず、連続王手により `PerpetualCheck(4)` で攻方反則負けとなる。すなわち、`NoMate` 判定において `ContractB` 下の位置不変戦略存在は `PerpetualCheck(4)` 下での不詰みの十分条件である。
- **Case 2（単一の閉路区間での強制反復：双方の位置不変戦略）**: 探索木上の単一経路 $\pi$ で $P_k \equiv P_j$（$j < k$）が観測されただけでは、攻方が 2 回目の $P_j$ 到達時に別手 $m' \neq m_1$ を選んで詰ませる可能性があるため（攻方履歴依存性の反例）、単一経路の初回再到達のみから攻方敗北を導くには **攻方・玉方双方が位置不変戦略に従う** か、**全攻方分岐において位置不変戦略 $\sigma$ で再び閉路へ誘導可能である（Case 1）** ことが必要となる。
- **非空初期履歴で崩れる理由**: $r > 0$ で初期履歴に既に重複や非王手手が含まれる場合、$j < r$ への初回再到達は必ずしも「連続王手のみによる 4 回出現」を意味しない。
- **実装契約の境界**: 上記以外の未証明の同値性（特に `ContractA ⇔ PerpetualCheck(4)`、`hand_ge ⇔ REPETITION`、および攻方が履歴依存し得る場面での単一閉路のみによる勝敗確定）は実装契約に一切含めない。

---

## 2. 合法手集合と終端条件

局面 $P$ における合法手集合 $\text{Legal}(P)$ は手番およびルールセット $R$ に応じて以下で定義される。
- **攻方手番 ($\text{turn} = \text{ATK}$)**:
  $$\text{Legal}_{\text{atk}}(P) = \{\, m \mid m \in L_{\text{shogi}}(P; R) \land \text{InCheck}(P \cdot m) \,\}$$
  （$L_{\text{shogi}}(P; R)$ には二歩・行き所のない駒・自玉王手放置に加え、$R.\text{uchifuzume} = \text{forbidden}$ に基づく打ち歩詰め禁止の除外が含まれる）。
- **玉方手番 ($\text{turn} = \text{DEF}$、前提: $\text{InCheck}(P)$)**:
  $$\text{Legal}_{\text{def}}(P) = \{\, m \mid m \in L_{\text{shogi}}(P; R) \land \neg\text{InCheck}(P \cdot m) \,\}$$

### 終端条件と $d = 0$ 時の判定優先順位
1. **詰み終端 (`MATED`)**: $\text{turn}(P) = \text{DEF} \land \text{InCheck}(P) \land \text{Legal}_{\text{def}}(P) = \emptyset \land P \notin \text{Rec}(\pi)$。
2. **千日手終端 (`REPETITION`)**: 履歴契約 $\mathcal{C}_{\text{hist}}$ の下で $P \in \text{Rec}(\pi)$。
3. **王手なし終端 (`NO_CHECKS`)**: $\text{turn}(P) = \text{ATK} \land \text{Legal}_{\text{atk}}(P) = \emptyset$。
4. **有界手数上限終端 (`BOUND_EXHAUSTED`)**: 残り許容手数 $d = 0$ かつ詰み終端・千日手終端・王手なし終端のいずれでもない状態（$\text{turn}(P) = \text{ATK} \land \text{Legal}_{\text{atk}}(P) \neq \emptyset$、または $\text{turn}(P) = \text{DEF} \land \text{InCheck}(P) \land \text{Legal}_{\text{def}}(P) \neq \emptyset$）。
- **$d = 0$ 時の終端優先順位**: 独立参照オラクルの S8=`rep_first` と整合し、**`MATED` $\to$ `REPETITION` $\to$ `NO_CHECKS` $\to$ `BOUND_EXHAUSTED`** の順で判定する（`NO_CHECKS` と `REPETITION` が両方成立する局面がある場合は `REPETITION` 優先でもともに `SatBound::Infinite` となるため `proven_lb` 値は不変）。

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

### 4.2 飽和算術（`SatBound`）の厳密定義とオラクルとの対応
`proven_lb(v)` の計算において、`UINT32_MAX` をそのまま「無限大」とみなすと、`bound_plies = UINT32_MAX` の検査時に有限上限との区別が失われる危険がある（`ADV-08D`）。よって検証器内部では以下の直和型 `SatBound` を用いる：
```
SatBound := Infinite | Finite(uint32_t value)   // ただし Finite の値域は 0 ..= UINT32_MAX - 1
```
- **定数**: `BOUND_EXHAUSTED` $\mapsto \text{Finite}(0)$、`NO_CHECKS` / `REPETITION` $\mapsto \text{Infinite}$。
- **加算 `sat_add1(b)`**: `Infinite` $\mapsto$ `Infinite`; `Finite(x)` で $x < \text{UINT32\_MAX} - 1$ なら `Finite(x + 1)`、$x = \text{UINT32\_MAX} - 1$ なら検証予算超過・表現上限として `UNKNOWN (VERIFY_BOUND_OVERFLOW)`（決して `Infinite` へ昇格させない）。
- **集約**: `ATTACK_ALL` は $\min_c \text{proven\_lb}(c)$ に対して `sat_add1`、`DEFEND_CHOICE` は唯一子に対して `sat_add1`（`Infinite` は `Finite(_)` より常に大）。
- **閾値判定（`SatBound` 最終裁定・案 1 確定）**: `bound_plies` $d$ は `ValueLowerBound` で `0 <= d <= UINT32_MAX - 1`（`ValueUpperBound` では奇数 `1 <= d <= UINT32_MAX - 2`）に制限する（超過ヘッダは `MALFORMED_HEADER_OR_SFEN`）。各状態の `proven_lb(P)` は「$P$ から少なくとも $k + 1$ 手以上詰まない（`Finite(k) ⇔ L*(P) >= k + 1`、ただし `Finite(0)` は「現在局面 $P$ がまだ詰んでいない（`¬IsMated(P)`）」）」を表す。したがって `BOUND_EXHAUSTED` 葉には **玉方手番時の `¬IsMated`（`Legal_def(P) != ∅`）検査を必須**とし、ルート閾値判定は包含境界 **`proven_lb(root) >= Finite(d)`**（`Infinite` なら常に真、`Finite(x)` なら `x >= d`）を用いる。D1 識別反例 `NAT-BE-01` / `BOUNDARY-SB-01`（`INVALID / INVALID_TERMINAL`）および D2 識別反例 `NAT-BE-02` / `BOUNDARY-SB-02`（`VALID / NONE`）により、Lean 4 形式化（`thm_17_guarded_lb_root_soundness`）・独立オラクル・C++ 検証器実装との 4 系統完全整合を確認済み。これにより `Finite` の飽和が無限大に化ける誤判定を完全に排除する。
- **オラクル状態との対応（S7=`check_only` 時）**: `tsume_oracle` における `BOUNDED_NO_MATE(d)`（全探索木が深さ $d$ に達するか全分岐が詰まない状態で終了）は `SatBound::Finite(d)` 以上の下界（$\ge d$）に対応し、`UNBOUNDED_NO_MATE`（$d$ に達する前に全分岐が `NO_CHECKS` または千日手終端で閉じた場合）は `SatBound::Infinite` に対応する。

---

## 5. DAG 検証アルゴリズムと計算量解析（`BLK-05`）

### 5.1 詰み DAG の `AncUnion` と `Reach` による検証条件
固定された非巡回 DAG $G = (V, E, \text{root})$ と各ノード $v \in V$ の束縛状態 $\lambda(v) = \text{node\_state}[v]$（`ExactBoardKey`）に対し、
- $\text{AncUnion}(v)$: 履歴契約 $\mathcal{C}_{\text{hist}}$ の下で、$\text{root}$ から $v$ へ至る**すべての有向パス**上の記録対象祖先（`ContractB` では初期履歴 $\text{Rec}_B(\pi_0) = \{Q_0, \dots, Q_{r-1}\}$ および `root` を含む真の祖先、`ContractA` では $Q_0$（空初期履歴時は `root` 自体）を除外した $\text{Rec}_A(\pi_0) = \{Q_1, \dots, Q_{r-1}\}$ および $Q_0$ 以外の真の祖先）に現れる `ExactBoardKey` の和集合。
- $\text{Reach}(v)$: $\{\lambda(v)\} \cup \bigcup_{(v, w) \in E} \text{Reach}(w)$（$v$ から到達可能な全子孫の `ExactBoardKey` 集合）。

**必要十分条件定理（`DAG_VALIDATION_THEOREM`、`[PROVEN]`）**:
> 履歴契約 $\mathcal{C}_{\text{hist}}$ の下で定義された $\text{AncUnion}(v)$ に対し、任意の DAG においてすべての根葉パスが契約上の履歴再到達を持たないことと、すべてのノード $v \in V$ で $\lambda(v) \notin \text{AncUnion}(v)$（$\text{ContractB}$ 等で $\text{AncUnion}(v)$ が全祖先へ単調引き継がれる場合は $\text{AncUnion}(v) \cap \text{Reach}(v) = \emptyset$ と等価）が成り立つことは**必要十分**である。

### 5.2 正規化によって保存される性質と適用範囲
- **単一局面正規化（1 `ExactBoardKey` $\leftrightarrow$ 1 `NodeId`）**: 詰み DAG において同一 `ExactBoardKey` を複数ノードへ分裂させない正規化を行うと、任意の有向パス上のノード列は相異なる `ExactBoardKey` を持つ。したがって、`ContractB` の空初期履歴（$\text{Rec}_B(\pi_0) = \emptyset$）の下では**DAG 内部の祖先重複は非巡回性のみから構造上不可能**となる（一方 `ContractA` ではルート $v_0$ への再到達が合法となり得るため、線形最適化の適用対象は **`ContractB` かつ `initial_history_moves == []`** のみに限定する）。
- **複数履歴合流・非空初期履歴・`ContractA` の扱い**: 複数経路から共有ノード $v$ へ合流する場合、ある経路でのみ再到達するケースを逃さないため、検証器は以下の手順を明示実行する：
  1. **`ContractB` かつ `initial_history_moves == []`** かつ全ノードが相異なる `ExactBoardKey`（単一局面正規化済み）であることを線形マップで確認できた場合: 非巡回性検査のみで全経路無再到達が確定する。
  2. 上記以外（非単一正規化、`initial_history_moves != []`、または `ContractA`）の場合:
     - 初期履歴 $\text{Rec}(\pi_0)$ に含まれる局面が DAG 内の任意ノード $\lambda(v)$（`ContractA` で `r == 0` の場合は $v_0$ を除く）に現れないことを検査し、さらにトポロジカル順で $\text{AncUnion}(v)$ を伝播（`ContractA` かつ `r == 0` の場合は $v_0$ の $\lambda(v_0)$ を $\text{AncUnion}$ に注入しない）して $\lambda(v) \notin \text{AncUnion}(v)$ を検査する（`VerifyBudget` 超過時は `UNKNOWN`）。

### 5.3 計算量解析（正確な上界の明示）
1 `ExactBoardKey` の比較・ハッシュコストを $|K| = O(1)$（固定長 9×9 盤面＋持駒）、頂点数を $|V|$、辺数を $|E|$、初期履歴長を $r = |\pi_0|$ とする。
- **一般 DAG（集合伝播）**: 各ノードが最大 $|V| + r$ 要素の集合を持つため、最悪時間計算量は $O((|V| + |E|) \cdot (|V| + r) \cdot |K|)$、補助記憶量は $O(|V| \cdot (|V| + r) \cdot |K|)$ となる（**無条件 $O(|V|)$ ではない**）。
- **単一局面正規化＋空初期履歴時（`r = 0`、`ContractB`）**: 状態マップで各 $\lambda(v)$ の一意性を検査し非巡回 DFS を行うのみで済むため、**時間 $O((|V| + |E|) \cdot |K|)$、補助記憶 $O(|V| \cdot |K|)$** となる。
- **非空初期履歴＋単一局面正規化時（`ContractB`）**: $\text{Rec}_B(\pi_0)$ との照合 $O((|V| + r) \cdot |K|)$ を加え、**時間 $O((|V| + |E| + r) \cdot |K|)$** となる。
- したがって仕様上、一般非正規化 DAG では集合伝播の上界 $O((|V| + |E|)(|V| + r)|K|)$ を認め、メモリ・時間超過時は `VerifyBudget` により確実に `UNKNOWN` を返す設計とする。

### 5.4 有界不詰み DAG の `REPETITION` 文脈依存性と `Dep(v)` 検証
- `REPETITION` 葉は「その葉へ到達した経路の真の祖先 $\text{Rec}(\pi)$ に $\lambda(v)$ が含まれる」という**経路文脈依存**の規則である。
- `Dep(v)` は各ノード $v \in V$ に対して以下の通り帰納的に定義される：
  $$\text{Dep}(v) = \begin{cases} \emptyset & v \text{ が } \texttt{BOUND\_EXHAUSTED} \text{ または } \texttt{NO\_CHECKS} \text{ 葉} \\ \{\lambda(v)\} & v \text{ が } \texttt{REPETITION} \text{ 葉} \\ \bigcup_{(v, w) \in E} \text{Dep}(w) & v \text{ が内部ノード（}\texttt{ATTACK\_ALL} \text{ または } \texttt{DEFEND\_CHOICE}\text{）} \end{cases}$$
- `ValueLowerBoundCertificate` では、検証器がボトムアップで $\text{Dep}(v)$ と `proven_lb(v)`（`SatBound`）を算出し、以下を強制する：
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
