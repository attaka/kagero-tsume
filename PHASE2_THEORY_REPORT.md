# Kagero詰将棋エンジン Phase 2 独立数学研究報告書（改訂版 v4・最終厳密化）
## 経路履歴付き状態空間における詰み・不詰み・最短性および検証可能証明体系の厳密定式化

- **担当**: 独立数学研究担当（GMN-01）
- **対象モデル**: 無駄合排除を行わない基本詰将棋モデル $\mathcal{M}_0$（全合法着手を 1 手と計数）
- **位置づけ**: Phase 2 正式仕様に対する独立した数学的基礎理論、実装契約、検証器拒絶テスト仕様、および主任エージェント策定仕様（GMN-00）と共通証明書プロトコル（GMN-03）・検証テスト（GMN-02）・設計/実装（GMN-04）との独立突合監査
- **関連成果物（v4 提出物および v3 補遺報告書群）**:
  1. `PHASE2_THEORY_REPORT.md`（本報告書 v4）
  2. `THEOREM_DEPENDENCY_GRAPH.md`（全定理・補題・定義・契約・仮定の依存DAGと証明状態分類）
  3. `THEOREM_ASSUMPTION_MATRIX.md`（TASK-06: `THM-REP-02` 完全形式化・勝敗/手数分離証明・`ASM-REP-01..04` 独立性・適用前提マトリクス）
  4. `MACHINE_CHECKABLE_CONTRACTS.md`（TASK-08/09: DAG検証論理階層・`AncUnion` 最悪計算量・OOM/予算超過契約・TT契約 `M1..M8`/`N1..N6`/`L1..L6` 機械判定述語）
  5. `PHASE2_FORMALIZATION_REPORT.md` + `formal/KageroPhase2.lean`（TASK-11: Lean 4 形式検証可能性調査と最小独立形式モデル）
  6. `PHASE2_MATHEMATICAL_ACCEPTANCE.md`（Phase 2 数学基盤の最終受入判定・残存未解決境界・監査チェックリスト）
  7. `counterexamples/ghi_counterexamples.json` + `scripts/verify_counterexamples.py`（TASK-07: 独立 $\mathcal{M}_0$ オラクルおよび再現スクリプト）
  - （v3 補遺群）: `REPETITION_EQUIVALENCE_THEOREM.md`、`DAG_VALIDATION_THEOREM.md`、`GHI_COUNTEREXAMPLES.md`、`TT_REUSE_CONTRACT_MATRIX.md`
- **改訂履歴**:
  - v1: 9項目（経路履歴・AND/OR意味論・強制詰み/不詰み・有界判定・上下界/最短性・千日手とGHI・ProofDag共有条件・有限証明による無制限不詰み・健全性/完全性）を独立定式化。
  - v2: 9項目の追加研究（GHIにおけるMATE経路独立性の再検証、ルート同値性と途中節点再利用の分離、TT格納・再利用条件の3体系別定式化、持駒優越単調性の位置/履歴分離証明、無制限不詰み戦略グラフの厳密定義と独立検証アルゴリズム、各定理の適用前提の明文化、一意ID体系と依存関係図、定理別反例候補と検証器拒絶テスト、主任エージェントPhase 2仕様書との重大度別突合）を統合。
  - v3: TASK-01〜TASK-05 を統合。`OPEN-01` に関する機械検証済み9×9実将棋コア反例の反映、`GAP-04` の v2 誤り（`PosInjective` なしの線形検証不成立）の厳密訂正、および GMN-03 共通証明書プロトコル（`tsume.cert.v1`）に対する表現非依存の数学的意味論（§11）を新設。
  - v4（本版）: TASK-06〜TASK-11（最終厳密化）を統合。§11 に空履歴・非空履歴間の完全含意/禁止昇格行列、排他的下界・手番パリティ・0手・$+\infty$・整数境界・`ExactValue` 監査、および探索打ち切り/資源枯渇/検証失敗の不正昇格禁止を追加し、§12 に全成果物（`PROVEN`/`CONDITIONAL`/`DISPROVEN`/`UNPROVEN`/`SOLVER-ASSUMPTION`）の最終総括を追記。

---

## 0. 表記規約・ epistemics（証明状態の分類）・ID体系

本報告書では、数学的に証明された命題、未証明の予想、および実装側の前提（Trusted Computing Base や互換性規約）を厳格に区別するため、以下のタグと一意ID体系を導入する。

### 0.1 一意ID体系
| プレフィックス | 区分 | 役割 |
|---|---|---|
| `PRE-xx` | 適用前提（Precondition） | 単玉・双玉・手番・盤外駒・不正局面等の定義域制約 |
| `DEF-xx` | 定義（Definition） | 状態空間・ゲーム意味論・証明対象・戦略グラフの厳密定義 |
| `LEM-xx` | 補題（Lemma） | 定理の証明を支える補助命題 |
| `THM-xx` | 定理（Theorem） | 数学的証明を伴う主結果（反証された命題は反例定理として明示） |
| `COR-xx` | 系（Corollary） | 定理から直接導かれる帰結 |
| `CNT-xx` | 実装契約（Contract） | ソルバ・TT・証明書・独立検証器が遵守すべき仕様上の不変条件 |
| `REJ-xx` | 拒絶テスト（Rejection Test） | 独立検証器が必ず `INVALID` として拒絶すべき改ざん・境界違反ケース |
| `GAP-xx` | 仕様突合差異（Spec Gap） | 主任エージェント仕様書との差異（重大度 `Critical` / `High` / `Medium` / `Low`） |

### 0.2 証明状態ラベル
- **`[PROVEN]`**: 基本モデル $\mathcal{M}_0$ および明示された `PRE-*` の下で厳密に証明済み。
- **`[DISPROVEN]`**: 厳密な反例により一般には不成立であることを証明済み。
- **`[UNPROVEN]`**: 数学的証明も反例構成も完了していない未解決事項（推論や直観で「成立」とみなしてはならない）。
- **`[SOLVER-ASSUMPTION]`**: 数学的定理ではなく、ソルバ実装・外部互換性・TCB（Trusted Computing Base）上の仮定または設計選択。

---

## 1. 適用前提の明文化と基本状態空間（`PRE-01`〜`PRE-06`, `DEF-01`〜`DEF-05`）

定理の適用範囲を曖昧にすると、双玉の自殺手や盤外駒の扱い、玉方番の途中局面での証明書共有において健全性破綻が生じる。本節では、基本モデル $\mathcal{M}_0$ の定義域と適用前提を明文化する。

### 1.1 適用前提の定義（`PRE-01`〜`PRE-06`）

- **`PRE-01`（合法局面・不正局面の排除）**:
  局面 $p = (B, H_{\mathrm{atk}}, H_{\mathrm{def}}, \tau)$ が **整形式（well-formed）** であるとは、以下をすべて満たすことをいう。
  1. 盤面 $B : \{1,\dots,81\} \to \Sigma_{\mathrm{board}} \cup \{\bot\}$ 上の玉の枚数は、玉方玉が厳密に 1 枚（$\#K_{\mathrm{def}}(B) = 1$）、攻方玉が 0 枚または 1 枚（$\#K_{\mathrm{atk}}(B) \in \{0, 1\}$）である。
  2. 攻方・玉方いずれにも二歩および行き所のない駒（1段目の歩・香、1–2段目の桂、および玉方側の対称配置）が存在しない。
  3. **非手番側への王手不在**: 手番 $\tau$ の相手側 $\bar{\tau}$ の玉（存在する場合）に王手が掛かっていない（$\neg \mathrm{InCheck}(p, \bar{\tau})$）。特に $\tau = \mathrm{DEF}$ の局面では $\mathrm{InCheck}(p, \mathrm{DEF})$ が成立していること（詰将棋の連続王手不変条件）。
  4. 各駒種 $t \in \{\mathrm{P,L,N,S,G,B,R}\}$ の総枚数が標準将棋の上限 $T(t)$（歩18, 香桂銀金各4, 角飛各2）以下である。
  これらを満たさない局面は **不正局面（ill-formed position）** とし、すべての定理の適用対象外とする（検証器は入口で即座に拒絶しなければならない）。

- **`PRE-02`（単玉・双玉の区別）**:
  - `PRE-02a`（単玉: Single-King）: $\#K_{\mathrm{atk}}(B) = 0, \#K_{\mathrm{def}}(B) = 1$。攻方玉が存在しないため、攻方の自殺手チェックおよび玉方による打ち歩詰め判定は空虚に真（発生しない）。
  - `PRE-02b`（双玉: Dual-King）: $\#K_{\mathrm{atk}}(B) = 1, \#K_{\mathrm{def}}(B) = 1$。攻方の王手は自玉放置（自殺手）を禁止し、玉方の応手（合駒を含む）は攻方玉への逆王手や打ち歩詰め禁止規則に従う。

- **`PRE-03`（駒保存則 vs 盤外駒許容）**:
  - `PRE-03a`（駒保存モデル: Conservation）: すべての駒種 $t \in \{\mathrm{P,L,N,S,G,B,R}\}$ について $\mathrm{OnBoard}_t(B) + H_{\mathrm{atk}}(t) + H_{\mathrm{def}}(t) = T(t)$ が成立する。このとき $H_{\mathrm{def}}$ は $(B, H_{\mathrm{atk}})$ から一意に定まる。
  - `PRE-03b`（盤外駒許容モデル: Off-Board Permitted）: $\mathrm{OnBoard}_t(B) + H_{\mathrm{atk}}(t) + H_{\mathrm{def}}(t) \le T(t)$ のみを課し、残余駒は盤外（双方使用不可）に置かれる。このとき $H_{\mathrm{def}}$ は $(B, H_{\mathrm{atk}})$ からは定まらず、状態同値判定に $H_{\mathrm{def}}$ の明示的比較が必須となる。

- **`PRE-04`（ルート手番制約）**:
  - `PRE-04a`（攻方番ルート）: 初期局面 $p_0$ が $\tau(p_0) = \mathrm{ATK}$ を満たす。
  - `PRE-04b`（任意手番ルート）: $\tau(p_0) \in \{\mathrm{ATK}, \mathrm{DEF}\}$ を許容する（ただし $\tau(p_0) = \mathrm{DEF}$ ならば $\mathrm{InCheck}(p_0, \mathrm{DEF})$ を満たす）。

- **`PRE-05`（基本詰将棋ルール $\mathcal{M}_0$）**:
  1. 攻方の合法着手集合 $\mathcal{A}_{\mathrm{ATK}}(p)$ は、通常の将棋の合法手のうち (i) 着手後に玉方玉へ王手が掛かる、(ii) 打ち歩詰め（`Uchifuzume`）でない、の双方を満たす全着手である。
  2. 玉方の合法着手集合 $\mathcal{A}_{\mathrm{DEF}}(p)$ は、王手回避となる全合法着手であり、**無駄合排除は一切行わない**。
  3. すべての合法着手は 1 手（1 ply）として計数する。
  4. 状態空間の有限性: 整形式局面集合 $\mathcal{P}_{\mathrm{wf}}$ は有限集合（$|\mathcal{P}_{\mathrm{wf}}| < \infty$）であり、各局面の分岐数も有限（最大合法手数 $\le 593$）である。

- **`PRE-06`（千日手規則の選択）**:
  同一局面の再訪に関する規則として以下を明示的に区別する。
  - `PRE-06a`（4回千日手・本将棋基準）: 同一局面 $p$ が経路上で 4 回目に出現したとき連続王手の千日手として攻方敗北（不詰み）。
  - `PRE-06b`（初回再訪禁止・1回千日手基準）: 同一局面 $p$ が経路上で 2 回目に出現した瞬間に攻方敗北（不詰み）。
  - `PRE-06c`（優越劣後ループ禁止）: 経路上の祖先局面 $p'$ と盤面・手番が一致し、攻方持駒が劣後（$H_{\mathrm{atk}}(p) \le H_{\mathrm{atk}}(p')$ かつ `PRE-03b` 下では $H_{\mathrm{def}}(p) \ge H_{\mathrm{def}}(p')$）した瞬間に攻方敗北とみなす（探索上の枝刈り規則）。

### 1.2 基本定義（`DEF-01`〜`DEF-05`）

- **`DEF-01`（局面状態空間と厳密同値）**:
  整形式局面集合を $\mathcal{P} \subseteq \mathcal{P}_{\mathrm{wf}}$ とし、各 $p \in \mathcal{P}$ は4つ組 $p = (B, H_{\mathrm{atk}}, H_{\mathrm{def}}, \tau)$ で表す。ここで $\tau \in \{\mathrm{ATK}, \mathrm{DEF}\}$。2局面 $p, q \in \mathcal{P}$ の厳密同値 $p = q$ は全4成分の完全一致で定義する。Zobrist ハッシュの一致は同値ではなく衝突可能性を持つ近似キーに過ぎない。遷移関数を $\delta : \mathcal{P} \times \mathcal{M} \rightharpoonup \mathcal{P}$ とし、$\mathcal{A}(p)$ を $p$ における $\mathcal{M}_0$ 合法手集合、$\mathrm{Succ}(p) = \{\delta(p, m) \mid m \in \mathcal{A}(p)\}$ とする。
  また、$\mathcal{P}_{\mathrm{OR}} = \{p \in \mathcal{P} \mid \tau(p) = \mathrm{ATK}\}$、$\mathcal{P}_{\mathrm{AND}} = \{p \in \mathcal{P} \mid \tau(p) = \mathrm{DEF}\}$ と分割する。

- **`DEF-02`（経路履歴付き状態空間）**:
  有限列 $\rho = (p_0, p_1, \dots, p_k) \in \mathcal{P}^+$（$k \ge 0$）が各 $0 \le i < k$ について $p_{i+1} \in \mathrm{Succ}(p_i)$ を満たすとき、$\rho$ を **合法履歴（legal history）** と呼ぶ。
  履歴付き状態空間を $\mathcal{H} = \{ (p, \rho) \mid \rho = (p_0, \dots, p_k) \text{ は合法履歴かつ } p_k = p \}$ と定義する。
  履歴 $\rho = (p_0, \dots, p_k)$ に対し、
  - **祖先局面集合**: $\mathrm{Anc}(\rho) = \{p_0, p_1, \dots, p_{k-1}\}$（$k = 0$ のとき $\emptyset$）
  - **出現回数**: $\mathrm{cnt}(\rho, q) = |\{i \in \{0, \dots, k\} \mid p_i = q\}|$
  - **履歴長（手数）**: $|\rho| = k$
  履歴付き遷移を $(p, \rho) \xrightarrow{m} (\delta(p, m), \rho \cdot \delta(p, m))$ と定義する。

- **`DEF-03`（終端局面と千日手終端）**:
  1. **詰み終端（Mate Terminal）**: $p \in \mathcal{P}_{\mathrm{AND}}$ かつ $\mathcal{A}(p) = \emptyset$ のとき、$p$ は詰み終端（$\mathrm{IsMated}(p)$）。
  2. **王手なし終端（No-Checks Terminal）**: $p \in \mathcal{P}_{\mathrm{OR}}$ かつ $\mathcal{A}(p) = \emptyset$ のとき、$p$ は攻方手詰まり終端（$\mathrm{IsNoChecks}(p)$）。
  3. **千日手終端（Repetition Terminal）**: 閾値 $r \in \mathbb{N}_{\ge 2}$ を固定したとき、履歴状態 $(p, \rho) \in \mathcal{H}$ が $\mathrm{cnt}(\rho, p) \ge r$ を満たすならば、$(p, \rho)$ を **$r$-回千日手終端**（$\mathrm{IsRep}_r(p, \rho)$）とし、攻方敗北（不詰み）とする。
     - $r = 2$: 初回再訪禁止（`PRE-06b`、すなわち $p \in \mathrm{Anc}(\rho)$）
     - $r = 4$: 本将棋4回千日手（`PRE-06a`）
     なお、`PRE-06b` の変種として、ルート $p_0$ を再訪対象から除外する規約 $\mathrm{Anc}_A(\rho) = \{p_1, \dots, p_{k-1}\}$ がある場合は、`ContractA` として明示的に区別する（§9参照）。

- **`DEF-04`（位置ゲームと履歴ゲームのAND/OR意味論）**:
  1. **位置ゲーム（Positional Reachability Game） $\mathcal{G}_{\mathrm{pos}}$**:
     履歴を保持せず、局面グラフ $(\mathcal{P}, \mathrm{Succ})$ 上でプレイされる無限長許容の到達ゲーム。攻方（OR）は有限手数以内に詰み終端 $\mathcal{T}_{\mathrm{mate}} = \{p \in \mathcal{P}_{\mathrm{AND}} \mid \mathcal{A}(p) = \emptyset\}$ へ到達すれば勝ち、それ以外（$\mathcal{T}_{\mathrm{nochecks}}$ への到達、または無限プレイ）は玉方（AND）の勝ち（不詰み）とする。
     最小不動点（帰納的定義）により、位置ゲームの $d$ 手以内強制詰み集合 $W_d^{\mathrm{pos}}$ を定義する：
     $$W_0^{\mathrm{pos}} = \mathcal{T}_{\mathrm{mate}}$$
     $$W_{d+1}^{\mathrm{pos}} = W_d^{\mathrm{pos}} \cup \{p \in \mathcal{P}_{\mathrm{OR}} \mid \exists q \in \mathrm{Succ}(p),\; q \in W_d^{\mathrm{pos}}\} \cup \{p \in \mathcal{P}_{\mathrm{AND}} \mid \forall q \in \mathrm{Succ}(p),\; q \in W_d^{\mathrm{pos}}\}$$
     これに対し、
     - **位置的強制詰み**: $\mathsf{Mate}_{\mathrm{pos}}(p) \iff p \in W^{\mathrm{pos}} := \bigcup_{d \ge 0} W_d^{\mathrm{pos}}$
     - **位置的無制限不詰み**: $\mathsf{NoMate}_{\mathrm{pos}}(p) \iff p \notin W^{\mathrm{pos}}$
     - **位置的詰み手数（最短詰み手数）**:
       $$L_{\mathrm{pos}}^*(p) = \begin{cases} \min \{d \in \mathbb{N} \mid p \in W_d^{\mathrm{pos}}\} & (\mathsf{Mate}_{\mathrm{pos}}(p)) \\ +\infty & (\mathsf{NoMate}_{\mathrm{pos}}(p)) \end{cases}$$
     なお、$|\mathcal{P}| < \infty$ より $W^{\mathrm{pos}} = W_{|\mathcal{P}|}^{\mathrm{pos}}$ であり、$\mathsf{Mate}_{\mathrm{pos}}(p)$ ならば $L_{\mathrm{pos}}^*(p) \le |\mathcal{P}| - 1$。また、$\mathcal{G}_{\mathrm{pos}}$ は到達ゲームであるため **決定性（determinacy）** と **記憶不要戦略の存在（positional determinacy）** が成り立つ（`LEM-01`）。

  2. **履歴付きゲーム（History-Conditioned Game） $\mathcal{G}_{\mathrm{hist}}^{(r)}$**:
     千日手閾値 $r \ge 2$ の下で、履歴状態空間 $\mathcal{H}$ 上でプレイされる有限深さゲーム（任意の経路長は $(r-1)|\mathcal{P}|$ 以下で必ず終端または千日手終端に達する）。
     $\mathrm{IsRep}_r(p, \rho)$ なる状態では即時玉方勝ちとする。任意の $(p, \rho) \in \mathcal{H}$ について、有界強制詰み集合 $W_d^{(r)} \subseteq \mathcal{H}$ を帰納的に定義する：
     $$W_0^{(r)} = \{(p, \rho) \in \mathcal{H} \mid \neg \mathrm{IsRep}_r(p, \rho) \land \mathrm{IsMated}(p)\}$$
     $$W_{d+1}^{(r)} = W_d^{(r)} \cup \left\{(p, \rho) \in \mathcal{H} \;\middle|\; \neg \mathrm{IsRep}_r(p, \rho) \land \begin{cases} \exists q \in \mathrm{Succ}(p),\; (q, \rho \cdot q) \in W_d^{(r)} & (p \in \mathcal{P}_{\mathrm{OR}}) \\ \forall q \in \mathrm{Succ}(p),\; (q, \rho \cdot q) \in W_d^{(r)} & (p \in \mathcal{P}_{\mathrm{AND}}) \end{cases}\right\}$$
     これに対し、
     - **履歴付き強制詰み**: $\mathsf{Mate}_{\mathrm{hist}}^{(r)}(p, \rho) \iff (p, \rho) \in W^{(r)} := \bigcup_{d \ge 0} W_d^{(r)}$
     - **履歴付き不詰み**: $\mathsf{NoMate}_{\mathrm{hist}}^{(r)}(p, \rho) \iff (p, \rho) \notin W^{(r)}$
     - **履歴付き最短詰み手数**: $L_{\mathrm{hist}}^{(r)}(p, \rho) = \min \{d \mid (p, \rho) \in W_d^{(r)}\}$（不詰み時は $+\infty$）。

- **`DEF-05`（有界詰み・有界不詰み・探索打ち切りとの厳格分離）**:
  非負整数 $U, D \in \mathbb{N}$ に対し、
  - **有界詰み（Bounded Mate / Upper Bound）**:
    $$\mathsf{Mate}_{\le U}^{\mathrm{pos}}(p) \iff L_{\mathrm{pos}}^*(p) \le U, \qquad \mathsf{Mate}_{\le U}^{(r)}(p, \rho) \iff L_{\mathrm{hist}}^{(r)}(p, \rho) \le U$$
  - **有界不詰み（Bounded No-Mate / Lower Bound）**:
    $$\mathsf{NoMate}_{\le D}^{\mathrm{pos}}(p) \iff L_{\mathrm{pos}}^*(p) > D, \qquad \mathsf{NoMate}_{\le D}^{(r)}(p, \rho) \iff L_{\mathrm{hist}}^{(r)}(p, \rho) > D$$
    （すなわち、攻方番 $p \in \mathcal{P}_{\mathrm{OR}}$ かつ $D$ が奇数のとき「$D$ 手以内では詰まない」、玉方番では偶奇反転）。
  - **重要注意（探索打ち切り $\neq$ 数学的反証）**:
    ノード上限（`NODE_LIMIT`）、時間上限（`TIME_LIMIT`）、メモリ上限（`MEMORY_LIMIT`）、および探索深さ上限（`DEPTH_LIMIT`）による打ち切りは、それぞれ次のように意味論が異なる：
    - `NODE_LIMIT` / `TIME_LIMIT` / `MEMORY_LIMIT`: 数学的には何も証明していない（`UNKNOWN`）。
    - `DEPTH_LIMIT = D` の **完全探索** による不詰み結論: 証明するのは $\mathsf{NoMate}_{\le D}$ のみであり、$\mathsf{NoMate}$（無制限不詰み）ではない。

---

## 2. GHIにおける詰みの経路独立性の再検証（課題1・課題2）

v1 の議論で最も慎重な検証を要するのが、「詰み（`MATE`）は経路独立か？」という命題である。本節では、**位置ゲームの詰み $\mathsf{Mate}_{\mathrm{pos}}(p)$** と **既存履歴 $\rho$ を背負った状態での詰み $\mathsf{Mate}_{\mathrm{hist}}^{(r)}(p, \rho)$** を厳密に分離し、ルート同値性と途中節点での証明再利用を別個の定理として確立する。

### 2.1 基礎補題：位置ゲームの記憶不要決定性と単純経路性

- **`LEM-01`（位置ゲームの記憶不要決定性・単純詰み戦略の存在） `[PROVEN]`**
  - **適用前提**: `PRE-01`, `PRE-05`（単玉 `PRE-02a`・双玉 `PRE-02b`、盤外駒 `PRE-03a`/`PRE-03b`、手番 `PRE-04b` のすべてで成立）
  - **主張**:
    1. 任意の $p \in \mathcal{P}$ について、$\mathsf{Mate}_{\mathrm{pos}}(p)$ ならば、**同一局面を二度通らない（単純経路のみを生成する）記憶不要の攻方必勝戦略** $\sigma^* : W^{\mathrm{pos}} \cap \mathcal{P}_{\mathrm{OR}} \to \mathcal{M}$ が存在する。さらに、$\sigma^*$ によって達成される最悪手数は $L_{\mathrm{pos}}^*(p)$ に一致する。
    2. 任意の $p \in \mathcal{P}$ について、$\mathsf{NoMate}_{\mathrm{pos}}(p)$ ならば、**記憶不要の玉方必勝戦略** $\tau^* : (\mathcal{P} \setminus W^{\mathrm{pos}}) \cap \mathcal{P}_{\mathrm{AND}} \to \mathcal{M}$ が存在し、攻方のいかなる応手に対しても盤面は $\mathcal{P} \setminus W^{\mathrm{pos}}$ に留まり続け、決して $\mathcal{T}_{\mathrm{mate}}$ に到達しない。
  - **証明**:
    1. 各 $p \in W^{\mathrm{pos}} \cap \mathcal{P}_{\mathrm{OR}}$ に対し、$L_{\mathrm{pos}}^*(\delta(p, m)) = L_{\mathrm{pos}}^*(p) - 1$ を満たす着手 $m \in \mathcal{A}(p)$ が $W_d^{\mathrm{pos}}$ の最小性から必ず存在する。その1つを $\sigma^*(p)$ と定める。
       - OR節点 $p$ から $\sigma^*(p)$ を指すと $L_{\mathrm{pos}}^*$ は厳密に 1 減少する。
       - AND節点 $q \in W^{\mathrm{pos}} \cap \mathcal{P}_{\mathrm{AND}}$ では、任意の $q' \in \mathrm{Succ}(q)$ に対し $L_{\mathrm{pos}}^*(q') \le L_{\mathrm{pos}}^*(q) - 1$ が成り立つ（定義上 $q \in W_d^{\mathrm{pos}} \implies \forall q' \in \mathrm{Succ}(q),\, q' \in W_{d-1}^{\mathrm{pos}}$）。
       よって、$\sigma^*$ に従う任意のプレイ列 $p = q_0 \to q_1 \to \dots$ に沿って $L_{\mathrm{pos}}^*(q_i)$ は **厳密に単調減少** する。したがって同一局面 $q_i = q_j$ ($i < j$) は決して出現し得ず、最大 $L_{\mathrm{pos}}^*(p)$ 手以内に $L_{\mathrm{pos}}^* = 0$ すなわち $\mathcal{T}_{\mathrm{mate}}$ に到達する。
    2. $U := \mathcal{P} \setminus W^{\mathrm{pos}}$ とおく。任意の $q \in U \cap \mathcal{P}_{\mathrm{AND}}$ について、もし $\mathrm{Succ}(q) \subseteq W^{\mathrm{pos}}$ なら有限性より $d = \max_{q' \in \mathrm{Succ}(q)} L_{\mathrm{pos}}^*(q') < \infty$ となり $q \in W_{d+1}^{\mathrm{pos}} \subseteq W^{\mathrm{pos}}$ となって矛盾する。ゆえに $\exists m \in \mathcal{A}(q)$ で $\delta(q, m) \in U$ となるものが存在する。これを $\tau^*(q)$ と選べば、任意の $p \in U \cap \mathcal{P}_{\mathrm{OR}}$ については $\mathrm{Succ}(p) \subseteq U$（さもなければ $p \in W^{\mathrm{pos}}$）であるから、プレイは永久に $U$ に閉じ込められ、$\mathcal{T}_{\mathrm{mate}} \subseteq W^{\mathrm{pos}}$ に到達しない。 $\blacksquare$

### 2.2 履歴付きゲームにおけるMATEの経路依存性（反例定理）

ここが核心である。`LEM-01` は「ルートから始めて履歴が空（$\rho = (p_0)$）のとき」に同一局面を再訪しない戦略が存在することを保証するに過ぎない。**既に非空の祖先履歴 $\mathrm{Anc}(\rho)$ を持つ途中状態 $(p, \rho)$ においては、$\mathsf{Mate}_{\mathrm{hist}}^{(r)}(p, \rho)$ は一般に経路依存である。**

- **`THM-01`（一般到達ゲームにおける履歴付きMATEの経路依存性：反例定理） `[PROVEN / DISPROVEN: 途中節点MATEの経路独立性は偽]`**
  - **適用前提**: 任意の $r \ge 2$ に対する一般の有限AND/OR到達ゲーム（千日手閾値 $r$ 付き）
  - **主張**:
    同じ局面 $p$ に対して、2つの合法履歴 $\rho_1, \rho_2$（いずれも末尾 $p$、かつ $\neg \mathrm{IsRep}_r(p, \rho_i)$）が存在し、
    $$\mathsf{Mate}_{\mathrm{hist}}^{(r)}(p, \rho_1) = \mathrm{true}, \qquad \mathsf{Mate}_{\mathrm{hist}}^{(r)}(p, \rho_2) = \mathrm{false}$$
    となるような有限グラフゲームが存在する。すなわち、**$\mathsf{Mate}_{\mathrm{hist}}^{(r)}(p, \rho)$ は経路独立ではない**。
  - **証明（明示的反例構成）**:
    まず $r = 2$（初回再訪禁止）の場合を構成する。
    局面集合 $\{s, a, p, b, t\}$ を考える（$s, p \in \mathcal{P}_{\mathrm{OR}}$、$a, b, t \in \mathcal{P}_{\mathrm{AND}}$、$t$ は詰み終端 $\mathrm{Succ}(t) = \emptyset$）。
    遷移を以下で定める：
    - $s \to a$, $a \to p$, $s \to p$（2通りの経路で $p$ に至る。あるいは手番整合を保つなら $s \to a \to p$ と $s' \to p$）
    - $p \to b$, $b \to a$（$b$ は $a$ への1手のみ、あるいは $a$ 経由でしか $t$ に到達できない）
    - $a$ から $p$ 以外の枝で $a \to t$ とはせず、$p \to a_{\mathrm{check}} \to \dots$ ではなく、手番が交互（OR/AND二部グラフ）になるように最小構成する：
      - OR節点: $p_0, p, q$、AND節点: $a, b, t$（$t$ は詰み終端）
      - 遷移:
        - $p_0 \to a$, $p_0 \to b$
        - $a \to p$（単一応手）, $a \to \text{(なし)}$ ではなく $a$ は AND なので全応手詰みが必要。ここで $p$ への到達を OR の選択で作る：
          - ルート $p_0$（OR）から2経路で $p$（OR）へ行く：
            - 経路1（$\rho_1$）: $p_0 \xrightarrow{\mathrm{OR}} b \xrightarrow{\mathrm{AND}} p$（$\mathrm{Anc}(\rho_1) = \{p_0, b\}$）
            - 経路2（$\rho_2$）: $p_0 \xrightarrow{\mathrm{OR}} a \xrightarrow{\mathrm{AND}} p$（$\mathrm{Anc}(\rho_2) = \{p_0, a\}$）
          - $p$（OR）からの唯一の詰み筋は $p \xrightarrow{\mathrm{OR}} a \xrightarrow{\mathrm{AND}} \dots$ だが、$a$ から $p$ 以外の枝があると $a$ のAND性質に注意が必要。正確には以下のようにすれば完全に交互二部グラフで成立する：
            - OR節点: $p_0, p, x$、AND節点: $a, b, t$（$\mathrm{Succ}(t) = \emptyset$）
            - 遷移:
              - $\mathrm{Succ}(p_0) = \{a, b\}$
              - $\mathrm{Succ}(b) = \{p\}$
              - $\mathrm{Succ}(a) = \{p, x\}$（$a$ は AND 節点）
              - $\mathrm{Succ}(p) = \{a\}$（$p$ からの唯一の王手は $a$）
              - $\mathrm{Succ}(x) = \{t\}$
            - 検証:
              - 位置ゲーム $\mathcal{G}_{\mathrm{pos}}$: $L_{\mathrm{pos}}^*(t) = 0 \implies L_{\mathrm{pos}}^*(x) = 1$。しかし $a$ の子に $p$ があり、$p$ の子は $a$ のみなので、$p \leftrightarrow a$ がサイクルを作り $a, p \notin W^{\mathrm{pos}}$ となってしまう。
              - **修正版（$p$ が位置的に詰み $\mathsf{Mate}_{\mathrm{pos}}(p) = \mathrm{true}$ である反例）**:
                - OR節点: $p_0, p, x$、AND節点: $a, b, c, t$（$\mathrm{Succ}(t) = \emptyset$）
                - 遷移:
                  - $\mathrm{Succ}(p_0) = \{a, b\}$
                  - $\mathrm{Succ}(b) = \{p\}$
                  - $\mathrm{Succ}(a) = \{p, x\}$? いや、$a$ に入った後に $p$ へ戻る選択肢を玉方に与えると $p \to a \to p$ でサイクルになる。必要なのは「**経路2が、$p$ からの唯一の詰み手順の途中局面 $c$ を既に踏んでしまっている**」構造である。
                  - OR節点: $p_0, p, y$、AND節点: $b, c, t$（$\mathrm{Succ}(t) = \emptyset$）
                  - 遷移:
                    - $\mathrm{Succ}(p_0) = \{b, c\}$
                    - $\mathrm{Succ}(b) = \{p\}$（経路1: $\rho_1 = (p_0, b, p)$）
                    - $\mathrm{Succ}(c) = \{p, y\}$ だと $p \to c$ のとき玉方が $p$ に戻せてしまうので、$c$ から $p$ に行くのは **OR節点 $z$ を経由** させる：
                      - OR節点: $p_0, z, p$、AND節点: $b, c, t$（$\mathrm{Succ}(t) = \emptyset$）
                      - $\mathrm{Succ}(p_0) = \{b, c\}$
                      - $\mathrm{Succ}(b) = \{p\}$
                      - $\mathrm{Succ}(c) = \{z\}$（$c$ の唯一応手は $z$）
                      - $\mathrm{Succ}(z) = \{p, t\}$（$z$ は OR 節点！攻方は $p$ にも行けるし $t$ で詰ますこともできる）
                      - $\mathrm{Succ}(p) = \{c\}$（$p$ からの唯一の王手は $c$）
                - **完全検証（交互二部グラフ、$r=2$）**:
                  1. **位置的詰み**: $L_{\mathrm{pos}}^*(t) = 0 \implies z \in W_1^{\mathrm{pos}}$（$z \to t$）$\implies c \in W_2^{\mathrm{pos}}$（$c$ の唯一の子 $z \in W_1^{\mathrm{pos}}$）$\implies p \in W_3^{\mathrm{pos}}$（$p \to c$）。よって $\mathsf{Mate}_{\mathrm{pos}}(p) = \mathrm{true}$、$L_{\mathrm{pos}}^*(p) = 3$。
                  2. **経路1**: $\rho_1 = (p_0, b, p)$。$\mathrm{Anc}(\rho_1) = \{p_0, b\}$。$p \to c \to z \to t$ は $\{p_0, b, p\}$ と交わらないため、$\mathsf{Mate}_{\mathrm{hist}}^{(2)}(p, \rho_1) = \mathrm{true}$（手数 3）。
                  3. **経路2**: $\rho_2 = (p_0, c, z, p)$（攻方が $z$ で $t$ を指さず悪手 $p$ を指して到達）。$\mathrm{Anc}(\rho_2) = \{p_0, c, z\}$。ここで $(p, \rho_2)$ から攻方の唯一の手は $p \to c$ だが、$c \in \mathrm{Anc}(\rho_2)$ のため $\mathrm{cnt}(\rho_2 \cdot c, c) = 2 \ge r$ となり即座に千日手負け。ゆえに $\mathsf{Mate}_{\mathrm{hist}}^{(2)}(p, \rho_2) = \mathrm{false}$！
    - 一般の $r \ge 2$ への拡張: 経路2として、$p_0 \to c \to z \to p \to c \to z \to \dots \to p$ のように $(c, z, p)$ を $r-1$ 回繰り返して $c$ の出現回数を既に $r-1$ 回にした履歴 $\rho_2$ をとれば、$(p, \rho_2)$ からの唯一の手 $p \to c$ で $\mathrm{cnt}(\rho_2 \cdot c, c) = r$ となり同様に $\mathsf{Mate}_{\mathrm{hist}}^{(r)}(p, \rho_2) = \mathrm{false}$ となる。一方 $\rho_1 = (p_0, b, p)$ では $\mathrm{cnt}(\rho_1, c) = 0$ なので $\mathsf{Mate}_{\mathrm{hist}}^{(r)}(p, \rho_1) = \mathrm{true}$。 $\blacksquare$

### 2.3 詰将棋固有の反例の成立可能性

`THM-01` は一般の交互二部グラフ（到達ゲーム）での反例である。では、**実際の詰将棋（$\mathcal{M}_0$、9×9盤面・将棋の合法手規則）において、`THM-01` と同型の構造は成立するか？**

- **構造解析（詰将棋における実現メカニズム）**:
  `THM-01` の最小構造 $p_0 \to c \to z \to p \to c \to z \to t$ が詰将棋で成立するための必要十分条件は以下である：
  1. 局面 $c$（玉方番）から玉方の唯一応手（または全応手）により $z$（攻方番）へ遷移する。
  2. $z$ には即詰み（$z \to t$）または別手順の詰みがあるが、攻方があえて王手 $z \to p$ を指して局面 $p$ に遷移できる（可逆な盤面移動、例えば龍・馬・金の往復王手や空き王手の開閉）。
  3. 局面 $p$ から詰ますための **すべての** 攻方必勝手順が、必ず局面 $c$（または $\mathrm{Anc}(\rho_2)$ 内のいずれかの局面）を経由せざるを得ない（例: $p$ での王手が $c$ への戻し王手しか残らない、あるいは他の王手は玉方に脱出路を与え不詰みになる）。

- **評価と epistemics 分類（v3 更新：`GHI_COUNTEREXAMPLES.md` 参照）**:
  - **2つの異なる合法開始局面（空初期履歴ルート）からの到達コア反例 `[PROVEN]`**:
    `kagero_tsume --no-nominal --no-staged-inter --shortest --unique` による機械検証により、合法 9×9 局面 $p$（`9/9/9/7+R1/6gPP/6p1k/6lR1/6GBB/9 b - 1`、唯一最短3手詰み `2g1g 1f2f 3h2g`）に対し、同一 $p$ へ至る2つの合法連続王手列 $\rho_1$（開始局面 `9/9/9/7+R1/6gPP/6pk1/6l2/6GBB/9 b R 1` から `R*2g 2f1f`、2手）と $\rho_2$（開始局面 `9/9/9/7+R1/6gPP/6p1k/6l2/6GBB/9 b R 1` から `R*1g 1f2f 1g2g 2f1f`、4手）を構成し、同じ $p$ が `ContractA`・`ContractB` 双方の下で $\mathsf{Mate}_{\mathrm{hist}}^{(2)}(p, \rho_1) = \mathrm{true}$（3手）かつ $\mathsf{Mate}_{\mathrm{hist}}^{(2)}(p, \rho_2) = \mathrm{false}$（不詰み）となることを実証した（`CE-SHOGI-01`）。同様に `THM-06` についても 9×9 コア対 $(p, p')$（歩なし vs 桂持）の機械検証を完了した（`CE-SHOGI-02`）。
  - **単一共通ルート $p_0$ からの分岐構成 `[UNPROVEN]`**:
    一方、1つの共通開始局面 $p_0$ から $\rho_1$ と $\rho_2$ の双方へ分岐する単一ルート 9×9 SFEN（および `THM-06` の単一共通プレフィックス SFEN）は、玉位置導入部（preamble）の構成が未完了のため **`[UNPROVEN]`** として維持する。
  - **設計上の帰結**: 一般到達ゲーム（`THM-01`）に加えて実将棋9×9盤面の合法履歴ペアでも途中節点 `MATE` の経路依存性が実証された以上、**健全な証明体系および検証器は、途中節点における $\mathsf{Mate}_{\mathrm{hist}}^{(r)}(p, \rho)$ の無条件な経路独立性を仮定してはならない**。

### 2.4 ルート同値性定理と途中節点証明再利用定理の分離（課題2）

v1 では混同されやすかった「ルート局面での位置ゲームと履歴ゲームの同値性」と「探索途中の節点における証明の再利用条件」を、以下の2つの独立した定理に厳密に分離する。

- **`THM-02`（ルート同値性定理: Root Equivalence Theorem） `[PROVEN]`**
  - **適用前提**: `PRE-01`, `PRE-05`（`PRE-02a`/`PRE-02b`, `PRE-03a`/`PRE-03b`, `PRE-04b` すべてで成立）。初期履歴は空（$\rho_0 = (p_0)$、すなわち $\mathrm{Anc}(\rho_0) = \emptyset$）。
  - **主張**: 任意の整形式局面 $p_0 \in \mathcal{P}$ および任意の千日手閾値 $r \ge 2$ に対して、以下がすべて同値である：
    1. $\mathsf{Mate}_{\mathrm{pos}}(p_0) \iff \mathsf{Mate}_{\mathrm{hist}}^{(2)}(p_0, (p_0)) \iff \mathsf{Mate}_{\mathrm{hist}}^{(r)}(p_0, (p_0))$
    2. $\mathsf{NoMate}_{\mathrm{pos}}(p_0) \iff \mathsf{NoMate}_{\mathrm{hist}}^{(2)}(p_0, (p_0)) \iff \mathsf{NoMate}_{\mathrm{hist}}^{(r)}(p_0, (p_0))$
    3. 最短詰み手数も完全一致する：
       $$L_{\mathrm{pos}}^*(p_0) = L_{\mathrm{hist}}^{(2)}(p_0, (p_0)) = L_{\mathrm{hist}}^{(r)}(p_0, (p_0))$$
    4. 任意の $U, D \in \mathbb{N}$ に対し、有界詰み・有界不詰みもルートでは一致する：
       $$\mathsf{Mate}_{\le U}^{\mathrm{pos}}(p_0) \iff \mathsf{Mate}_{\le U}^{(r)}(p_0, (p_0)), \qquad \mathsf{NoMate}_{\le D}^{\mathrm{pos}}(p_0) \iff \mathsf{NoMate}_{\le D}^{(r)}(p_0, (p_0))$$
  - **証明**:
    - ($\mathsf{Mate}_{\mathrm{pos}}(p_0) \implies \mathsf{Mate}_{\mathrm{hist}}^{(2)}(p_0, (p_0))$ および $L_{\mathrm{hist}}^{(2)} \le L_{\mathrm{pos}}^*$):
      `LEM-01` (1) より、$p_0$ から $L_{\mathrm{pos}}^*(p_0)$ 手以内で詰み終端に達し、かつ**同一局面を二度通過しない**記憶不要戦略 $\sigma^*$ が存在する。初期履歴 $\rho_0 = (p_0)$ には $p_0$ 以外の祖先が存在しないため、$\sigma^*$ に従う任意のプレイ列 $(p_0, q_1, \dots, q_m)$ において全局面は相異なる（$\forall q,\, \mathrm{cnt} \le 1 < 2 \le r$）。よって $\mathrm{IsRep}_2$ も $\mathrm{IsRep}_r$ も一度も発火せず、$(p_0, (p_0)) \in W_{L_{\mathrm{pos}}^*(p_0)}^{(2)} \subseteq W_{L_{\mathrm{pos}}^*(p_0)}^{(r)}$。ゆえに $L_{\mathrm{hist}}^{(r)}(p_0, (p_0)) \le L_{\mathrm{hist}}^{(2)}(p_0, (p_0)) \le L_{\mathrm{pos}}^*(p_0)$。
    - ($\mathsf{Mate}_{\mathrm{hist}}^{(r)}(p_0, (p_0)) \implies \mathsf{Mate}_{\mathrm{pos}}(p_0)$ および $L_{\mathrm{pos}}^* \le L_{\mathrm{hist}}^{(r)}$):
      履歴付きゲーム $\mathcal{G}_{\mathrm{hist}}^{(r)}$ の制約（千日手負け）は攻方にとって不利な追加制約に過ぎない。任意の $d \ge 0$ について $(p, \rho) \in W_d^{(r)} \implies p \in W_d^{\mathrm{pos}}$ が $d$ の帰納法で直ちに成立する（$d=0$: $\mathrm{IsMated}(p) \implies p \in W_0^{\mathrm{pos}}$; 帰納ステップ: OR/AND ともに $\mathrm{IsRep}_r$ 条件を落とせば $W_{d+1}^{\mathrm{pos}}$ の定義を満たす）。よって $L_{\mathrm{pos}}^*(p_0) \le L_{\mathrm{hist}}^{(r)}(p_0, (p_0))$。
    - 以上より $L_{\mathrm{pos}}^*(p_0) = L_{\mathrm{hist}}^{(2)}(p_0, (p_0)) = L_{\mathrm{hist}}^{(r)}(p_0, (p_0))$ が成立し、1, 2, 4 はすべて直ちに従う。 $\blacksquare$
  - **重要な注意（非空初期履歴の除外）**:
    `THM-02` は **$\rho_0 = (p_0)$（初期履歴が空）であることに本質的に依存する**。初期履歴が非空（$\mathrm{Anc}(\rho_0) \neq \emptyset$）の場合、`THM-01` により $\mathsf{Mate}_{\mathrm{pos}}(p_0)$ と $\mathsf{Mate}_{\mathrm{hist}}^{(r)}(p_0, \rho_0)$ は一致しない。

- **`THM-03`（途中節点での証明再利用定理: Mid-Path Proof Reuse Theorem） `[PROVEN]`**
  - **適用前提**: `PRE-01`, `PRE-05`。非空の祖先履歴を持ち得る途中状態 $(p, \rho) \in \mathcal{H}$ と、$p$ を根とする検証済み部分証明（DAG）$\Pi_p$ を考える。
  - **記号**: $\Pi_p$ 内の全到達可能節点が表す局面集合を $\mathrm{Reach}(\Pi_p) \subseteq \mathcal{P}$ とする（$p \in \mathrm{Reach}(\Pi_p)$）。また、$\Pi_p$ が千日手葉（`REPETITION`）を含む場合、それら千日手葉の局面集合を $\mathrm{Dep}(\Pi_p) \subseteq \mathcal{P}$ とする。
  - **主張（4種の部分証明ごとの健全な再利用条件）**:
    1. **位置的詰み・上界証明の途中再利用（`MATE` / `UB(U)`）**:
       $\Pi_p$ が非巡回な詰み証明DAG（最大深さ $\le U$）であり、位置ゲーム $\mathcal{G}_{\mathrm{pos}}$ で健全（したがって $\mathsf{Mate}_{\le U}^{\mathrm{pos}}(p)$ を証明）であるとする。このとき、任意の履歴状態 $(p, \rho)$ について、
       - **(a) $r = 2$（初回再訪禁止）の場合**:
         $$\mathrm{Anc}(\rho) \cap \mathrm{Reach}(\Pi_p) = \emptyset$$
         が成立すれば、$\Pi_p$ は $(p, \rho)$ における $\mathsf{Mate}_{\le U}^{(2)}(p, \rho)$ の健全な証明として再利用できる。
       - **(b) 一般の $r \ge 2$ の場合**:
         $\Pi_p$ が非巡回かつ各単純経路上で同一局面が最大 1 回しか現れない（`Reach`-disjoint、または各経路長内での重複が最大 $1$ 回）なら、$\forall q \in \mathrm{Reach}(\Pi_p),\; \mathrm{cnt}(\rho, q) \le r - 2$（ただし $p$ 自身は $\mathrm{cnt}(\rho, p) \le r - 1$ かつ $\Pi_p$ の真の子孫に $p$ が現れない）であれば、$\Pi_p$ は $(p, \rho)$ における $\mathsf{Mate}_{\le U}^{(r)}(p, \rho)$ の健全な証明として再利用できる。
       - **(c) 歴史的再訪が存在する場合の救済（ルートからの見直し）**:
         たとえ $\mathrm{Anc}(\rho) \cap \mathrm{Reach}(\Pi_p) \neq \emptyset$ であっても、$\mathsf{Mate}_{\mathrm{pos}}(p)$ 自体は真であるため、**$p$ を新たにルートとみなした位置ゲーム（または初期履歴空のルート探索）では常に再利用可能**である。ただし、$(p, \rho)$ の文脈で $L_{\mathrm{hist}}^{(r)}(p, \rho) \le U$ を主張するには上記交差条件が不可欠である。
    2. **位置的無制限不詰み証明の途中再利用（`NO_MATE`）**:
       $\Pi_p$ が位置ゲームでの無制限不詰み戦略グラフ（§5で定義、千日手葉を含まない閉じた玉方不変集合 $W_{\Pi_p}$）であり $\mathsf{NoMate}_{\mathrm{pos}}(p)$ を証明しているとき、**任意の履歴 $\rho$ に対して無条件で** $\mathsf{NoMate}_{\mathrm{hist}}^{(r)}(p, \rho)$ が成立し、再利用可能である。
       （理由: 履歴ゲームで千日手が起きても玉方勝ちになるだけであり、$\mathsf{NoMate}_{\mathrm{pos}}(p) \implies \forall \rho,\, \mathsf{NoMate}_{\mathrm{hist}}^{(r)}(p, \rho)$ が無条件に成立するため。）
    3. **純粋有界不詰み証明の途中再利用（千日手葉なし `LB(D)`）**:
       $\Pi_p$ が千日手葉を一切含まない（$\mathrm{Dep}(\Pi_p) = \emptyset$）有界不詰み証明DAGであり $\mathsf{NoMate}_{\le D}^{\mathrm{pos}}(p)$ を証明しているとき、**任意の履歴 $\rho$ に対して無条件で** $\mathsf{NoMate}_{\le D}^{(r)}(p, \rho)$ が成立し、再利用可能である。
    4. **千日手依存有界不詰み証明の途中再利用（千日手葉あり `LB(D)`）**:
       $\Pi_p$ が $r = 2$ 下で千日手葉集合 $\mathrm{Dep}(\Pi_p) \neq \emptyset$ を含む有界不詰み証明であるとき、新たな履歴状態 $(p, \rho')$ での再利用が健全であるための **十分条件** は、
       $$\mathrm{Dep}(\Pi_p) \subseteq \mathrm{Anc}(\rho') \cup \{p\}$$
       （厳密には、各千日手葉 $q \in \mathrm{Dep}(\Pi_p)$ が $\Pi_p$ 内部の祖先ではなく $\rho$ に由来する場合、$q \in \mathrm{Anc}(\rho') \cup \{p\}$ であること。特に単一親制約 `in-degree <= 1` はこの条件を自明に満たす強い十分条件である）。
  - **証明**:
    1. (a) $\Pi_p$ は非巡回であり、任意の根から葉への経路上の全局面は相異なる（厳密には、$\Pi_p$ が同一局面を同経路上に 2 度含まないことを保証すれば、任意の経路 $(q_0 = p, q_1, \dots, q_m)$ の各 $q_i \in \mathrm{Reach}(\Pi_p)$ は $\mathrm{Anc}(\rho)$ と交わらないため、連結経路 $\rho \cdot q_1 \cdots q_m$ に重複局面は一切現れない）。ゆえに $\mathrm{IsRep}_2$ は発火せず、全葉が $\mathrm{IsMated}$ かつ深さ $\le U$ なので $(p, \rho) \in W_U^{(2)}$。(b) も出現回数カウントの和が $r - 1$ 以下に収まることから同様。
    2. `THM-02` の証明で示した通り、任意の $(q, \rho')$ について $(q, \rho') \in W^{(r)} \implies q \in W^{\mathrm{pos}}$ である。対偶をとれば $p \notin W^{\mathrm{pos}} \implies \forall \rho,\; (p, \rho) \notin W^{(r)}$。
    3. 同じく $(q, \rho') \in W_D^{(r)} \implies q \in W_D^{\mathrm{pos}}$ の対偶より、$p \notin W_D^{\mathrm{pos}} \implies \forall \rho,\; (p, \rho) \notin W_D^{(r)}$。
    4. $\Pi_p$ 内の外部依存千日手葉 $q \in \mathrm{Dep}_{\mathrm{ext}}(\Pi_p)$ が $\rho'$ の祖先集合 $\mathrm{Anc}(\rho') \cup \{p\}$ に含まれていれば、$\rho'$ に $\Pi_p$ 内の経路を連結した終端でも $\mathrm{cnt} \ge 2$ が依然として成立し、千日手終端規則が健全に発火する。 $\blacksquare$

- **`COR-01`（ProofDag共有時の非対称性） `[PROVEN]`**
  1. `NoMate`（純粋位置不変グラフ）および千日手葉なしの `NoMate_<=D` は、**無条件にDAG共有（in-degree $> 1$）可能**である。
  2. `Mate` / `Mate_<=U` は、**ルート初期履歴が空かつDAG全体が非巡回かつ各経路上に重複局面がない限り** DAG共有可能である。しかし非空の初期履歴 $\rho_0$ がある場合、または途中節点として他経路から合流する場合、$\mathrm{Anc}(\rho) \cap \mathrm{Reach}(\Pi_p) = \emptyset$ の検証なしに共有してはならない。
  3. 千日手葉を含む `NoMate_<=D` は、$\mathrm{Dep}_{\mathrm{ext}}(\Pi_p) \neq \emptyset$ である限り一般には共有不可であり、共有するには全流入経路 $\rho_1, \dots, \rho_k$ に対して $\mathrm{Dep}_{\mathrm{ext}}(\Pi_p) \subseteq \bigcap_{i=1}^k (\mathrm{Anc}(\rho_i) \cup \{p\})$ を満たすか、より単純な十分条件として `in-degree <= 1`（木展開）を課す必要がある。

---

## 3. TT格納条件および再利用条件の体系別定式化（課題3）

探索エンジン（df-pn、有界探索、反復深化等）における置換表（Transposition Table: TT）の誤用は、GHIバグおよび誤証明（偽詰み・偽不詰み・最短手数誤判定）の最大原因である。本節では、(A) 位置ゲーム、(B) 履歴付き探索、(C) 有界探索の 3 体系について、`MATE`・`NO_MATE`・`UB(U)`・`LB(D)` の **TT格納条件** と **TT再利用条件** を厳密に定式化する。

### 3.1 基本記号
TTは局面キー $p \in \mathcal{P}$（厳密同値 `ExactBoardKey`、または衝突検出付きキー）に対してエントリを保持するものとする（ハッシュ衝突を無視した Zobrist のみの TT 参照は `[SOLVER-ASSUMPTION]` であり、数学的証明の根拠には使えない。独立検証器は TT を一切信頼しない）。
探索中の状態 $(p, \rho)$ における評価結果が「経路上の千日手枝刈りに依存したか」を表すフラグを `path_dep` とする（内部ループのみによる不詰みは $\mathrm{Dep}_{\mathrm{ext}} = \emptyset$ であれば純粋化可能だが、外部祖先 $\mathrm{Anc}(\rho)$ に依存した場合は `path_dep = true`）。

### 3.2 3体系別のTT格納・再利用条件一覧（`THM-04`, `CNT-01`〜`CNT-03`）

#### (A) 位置ゲーム（$\mathcal{G}_{\mathrm{pos}}$、履歴なしの意味論）
| 結論種別 | 意味論 | TT格納条件（必要十分 / 健全十分） | TT再利用条件（状態 $p$ での参照時） | 備考 |
|---|---|---|---|---|
| `MATE` | $\mathsf{Mate}_{\mathrm{pos}}(p)$ | **[必要十分]** $p \in W^{\mathrm{pos}}$ が証明済み | **[必要十分]** 同一局面 $p$ に一致すれば無条件再利用可 | 位置ゲームでは経路概念がないため無条件 |
| `NO_MATE` | $\mathsf{NoMate}_{\mathrm{pos}}(p)$ | **[必要十分]** 閉じた玉方不変集合 $W \ni p$ が存在（外部依存なし） | **[必要十分]** 同一局面 $p$ に一致すれば無条件再利用可 | 有限閉包の確認が必要 |
| `UB(U)` | $L_{\mathrm{pos}}^*(p) \le U$ | **[必要十分]** $p \in W_U^{\mathrm{pos}}$ が証明済み | **[必要十分]** 要求上限 $U_{\mathrm{req}} \ge U$ なら再利用可 | より小さい $U$ で上書き更新可 |
| `LB(D)` | $L_{\mathrm{pos}}^*(p) > D$ | **[必要十分]** $p \notin W_D^{\mathrm{pos}}$ が証明済み | **[必要十分]** 要求下限 $D_{\mathrm{req}} \le D$ なら再利用可 | より大きい $D$ で上書き更新可 |

#### (B) 履歴付き探索（$\mathcal{G}_{\mathrm{hist}}^{(r)}$、$r \ge 2$、千日手枝刈りあり）
探索木は履歴状態 $(p, \rho)$ 上を走るが、TTは局面 $p$ のみ（履歴を捨てたキー）で引かれるため、**格納時**と**再利用時**の双方に非対称な制約が生じる。

| 結論種別 | 探索で得た事実 | TT格納条件（局面キー $p$ へ格納してよい条件） | TT再利用条件（別経路 $(p, \rho')$ で引く条件） | 根拠 |
|---|---|---|---|---|
| `MATE` | $\mathsf{Mate}_{\mathrm{hist}}^{(r)}(p, \rho)$ | **[健全十分]** 常に $p \in W^{\mathrm{pos}}$ を含意するため、`MATE_POS` として格納可（千日手制約を外しても詰みは保存される） | **[重要・二段階]**<br>1. ルート探索の途中節点で **$\mathsf{Mate}_{\mathrm{pos}}(p)$ の証拠として使う場合**: もしルート $\rho_0=(p_0)$ の解を最終的に位置ゲームで再構成するなら利用可（ただし現経路 $\rho'$ 上での直接連結は $\mathrm{Anc}(\rho') \cap \mathrm{Reach}(\Pi_p) = \emptyset$ の確認が必要：`THM-03`(1)）。<br>2. **履歴付き手数・現在経路での合法詰みを保証する場合**: $\mathrm{Anc}(\rho') \cap \mathrm{Reach}(\Pi_p) = \emptyset$（$r=2$）が必要。無条件再利用は `THM-01` により **不健全**。 | `THM-01`, `THM-02`, `THM-03`(1) |
| `NO_MATE` | $\mathsf{NoMate}_{\mathrm{hist}}^{(r)}(p, \rho)$ | **[健全十分]** `path_dep == false`（すなわち $\mathrm{Dep}_{\mathrm{ext}} = \emptyset$ かつ閉じた位置的玉方戦略の存在が確認済み）のときのみ格納可。**`path_dep == true` の場合は格納禁止**。 | **[健全十分]** 純粋 `NO_MATE_POS` として格納されたエントリは、任意の別経路 $(p, \rho')$ で無条件に再利用可（`THM-03`(2)）。 | `THM-03`(2) |
| `UB(U)` | $L_{\mathrm{hist}}^{(r)}(p, \rho) \le U$ | **[健全十分]** $L_{\mathrm{pos}}^*(p) \le L_{\mathrm{hist}}^{(r)}(p, \rho) \le U$ なので、`UB_POS(U)` として格納可。 | **[健全十分]** 要求上限 $U_{\mathrm{req}} \ge U$ かつ、(i) 位置的詰み上界のみを求めるなら利用可（ただし抽出時にサイクル除去が必要）、(ii) 現在経路 $\rho'$ での $L_{\mathrm{hist}}^{(r)}(p, \rho') \le U$ を主張するなら $\mathrm{Anc}(\rho') \cap \mathrm{Reach}(\Pi_p) = \emptyset$ が必要。 | `THM-02`, `THM-03`(1) |
| `LB(D)` | $L_{\mathrm{hist}}^{(r)}(p, \rho) > D$ | **[健全十分]** `path_dep == false`（千日手枝刈りに一度も依存せず、全枝が深さ $D$ 超過または `NO_CHECKS` で閉じた）のときのみ `LB_POS(D)` として格納可。**千日手カットを1回でも含む場合は格納禁止**（さもなければ `THM-01` の経路2で得た偽の不詰みを経路1へ汚染する）。 | **[健全十分]** 純粋 `LB_POS(D)` として格納されたエントリは、要求下限 $D_{\mathrm{req}} \le D$ であれば任意の別経路 $(p, \rho')$ で無条件再利用可（`THM-03`(3)）。 | `THM-01`, `THM-03`(3) |

#### (C) 純粋有界探索（深さ上限 $D$ / $U$ 付き、千日手枝刈りなし）
深さ残余 $rem$ が 1 手ごとに厳密に 1 減少するため、探索木は自然に有限深さで終了し、**千日手枝刈りを導入する必要がない**。

| 結論種別 | 意味論 | TT格納条件（キー $(p, rem)$ または $p$ への上下界） | TT再利用条件 | 備考 |
|---|---|---|---|---|
| `MATE_<=U` (`UB(U)`) | $L_{\mathrm{pos}}^*(p) \le U$ | **[必要十分]** 残余深さ $U$ 内で詰み発見 | **[必要十分]** 現在の残余深さ $rem \ge U$ なら再利用可 | 千日手枝刈りなしのため完全に経路独立（`THM-04`） |
| `NO_MATE_<=D` (`LB(D)`) | $L_{\mathrm{pos}}^*(p) > D$ | **[必要十分]** 残余深さ $D$ 内で全王手が詰まず（ノード/時間打ち切りでない完全探索） | **[必要十分]** 現在の残余深さ $rem \le D$ なら再利用可 | **千日手枝刈りを混ぜた瞬間にこの必要十分性は崩壊し (B) に降格する** |

- **`THM-04`（純粋有界探索の経路独立性とTT健全性） `[PROVEN]`**
  - **適用前提**: `PRE-01`, `PRE-05`。探索が千日手枝刈りを一切行わず（`REPETITION` 終端を持たず）、ノード/時間打ち切りなしに深さ残余 $rem$ で完全評価を行うこと。
  - **主張**:
    純粋有界探索が局面 $p$・残余深さ $rem$ に対して返す真偽値は、$p$ に至る経路 $\rho$ に一切依存せず、位置ゲームの $p \in W_{rem}^{\mathrm{pos}}$ と厳密に同値である。したがって、$(p, U)$ の `UB` 格納および $(p, D)$ の `LB` 格納と上記表 (C) の再利用規則は **健全かつ完全** である。
  - **証明**:
    $rem$ に関する帰納法で直ちに成立する。$rem = 0$ では $\mathrm{IsMated}(p)$ のみに依存し経路無関係。$rem = k + 1$ では OR/AND ともに子局面 $q \in \mathrm{Succ}(p)$ での残余深さ $k$ の値のみに依存し、帰納法の仮定よりそれらは $q \in W_k^{\mathrm{pos}}$ に一致する。ゆえに結果は $p \in W_{k+1}^{\mathrm{pos}}$ に厳密に一致する。 $\blacksquare$

- **`CNT-01`（TT汚染防止契約：履歴付き探索における厳格ルール）**:
  1. 履歴付き探索（df-pn等）において、外部祖先 $\mathrm{Anc}(\rho)$ との千日手・劣後ループ検出に依存して導かれた `NO_MATE` または `LB(D)` は、**決して** 局面キーのみのTTへ格納してはならない。
  2. 探索中に TT の `MATE` / `UB(U)` を再利用してルート局面 $p_0$ の詰みを結論付けた場合、**TTの参照結果そのままを証明としてはならず**、必ず独立検証可能な非巡回 `ProofDag` を抽出（必要ならサイクル除去・再探索）し、独立検証器に通過させなければならない。
  3. Zobrist ハッシュ衝突の可能性が残るTTは「探索ヒューリスティック（Oracle）」としてのみ位置づけ、数学的確証の根拠としては一切用いない（`[SOLVER-ASSUMPTION]` の明確な隔離）。

---

## 4. 持駒優越単調性の位置ゲーム・履歴ゲーム分離証明（課題4）

詰将棋ソルバの高速化において、持駒優越（hand dominance: 盤面と手番が同じで攻方の持駒が多い局面の方が詰みやすい）は極めて重要な性質である。しかし、**位置ゲームでは成立する単調性が、履歴付きゲーム（特に初回再訪千日手 $r=2$）では一般には成立しない**。本節ではこれを厳密に分離して証明する。

### 4.1 持駒優越関係の定義（`DEF-06`）

- **`DEF-06`（持駒優越半順序 $\preceq$）**:
  2つの整形式局面 $p = (B, H_{\mathrm{atk}}, H_{\mathrm{def}}, \tau)$ と $p' = (B', H'_{\mathrm{atk}}, H'_{\mathrm{def}}, \tau')$ について、$p \preceq p'$（$p'$ が $p$ を **持駒優越する**）とは以下を満たすことと定義する：
  1. $B = B'$ かつ $\tau = \tau'$
  2. すべての駒種 $t \in \{\mathrm{P,L,N,S,G,B,R}\}$ について、
     $$H_{\mathrm{atk}}(t) \le H'_{\mathrm{atk}}(t) \quad \text{かつ} \quad H_{\mathrm{def}}(t) \ge H'_{\mathrm{def}}(t)$$
  （注意: `PRE-03a` 駒保存モデルの下では $H_{\mathrm{atk}} + H_{\mathrm{def}} = T - \mathrm{OnBoard}(B)$ より、$H_{\mathrm{atk}} \le H'_{\mathrm{atk}}$ は自動的に $H_{\mathrm{def}} \ge H'_{\mathrm{def}}$ を含意する。しかし `PRE-03b` 盤外駒許容モデルでは両方の不等式が必須である。）

### 4.2 位置ゲームにおける持駒優越単調性（`THM-05`）

- **`LEM-02`（合法手集合の優越保存） `[PROVEN]`**
  - **適用前提**: `PRE-01`, `PRE-05`（単玉 `PRE-02a`・双玉 `PRE-02b`、および `PRE-03a`/`PRE-03b` のいずれでも成立）。
  - **主張**: $p \preceq p'$ とする。
    1. $\tau = \mathrm{ATK}$（OR局面）のとき、任意の $m \in \mathcal{A}_{\mathrm{ATK}}(p)$ に対し、
       - $m$ が盤上移動または歩以外の駒打ちであれば、$m \in \mathcal{A}_{\mathrm{ATK}}(p')$ かつ $\delta(p, m) \preceq \delta(p', m)$。
       - $m$ が歩打ち（$\mathrm{Drop}(\mathrm{P}, sq)$）であるとき、$p'$ においては $H'_{\mathrm{def}} \le H_{\mathrm{def}}$ のため、$p$ では打ち歩詰めにならなかった歩打ちが **$p'$ では打ち歩詰め（玉方の合駒・対応手減少による）になる可能性** があるか？
         → **精密検証**: 歩打ち $m = \mathrm{Drop}(\mathrm{P}, sq)$ による王手は玉の頭（隣接マス）への打ちであり、**合駒は物理的に不可能**である。玉方の回避手は「玉の移動」または「盤上の玉方駒による歩の捕獲」のみであり、これらは盤面 $B = B'$ のみに依存し $H_{\mathrm{def}}$ に依存しない！また双玉時、玉方の応手が攻方玉への打ち歩詰めになるケースも歩打ち王手への応手（盤上移動のみ）では起きない。ゆえに **歩打ちの打ち歩詰め判定は盤面 $B$ のみに依存し、持駒 $(H_{\mathrm{atk}}, H_{\mathrm{def}})$ に完全に独立** である。
         したがって、すべての $m \in \mathcal{A}_{\mathrm{ATK}}(p)$ について $m \in \mathcal{A}_{\mathrm{ATK}}(p')$ かつ $\delta(p, m) \preceq \delta(p', m)$ が厳密に成立する！
    2. $\tau = \mathrm{DEF}$（AND局面）のとき、任意の $m' \in \mathcal{A}_{\mathrm{DEF}}(p')$ に対し、
       - $m'$ が盤上移動なら $m' \in \mathcal{A}_{\mathrm{DEF}}(p)$ かつ $\delta(p, m') \preceq \delta(p', m')$。
       - $m'$ が合駒打ち $\mathrm{Drop}(t, sq)$ なら、$H_{\mathrm{def}}(t) \ge H'_{\mathrm{def}}(t) \ge 1$ より $p$ でも駒 $t$ を所持しており、さらに双玉（`PRE-02b`）で $t = \mathrm{P}$ の場合の「玉方による攻方玉への打ち歩詰め禁止」も上記と同じ理由（隣接マスへの歩打ちは攻方の合駒不可で盤面 $B$ のみに依存）から $p$ と $p'$ で完全に一致する。ゆえに $m' \in \mathcal{A}_{\mathrm{DEF}}(p)$ かつ $\delta(p, m') \preceq \delta(p', m')$ が成立する！
  - **帰結**:
    - OR局面では $\mathcal{A}_{\mathrm{ATK}}(p) \subseteq \mathcal{A}_{\mathrm{ATK}}(p')$ かつ共通手 $m$ で $\delta(p, m) \preceq \delta(p', m)$。
    - AND局面では $\mathcal{A}_{\mathrm{DEF}}(p') \subseteq \mathcal{A}_{\mathrm{DEF}}(p)$ かつ共通手 $m'$ で $\delta(p, m') \preceq \delta(p', m')$。 $\blacksquare$

- **`THM-05`（位置ゲームにおける持駒優越単調性定理） `[PROVEN]`**
  - **適用前提**: `PRE-01`, `PRE-05`（単玉 `PRE-02a`・双玉 `PRE-02b`、`PRE-03a`/`PRE-03b`、任意手番 `PRE-04b` すべてで成立。無駄合排除を行わない $\mathcal{M}_0$ であることが本質的）。
  - **主張**: $p \preceq p'$ ならば、任意の $d \in \mathbb{N}$ に対して
    $$p \in W_d^{\mathrm{pos}} \implies p' \in W_d^{\mathrm{pos}}$$
    したがって、
    1. $L_{\mathrm{pos}}^*(p') \le L_{\mathrm{pos}}^*(p)$
    2. $\mathsf{Mate}_{\mathrm{pos}}(p) \implies \mathsf{Mate}_{\mathrm{pos}}(p')$
    3. $\mathsf{NoMate}_{\mathrm{pos}}(p') \implies \mathsf{NoMate}_{\mathrm{pos}}(p)$
    4. $\mathsf{Mate}_{\le U}^{\mathrm{pos}}(p) \implies \mathsf{Mate}_{\le U}^{\mathrm{pos}}(p')$ および $\mathsf{NoMate}_{\le D}^{\mathrm{pos}}(p') \implies \mathsf{NoMate}_{\le D}^{\mathrm{pos}}(p)$
  - **証明**:
    $d$ に関する数学的帰納法による。
    - 基底 $d = 0$: $p \in W_0^{\mathrm{pos}} \iff p \in \mathcal{P}_{\mathrm{AND}} \land \mathcal{A}_{\mathrm{DEF}}(p) = \emptyset$。`LEM-02`(2) より $\mathcal{A}_{\mathrm{DEF}}(p') \subseteq \mathcal{A}_{\mathrm{DEF}}(p) = \emptyset$ なので $p' \in W_0^{\mathrm{pos}}$。
    - 帰納ステップ $d \to d+1$:
      - $p \in \mathcal{P}_{\mathrm{OR}}$ のとき、$\exists m \in \mathcal{A}_{\mathrm{ATK}}(p)$ で $\delta(p, m) \in W_d^{\mathrm{pos}}$。`LEM-02`(1) より $m \in \mathcal{A}_{\mathrm{ATK}}(p')$ かつ $\delta(p, m) \preceq \delta(p', m)$。帰納法の仮定より $\delta(p', m) \in W_d^{\mathrm{pos}}$ ゆえ $p' \in W_{d+1}^{\mathrm{pos}}$。
      - $p \in \mathcal{P}_{\mathrm{AND}}$ のとき、任意の $m' \in \mathcal{A}_{\mathrm{DEF}}(p')$ に対し `LEM-02`(2) より $m' \in \mathcal{A}_{\mathrm{DEF}}(p)$ かつ $\delta(p, m') \preceq \delta(p', m')$。仮定より $\delta(p, m') \in W_d^{\mathrm{pos}}$ なので帰納法の仮定より $\delta(p', m') \in W_d^{\mathrm{pos}}$。よって $p' \in W_{d+1}^{\mathrm{pos}}$。 $\blacksquare$
  - **注意**: 無駄合排除を導入するモデル（Phase 3 以降）では、玉方の合駒 $m'$ が $p$ で無駄合と判定されても $p'$ で無駄合でない場合があり得るため、`THM-05` の直接適用には別途検証が必要である。

### 4.3 履歴付きゲームにおける持駒優越単調性の破綻と回復（`THM-06`, `THM-07`）

- **`THM-06`（厳密一致千日手付き履歴ゲームにおける持駒優越単調性の破綻：反例定理） `[PROVEN / DISPROVEN: 一般には偽]`**
  - **適用前提**: 千日手規則 `PRE-06a` または `PRE-06b`（厳密一致 $q = q'$ のみを千日手と判定する履歴ゲーム $\mathcal{G}_{\mathrm{hist}}^{(r)}$）。
  - **主張**: 同一の既存履歴プレフィックス（祖先集合）$\mathrm{Anc}(\rho)$ を持つ2つの履歴状態 $(p, \rho)$ と $(p', \rho')$（ただし $\mathrm{Anc}(\rho) = \mathrm{Anc}(\rho')$ かつ $p \preceq p'$）であっても、**一般には**
    $$\mathsf{Mate}_{\mathrm{hist}}^{(r)}(p, \rho) \;\not\!\!\implies \mathsf{Mate}_{\mathrm{hist}}^{(r)}(p', \rho')$$
    である。
  - **証明（反例メカニズム）**:
    $r = 2$ とし、祖先集合 $A = \mathrm{Anc}(\rho) = \mathrm{Anc}(\rho')$ に局面 $c'$ が含まれているが、$c' \neq c$ かつ $c \prec c'$ なる局面 $c$ は $A$ に含まれていない状況を想定する。
    - $p$ から唯一の詰み手順 $m$ を指すと $c = \delta(p, m)$ へ遷移する。$c \notin A$ なので千日手にならず、そのまま詰み終端 $t$ へ到達し $\mathsf{Mate}_{\mathrm{hist}}^{(2)}(p, \rho) = \mathrm{true}$。
    - 一方、持駒が多い優越局面 $p' \succ p$ から同じ手 $m$ を指すと $c' = \delta(p', m)$ へ遷移するが、ちょうど **$c' \in A$** に衝突してしまい、厳密一致千日手 $\mathrm{IsRep}_2(c', \rho' \cdot c')$ が発火して攻方敗北となる。もし $p'$ に他の詰み筋がなければ $\mathsf{Mate}_{\mathrm{hist}}^{(2)}(p', \rho') = \mathrm{false}$ となる。
    （直感: 持駒が多いせいで、過去に踏んだ厳密同一局面と「運悪く一致」して千日手負けを踏む現象。） $\blacksquare$

- **`THM-07`（履歴付きゲームで持駒優越単調性が回復する2つの十分条件） `[PROVEN]`**
  - **適用前提**: `PRE-01`, `PRE-05`。
  - **主張**: 以下のいずれかが成り立つとき、履歴付きゲームでも持駒優越単調性が厳密に回復する。
    1. **ルート（空履歴）条件**: $\rho = (p)$ かつ $\rho' = (p')$ ならば、`THM-02` と `THM-05` の合成により
       $$p \preceq p' \implies L_{\mathrm{hist}}^{(r)}(p', (p')) \le L_{\mathrm{hist}}^{(r)}(p, (p))$$
       が無条件に成立する。
    2. **劣後ループ禁止規則（`PRE-06c`）の下での優越履歴比較**:
       経路上の終了条件を「厳密一致」ではなく「祖先 $a \in \mathrm{Anc}(\rho)$ に対して $q \preceq a$ となった瞬間に攻方敗北（劣後ループ禁止）」と定義したゲーム $\mathcal{G}_{\mathrm{dom}}$ を考える。
       このとき、$p \preceq p'$ かつ $\mathrm{Anc}(\rho')$ の任意の要素 $a'$ に対して $\exists a \in \mathrm{Anc}(\rho)$ で $a' \preceq a$ が成り立つ（特に $\mathrm{Anc}(\rho) = \mathrm{Anc}(\rho')$）ならば、
       $$L_{\mathrm{dom}}(p', \rho') \le L_{\mathrm{dom}}(p, \rho)$$
       が成立する。
  - **証明**:
    (1) は `THM-02`（$L_{\mathrm{hist}}^{(r)}(q, (q)) = L_{\mathrm{pos}}^*(q)$）と `THM-05`（$L_{\mathrm{pos}}^*(p') \le L_{\mathrm{pos}}^*(p)$）の直接帰結。
    (2) 劣後ループ規則の下では、$\delta(p, m) \preceq \delta(p', m)$ に対して、もし $p'$ 側で $\delta(p', m) \preceq a' \in \mathrm{Anc}(\rho')$ により劣後ループ負けになるなら、仮定より $\exists a \in \mathrm{Anc}(\rho)$ で $a' \preceq a$ であり、$\preceq$ の推移律から $\delta(p, m) \preceq \delta(p', m) \preceq a' \preceq a$ となるため、**$p$ 側でも必ず劣後ループ負けになっていた**ことになる。ゆえに対偶として、$p$ 側で劣後ループを回避できた手は $p'$ 側でも必ず回避できる。残りは `THM-05` と同じ帰納法で成立する。 $\blacksquare$

- **`COR-02`（劣後ループ枝刈りのルート健全性） `[PROVEN]`**
  空履歴のルート $p_0$ において、劣後ループ禁止規則（`PRE-06c`、既存実装 `kagero_tsume.cpp` の `hand_ge(anc.black_hand, pos.hand[BLACK])` に相当）を用いても、ルート詰み手数および詰み・不詰み判定は位置ゲームと一致する（`PRE-03a` 駒保存モデル下）。
  **証明**: `LEM-01`(1) の単純最適戦略 $\sigma^*$ に沿って進むと $L_{\mathrm{pos}}^*$ が厳密単調減少する。もし途中の局面 $q$ が祖先 $a$ に対して $q \preceq a$ を満たしたとすると、`THM-05` より $L_{\mathrm{pos}}^*(a) \le L_{\mathrm{pos}}^*(q)$ となり、$L_{\mathrm{pos}}^*$ の厳密単調減少（$L_{\mathrm{pos}}^*(q) < L_{\mathrm{pos}}^*(a)$）と矛盾する！よって最適戦略 $\sigma^*$ は劣後ループを一度も踏まない。逆向きは追加制約の除去により自明。
  **重要制約**: ただしこれは **ルート $\rho_0 = (p_0)$ かつ `PRE-03a`（駒保存）** の場合であり、盤外駒許容 `PRE-03b` では $H_{\mathrm{def}}(q) \ge H_{\mathrm{def}}(a)$ の確認なしに `hand_ge(anc.atk, cur.atk)` だけで枝刈りするのは **不健全** である。また、途中節点で劣後ループ枝刈りに依存して得た不詰みは `path_dep = true` としてTT格納禁止（`CNT-01`）としなければならない。 $\blacksquare$

---

## 5. 無制限不詰み戦略グラフの厳密定義と独立検証アルゴリズム（課題5）

有限の証明オブジェクトによって「何手かけても絶対に詰まない（$\mathsf{NoMate}_{\mathrm{pos}}(p_0)$）」を数学的に証明するには、探索打ち切りではなく、玉方が攻方の全王手を永久に逃れ続ける **閉じた有限不変戦略グラフ（Closed Defender Strategy Graph）** を提示する必要がある。

### 5.1 無制限不詰み戦略グラフの厳密定義（`DEF-07`）

- **`DEF-07`（無制限不詰み戦略グラフ: Unbounded No-Mate Strategy Graph）**:
  整形式局面 $p_0 \in \mathcal{P}$ に対する **無制限不詰み戦略グラフ** とは、有限有向グラフ $G = (V, E, v_0, \lambda, \mu)$ であって、以下の 5 群の条件をすべて満たすものをいう：
  1. **型とラベリング**:
     - $V$ は有限頂点集合（$|V| < \infty$）、$v_0 \in V$ はルート頂点。
     - $\lambda : V \to \mathcal{P}$ は各頂点への整形式局面の割り当てであり、$\lambda(v_0) = p_0$。
     - 各頂点 $v \in V$ には種別 $\mathrm{kind}(v) \in \{\mathrm{ATTACK\_ALL}, \mathrm{DEFEND\_CHOICE}, \mathrm{NO\_CHECKS}\}$ が割り当てられ、$\mu : E \to \mathcal{M}$ は各辺への合法着手の割り当てである。
  2. **終端条件（Terminal Conditions）**:
     - $\mathrm{kind}(v) = \mathrm{NO\_CHECKS}$ のとき、$\lambda(v) \in \mathcal{P}_{\mathrm{OR}}$ かつ $\mathcal{A}_{\mathrm{ATK}}(\lambda(v)) = \emptyset$（合法王手が 0 本）かつ出次数 $\mathrm{deg}^+(v) = 0$。
     - **禁止種別**: 詰み終端（`MATED`）、深さ打ち切り葉（`BOUND_EXHAUSTED`）、および千日手葉（`REPETITION`）は **一切存在してはならない**。
  3. **閉包条件（Closure Conditions）**:
     - **OR頂点（$\mathrm{kind}(v) = \mathrm{ATTACK\_ALL}$）**:
       - $\lambda(v) \in \mathcal{P}_{\mathrm{OR}}$ かつ $\mathcal{A}_{\mathrm{ATK}}(\lambda(v)) \neq \emptyset$。
       - **全合法王手網羅**: すべての $m \in \mathcal{A}_{\mathrm{ATK}}(\lambda(v))$ に対して、$\mu(v, u) = m$ かつ $\lambda(u) = \delta(\lambda(v), m)$ を満たす辺 $(v, u) \in E$（$u \in V$）が **厳密に 1 本** 存在する（漏れ・余剰・不正遷移・状態不一致を一切許さない）。
     - **AND頂点（$\mathrm{kind}(v) = \mathrm{DEFEND\_CHOICE}$）**:
       - $\lambda(v) \in \mathcal{P}_{\mathrm{AND}}$ かつ $\mathcal{A}_{\mathrm{DEF}}(\lambda(v)) \neq \emptyset$（詰み終端でない）。
       - **玉方応手選択**: 出次数 $\mathrm{deg}^+(v) = 1$ であり、唯一の辺 $(v, u) \in E$ について $m = \mu(v, u) \in \mathcal{A}_{\mathrm{DEF}}(\lambda(v))$ かつ $\lambda(u) = \delta(\lambda(v), m)$ を満たす（すなわち $u \in V$ へ閉じて遷移する）。
  4. **循環の許容条件（Cycle Admissibility Conditions）**:
     - グラフ $G$ は **有向閉路（サイクル・back-edge）を無制限に許容する**。
     - ただし、サイクルを形成する back-edge $(v, u) \in E$ についても、通常の辺と全く同じく **$\mu(v, u) \in \mathcal{A}(\lambda(v))$ かつ $\lambda(u) = \delta(\lambda(v), \mu(v, u))$（厳密同値 `ExactBoardKey` 一致）** を満たさなければならない。
     - サイクル上に `MATED` 頂点は存在し得ない（全AND頂点が `DEFEND_CHOICE` として合法応手を持ち、グラフ内に閉じているため）。
  5. **到達可能性（整形式性・任意だが推奨）**:
     - すべての $v \in V$ は $v_0$ から $E$ に沿って到達可能である（孤立ゴミ節点の禁止）。

### 5.2 無制限不詰み戦略グラフの健全性・完全性定理（`THM-08`）

- **`THM-08`（有限戦略グラフによる無制限不詰み証明の健全性および完全性） `[PROVEN]`**
  - **適用前提**: `PRE-01`, `PRE-05`（単玉 `PRE-02a`・双玉 `PRE-02b`、`PRE-03a`/`PRE-03b`、任意手番 `PRE-04b` すべてで成立）。
  - **主張**:
    1. **健全性（Soundness）**: 局面 $p_0$ に対して `DEF-07` を満たす有限戦略グラフ $G$ が存在するならば、$\mathsf{NoMate}_{\mathrm{pos}}(p_0)$ が成立する。さらに任意の履歴 $\rho$（末尾 $p_0$）および任意の $r \ge 2$ に対して $\mathsf{NoMate}_{\mathrm{hist}}^{(r)}(p_0, \rho)$ が成立する。
    2. **完全性（Completeness）**: 逆に $\mathsf{NoMate}_{\mathrm{pos}}(p_0)$ が成立するならば、`DEF-07` を満たす有限戦略グラフ $G$（頂点数 $|V| \le |\mathcal{P}| < \infty$、各局面最大 1 頂点）が必ず存在する。
  - **証明**:
    1. **健全性（余帰納法 / 距離帰納法）**:
       $S := \{\lambda(v) \mid v \in V\} \subseteq \mathcal{P}$ とおく。任意の $d \in \mathbb{N}$ について $S \cap W_d^{\mathrm{pos}} = \emptyset$ を $d$ の帰納法で示す。
       - $d = 0$: $W_0^{\mathrm{pos}} = \mathcal{T}_{\mathrm{mate}}$。任意の $v \in V$ について、$\lambda(v) \in \mathcal{P}_{\mathrm{AND}}$ ならば $\mathrm{kind}(v) = \mathrm{DEFEND\_CHOICE}$ ゆえ $\mathcal{A}_{\mathrm{DEF}}(\lambda(v)) \neq \emptyset$、すなわち $\lambda(v) \notin \mathcal{T}_{\mathrm{mate}}$。よって $S \cap W_0^{\mathrm{pos}} = \emptyset$。
       - $d \to d+1$: 任意に $v \in V$ をとる。
         - $\lambda(v) \in \mathcal{P}_{\mathrm{OR}}$ のとき: `NO_CHECKS` なら $\mathrm{Succ}(\lambda(v)) = \emptyset$ ゆえ $\lambda(v) \notin W_{d+1}^{\mathrm{pos}}$。`ATTACK_ALL` なら全 $q \in \mathrm{Succ}(\lambda(v))$ が $S$ に属し、帰納法の仮定より $q \notin W_d^{\mathrm{pos}}$。よって $\lambda(v) \notin W_{d+1}^{\mathrm{pos}}$。
         - $\lambda(v) \in \mathcal{P}_{\mathrm{AND}}$ のとき: `DEFEND_CHOICE` の唯一辺 $(v, u)$ により $q = \lambda(u) \in \mathrm{Succ}(\lambda(v)) \cap S$ が存在し、帰納法の仮定より $q \notin W_d^{\mathrm{pos}}$。よって $\lambda(v) \notin W_{d+1}^{\mathrm{pos}}$。
       以上よりすべての $d \ge 0$ で $S \cap W_d^{\mathrm{pos}} = \emptyset$、したがって $p_0 = \lambda(v_0) \notin W^{\mathrm{pos}}$ すなわち $\mathsf{NoMate}_{\mathrm{pos}}(p_0)$。さらに `THM-03`(2) より任意の履歴 $\rho$ で $\mathsf{NoMate}_{\mathrm{hist}}^{(r)}(p_0, \rho)$ が従う。
    2. **完全性**:
       $\mathsf{NoMate}_{\mathrm{pos}}(p_0)$ とする。`LEM-01`(2) により記憶不要の玉方必勝戦略 $\tau^* : (\mathcal{P} \setminus W^{\mathrm{pos}}) \cap \mathcal{P}_{\mathrm{AND}} \to \mathcal{M}$ が存在する。
       $p_0$ から出発して、OR局面では全合法王手、AND局面では $\tau^*(p)$ のみを辿って到達可能な局面集合 $V \subseteq \mathcal{P} \setminus W^{\mathrm{pos}}$ を構成し、$\lambda = \mathrm{id}_V$ とおく。$|\mathcal{P}| < \infty$ より $V$ は有限であり、構成法から `DEF-07` の全条件（終端・閉包・許容循環・到達可能性）を満たす。 $\blacksquare$

### 5.3 無制限不詰み戦略グラフの独立検証アルゴリズム（`ALG-01`）

独立検証器はソルバの内部状態（TT・pn/dn値・探索木）を一切参照せず、証明書グラフ $G = (V, E, v_0, \lambda, \mu)$ と基本ルールエンジン $\mathcal{M}_0$ のみを用いて、以下の決定論的アルゴリズム `VerifyNoMate(p_0, G, Budget)` を実行する。

```text
Algorithm VerifyNoMate(p_0, G = (V, E, v_0, λ, μ), Budget):
  1. [基本構文・入口検証]
     - If not WellFormed(p_0) or v_0 ∉ V: return INVALID(INVALID_INITIAL_POSITION)
     - If λ(v_0) ≠ p_0 (厳密一致 ExactBoardKey): return INVALID(STATE_MISMATCH)
     - 頂点IDの重複・範囲外参照を検査; 違反時は INVALID(INVALID_NODE_ID / INVALID_DAG_STRUCTURE)

  2. [到達可能性検査（BFS/DFS from v_0）]
     - Reachable := BFS(G, v_0)  // 予算 Budget(node/time/mem) 超過時は UNKNOWN
     - If Reachable ≠ V: return INVALID(UNREACHABLE_NODE)

  3. [全頂点の局所閉包・終端・遷移検証]
     - For each v ∈ V:
       - Check Budget; 超過時は return UNKNOWN(VERIFY_*_LIMIT)
       - p := λ(v)
       - If not WellFormed(p): return INVALID(INVALID_NODE_POSITION)
       - Switch kind(v):
         Case NO_CHECKS:
           - If τ(p) ≠ ATK: return INVALID(TURN_MISMATCH)
           - If out_edges(v) ≠ ∅: return INVALID(INVALID_LEAF_CHILDREN)
           - If GenerateChecks_M0(p) ≠ ∅: return INVALID(INCOMPLETE_ATTACK_EXPANSION)
         Case ATTACK_ALL:
           - If τ(p) ≠ ATK: return INVALID(TURN_MISMATCH)
           - L := GenerateChecks_M0(p)
           - If L = ∅: return INVALID(EMPTY_ATTACK_ALL)
           - Out := out_edges(v)
           - If |Out| ≠ |L| or duplicate move in Out: return INVALID(INCOMPLETE_OR_DUPLICATE_ATTACK)
           - For each (m, u) ∈ Out:
             - If m ∉ L: return INVALID(ILLEGAL_MOVE)
             - If λ(u) ≠ ApplyMove_M0(p, m) (厳密一致): return INVALID(STATE_MISMATCH)
         Case DEFEND_CHOICE:
           - If τ(p) ≠ DEF: return INVALID(TURN_MISMATCH)
           - If |out_edges(v)| ≠ 1: return INVALID(INVALID_DEFEND_CHOICE_DEGREE)
           - Let (m, u) be the unique out-edge of v
           - L := GenerateEvasions_M0(p)
           - If m ∉ L: return INVALID(ILLEGAL_MOVE)
           - If λ(u) ≠ ApplyMove_M0(p, m) (厳密一致): return INVALID(STATE_MISMATCH)
         Default (MATED, BOUND_EXHAUSTED, REPETITION, etc.):
           - return INVALID(FORBIDDEN_NODE_KIND)

  4. return VALID
```

- **計算量と決定性**:
  各頂点 $v \in V$ に対して合法手生成を 1 回、各辺に対して局面適用と厳密同値比較を 1 回行うのみであり、時間計算量は $O(|V| \cdot b_{\max})$（$b_{\max} \le 593$）、空間計算量は $O(|V|)$ である。グラフにサイクルが含まれていても、各頂点を 1 回ずつ検査するだけで完了するため **無限ループは一切発生しない**。
- **重要な補足（$\lambda(v)$ の省略表現と再構成）**:
  もし証明書フォーマットが各頂点に明示的な局面 $\lambda(v)$ を持たず、親からの着手適用で初めて $\lambda(v)$ を復元する方式を採る場合、アルゴリズムは BFS/DFS 中に最初に到達した際に `derived_state[u] := ApplyMove(derived_state[v], m)` を記録し、2回目以降の到達（合流・back-edge）時に `derived_state[u] == ApplyMove(derived_state[v], m)` を厳密比較する。この方式でも数学的に `DEF-07` と完全に同値である。

---

## 6. 全証明書体系の健全性・完全性定理および最短性証明（`DEF-08`〜`DEF-10`, `THM-09`〜`THM-12`）

### 6.1 4種の証明オブジェクトの定義

- **`DEF-08`（詰み・上界証明DAG: `Mate` / `Mate_<=U`）**:
  局面 $p_0$（および任意の初期履歴 $\rho_0$、デフォルトは空履歴 $\rho_0 = (p_0)$）に対する有限有向グラフ $G = (V, E, v_0, \lambda, \mu)$ が以下を満たすとき、`Mate_<=U(p_0, ρ_0)` 証明DAGと呼ぶ（$U = \infty$ が `Mate`）：
  1. **非巡回性（DAG）**: $G$ は有向閉路を持たない（トポロジカル順序が存在する）。
  2. **頂点種別**: `MATED`（$\tau=\mathrm{DEF}, \mathcal{A}_{\mathrm{DEF}}=\emptyset, \mathrm{deg}^+=0$）、`ATTACK_CHOICE`（$\tau=\mathrm{ATK}, \mathrm{deg}^+=1$, 合法王手）、`DEFEND_ALL`（$\tau=\mathrm{DEF}, \mathcal{A}_{\mathrm{DEF}} \neq \emptyset$, 全合法応手を厳密に1対1網羅）。`NO_CHECKS`, `BOUND_EXHAUSTED`, `REPETITION` は禁止。
  3. **状態整合**: $\lambda(v_0) = p_0$、かつ全辺 $(v, m, u)$ で $\lambda(u) = \delta(\lambda(v), m)$。
  4. **深さ上界**: ボトムアップ定義 $h(v) = 0$（`MATED`）、$h(v) = 1 + \max_{(v,u)\in E} h(u)$（内部節点）が $h(v_0) \le U$ を満たす。
  5. **履歴非再訪条件（非空 $\rho_0$ または $r$-千日手検証時）**:
     - $\rho_0 = (p_0)$（空履歴）のとき: $G$ の各根–葉経路上に同一局面が重複しない（厳密には `THM-09` の通り、非巡回DAGで各頂点が相異なる局面 $\lambda$ を持てば自動成立。同一局面を別頂点に複製する改ざんを防ぐため、経路上の局面重複または $\mathrm{Reach}(v)$ との非交差を検査する）。
     - 一般の $\rho_0$（$r=2$）のとき: $\mathrm{Anc}(\rho_0) \cap \mathrm{Reach}(v_0) = \emptyset$ かつ任意の経路上で同一局面が再訪されない。

- **`DEF-09`（有界不詰み証明DAG: `NoMate_<=D`）**:
  以下の2変種を厳密に区別する：
  - **`DEF-09a`（純粋位置的 `NoMate_<=D` — 本理論の推奨標準）**:
    非巡回DAG $G$ であって、頂点種別は `ATTACK_ALL`（全合法王手網羅）、`DEFEND_CHOICE`（1合法応手選択）、`NO_CHECKS`（$\mathrm{lb}=+\infty$）、`BOUND_EXHAUSTED`（$\mathrm{lb}=0$）のみを許し、**`MATED` および `REPETITION` を禁止する**。ボトムアップ下界：
    $$\mathrm{lb}(v) = \begin{cases} +\infty & (\mathrm{NO\_CHECKS}) \\ 0 & (\mathrm{BOUND\_EXHAUSTED}) \\ 1 + \min_{(v,u)\in E} \mathrm{lb}(u) & (\mathrm{ATTACK\_ALL}) \\ 1 + \mathrm{lb}(u) & (\mathrm{DEFEND\_CHOICE},\; (v,u)\in E) \end{cases}$$
    が $\mathrm{lb}(v_0) > D$（あるいは手数定義を「残余深さ $d_{\mathrm{req}}$ で詰まない」と揃えるなら、`BOUND_EXHAUSTED` を $\mathrm{lb}=0$ と置いた上で、攻方番で $D$ 手以内不詰みを示すには $\mathrm{lb}(v_0) \ge D + 1$、※ただし $\mathrm{BOUND\_EXHAUSTED}$ の位置が玉方番か攻方番かでパリティが 1 手ずれる点に注意。正確には $\forall v \in V,\; \mathrm{lb}(v)$ は「$v$ から詰み終端に達するまでに必要な最小手数の下界」であり、$p_0 \notin W_D^{\mathrm{pos}} \iff L_{\mathrm{pos}}^*(p_0) \ge D + 1$。ここで `BOUND_EXHAUSTED` が玉方番 $q \in \mathcal{P}_{\mathrm{AND}}$ に置かれると、もし $q$ が実は `MATED` なら $L_{\mathrm{pos}}^*(q) = 0$ なので $\mathrm{lb}(q) = 0$ がタイト；攻方番 $q \in \mathcal{P}_{\mathrm{OR}}$ に置かれるなら最短でも 1 手掛かるので $\mathrm{lb}(q) = 1$ も健全だが、安全側 $\mathrm{lb} = 0$ に統一しても $\mathrm{lb}(v_0) \ge D + 1$ を要求すれば完全に健全。なお、`DEFEND_CHOICE` を残余 0 で打ち切ることは `MATED` 見逃しに繋がるため、**`BOUND_EXHAUSTED` が許されるのは $\tau(p) = \mathrm{ATK}$（残余 0 手で王手を指せない）または残余 $d_{\mathrm{req}} = 0$ かつ $\neg \mathrm{IsMated}(p)$ の場合のみ**とするのが最も厳密である！）。
    → **パリティ・終端安全性の厳密定式化**:
    `BOUND_EXHAUSTED` 葉 $v$ について、
    - $\mathrm{lb}(v) = 0$ と定義し、ルート条件を $\mathrm{lb}(v_0) > D$（すなわち $\mathrm{lb}(v_0) \ge D + 1$）とすれば、仮に `BOUND_EXHAUSTED` 葉が実際には $L_{\mathrm{pos}}^* = 0$（詰み終端）であっても、ルートからその葉まで少なくとも $D + 1$ 手を要するため、$L_{\mathrm{pos}}^*(p_0) \ge D + 1 > D$ が **無条件に健全** である！（例: $D = 1$ のとき、攻方王手 1 手 → 玉方応手 1 手 → 攻方番葉 `BOUND_EXHAUSTED`($\mathrm{lb}=0$) なら $\mathrm{lb}(v_0) = 2 > 1$ となり、1手詰みでないことを健全に証明する。逆に 1 手詰みなら玉方番が `MATED` であり `DEFEND_CHOICE` が存在しないため、$\mathrm{lb}(v_0) \ge 2$ を作れない。）
    - これにより、`BOUND_EXHAUSTED` の手番や $\neg \mathrm{IsMated}$ チェックすら不要で $\mathrm{lb}(v) = 0 \land \mathrm{lb}(v_0) > D$ が統一的に健全となる！
  - **`DEF-09b`（千日手葉許容・履歴付き `NoMate_<=D`）**:
    `DEF-09a` に加え、`REPETITION` 葉（$\mathrm{lb} = +\infty, \mathrm{Dep}(v) = \{\lambda(v)\}$）を許容する変種。ただしこの変種が証明するのは **履歴付き下界 $\mathsf{NoMate}_{\le D}^{(r)}(p_0, \rho_0)$** のみであり、$\mathrm{Dep}(v) \neq \emptyset$ なる部分DAGの共有には `THM-03`(4) の制約が必須となる。

- **`DEF-10`（最短詰み・手数確定証明: Exact Shortest Mate）**:
  空履歴のルート $p_0 \in \mathcal{P}_{\mathrm{OR}}$ において、奇数 $n \ge 1$ が最短詰み手数 $L_{\mathrm{pos}}^*(p_0) = n$ であることの完全証明書は、以下の対 $(\Pi_{\mathrm{UB}}, \Pi_{\mathrm{LB}})$ である：
  1. $\Pi_{\mathrm{UB}}$: `DEF-08` を満たす `Mate_<=n(p_0, (p_0))` 証明書（$L_{\mathrm{pos}}^*(p_0) \le n$）。
  2. $n = 1$ のときは $\Pi_{\mathrm{LB}}$ 不要（$\tau(p_0) = \mathrm{ATK}$ より $L_{\mathrm{pos}}^*(p_0) \ge 1$ が自明）。$n \ge 3$ のときは `DEF-09a`（または空履歴下での `DEF-09b`）を満たす `NoMate_<=n-2(p_0, (p_0))` 証明書（$L_{\mathrm{pos}}^*(p_0) > n - 2$、パリティより $L_{\mathrm{pos}}^*(p_0) \ge n$）。

### 6.2 健全性・完全性・最短性定理（`THM-09`〜`THM-12`）

- **`THM-09`（`Mate` / `Mate_<=U` 証明DAGの健全性と完全性） `[PROVEN]`**
  - **適用前提**: `PRE-01`, `PRE-05`（`PRE-02a`/`PRE-02b`, `PRE-03a`/`PRE-03b`, `PRE-04b`）。
  - **主張**:
    1. **健全性**: `DEF-08` を満たす DAG $G$ が存在すれば、$\mathsf{Mate}_{\le U}^{\mathrm{pos}}(p_0)$（さらに非再訪条件を満たせば $\mathsf{Mate}_{\le U}^{(r)}(p_0, \rho_0)$）が成立し、$L_{\mathrm{pos}}^*(p_0) \le h(v_0) \le U$。
    2. **完全性**: 逆に $\mathsf{Mate}_{\le U}^{\mathrm{pos}}(p_0)$ が成立すれば、$\rho_0 = (p_0)$ に対して `DEF-08` を満たす非巡回 DAG $G$（$h(v_0) = L_{\mathrm{pos}}^*(p_0) \le U$）が存在する。
  - **証明**:
    1. 非巡回DAGのトポロジカル逆順に関する帰納法で、全 $v \in V$ に対し $\lambda(v) \in W_{h(v)}^{\mathrm{pos}}$ を示す。`MATED` は $h(v)=0$ で $W_0^{\mathrm{pos}}$ に属する。`ATTACK_CHOICE` は唯一の子 $u$ が $W_{h(u)}^{\mathrm{pos}}$ に属するので $\lambda(v) \in W_{1+h(u)}^{\mathrm{pos}} = W_{h(v)}^{\mathrm{pos}}$。`DEFEND_ALL` は全合法応手の子 $u$ が $W_{h(u)}^{\mathrm{pos}} \subseteq W_{\max h(u)}^{\mathrm{pos}}$ に属するので $\lambda(v) \in W_{1+\max h(u)}^{\mathrm{pos}} = W_{h(v)}^{\mathrm{pos}}$。履歴付きの場合も、非再訪条件により任意の根–葉経路で $\mathrm{IsRep}_r$ が発火しないため $W_{h(v)}^{(r)}$ に属する。
    2. `LEM-01`(1) の単純最適戦略 $\sigma^*$ に従い $p_0$ から到達可能な局面を頂点とするグラフを作れば、$L_{\mathrm{pos}}^*$ の厳密単調減少性より非巡回DAGとなり $h(v_0) = L_{\mathrm{pos}}^*(p_0) \le U$ を満たす。 $\blacksquare$

- **`THM-10`（純粋有界不詰み `NoMate_<=D` 証明DAGの健全性と完全性） `[PROVEN]`**
  - **適用前提**: `PRE-01`, `PRE-05`（`PRE-02a`/`PRE-02b`, `PRE-03a`/`PRE-03b`, `PRE-04b`）。
  - **主張**:
    1. **健全性**: `DEF-09a` を満たす非巡回 DAG $G$ が存在し $\mathrm{lb}(v_0) > D$ ならば、$\mathsf{NoMate}_{\le D}^{\mathrm{pos}}(p_0)$（すなわち $L_{\mathrm{pos}}^*(p_0) \ge \mathrm{lb}(v_0) > D$）が成立し、さらに任意の履歴 $\rho$ に対して $\mathsf{NoMate}_{\le D}^{(r)}(p_0, \rho)$ が成立する。
    2. **完全性**: 逆に $\mathsf{NoMate}_{\le D}^{\mathrm{pos}}(p_0)$ が成立すれば、`DEF-09a` を満たし $\mathrm{lb}(v_0) \ge D + 1$ となる有限非巡回 DAG $G$ が存在する。
  - **証明**:
    1. トポロジカル逆順の帰納法で、全 $v \in V$ に対し $L_{\mathrm{pos}}^*(\lambda(v)) \ge \mathrm{lb}(v)$ を示す。`NO_CHECKS` は $L_{\mathrm{pos}}^* = +\infty = \mathrm{lb}(v)$。`BOUND_EXHAUSTED` は任意の局面で $L_{\mathrm{pos}}^* \ge 0 = \mathrm{lb}(v)$。`ATTACK_ALL` は全合法王手 $u$ について $L_{\mathrm{pos}}^*(\lambda(u)) \ge \mathrm{lb}(u)$ より $L_{\mathrm{pos}}^*(\lambda(v)) = 1 + \min_u L_{\mathrm{pos}}^*(\lambda(u)) \ge 1 + \min_u \mathrm{lb}(u) = \mathrm{lb}(v)$。`DEFEND_CHOICE` は選んだ合法応手 $u$ について $L_{\mathrm{pos}}^*(\lambda(v)) = 1 + \max_{u' \in \mathrm{Succ}} L_{\mathrm{pos}}^*(u') \ge 1 + L_{\mathrm{pos}}^*(\lambda(u)) \ge 1 + \mathrm{lb}(u) = \mathrm{lb}(v)$。よって $L_{\mathrm{pos}}^*(p_0) \ge \mathrm{lb}(v_0) > D$。履歴への拡張は `THM-03`(3) による。
    2. $p_0 \notin W_D^{\mathrm{pos}}$ より、残余深さ $rem = D + 1$ から開始してトップダウンに木（または $(p, rem)$ を共有するDAG）を構成する：$rem = 0$ に達したら `BOUND_EXHAUSTED`($\mathrm{lb}=0$)、$p \in \mathcal{P}_{\mathrm{OR}}$ で $\mathcal{A}=\emptyset$ なら `NO_CHECKS`、それ以外の OR 節点は全王手を $rem - 1$ へ展開（$p \notin W_{rem-1}^{\mathrm{pos}}$ より全子が $W_{rem-2}^{\mathrm{pos}}$ に属さない）、AND 節点は $p \notin W_{rem-1}^{\mathrm{pos}}$ より $W_{rem-2}^{\mathrm{pos}}$ に属さない子 $q$ を 1 つ選んで $rem - 1$ へ遷移する。$rem$ が厳密減少するため非巡回であり、帰納的に $\mathrm{lb}(v) \ge rem$、ゆえに $\mathrm{lb}(v_0) \ge D + 1 > D$。 $\blacksquare$

- **`THM-11`（履歴付き有界不詰み `DEF-09b` の健全性と共有条件） `[PROVEN]`**
  - **適用前提**: `PRE-01`, `PRE-05`, `PRE-06b`（$r=2$）。
  - **主張**: `DEF-09b`（`REPETITION` 葉を含む）において、全頂点 $v$ の依存局面集合 $\mathrm{Dep}(v)$ をボトムアップに $\mathrm{Dep}(\mathrm{REPETITION}) = \{\lambda(v)\}$, $\mathrm{Dep}(\text{他葉}) = \emptyset$, $\mathrm{Dep}(\text{内部}) = \bigcup_{(v,u)\in E} \mathrm{Dep}(u)$ で計算するとき、
    1. 任意の $v \in V$ と $v_0 \to^* v$ なる任意の経路 $\pi$ に対し、$\mathrm{Dep}(v) \subseteq \mathrm{Anc}(\rho_0 \cdot \pi) \cup \{\lambda(v)\}$（特に、$\mathrm{Dep}(v) \neq \emptyset$ なる頂点 $v$ の入次数を $\le 1$ に制限し、かつ各 `REPETITION` 葉 $w$ の局面 $\lambda(w)$ が根からの唯一経路上の真の祖先または $\mathrm{Anc}(\rho_0)$ に含まれることを検証する）ならば、$L_{\mathrm{hist}}^{(2)}(p_0, \rho_0) \ge \mathrm{lb}(v_0) > D$ が健全に成立する。
    2. **重要注意**: $\rho_0 = (p_0)$（空履歴）のときに限り、`THM-02` により $L_{\mathrm{pos}}^*(p_0) = L_{\mathrm{hist}}^{(2)}(p_0, (p_0)) > D$ へ昇格できる。**$\mathrm{Anc}(\rho_0) \neq \emptyset$ のときに `DEF-09b` を用いて位置的下界 $L_{\mathrm{pos}}^*(p_0) > D$ を主張することは不健全である（`THM-01`）。** $\blacksquare$

- **`THM-12`（最短詰み手数確定定理） `[PROVEN]`**
  - **適用前提**: `PRE-01`, `PRE-04a`（$\tau(p_0) = \mathrm{ATK}$）, `PRE-05`, **空履歴 $\rho_0 = (p_0)$**。
  - **主張**: 奇数 $n \ge 1$ について、`DEF-10` の証明書対 $(\Pi_{\mathrm{UB}}, \Pi_{\mathrm{LB}})$ が独立検証器で `VALID` と判定されることは、$L_{\mathrm{pos}}^*(p_0) = n$ であることの **必要十分条件** である。
  - **証明**:
    攻方番 $p_0 \in \mathcal{P}_{\mathrm{OR}}$ からの詰み手数は、詰み終端が $\mathcal{P}_{\mathrm{AND}}$ であることから必ず奇数である（`LEM-03`: 手番パリティ不変量、$\tau(p_0)=\mathrm{ATK} \implies L_{\mathrm{pos}}^*(p_0) \in \{1, 3, 5, \dots\} \cup \{+\infty\}$）。
    - 健全性: `THM-09` より $L_{\mathrm{pos}}^*(p_0) \le n$。$n=1$ ならパリティより $L_{\mathrm{pos}}^*(p_0) = 1$。$n \ge 3$ なら `THM-10`（または空履歴下の `THM-11` + `THM-02`）より $L_{\mathrm{pos}}^*(p_0) > n - 2$、すなわち $L_{\mathrm{pos}}^*(p_0) \ge n - 1$。奇数性より $L_{\mathrm{pos}}^*(p_0) \ge n$。合わせて $L_{\mathrm{pos}}^*(p_0) = n$。
    - 完全性: $L_{\mathrm{pos}}^*(p_0) = n$ ならば `THM-09`(2) より $\Pi_{\mathrm{UB}}$ が、`THM-10`(2) より $\Pi_{\mathrm{LB}}$ がそれぞれ必ず存在する。 $\blacksquare$

---

## 7. 定理適用前提マトリクスと依存関係整理（課題6・課題7）

### 7.1 全定理の適用前提マトリクス（課題6）

| ID | 命題名 | 状態 | 単玉 `PRE-02a` | 双玉 `PRE-02b` | 攻方番 `PRE-04a` | 玉方番 `PRE-04b` | 駒保存 `PRE-03a` | 盤外駒 `PRE-03b` | 空履歴必須 | 不正局面 |
|---|---|---|---|---|---|---|---|---|---|---|
| `LEM-01` | 位置ゲーム記憶不要決定性 | `[PROVEN]` | 可 | 可 | 可 | 可 | 可 | 可 | N/A | 不可 |
| `LEM-02` | 合法手集合の優越保存 | `[PROVEN]` | 可 | 可 | 可 | 可 | 可 | 可（双方向不等式要） | N/A | 不可 |
| `THM-01` | 途中節点MATE経路依存反例 | `[PROVEN]` | 構造可（※） | 構造可（※） | 可 | 可 | 可 | 可 | 非空が本質 | 不可 |
| `THM-02` | ルート同値性定理 | `[PROVEN]` | 可 | 可 | 可 | 可 | 可 | 可 | **必須** | 不可 |
| `THM-03` | 途中節点証明再利用定理 | `[PROVEN]` | 可 | 可 | 可 | 可 | 可 | 可 | 不要（条件付） | 不可 |
| `THM-04` | 純粋有界探索の経路独立性 | `[PROVEN]` | 可 | 可 | 可 | 可 | 可 | 可 | 不要 | 不可 |
| `THM-05` | 位置ゲームの持駒優越単調性 | `[PROVEN]` | 可 | 可 | 可 | 可 | 可 | 可（`DEF-06`要） | N/A | 不可 |
| `THM-06` | 履歴ゲームの優越単調性破綻 | `[PROVEN]` | 可 | 可 | 可 | 可 | 可 | 可 | 非空が本質 | 不可 |
| `THM-07` | 履歴ゲーム優越単調性回復 | `[PROVEN]` | 可 | 可 | 可 | 可 | 可 | 可（`DEF-06`要） | (1)必須/(2)不要 | 不可 |
| `COR-02` | 劣後ループ枝刈りルート健全性 | `[PROVEN]` | 可 | 可 | 可 | 可 | **必須**（※2） | 条件付（※2） | **必須** | 不可 |
| `THM-08` | 無制限不詰み戦略グラフ健全/完全 | `[PROVEN]` | 可 | 可 | 可 | 可 | 可 | 可 | 位置的結論 | 不可 |
| `THM-09` | `Mate`/`Mate_<=U` 健全/完全 | `[PROVEN]` | 可 | 可 | 可 | 可 | 可 | 可 | 完全性は必須 | 不可 |
| `THM-10` | 純粋 `NoMate_<=D` 健全/完全 | `[PROVEN]` | 可 | 可 | 可 | 可 | 可 | 可 | 不要 | 不可 |
| `THM-11` | 千日手葉付き `NoMate_<=D` 健全 | `[PROVEN]` | 可 | 可 | 可 | 可 | 可 | 可 | 位置昇格は必須 | 不可 |
| `THM-12` | 最短詰み手数確定定理 | `[PROVEN]` | 可 | 可 | **必須**（奇数性） | 偶数拡張要 | 可 | 可 | **必須** | 不可 |

-（※）`THM-01` の一般到達ゲームでの反例は `[PROVEN]`、9×9 実詰将棋盤面での具体SFEN構成は `[UNPROVEN]`。
-（※2）`COR-02` は、実装の `hand_ge(anc.atk, cur.atk)` のみの比較で健全となるのは `PRE-03a`（駒保存モデル）に限られる。`PRE-03b`（盤外駒許容）では `hand_ge(anc.atk, cur.atk) && hand_ge(cur.def, anc.def)` の両側判定が必須である。

### 7.2 定義・補題・定理・系・実装契約の依存関係図（課題7）

```text
[前提層]
  PRE-01(整形式) / PRE-02(単双玉) / PRE-03(駒保存・盤外駒) / PRE-04(手番) / PRE-05(M_0) / PRE-06(千日手)
       │
       ▼
[定義層]
  DEF-01(局面・厳密同値) ──► DEF-02(履歴空間) ──► DEF-03(終端・r回千日手)
       │                                               │
       ▼                                               ▼
  DEF-04(位置/履歴AND-OR意味論) ◄───────────────────────┘
       ├──► DEF-05(有界詰み/不詰み・打切り分離)
       ├──► DEF-06(持駒優越半順序 ⪯)
       ├──► DEF-07(無制限不詰み戦略グラフ)
       └──► DEF-08(Mate DAG) / DEF-09(NoMate_<=D DAG) / DEF-10(最短詰み対)
       │
       ▼
[補題・定理・系層]
  DEF-04 ──► LEM-01(記憶不要決定性・単純戦略)
               ├──► THM-02(ルート同値性) ──► THM-12(最短詰み確定)
               ├──► THM-03(途中節点証明再利用) ──► COR-01(ProofDag共有非対称性)
               ├──► THM-08(無制限不詰み健全/完全) ──► ALG-01(独立検証アルゴリズム)
               └──► THM-09(Mate/UB健全/完全) ──► THM-12
  DEF-02,03,04 ──► THM-01(途中MATE経路依存反例) ──► CNT-01(TT汚染防止)
  DEF-04,05 ──► THM-04(純粋有界探索経路独立性) ──► CNT-02(有界TT契約)
  DEF-05,09a ──► THM-10(純粋NoMate_<=D健全/完全) ──► THM-12
  DEF-09b,THM-03 ──► THM-11(千日手葉付NoMate_<=D健全性) ──► CNT-03(Dep追跡契約)
  DEF-06 ──► LEM-02(合法手優越保存) ──► THM-05(位置ゲーム優越単調性)
               ├──► THM-07(履歴優越単調性回復) ──► COR-02(劣後ループ枝刈り健全性) ──► CNT-04(双方向持駒比較契約)
  DEF-03,06 ──► THM-06(厳密千日手での優越単調性破綻反例)
```

### 7.3 実装契約（`CNT-01`〜`CNT-08`）と未証明・仮定事項の隔離

| ID | 実装契約 / 仮定 | 根拠定理 | 分類 |
|---|---|---|---|
| `CNT-01` | 外部祖先依存（`path_dep == true`）の不詰み・下界は局面キーのみのTTへ格納禁止 | `THM-01`, `THM-03` | 数学的必須契約 |
| `CNT-02` | 純粋有界探索（千日手枝刈りなし）は $(p, rem)$ 単位でTT格納・再利用可 | `THM-04` | 数学的必須契約 |
| `CNT-03` | 千日手葉を含む `NoMate_<=D` 証明書では $\mathrm{Dep}(v) \neq \emptyset$ の節点共有を制限（十分条件: `in-degree <= 1`） | `THM-03`(4), `THM-11` | 数学的必須契約 |
| `CNT-04` | 盤外駒許容モデル（`PRE-03b`）で劣後ループ枝刈りを行う場合、攻方・玉方双方の持駒不等式を比較すること | `LEM-02`, `COR-02` | 数学的必須契約 |
| `CNT-05` | 探索打ち切り（`NODE_LIMIT`/`TIME_LIMIT`/`MEMORY_LIMIT`）は必ず `UNKNOWN` とし、反証証明書を発行しない | `DEF-05` | 数学的必須契約 |
| `CNT-06` | 独立検証器は `ExactBoardKey`（盤面・攻方持駒・玉方持駒・手番の完全一致）を用い、Zobristハッシュ一致のみを信頼しない | `DEF-01` | 数学的必須契約 |
| `CNT-07` | ルート局面の最短詰み確定（`strict_mate_exact`）は初期履歴空（$\rho_0 = (p_0)$）で証明すること | `THM-02`, `THM-12` | 数学的必須契約 |
| `CNT-08` | 独立検証器は `VerifyBudget` 超過時に `INVALID` ではなく `UNKNOWN` を返し、誤棄却と不完全検証を区別する | 運用契約 | `[SOLVER-ASSUMPTION]` |
| `ASM-01` | 検証器が利用する $\mathcal{M}_0$ 合法手生成器（`Position`）のバグ不在（TCB仮定；独立ナイーブ生成器との差分テストで緩和） | — | `[SOLVER-ASSUMPTION]` |
| `ASM-02` | `ContractA`（初期局面 $P_{\mathrm{start}}$ を再訪対象から除外する RT 互換規約）は外部互換仕様であり、4回千日手との同値定理の対象外 | `DEF-03` | `[SOLVER-ASSUMPTION]` |
| `OPEN-01` | 9×9 実詰将棋盤面における `THM-01` 反例（2開始局面からの合法履歴ペアは `[PROVEN]`（`GHI_COUNTEREXAMPLES.md`）、単一共通ルート $p_0$ からの分岐構成のみ `[UNPROVEN]`） | `THM-01` | 部分的 `[PROVEN]` / 単一ルート `[UNPROVEN]` |

---

## 8. 定理別反例候補と独立検証器の拒絶テスト仕様（課題8：`REJ-01`〜`REJ-16`）

各定理の前提を意図的に破ったとき、どのような誤証明が発生するかを **反例候補** として列挙し、独立検証器が必ず `INVALID` として弾くべき **拒絶テストケース（`REJ-01`〜`REJ-16`）** を定義する。

### 8.1 定理別・前提違反の反例候補マトリクス

| 対象定理 | 破る前提・条件 | 発生する破綻（反例シナリオ） | 対応拒絶テスト |
|---|---|---|---|
| `PRE-01` | 不正局面（二歩・玉不在・非手番玉王手） | 非合法開始状態から偽の即詰みや偽の不詰みを構成 | `REJ-01`, `REJ-02` |
| `PRE-02b` | 双玉での攻方自殺手・玉方打ち歩詰め見落とし | 攻方が自玉放置王手で偽詰み、または玉方が違法打ち歩詰めで偽不詰み | `REJ-03` |
| `PRE-03b` | 盤外駒ありで `ExactBoardKey` から $H_{\mathrm{def}}$ を省略 | 盤面・$H_{\mathrm{atk}}$ 一致だが $H_{\mathrm{def}}$ が異なる別局面を同一視して偽合流 | `REJ-04` |
| `THM-01` / `THM-03`(1) | 非空初期履歴で $\mathrm{Anc}(\rho_0) \cap \mathrm{Reach}(\Pi_p) \neq \emptyset$ を無視 | 経路2で既に踏んだ局面を再訪する偽の履歴付き詰み証明書 | `REJ-05` |
| `THM-02` / `THM-12` | 非空 `initial_history_moves` の `NoMate_<=n-2` で位置的 $L_{\mathrm{pos}}^* = n$ を主張 | 履歴依存の千日手不詰みで真の最短手順を隠し、偽の最短手数を主張 | `REJ-06` |
| `THM-08` | `NoMate` 戦略グラフに `BOUND_EXHAUSTED` または `REPETITION` を混入 | 有限深さ打ち切りや経路依存カットを無制限不詰みと偽装 | `REJ-07`, `REJ-08` |
| `THM-08` | `NoMate` 戦略グラフの back-edge で局面不一致（Zobrist衝突偽装等） | 実際には異なる局面へ戻る偽サイクルで不詰みを偽装 | `REJ-09` |
| `THM-08` | `NoMate` 戦略グラフの `ATTACK_ALL` から詰み筋の王手を 1 手欠落 | 攻方の必勝王手を隠蔽した偽不詰みグラフ | `REJ-10` |
| `THM-09` | `Mate` DAG にサイクル（back-edge）を混入 | 無限ループを詰み証明と偽装（帰納法基盤の崩壊） | `REJ-11` |
| `THM-09` | `Mate` DAG の `DEFEND_ALL` から玉方の逃げ道（合駒含む）を 1 手欠落 | 無駄合排除の誤適用または逃げ道隠蔽による偽詰み | `REJ-12` |
| `THM-09` | `Mate_<=U` の実深さ $h(v_0) > U$ なのに `bound_plies = U` と偽装 | 実際は 5 手詰みなのに 3 手以内詰みと偽装 | `REJ-13` |
| `THM-10` | `NoMate_<=D` の `BOUND_EXHAUSTED` を浅すぎる位置に配置（$\mathrm{lb}(v_0) \le D$） | 深さ不足の打ち切りを $D$ 手以内不詰みと偽装 | `REJ-14` |
| `THM-11` | 千日手葉付き `NoMate_<=D` で `Dep(v) != ∅` の節点を別経路で共有（`in-degree > 1`） | 経路 A の祖先千日手による不詰みを、その祖先を含まない経路 B へ流用 | `REJ-15` |
| `DEF-07`/`08`/`09` | 孤立到達不能ノード・違法手（打ち歩詰め・非王手）・手番不一致 | 証明書構造の改ざんによるバイパス | `REJ-16` |

### 8.2 独立検証器の拒絶テストスイート（`REJ-01`〜`REJ-16`）

| テストID | 対象証明書種別 | 改ざん・入力内容 | 期待結果（必須） |
|---|---|---|---|
| `REJ-01` | 全種別 | 玉方玉が 0 枚または 2 枚、二歩、行き所のない駒を含む `initial_sfen` | `INVALID`（不正初期局面） |
| `REJ-02` | 全種別 | 初期局面で攻方番なのに攻方玉に王手が掛かっている（双玉・非手番王手） | `INVALID`（不正初期局面） |
| `REJ-03` | `mate` / `no_mate` | 双玉局面で攻方の自殺手王手、または打ち歩詰め着手を `ATTACK_CHOICE` / `DEFEND_CHOICE` に記載 | `INVALID`（非合法手） |
| `REJ-04` | `no_mate` / `mate` | 盤面と $H_{\mathrm{atk}}$ は同じだが $H_{\mathrm{def}}$ が異なる 2 局面を同一ノード ID へ合流させる（`PRE-03b` 環境） | `INVALID`（状態不一致） |
| `REJ-05` | `mate` / `value_upper_bound` | 非空の `initial_history_moves` に含まれる局面を、DAG 内の到達可能節点で再訪する | `INVALID`（履歴再訪） |
| `REJ-06` | 最短性合成判定 | 非空 `initial_history_moves` 下の `value_lower_bound` を用いて、$p_0$ の位置的 `strict_mate_exact` を要求 | `INVALID`（前提違反・履歴条件付きのみ可） |
| `REJ-07` | `no_mate` | 無制限不詰み戦略グラフの葉に `BOUND_EXHAUSTED` を 1 つ混入 | `INVALID`（禁止ノード種別） |
| `REJ-08` | `no_mate` | 無制限不詰み戦略グラフの葉に `REPETITION` を 1 つ混入 | `INVALID`（禁止ノード種別） |
| `REJ-09` | `no_mate` | サイクルの back-edge 先ノードの局面が遷移後局面と持駒 1 枚だけ異なる | `INVALID`（状態不一致） |
| `REJ-10` | `no_mate` | `ATTACK_ALL` ノードの辺から、実際の合法王手（詰み筋）を 1 本削除 | `INVALID`（攻方王手網羅漏れ） |
| `REJ-11` | `mate` / `value_upper_bound` | `Mate` DAG 内に長さ 2 の有向閉路（back-edge）を挿入 | `INVALID`（循環検出） |
| `REJ-12` | `mate` / `value_upper_bound` | `DEFEND_ALL` ノードから合駒応手（無駄合を含む）を 1 本削除 | `INVALID`（玉方応手網羅漏れ） |
| `REJ-13` | `value_upper_bound` | 5 手詰みの正当な DAG に対し `bound_plies = 3` を宣言 | `INVALID`（上界超過） |
| `REJ-14` | `value_lower_bound` | 3 手詰み局面に対し深さ 1 で `BOUND_EXHAUSTED` を置き `bound_plies = 3` を宣言 | `INVALID`（下界未達） |
| `REJ-15` | `value_lower_bound` | `REPETITION` 葉を持つ部分木（`Dep(v) != ∅`）を別経路から合流共有（`in-degree = 2`）、かつ `path_dependent = false` と偽装 | `INVALID`（経路依存共有・フラグ虚偽） |
| `REJ-16` | 全種別 | `root` から到達不能なダミーノードを追加、または `ATTACK_CHOICE` に非王手合法手を指定 | `INVALID`（到達不能ノード / 非合法王手） |

---

## 9. 主任エージェント Phase 2 仕様書との独立突合報告（課題9）

本節では、§1〜§8 の独立数学研究を完了した後に参照した主任エージェント側の Phase 2 仕様書 4 文書
- `docs/PROOF_MODEL.md`
- `docs/PHASE2_SPEC.md`
- `docs/CERTIFICATE_FORMAT.md`
- `docs/PHASE2_TEST_PLAN.md`

に対して厳密な突合を行い、数学的整合性・健全性・完全性・仕様の明確性の観点から差異を重大度別（`Critical` / `High` / `Medium` / `Low`）に報告する。

### 9.1 全体評価（先に結論）
主任エージェントの仕様書群は極めて高い設計水準にあり、特に以下の核心事項は本独立研究の結論と完全に一致している：
1. **Zero-Trust 独立検証器アーキテクチャ**と `ExactBoardKey`（Zobrist 依存の排除）。
2. **`NoMateCertificate` の閉じた玉方不変戦略グラフ**（`MATED` / `BOUND_EXHAUSTED` / `REPETITION` の禁止と back-edge の厳密状態一致検証）。
3. **3値検証結果（`VALID` / `INVALID` / `UNKNOWN`）**による `VerifyBudget` 打ち切りと数学的反証の分離。
4. **`Mate` DAG の `Reach(v)` による履歴再訪禁止**と、**`ValueLowerBound` の `Dep(v)` 追跡による `path_dependent` 虚偽・共有改ざんの拒絶**。
5. 22 件の敵対的改ざんテスト（Category B）による検証器防御。

したがって、**直ちに偽詰み・偽不詰みを量産する `Critical` な健全性崩壊バグは確認されなかった**。一方で、**境界条件・非空初期履歴・双玉の盤外駒・規約の数学的位置づけ**に関して、実装前に仕様を明文化・修正すべき **`High` 4 件、`Medium` 3 件、`Low` 2 件** の差異が存在する。

### 9.2 重大度別差異一覧（`GAP-01`〜`GAP-09`）

| ID | 重大度 | 対象文書・箇所 | 差異の要約 | 数学的リスク / 影響 |
|---|---|---|---|---|
| `GAP-01` | **High** | `PROOF_MODEL.md` §3.3, §4 | 非空 `initial_history_moves` 下での `Mate_<=n` + `NoMate_<=n-2` を位置的最適手数 $L^*(P_0)$ と混同し得る | 履歴依存の千日手で真の最短手順が塞がれた場合、位置的最短手数 $L_{\mathrm{pos}}^*(P_0)$ に対する偽の最短証明になり得る（`THM-01`, `THM-02`, `THM-12`） |
| `GAP-02` | **High** | `PROOF_MODEL.md` §1.2 | `ContractA`（$P_{\mathrm{start}}$ を再訪対象から除外）に対する「初回再訪 $\iff$ 4回千日手」の正当化が不成立 | `ContractB` では `THM-02` より 4 回千日手と同値だが、`ContractA` は $P_{\mathrm{start}}$ の 1 回再訪を許す別規則であり、数学的同値ではなく `[SOLVER-ASSUMPTION]`（外部 RT 互換規約）として分離すべき |
| `GAP-03` | **High** | `PROOF_MODEL.md` §1.1, `CERTIFICATE_FORMAT.md` §1 | 双玉詰将棋における残余駒の扱い（$H_{\mathrm{def}}$ 補完か盤外駒許容か）が未規定 | 既存 C++ 実装は双玉でも $H_{\mathrm{def}}$ 自動補完（`PRE-03a`）だが、`PROOF_MODEL.md` §1.1 は「単玉詰将棋では $H_{\mathrm{def}}$ へ補完」としか書いていない。`PRE-03a` か `PRE-03b` かが曖昧だと `ExactBoardKey`・合駒生成・劣後ループ枝刈り（`COR-02`）に不整合が生じる |
| `GAP-04` | **High** | `PROOF_MODEL.md` §5.2 | `Mate` / `ValueUpperBound` の `Reach(v)` 集合の明示的構築による $O(|V|^2)$ 最悪計算量と、線形検査が成立するための正確条件（v3 訂正：`DAG_VALIDATION_THEOREM.md`） | (a) DAG 内で異なるノードID $v_1 \neq v_3$ が同一完全局面 $q$ を共有し得る場合（`PosInjective` 不成立）、v2 §9.3 で述べた「`ExtDisjoint(A_0)` + `NodeAcyclic` のみの $O(|V|)$ 検査」は **反例により不健全**（`THM-DAG-01`）。(b) 線形時間 $O(|V|+|E|+|A_0|)$ 検証が健全となるのは `PosInjective`（または `PosRanked`）を追加した場合に限られ（`THM-DAG-02`〜`04`）、一般DAGを許す場合は厳密 `AncUnion`（ビット集合・参照カウント等で最適化）が必須である |
| `GAP-05` | **Medium** | `PROOF_MODEL.md` §3.3, §5.3 | `ValueLowerBoundCertificate` で `REPETITION` 葉を許容する設計と `Dep(v)` 共有条件 | 本独立研究では `NoMate_<=d` は `REPETITION` 葉を禁止する純粋有界モデル（`DEF-09a`, `THM-04`, `THM-10`）を推奨。仕様通り `REPETITION` を残す場合、仕様の `Dep(v) != ∅ => in-degree <= 1` は「必要十分」ではなく「健全な十分条件」（`THM-03`(4)）であることを明記し、かつ非空初期履歴時は位置的下界へ昇格不可（`THM-11`）と規定すべき |
| `GAP-06` | **Medium** | `PROOF_MODEL.md` §3.4, §5.4 | 非空 `initial_history_moves` 下での `NoMateCertificate` の不完全性 | `NoMateCertificate` は `REPETITION` 葉を禁止した純粋位置的戦略グラフ（`DEF-07`）であるため、健全だが、$P_0$ が位置的には詰むものの $\pi_0$ の履歴制約下でのみ不詰みになるケース（`THM-01`）を証明できない（不完全）。`NoMateCertificate` は `initial_history_moves = []` を前提とする位置的 $\mathsf{NoMate}_{\mathrm{pos}}(P_0)$ の証明書であることを明記すべき |
| `GAP-07` | **Medium** | `CERTIFICATE_FORMAT.md` §1, §2.3 | ルート局面を `turn == ATK` および `value_upper_bound.bound_plies` を奇数 $U \ge 1$ に限定 | Phase 2 の標準詰将棋問題には十分だが、Phase 4（作意評価・変化別検証）で玉方番途中局面の部分証明書を独立検証したくなった際に拡張が必要。`PRE-04a` 制約として明文化しておけば将来の破壊的変更を防げる |
| `GAP-08` | **Low** | `CERTIFICATE_FORMAT.md` §2.6 | `VerificationResult.extracted_pv` の非詰み証明書（`no_mate`, `value_lower_bound`）における仕様が未明記 | `no_mate` / `value_lower_bound` 時は `extracted_pv = []`（または `null`）であることを明文化すべき |
| `GAP-09` | **Low** | `PROOF_MODEL.md` 全体, `PHASE2_TEST_PLAN.md` | 帰納法・余帰納法による形式的健全性/完全性証明と、定理ID–実装契約–テストID間のトレーサビリティ表が未整備 | `PROOF_MODEL.md` に本報告書の `THM-02`〜`THM-12` の証明骨子と、`REJ-04`（`PRE-03b` 時）・`REJ-06`（非空初期履歴での最短性偽装）を `PHASE2_TEST_PLAN.md` の Category B に追加することを推奨 |

### 9.3 重大度 `High` 項目に対する具体的修正勧告

1. **`GAP-01`（最短性確定の初期履歴空制約）**:
   `PROOF_MODEL.md` §4 に以下を明記すること：
   - 位置的最短詰み手数 $L_{\mathrm{pos}}^*(P_0) = n$（`strict_mate_exact`）を確定させるには、`initial_history_moves` が **空（$r = 0$）** であることを必須条件とする（`THM-02`, `THM-12`）。
   - `initial_history_moves` が非空のときに得られるのは「履歴 $\pi_0$ を条件とした最短手数 $L_{\mathrm{hist}}(P_0 \mid \pi_0) = n$」であり、位置的最短手数と区別して記録する。

2. **`GAP-02`（`ContractA` と `ContractB` の理論的位置づけ分離）**:
   `PROOF_MODEL.md` §1.2 において、「初回再訪禁止が 4 回千日手と同値である」という数学的主張（`THM-02`）の適用対象を **`ContractB`（かつ空初期履歴）に限定**し、`ContractA` は外部テストベンチマーク（RT）との互換性を保つための規約（`[SOLVER-ASSUMPTION]`）として明示的に分離すること。

3. **`GAP-03`（双玉における残余駒・盤外駒規約の確定）**:
   `PROOF_MODEL.md` §1.1 および `CERTIFICATE_FORMAT.md` §1 で、双玉（`dual_king`）における残余駒の正規化規約を次のいずれかに一意確定すること：
   - **案 A（推奨・既存 C++ 実装と整合）**: 単玉・双玉ともに駒保存モデル（`PRE-03a`）を採用し、残余駒はすべて $H_{\mathrm{def}}$ へ自動補完する。
   - **案 B（盤外駒許容 `PRE-03b`）**: 双玉では SFEN の持駒表記をそのまま採用し残余駒を盤外とする。この場合は (i) `ExactBoardKey` に $H_{\mathrm{def}}$ を必須含入（現行仕様で対応済み）、(ii) ソルバ側の劣後ループ判定に $H_{\mathrm{def}}$ の逆不等式（`CNT-04`）を追加、(iii) `PHASE2_TEST_PLAN.md` に `REJ-04` を追加すること。

4. **`GAP-04`（`Mate` DAG 検証の線形性条件と厳密 `AncUnion` 最適化 — v3 訂正、`DAG_VALIDATION_THEOREM.md` 参照）**:
   - **v2 記述の撤回と訂正**: v2 では「`ExtDisjoint(A_0)` と `NodeAcyclic` のみで $O(|V|)$ 検証可能」と記述したが、`DAG_VALIDATION_THEOREM.md`（`THM-DAG-01`）で示した通り、異なるノードIDが同一完全局面を表す非巡回DAG（$v_0(p_0) \to v_1(q) \to v_2(q') \to v_3(q) \to v_4(t)$）において DAG 内部の局面再訪を見逃すため、**一般DAGに対しては誤り（`[DISPROVEN]`）** である。
   - **線形時間検証の正しい十分条件（`THM-DAG-02`〜`04`）**: 線形時間 $O(|V|+|E|+|A_0|)$ 検証が健全かつ完全であるためには、`ExtDisjoint(A_0)` + `NodeAcyclic` に加えて **完全局面キーの一意性 `PosInjective`**（各完全局面が DAG 内で高々 1 ノードにしか対応しない正規化）または完全局面上の狭義単調ランク関数 `PosRanked` が必要十分に近い強条件として必須である。
   - **一般DAGを許す場合の厳密検証最適化**: 異なるノードIDが同一局面を持ち得る一般DAGを許容する場合は、厳密 `AncUnion`（DAG内部の祖先局面再訪検査）を維持した上で、密番号ビット集合（`0..M-1`）・トポロジカル参照カウント解放・単一親所有権移譲により計算量を実用的に削減する（`ALG-DAG-01`）。

---

## 10. 総括（Phase 2 仕様承認に向けた理論的チェックリスト）

Phase 2 実装着手の前に、以下の 6 点が仕様書側へ反映されていれば、数学的健全性・完全性・検証可能性の基盤は十分に強固であると判定できる：

1. **最短詰み確定（`strict_mate_exact`）の空初期履歴条件の明文化**（`GAP-01` / `THM-02`, `THM-12`）。
2. **`ContractA`（外部互換規約）と `ContractB`（4回千日手同値）の理論分離**（`GAP-02` / `ASM-02`, `REPETITION_EQUIVALENCE_THEOREM.md`）。
3. **双玉における駒保存則（`PRE-03a`）vs 盤外駒許容（`PRE-03b`）の一意確定**（`GAP-03` / `CNT-04`）。
4. **`Mate` DAG 検証への `PosInjective` 正規化（$O(|V|+|E|+|A_0|)$）またはビット集合/参照カウント付き厳密 `AncUnion` の採用**（`GAP-04` / `DAG_VALIDATION_THEOREM.md`）。
5. **非空初期履歴下での `NoMateCertificate` および `ValueLowerBoundCertificate` の意味論的適用範囲の明記**（`GAP-05`, `GAP-06`）。
6. **共通証明書プロトコル（`tsume.cert.v1`）との意味論的整合・境界変換契約の明文化**（§11 / `THM-CERT-01`〜`03`）。

---

## 11. 課題5（TASK-05）：GMN-03 共通証明書プロトコル（`tsume.cert.v1`）に対する表現非依存の数学的意味論

本節では、GMN-03 が策定する共通証明書プロトコル（`docs/interop/CERTIFICATE_SPEC.md`, `tsume.cert.v1`, `profile: "core.v1"`）に対して、証明書フォーマットの構文や内部ノード表現に依存しない **表現非依存（representation-independent）の数学的意味論** を与える。これにより、Kagero Phase 2 内部形式と `tsume.cert.v1` 間の変換器・検証器が満たすべき数学的不変条件を確定する。

### 11.1 命題語彙の表現非依存定義（`DEF-11`, `THM-CERT-01`）

対象モデルを `PRE-01`, `PRE-05` を満たす基本詰将棋モデル $\mathcal{M}_0$ とし、任意の状態は **位置的文脈 $p \in \mathcal{P}$** と **履歴条件付き文脈 $(p, \rho) \in \mathcal{H}$**（千日手規則 `Contract` $\in \{\mathrm{Pos}, \mathrm{ContractB}, \mathrm{ContractA}, \mathcal{G}_{\mathrm{hist}}^{(r)}\}$ で添字付けられる）の 2 つに厳密に分離する。

以下の 6 つの数学的述語は、証明グラフ（DAG・木・戦略グラフ）の具体表現には一切依存せず、ゲームの最小不動点 $W_d$（`DEF-04`）のみによって定義される。

| 述語（`TASK-05`） | 位置的意味論（履歴なし $\mathcal{G}_{\mathrm{pos}}$） | 履歴条件付き意味論（$(p, \rho) \in \mathcal{H}$、規則 $\mathcal{C}$） | `tsume.cert.v1` 対応（`core.v1`） |
|---|---|---|---|
| $\mathsf{Mate}(p)$ / $\mathsf{Mate}(p, \rho)$ | $p \in W^{\mathrm{pos}} \iff L_{\mathrm{pos}}^*(p) < \infty$ | $(p, \rho) \in W^{\mathcal{C}} \iff L_{\mathcal{C}}(p, \rho) < \infty$ | `certificate_kind: "mate"`, `claim: "forced_mate"` |
| $\mathsf{UpperBound}(p, U)$ / $(p, \rho, U)$ | $p \in W_U^{\mathrm{pos}} \iff L_{\mathrm{pos}}^*(p) \le U$ | $(p, \rho) \in W_U^{\mathcal{C}} \iff L_{\mathcal{C}}(p, \rho) \le U$ | `certificate_kind: "value_upper_bound"`, `claim: "mate_upper_bound"`, `bound_plies = U` |
| $\mathsf{LowerBound}(p, L)$ / $(p, \rho, L)$ | $L_{\mathrm{pos}}^*(p) \ge L$ | $L_{\mathcal{C}}(p, \rho) \ge L$ | `value_lower_bound` は下記 `BoundedNoMate(d)` と1手オフセットで接続 |
| $\mathsf{BoundedNoMate}(p, d)$ / $(p, \rho, d)$ | $p \notin W_d^{\mathrm{pos}} \iff L_{\mathrm{pos}}^*(p) > d$ | $(p, \rho) \notin W_d^{\mathcal{C}} \iff L_{\mathcal{C}}(p, \rho) > d$ | `certificate_kind: "value_lower_bound"`, `claim: "mate_lower_bound"`, `bound_plies = d` |
| $\mathsf{NoMate}(p)$ / $\mathsf{NoMate}(p, \rho)$ | $p \notin W^{\mathrm{pos}} \iff L_{\mathrm{pos}}^*(p) = +\infty$ | $(p, \rho) \notin W^{\mathcal{C}} \iff L_{\mathcal{C}}(p, \rho) = +\infty$ | `certificate_kind: "no_mate"`, `claim: "unbounded_no_mate"` |
| $\mathsf{ExactValue}(p, n)$ / $(p, \rho, n)$ | $L_{\mathrm{pos}}^*(p) = n$（$n \in \mathbb{N} \cup \{+\infty\}$） | $L_{\mathcal{C}}(p, \rho) = n$ | 複合主張（`UB(n)` かつ `BoundedNoMate(n-2)` / パリティによる） |

### 11.2 `LowerBound` と `BoundedNoMate` の厳密な関係とパリティ則（`THM-CERT-01`）

- **`THM-CERT-01`（`LowerBound` と `BoundedNoMate` の一般関係および手番パリティ昇格） `[PROVEN]`**
  - **適用前提**: `PRE-01`, `PRE-05`。
  - **主張**:
    1. 任意の手番 $\tau(p) \in \{\mathrm{ATK}, \mathrm{DEF}\}$ および任意の非負整数 $d \ge 0$ に対し、
       $$\mathsf{BoundedNoMate}(p, d) \iff \mathsf{LowerBound}(p, d + 1)$$
       が厳密に成立する（離散値 $L^* \in \mathbb{N} \cup \{+\infty\}$ において $L^* > d \iff L^* \ge d + 1$）。
    2. 特に $\tau(p) = \mathrm{ATK}$ かつ $d$ が奇数のとき（例：$d = n - 2$、$n \ge 3$ 奇数）、`LEM-03`（攻方番からの詰み手数は奇数のみ）より、
       $$\mathsf{BoundedNoMate}(p, n - 2) \iff \mathsf{LowerBound}(p, n - 1) \iff \mathsf{LowerBound}(p, n)$$
       が成立する。
    3. 逆に $\tau(p) = \mathrm{DEF}$ かつ $d$ が偶数のときは、$\mathsf{BoundedNoMate}(p, d) \iff \mathsf{LowerBound}(p, d + 2)$ となる（玉方番からの詰み手数は偶数のみ、例：即詰み $0$ 手）。
  - **重要注意（`tsume.cert.v1` `core.v1` の `bound_plies` 規約との整合）**:
    `docs/interop/CERTIFICATE_SPEC.md` では、`value_lower_bound` の `bound_plies` を「**$d$ 手以内では詰まない（NoMate within `bound_plies` plies）**」すなわち $\mathsf{BoundedNoMate}(\cdot, \mathrm{bound\_plies})$ として定義している。一方、直観的にこれを $\mathsf{LowerBound}$ と呼ぶ場合、**$d = n - 2$ に対して「$L^* > n - 2$（$= \mathsf{BoundedNoMate}(n-2)$）」と「$L^* \ge n$（$= \mathsf{LowerBound}(n)$）」が混同されやすい**。変換器および API では必ず「`bound_plies` は `NoMate_<=d` の $d$（排他的下界 $L^* > d$）である」ことを型・変数名で明示しなければならない。

### 11.3 位置的命題と履歴条件付き命題の昇格・降格規則（`THM-CERT-02`）

`tsume.cert.v1` の `position.initial_history_moves` の有無、および内部証明が `repetition` 葉を含むか否かにより、証明された命題の位置的昇格・降格の可否が次のように完全に特徴付けられる：

- **`THM-CERT-02`（位置–履歴間の含意関係と禁止方向） `[PROVEN]`**
  - **適用前提**: `PRE-01`, `PRE-05`、`ContractB` または `ContractA`。
  - **主張**:
    1. **空履歴ルートにおける完全同値（`REPETITION_EQUIVALENCE_THEOREM.md` `THM-REP-02` と `THM-02` の統合）**:
       `initial_history_moves = []`（$\rho_0 = (p_0)$）のもとでは、6 命題すべてについて位置的意味論と履歴条件付き意味論（`ContractA`, `ContractB`, `r`-再訪）が完全に一致する：
       $$\mathsf{Mate}_{\mathrm{pos}}(p_0) \iff \mathsf{Mate}_{\mathcal{C}}(p_0, (p_0)), \quad L_{\mathrm{pos}}^*(p_0) = L_{\mathcal{C}}(p_0, (p_0))$$
    2. **非空履歴（`initial_history_moves != []`, $\mathrm{Anc}(\rho_0) \neq \emptyset$）における一方向含意（非対称性）**:
       - `Mate` / `UpperBound(U)`: **履歴付き $\implies$ 位置的** は常に真（$\mathsf{Mate}_{\mathcal{C}}(p_0, \rho_0) \implies \mathsf{Mate}_{\mathrm{pos}}(p_0)$ かつ $L_{\mathrm{pos}}^*(p_0) \le U$）。しかし逆（位置的 $\implies$ 履歴付き）は **偽**（`THM-01`、`GHI_COUNTEREXAMPLES.md` `CE-SHOGI-01`）。
       - `BoundedNoMate(d)` / `NoMate`: **位置的 $\implies$ 任意の履歴付き** は常に真（`THM-03`(2)(3)）。しかし逆（履歴付き $\implies$ 位置的）は **偽**（`THM-01`, `THM-11`）。特に `value_lower_bound` が `repetition` 葉を含みかつ $\mathrm{Anc}(\rho_0) \neq \emptyset$ の場合、それが証明するのは履歴条件付き $\mathsf{BoundedNoMate}_{\mathcal{C}}(p_0, \rho_0, d)$ のみであり、位置的 $\mathsf{BoundedNoMate}_{\mathrm{pos}}(p_0, d)$ に昇格させてはならない。
       - `ExactValue(n)`: 非空履歴で得られる `UB(n)` + `BoundedNoMate(n-2)` が証明するのは $L_{\mathcal{C}}(p_0, \rho_0) = n$（条件付き最適手数）のみであり、位置的 $L_{\mathrm{pos}}^*(p_0) = n$ を主張してはならない（`GAP-01`）。

### 11.4 空履歴・非空履歴間の含意および禁止される昇格の完全行列（TASK-10）

`tsume.cert.v1` において証明対象となる全主張種別について、**空履歴（$\rho_0 = (p_0)$）** と **非空履歴（$\mathrm{Anc}(\rho_0) \neq \emptyset$）**、および **`repetition` 葉の有無** に応じた含意と禁止昇格を以下に確定する。

| 元主張（得られた証明） | `repetition` 葉 | 空履歴 $\rho_0=(p_0)$ での位置的意味論への昇格 | 非空履歴 $\rho_0$ での位置的意味論への昇格 | 履歴から別履歴 $\rho'$ への流用 | 禁止される不正昇格 |
|---|---|---|---|---|---|
| `mate` (`forced_mate`) | 不可 | **可**（`THM-02` `[PROVEN]`、同値） | **可**（常に $\mathsf{Mate}_{\mathrm{pos}}(p_0)$ を含意） | 不可（`Anc(\rho') \cap Reach = \emptyset` 要） | **別履歴 $\rho'$ での履歴付き `mate` への無条件昇格**（`THM-01`） |
| `value_upper_bound(U)` | 不可 | **可**（$L_{\mathrm{pos}}^*(p_0) \le U$、`THM-02`） | **可**（$L_{\mathrm{pos}}^*(p_0) \le U$、上界は保存） | 不可（同上） | **別履歴 $\rho'$ での $L_{\mathcal{C}}(p_0, \rho') \le U$ への昇格** |
| `value_lower_bound(d)` | **なし**（純粋 `DEF-09a`） | **可**（$L_{\mathrm{pos}}^*(p_0) > d$、`THM-10`） | **可**（$L_{\mathrm{pos}}^*(p_0) > d$、`THM-03`(3)） | **可**（任意履歴へ流用可） | `bound_plies = d` を $L^* \ge d$ と解釈すること（排他的下界 $L^* > d$） |
| `value_lower_bound(d)` | **あり**（`DEF-09b`） | **可**（$L_{\mathrm{pos}}^*(p_0) > d$、`THM-02`） | **禁止**（`THM-11`：$\mathsf{BoundedNoMate}_{\mathcal{C}}(p_0,\rho_0,d)$ のみ） | 不可（`Dep \subseteq Anc(\rho') \cup \{p_0\}` 要） | **非空履歴＋千日手葉付きから位置的 $L_{\mathrm{pos}}^*(p_0) > d$ への昇格** |
| `no_mate` (`unbounded_no_mate`) | 不可（`DEF-07`） | **可**（$L_{\mathrm{pos}}^*(p_0) = +\infty$、`THM-08`） | **可**（`DEF-07` は位置的不変集合のため） | **可**（任意履歴へ無条件流用可） | 千日手枝刈り・深さ打ち切りを `no_mate` へ昇格させること |
| `ExactValue(n)`（`UB(n)`+`LB(n-2)`） | `LB` 側に依存 | **可**（$L_{\mathrm{pos}}^*(p_0) = n$、`THM-12`） | **禁止**（`LB` に千日手葉がある場合は $L_{\mathcal{C}}(p_0,\rho_0)=n$ のみ） | 不可 | **非空履歴条件付き最適手数を位置的最短手数 $L_{\mathrm{pos}}^*$ と主張すること** |

### 11.5 排他的下界・手番パリティ・境界値（0手 / $+\infty$ / 整数境界 / `ExactValue`）監査（TASK-10）

1. **排他的下界（Exclusive Lower Bound）**: `value_lower_bound(d)` は常に $L^* > d \iff L^* \ge d + 1$ を意味する。
2. **手番パリティ（Turn Parity）**:
   - $\tau(p_0) = \mathrm{ATK}$ のとき、詰み終端は $\mathcal{P}_{\mathrm{AND}}$ に限られるため、取り得る有限詰み手数は **正の奇数 $\{1, 3, 5, \dots\}$ のみ**。したがって $d$ が奇数のとき $L^* > d \iff L^* \ge d + 2$。
   - $\tau(p_0) = \mathrm{DEF}$ のとき、取り得る有限詰み手数は **非負の偶数 $\{0, 2, 4, \dots\}$ のみ**。したがって $d$ が偶数のとき $L^* > d \iff L^* \ge d + 2$。
3. **0手（`0 plies`）境界**:
   - `value_upper_bound(0)` および `mate` の 0手証明は、$\tau(p_0) = \mathrm{DEF}$ かつ $\mathrm{IsMated}(p_0)$（単一 `MATED` 葉）の場合にのみ健全である。$\tau(p_0) = \mathrm{ATK}$ での 0手詰みはパリティ違反として `INVALID` とする。
   - `value_lower_bound(0)` は $L^* > 0 \iff L^* \ge 1$ を意味し、$\tau(p_0) = \mathrm{ATK}$ の整形式局面では自明に真（$\neg \mathrm{IsMated}$）、$\tau(p_0) = \mathrm{DEF}$ では `DEFEND_CHOICE` 1手で `BOUND_EXHAUSTED`($\mathrm{lb}=0$) へ遷移するか `MATED` でないことの証拠を要する（$\mathrm{lb}(v_0) \ge 1$）。
4. **無限値（$+\infty$）境界**:
   - `no_mate`（$L^* = +\infty$）は `NO_CHECKS` 葉および閉じた玉方不変戦略グラフ（`DEF-07`）でのみ表現可能であり、`bound_plies` への大きな整数（例：`INT_MAX` や `999999`）の代用を禁止する。
5. **整数境界（Integer Bounds）**:
   - `bound_plies` は非負整数 $0 \le d, U \le |\mathcal{P}| - 1$（実務上は 64-bit 符号なし/符号付き非負整数、負値・オーバーフロー・非整数は即座に `INVALID`）。
   - `value_lower_bound` の $\mathrm{lb}(v)$ 計算における $+\infty$（`NO_CHECKS`）の加算 $1 + (+\infty) = +\infty$ および $\min(x, +\infty) = x$ は飽和演算（saturating arithmetic）で実装し、整数オーバーフローによるラップアラウンドを禁止する。
6. **`ExactValue(n)` 成立条件**:
   - 空履歴 $\rho_0 = (p_0)$ かつ $\tau(p_0) = \mathrm{ATK}$、奇数 $n \ge 1$ について、$n = 1$ なら `value_upper_bound(1)` 単独、$n \ge 3$ なら `value_upper_bound(n)` と `value_lower_bound(n-2)` の双方が `VALID` であること（`THM-12`）。

### 11.6 探索打ち切り・資源枯渇・検証失敗の論理的結論への昇格禁止（`CNT-CERT-05`）

いかなる状況であっても、以下の運用終了・資源制約状態を論理的結論（`mate` / `no_mate` / `value_upper_bound` / `value_lower_bound`）へ昇格させてはならない：
- **探索側の打ち切り**: `NODE_LIMIT`、`TIME_LIMIT`、`MEMORY_LIMIT`、`ABORTED` はすべて証明未達（結論なし / `UNKNOWN`）であり、不詰みや下界の証拠としてはならない（`DEF-05`, `CNT-05`）。
- **検証側の資源枯渇**: 独立検証器における `VERIFY_NODE_LIMIT`、`VERIFY_TIME_LIMIT`、`VERIFY_MEMORY_LIMIT`（OOM含む）は必ず `UNKNOWN` を返し、`INVALID`（数学的反証・改ざん検出）とも `VALID` とも混同しない（`CNT-08`, `MACHINE_CHECKABLE_CONTRACTS.md` §1.5）。
- **検証失敗（`INVALID`）の誤用禁止**: 証明書が `INVALID` で拒絶されたことは「証明書が壊れている」ことを意味するだけであり、「逆の命題（例：`mate` 証明書が `INVALID` だから `no_mate`）」を証明したことには決してならない。

### 11.7 `tsume.cert.v1`（`core.v1`）への変換健全性不変条件（`CNT-CERT-01`〜`CNT-CERT-05`）

GMN-03 仕様（`docs/interop/CERTIFICATE_SPEC.md`）との完全整合のため、Kagero Phase 2 と共通プロトコル間の変換・検証では以下を必須契約とする：

| ID | 契約内容 | 根拠 | 重大度 |
|---|---|---|---|
| `CNT-CERT-01` | `initial_history_moves` は「初期局面 $P_{\mathrm{base}}$ からの合法手列」として与えられ、意味論的評価対象局面は終端局面 $P_{\mathrm{target}}$ と履歴 $\rho_0$ の対 $(P_{\mathrm{target}}, \rho_0)$ である。`Mate` / `UpperBound` で `initial_history_moves` 非空のとき、`ContractA`/`ContractB` のいずれを採用するかを `rules`（またはプロファイル）で一意に固定し、暗黙に混在させないこと | `THM-01`, `REPETITION_EQUIVALENCE_THEOREM.md` | **High** |
| `CNT-CERT-02` | `value_lower_bound` の `bound_plies = d` は $\mathsf{BoundedNoMate}(d)$（$= \mathsf{LowerBound}(d+1)$）であり、`ExactValue(n)` 確定（攻方番、奇数 $n \ge 3$）の対は `mate_upper_bound(U=n)` と `mate_lower_bound(d=n-2)` で構成する（`d = n` や `d = n-1` にしない） | `THM-CERT-01` | **High** |
| `CNT-CERT-03` | `tsume.cert.v1` `core.v1` で `mate` / `value_upper_bound` DAG を検証する際、異なるノードIDが同一完全局面を持つことを許容するなら、線形 `ExtDisjoint` + `NodeAcyclic` ではなく厳密 `AncUnion` を用いるか、`PosInjective`（同一局面1ノード）を構文制約として課すこと | `THM-DAG-01`〜`04` | **High** |
| `CNT-CERT-04` | `no_mate` 証明書は `repetition` 葉・`bound_exhausted` 葉・`mated` 葉を禁止した純粋位置的戦略グラフ（`DEF-07`）であるため、`initial_history_moves` が非空の場合でもそれが証明する命題は強い位置的 $\mathsf{NoMate}_{\mathrm{pos}}(P_{\mathrm{target}})$ であり、履歴制約下でのみ不詰みとなる局面に対しては不完全（証明不能）であることを明記すること | `GAP-06`, `THM-08` | **Medium** |
| `CNT-CERT-05` | 探索打ち切り・資源枯渇・`VERIFY_*_LIMIT`・`INVALID` を論理的結論（特に `no_mate` / `value_lower_bound` / 逆命題）へ昇格させることを禁止する | `DEF-05`, `CNT-05`, `CNT-08` | **High** |

### 11.8 GMN-03 仕様への反映提案（v3/v4 統合）

1. `docs/interop/CERTIFICATE_SPEC.md` の `value_lower_bound` 定義に、「`bound_plies = d` は表現非依存の $\mathsf{BoundedNoMate}(d)$（すなわち $L^* \ge d + 1$、攻方番で $d$ 奇数なら $L^* \ge d + 2$）に対応し、`ExactValue(n)` には $d = n - 2$ を用いる」ことを明記すること（`THM-CERT-01`）。
2. `position.initial_history_moves` が非空の場合の `claim` の意味論は **履歴条件付き意味論**（`forced_mate` / `mate_upper_bound` / `mate_lower_bound` on $(P_{\mathrm{target}}, \rho_0)$）であり、空履歴（`initial_history_moves = []`）の場合のみ `THM-CERT-02`(1) により無条件に位置的意味論と一致することを明記すること。
3. `docs/interop/CERTIFICATE_SPEC.md` の `mate` DAG 検証規則において、`PosInjective`（各完全局面が DAG 内で一意ノードに対応）を採用するか、一般 DAG 上の厳密 `AncUnion` を採用するかを明記し、`ExtDisjoint` のみでの線形化を行わないこと（`DAG_VALIDATION_THEOREM.md`）。

---

## 12. Phase 2 数学基盤の最終厳密化（TASK-06〜TASK-11）統合総括

v4 では、Phase 2 仕様を実装および他エージェント（`GMN-00`, `GMN-02`, `GMN-03`, `GMN-04`）が監査・採用できる水準へ確定するため、以下の 6 文書・スクリプト群を整備し、全定理を 5 区分（`PROVEN` / `CONDITIONAL` / `DISPROVEN` / `UNPROVEN` / `SOLVER-ASSUMPTION`）で分類した。

- **ルート同値性定理の最終厳密化（TASK-06）**: `THEOREM_ASSUMPTION_MATRIX.md` にて `THM-REP-02` を明示量化・min-max 値関数・戦略構成を含めて完全形式化し、勝敗同値性と最短手数同値性を分離証明、生存集合真包含の普遍/存在命題の区別、`ASM-REP-01..04` の独立性反例、および実将棋 4 回千日手への適用可能範囲を確定した。
- **単一共通ルート GHI 反例探索と独立オラクル（TASK-07）**: `counterexamples/ghi_counterexamples.json` および `scripts/verify_counterexamples.py` により 2 開始局面コア反例（`CE-SHOGI-01`, `CE-SHOGI-02`）を Kagero 非依存オラクルで機械検証した。一方、単一共通ルート 9×9 SFEN の構成は未完了であり、正直に `[UNPROVEN]` として維持している。
- **DAG 検証・TT 契約の機械判定可能化（TASK-08, TASK-09）**: `MACHINE_CHECKABLE_CONTRACTS.md` にて `PosInjective`/`PosRanked`/`ExtDisjoint`/`NodeAcyclic` の論理階層、`AncUnion` の最悪時間・空間計算量、OOM/予算超過の `UNKNOWN` 契約、および `M1..M8`/`N1..N6`/`L1..L6` の機械判定可能述語・境界例・反例・`path_dep` 限界を確定した。
- **形式検証可能性調査（TASK-11）**: `PHASE2_FORMALIZATION_REPORT.md` および `formal/KageroPhase2.lean` にて Lean 4 による最小独立形式モデルの骨格を構築し、ホスト環境に Lean 4 ツールチェーンが未導入である事実を隠蔽せず「紙上証明済み / オラクル検証済み / Lean 4 コンパイラ未検証」の境界を明記した。
- **最終受入判定（Acceptance Gate）**: `PHASE2_MATHEMATICAL_ACCEPTANCE.md` および `THEOREM_DEPENDENCY_GRAPH.md` を参照。
