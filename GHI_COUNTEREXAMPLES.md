# GHI・持駒優越反例構成報告書（GHI_COUNTEREXAMPLES）
## 抽象ゲーム上の反例と実将棋（9×9盤面）SFEN反例の厳密分離構成（TASK-03）

- **作成**: 独立数学研究担当（GMN-01）
- **提出先**: 主任エージェント（GMN-00）
- **対象モデル**: 無駄合排除なし基本詰将棋モデル $\mathcal{M}_0$（全合法着手 1 手、打ち歩詰め・二歩・行き所のない駒・非手番王手禁止）
- **検証環境**: `kagero_tsume` v0.6.3（`--no-nominal --no-staged-inter --shortest --unique`）

---

## 1. 基本方針：抽象反例と実将棋反例の厳格分離

抽象的な有限二部グラフ（到達可能性ゲーム）では遷移関数 $\delta$ を自由に設計できるため、`THM-01` および `THM-06` の反例は容易に構成できる。一方、実将棋（9×9 盤面）では、
1. 盤上の駒の移動規則（王手条件・非促進領域・ピン・二歩）
2. 盤上＋持駒の **総駒数保存則**（`PRE-03a`/`PRE-03b`）
という強い物理制約が課される。

本報告書では、**抽象ゲーム上の反例** と **実将棋 9×9 盤面上の反例** を明確に分離し、実将棋上で完全に機械検証できた部分（`[PROVEN]`）と、単一共通起点への前段付加が残る部分（`[UNPROVEN]`）を偽りなく報告する。

---

## 2. `OPEN-01`（`THM-01` 型：履歴付き `MATE` の経路依存性）

### 2.1 抽象ゲーム上の反例（`THM-01` 再掲・`[PROVEN]`）
- **頂点**: OR 節点 $\{p_0, p, z\}$、AND 節点 $\{b, c, d, t\}$（$\mathrm{Succ}(t) = \emptyset$）。
- **遷移**:
  - $\mathrm{Succ}(p_0) = \{b, c\}$
  - $\mathrm{Succ}(b) = \{p\}$
  - $\mathrm{Succ}(c) = \{z\}$
  - $\mathrm{Succ}(z) = \{t, d\}$（$z$ は即詰み $t$ と迂回王手 $d$ を持つ）
  - $\mathrm{Succ}(d) = \{p\}$
  - $\mathrm{Succ}(p) = \{c\}$（$p$ の唯一の王手は $c$）
- **値**:
  - 位置ゲーム: $\mathsf{Mate}_{\mathrm{pos}}(p) = \mathrm{true}$（$p \to c \to z \to t$、3 手）。
  - 履歴1 $\rho_1 = (p_0, b, p)$: $\mathrm{Rec}(\rho_1) = \{p_0, b\}$（`ContractA` では $\{b\}$）$\implies \mathsf{Mate}_{\mathrm{hist}}^{(2)}(p, \rho_1) = \mathrm{true}$。
  - 履歴2 $\rho_2 = (p_0, c, z, d, p)$: $c \in \mathrm{Rec}(\rho_2)$（`ContractA`/`ContractB` 双方）$\implies$ 唯一の手 $p \to c$ が千日手負けとなり $\mathsf{Mate}_{\mathrm{hist}}^{(2)}(p, \rho_2) = \mathrm{false}$。

### 2.2 実将棋 9×9 盤面上の構成（`kagero_tsume` 機械検証済みコア）

非成飛車の往復王手（5〜8段目＝非成領域 `e, f, g, h`）と龍による歩の紐付けを用い、抽象反例のサイクル $p \to c \to z \to d \to p$ および $z \to t$ を 9×9 盤面上で **完全再現** した。

#### 構成局面一覧（適用ルール: $\mathcal{M}_0$、単玉、`ContractA` / `ContractB` 双方で有効）

| 記号 | 役割 | SFEN | 手番 | 位置的価値（`kagero_tsume` 検証結果） |
|---|---|---|---|---|
| $p$ | 合流局面（攻方番） | `9/9/9/7+R1/6gPP/6p1k/6lR1/6GBB/9 b - 1` | 攻方 | **`MATE`（3手・唯一詰み手 `2g1g`）**: `2g1g 1f2f 3h2g` |
| $c$ | 飛車引き王手局面 | `9/9/9/7+R1/6gPP/6p1k/6l1R/6GBB/9 w - 1` | 玉方 | **`MATE`（2手）**: 唯一応手 `1f2f`（`1g` は `2h` 角が紐付け、`2g` は `3h` 金が紐付け） |
| $z$ | 1手詰み分岐局面 | `9/9/9/7+R1/6gPP/6pk1/6l1R/6GBB/9 b - 1` | 攻方 | **`MATE`（1手 `3h2g`）**。ただし迂回王手 `1g2g` も合法 |
| $d$ | 飛車戻し王手局面 | `9/9/9/7+R1/6gPP/6pk1/6lR1/6GBB/9 w - 1` | 玉方 | **`MATE`（4手）**: 唯一応手 `2f1f` で $p$ に戻る |
| $t$ | 詰み終端 | `9/9/9/7+R1/6gPP/6pk1/6lGR/8B/9 w - 1`（`3h2g` 後） | 玉方 | **`MATED`（0手）**: `1e,2e` は `2d` 龍が守り、`2g` 金は `1h` 角が守る |

#### 機械検証ログ（`./kagero_tsume --no-nominal --no-staged-inter --shortest --unique`）
- 局面 $p$ に対する `--unique` 検証結果:
  `Root-move uniqueness check: 1 winning first move(s), unknown=0`
  `[1] ▲１七飛 (3 plies): ▲１七飛 △２六玉 ▲２七金`（`2g1g 1f2f 3h2g`）
  （`2g2f` は `3e2f` 玉方金取りで逃れ。その他の王手もすべて不詰み。）
- 局面 $z$ に対する `--shortest` 検証結果:
  `Verdict : MATE (verified=YES, plies=1, shortest=YES) PV (USI): 3h2g`

#### 同一局面 $p$ に対する 2 つの合法到達履歴（非空初期履歴版・`[PROVEN]`）
- **履歴 $\rho_1$（詰み）**:
  - 起点 `initial_sfen_1`: `9/9/9/7+R1/6gPP/6pk1/6l2/6GBB/9 b R 1`（玉が `2f`、攻方持駒に `R`）
  - `initial_history_moves_1`: `["R*2g", "2f1f"]`（$p_{\mathrm{start},1} \to d \to p$）
  - 記録祖先: $\mathrm{Rec}_B(\rho_1) = \{p_{\mathrm{start},1}, d\}$、$\mathrm{Rec}_A(\rho_1) = \{d\}$。いずれも $c \notin \mathrm{Rec}(\rho_1)$。
  - **$(p, \rho_1)$ のゲーム価値**: `2g1g` $\to c \to z \to t$ は非再訪であり、**`MATE`（3手）**。
- **履歴 $\rho_2$（不詰み）**:
  - 起点 `initial_sfen_2`: `9/9/9/7+R1/6gPP/6p1k/6l2/6GBB/9 b R 1`（玉が `1f`、攻方持駒に `R`）
  - `initial_history_moves_2`: `["R*1g", "1f2f", "1g2g", "2f1f"]`（$p_{\mathrm{start},2} \to c \to z \to d \to p$）
  - 記録祖先: $c$ は ply 1 にあるため、**`ContractA`・`ContractB` の双方で $c \in \mathrm{Rec}(\rho_2)$**。
  - **$(p, \rho_2)$ のゲーム価値**: $p$ からの唯一の位置的詰み手 `2g1g` が $c \in \mathrm{Rec}(\rho_2)$ に突入し即千日手負け。他の全王手も位置的に不詰み（`THM-03`(2) より履歴付きでも不詰み）。よって **$(p, \rho_2)$ は `NO_MATE`**！

#### 未解決境界（`[UNPROVEN]` の明示）
- 上記は「異なる合法起点 `initial_sfen_1` / `initial_sfen_2` から同一局面 $p$ に至る 2 本の合法履歴 $\rho_1, \rho_2$」に対する **完全構成済み・機械検証済み反例** である（非空 `initial_history_moves` の条件下で `Mate_hist` が位置ゲームと乖離することの実将棋証明）。
- 一方、「**単一の共通ルート $p_0$** から空初期履歴で開始し、探索木内の 2 分岐によって $\rho_1$（$c$ 非経由で $p$ へ到達）と $\rho_2$（$c$ 経由で $p$ へ到達）の双方を生む 9×9 SFEN」については、$p_{\mathrm{start},1}$ と $p_{\mathrm{start},2}$ へ誘導する前段ガジェットの構成が未完了であるため、**`[UNPROVEN]`** として維持する。

---

## 3. `THM-06`（厳密一致千日手履歴ゲームでの持駒優越単調性破綻）

### 3.1 抽象ゲーム上の反例（`THM-06` 再掲・`[PROVEN]`）
- 同一盤面・手番で $p \prec p'$（$H_{\mathrm{atk}}(p) < H_{\mathrm{atk}}(p')$）。
- 共通の既存祖先集合 $A$ に $c'$ が含まれるが $c \notin A$（$c \prec c'$）。
- $p$ の唯一の詰み手 $m$ は $c \notin A$ を経て詰み終端に達する（`MATE`）が、$p'$ で同じ手 $m$ を指すと $c' \in A$ に厳密一致して千日手負けとなり、$p'$ に他に詰み手がなければ `NO_MATE` となる。

### 3.2 実将棋 9×9 盤面上の優越対コアの構成（`[PROVEN]` と `[UNPROVEN]` の境界）

§2.2 の局面 $p$ に攻方持駒「桂 (`N`)」を 1 枚追加した局面 $p'$ を構成する：

| 記号 | SFEN | 持駒関係 | 位置的価値（`kagero_tsume --unique` 検証） |
|---|---|---|---|
| $p$ | `9/9/9/7+R1/6gPP/6p1k/6lR1/6GBB/9 b - 1` | `b -` | **`MATE`（3手・唯一詰み手 `2g1g`）** |
| $p'$ | `9/9/9/7+R1/6gPP/6p1k/6lR1/6GBB/9 b N 1` | `b N`（$p \prec p'$） | **`MATE`（3手・唯一詰み手 `2g1g`）**（`N` は `1f` に王手できるマス `2h` が角で塞がっており一切使えない） |

- **$p \prec p'$ の性質（機械検証済み）**:
  - $p$ と $p'$ は盤面 $B$ が完全一致し、$p$ の持駒を $p'$ が真に優越する。
  - $p'$ でも `2g1g` が唯一の詰み筋であり（`Root-move uniqueness check: 1 winning first move(s)`）、$p' \xrightarrow{2g1g} c'$（$c'$ は $c$ に `b N` を足した局面）に遷移する。
- **実将棋での共通祖先制約と `[UNPROVEN]` の明示**:
  - もし祖先履歴 $\rho'$ が $c'$（`b N`）を含み、$\rho$ が $c$（`b -`）を含まないなら、$(p, \rho)$ は `MATE`、$(p', \rho')$ は `NO_MATE` となる（各別履歴では自明に成立）。
  - さらに $\mathrm{Anc}(\rho) = \mathrm{Anc}(\rho')$（単一共通プレフィックス $\rho_0$ の末尾から片方で `N` を駒損して $p$ へ、他方で `N` を温存して $p'$ へ到達する）を構成するには、共通プレフィックス内に $c'$（`b N`）を含めた上で、盤面 $B$ を元に戻しつつ `N` だけを玉方へ渡す「王手捨て＋元の盤面への復帰ガジェット」が必要となる。このガジェットの具体 SFEN は未構成であるため、**単一共通プレフィックスを持つ実将棋での `THM-06` 反例は `[UNPROVEN]`** とする。

---

## 4. 主任仕様への反映提案
1. `PHASE2_TEST_PLAN.md` Category B に、本報告書の検証済み SFEN $p$ と履歴 $\rho_1, \rho_2$ を **実将棋ベースの `HISTORY_REVISIT` 回帰テスト** として組み込むことを提案する（`Mate` 証明書が $\rho_1$ で `VALID`、$\rho_2$ で `INVALID(HISTORY_REVISIT)` となることの検証）。
2. `PROOF_MODEL.md` において、実将棋上でも非空初期履歴の `MATE` が経路依存になる実例が確認されたことを踏まえ、`initial_history_moves` 非空時の位置的解釈禁止（`GAP-01`）を必須ルールとして確定すること。
