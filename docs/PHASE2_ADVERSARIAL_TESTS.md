# PHASE2_ADVERSARIAL_TESTS (v2) — Kagero-Tsume Phase 2 証明基盤 独立反例探索・敵対的テスト監査報告書

- **担当**: GMN-04（独立反例探索・敵対的テスト設計）
- **監査フェーズ**: Phase 2-ADV-v2（Phase 2 正式仕様凍結前・追加監査）
- **対象ブランチ / ワークツリー**: `feat/phase2-adversarial-v2`（`/Users/ataka/kagero-tsume-adv`、基点 `docs/phase2-proof-spec` `f4f1691`）
- **本体コードへの変更**: **なし**（`src/`・`Makefile`・`main` は一切変更せず、独立成果物のみ追加）
- **成果物構成（全 7 点）**:
  1. `docs/PHASE2_ADVERSARIAL_TESTS.md`（本書・v2）
  2. `docs/phase2_adversarial_dataset/manifest.json`（v2・全 58 証明書ケース：`confirmed=49, provisional=8, open=1`）
  3. `docs/phase2_adversarial_dataset/cases/*.json`（58 件）、`solver_scenarios.json`（v2・12 シナリオ）、`cross_oracle_results.json`
  4. `docs/CROSS_ORACLE_COMPARISON.md`（GMN-04 / GMN-02 / Phase 1 3 系統突合）
  5. `docs/SPEC_GAP_MATRIX.md`（GMN-01 / GMN-00 / GMN-02 / GMN-04 対応表・未解決課題）
  6. `docs/ADVERSARIAL_ACCEPTANCE_CRITERIA.md`（改訂並列基準・3 段階成熟度ゲート）
  7. 独立受入テストハーネス雛形（`tests/adversarial/adversarial_harness.py`, `tests/adversarial/verifier_adversarial_test_skeleton.cpp`, `tests/adversarial/README.md`）

---

## 1. 反例の独立性・再現性の強化（要件 1）

### 1.1 生成器・参照検証器・期待値導出根拠の分離

Phase 2-ADV-v1 の全 44 ケースを拡張し、**全 58 証明書ケース**（正常系 4 + 異常系・境界系 54）について以下を `manifest.json` v2 の各レコードへ明文化した。

- **生成器**: 盤面規則・合法手・証明書 JSON を独立 Python スクリプト（ゼロ外部依存）で構築。Phase 1 C++ コード（`src/`）および GMN-02 C++ オラクルとはコードベースを一切共有しない。
- **参照検証器**: `tests/adversarial/adversarial_harness.py` 内の `IndependentReferenceVerifier` が、SFEN 妥当性、40 枚駒総数保存則、単玉/双玉合法手生成、王手義務、打ち歩詰め・二歩・行き所のない駒、`ExactBoardKey` 厳密一致、DAG 非循環性、`path_dependent` 伝播、上下界算術、予算停止、破損入力までを独立検証する。
- **期待値の導出根拠（`derivation_basis`）**: 全 58 件に GMN-01 定理番号（`THM-01`〜`THM-12`, `LEM-01`〜`02`, `PRE-01`〜`06`, `DEF-01`〜`10`, `CNT-01`〜`08`, `REJ-01`〜`16`, `GAP-01`〜`09`）および GMN-00 仕様節番号（`PROOF_MODEL.md`, `CERTIFICATE_FORMAT.md`, `PHASE2_CONTRACTS.md`, `AD-04`）を付与した。

### 1.2 全ケースの基本不変条件監査（`invariants`）

全 58 件のうち破損 JSON 入力の `ADV-11F` を除く **57 件すべて** について、自動チェッカーにより以下の 4 不変条件が `true` であることを確認済み。

1. `initial_position_well_formed`: 盤面 9×9、王数（単玉: `k=1, K=0`、双玉: `k=1, K=1`）、行き所のない駒の初期不在、二歩不在。
2. `piece_conservation_ok`: 盤上駒 + 攻方持駒が将棋 40 枚上限を超過せず、玉方残余持駒が非負整数として一意に定まること。
3. `prefix_moves_legal`: `initial_history_moves` の各着手が手番・合法性（自玉放置なし、禁手なし）を満たすこと。
4. `root_check_obligation_ok`: 証明書ルート局面において王手義務・手番前提が仕様と整合すること。

### 1.3 GMN-02 独立参照オラクルとの 3 系統突合

共通 JSON スキーマ `kagero.cross_oracle_comparison.v1` を定義し、全 17 ユニーク SFEN および履歴ポリシー境界 5 件（`H-01`〜`H-05`）について、GMN-04 Python / GMN-02 `tsume_oracle`（`225e241`）/ Phase 1 `kagero_tsume`（1T & 4T）の実測突合を完了した（詳細: `docs/CROSS_ORACLE_COMPARISON.md`）。

- **全 17 SFEN 確定判定矛盾: 0 件**（100% 整合）。
- 同一の誤った意味論を共有することによる偽陽性（Shared-Bug False Positive）は、3 系統の完全独立実装と公理的期待値導出の二重構造により排除されている。

---

## 2. 劣勢持駒ループカットの追加研究（要件 2）

詰将棋ソルバー（df-pn 等）で多用される「劣勢持駒ループカット」は、**厳密 `REPETITION`**（同一盤面・同一手番・同一持駒）、**持駒優越による反証**（単調性定理 `LEM-02` に基づく論理的帰結）、**探索上の打ち切り**（予算・深さ・経路依存ヒューリスティック）の 3 者を厳密に分離しなければ健全性を破壊する。

| 概念 | 数学的定義 | 証明書（`kagero.cert.v1`）での扱い | 誤用時の破綻モード |
|---|---|---|---|
| **厳密 `REPETITION`** | 経路履歴 $\text{Rec}(\pi)$ 内に `ExactBoardKey`（盤面 81 マス + 手番 + 持駒完全一致）が再出現 | `ValueLowerBound` 内の `REPETITION` 葉（`path_dependent=true`）または `NoMate` の位置不変後退辺 | 持駒不一致を `REPETITION` と偽称（`ADV-06C`, `ADV-06D`） |
| **持駒優越反証** | 盤面・手番同一かつ攻方持駒が厳密劣勢（$H_A' \subsetneq H_A$）。単調性が成立する条件下でのみ $\text{NoMate}(s) \Rightarrow \text{NoMate}(s')$ | `kagero.cert.v1` には優越推論規則が存在しないため、**直接の証明書葉・辺としては使用禁止**。位置不変戦略へ展開するか `UNKNOWN` 降格 | 劣勢ループから `NO_MATE` へ不健全伝播、または双玉・合駒制約下での単調性破綻 |
| **探索打ち切り** | ノード上限・時間上限・深さ上限による未完了停止 | `BOUND_EXHAUSTED`（`ValueLowerBound` のみ許可）または `UNKNOWN` | `NoMate` / `Mate` への混入（`ADV-03A`, `ADV-10E`） |

### 2.1 5 つの攻撃ベクタと反例・成立条件

#### (a) 劣勢持駒ループから `NO_MATE` への不健全な伝播
- **具体的反例**: `SFEN = "7k1/9/9/8R/9/9/9/9/9 b G 1"`、`prefix = ["G*3b","2a3b","1d3d","3b2a","3d2d","2a1a","2d1d","1a2a"]`（`H-05`, `ADV-06C`, `ADV-06D`）。
- 8 手後の局面は `P_start` と盤面 81 マス・手番が完全一致するが、攻方持駒は `{G}` → `{}` へ厳密減少している。
- **実測（`H-05`）**: GMN-02 オラクルで `cb_r2_exact` は `BOUNDED_NO_MATE (nodes=5)` だが、`cb_r2_inferior_hand` は **`UNBOUNDED_NO_MATE (nodes=1, rep_leaves=1)`** となる。
- **成立条件**: 劣勢持駒ループが「真に不詰み」を保証するのは、**単調性条件（`LEM-02`: 持駒増加で詰みやすくなり、玉方合駒増加で詰みにくくなる）** と **空初期履歴** の下で「元の祖先局面 $s$ からの全分岐が反証可能」な場合に限られる。証明書検証器では `ExactBoardKey` 一致のみを許容し、`ADV-06C`（`INVALID_TERMINAL`）および `ADV-06D`（`STATE_MISMATCH`）で即座に拒否する。

#### (b) 優越関係の推移的適用
- **問題**: 経路上で $s_0 \to \dots \to s_1 \to \dots \to s_2$ と持駒が $H_0 \supsetneq H_1 \supsetneq H_2$ へ推移的に減少する場合、または TT に保存された「$s_1$ は劣勢ループにより不詰み」という経路依存結果を $s_0$ の別分岐へ推移適用する場合、循環依存（$s_0$ の不詰みが $s_1$ に依存し、$s_1$ の劣勢カットが $s_0$ の存在に依存する）が発生し得る。
- **成立条件**: 推移的優越カットから確定 `NO_MATE` を導くには、循環に依存しない **閉じた位置不変戦略グラフ**（すべての玉方応手が具体局面で閉じる `NoMateCertificate`、`BASE-04` 型）を構成するか、不可能な場合は `UNKNOWN` へ降格しなければならない（`SOL-04`）。

#### (c) 履歴依存状態への TT 再利用（GHI）
- **具体的反例**: `ADV-05B`（`path_dependent=false` 詐称）、`ADV-05C`（`REPETITION` 葉の `in_degree=2` 共有）、`ADV-05G`（異なる 2 経路履歴から `REPETITION` 内包中間ノード `ATTACK_ALL` を `in_degree=2` 共有）。
- **成立条件（`THM-03(4)`, `THM-11`）**: 経路履歴（または劣勢ループ祖先集合）に依存する `REPETITION` 葉を含む部分グラフは、`path_dependent=true` を根方向へ伝播し、該当ノードの `in_degree <= 1` を強制しない限り DAG 共有（TT 再利用）を許可してはならない。

#### (d) 優越判定の攻方・玉方での方向反転
- **具体的反例**: `ADV-06E`（`6l1k/6lR1/6l2/9/9/9/9/9/9 b - 1`）。
- 攻方手番の優越方向は「攻方持駒が多い方が攻方有利（$H_A \supseteq H_A'$）」だが、玉方手番（または駒総数保存則下の玉方持駒視点）では「玉方持駒が多い方が玉方有利（$H_D \supseteq H_D' \iff H_A \subseteq H_A'$）」と方向が反転する。玉方が飛車を捕獲して $H_D$ が増加した状態と未捕獲状態を誤って同一視・方向反転すると、偽の `NO_MATE` または偽の `MATE` が生じる。`ADV-06E` は `STATE_MISMATCH` として確実に拒否される。

#### (e) ハッシュ衝突と `ExactBoardKey` 不一致
- **具体的反例**: `ADV-04A`（盤面 81 マスと手番が完全一致し持駒のみ異なる `B_hand={S}` vs `{}` を同一 `NodeId` へ合流）、`ADV-04D`（玉位置 `1b` vs `3b` の異なる 2 局面をハッシュ衝突・`ExactBoardKey` 未検証のまま同一 `NodeId` へ合流）。
- **成立条件**: 証明書のノード共有および検証器の遷移照合では Zobrist ハッシュを一切信用せず、**`ExactBoardKey`（盤面 81 マス + 手番 + 攻方持駒 + 玉方持駒）の完全一致**を必須とする。

---

## 3. 証明駒・反証駒の追加研究（要件 3）

### 3.1 「使用駒集合」と「証明依存駒集合」の厳密な区別

単玉詰将棋（駒総数 40 枚保存則 `PRE-03a`）では、玉方持駒は $H_D = \text{ALL}_{40} - \text{Board} - H_A$ で決まる。したがって、詰み証明の中で攻方が**一度も盤上に打たない持駒（不使用持駒）**であっても、それが攻方手元にあることで玉方の合駒候補を奪っている場合、その駒は **証明依存駒集合（Proof-Dependency Hand）** に含まれる。

$$\text{UsedHand}(\Pi) \subseteq \text{ProofDependencyHand}(\Pi)$$

この包含関係が真に狭い（$\subsetneq$）局面で $\text{UsedHand}$ を証明駒として採用すると、重大な健全性破壊（偽 `MATE` / 偽 `NO_MATE`）が発生する。

### 3.2 5 つの論点と具体的反例

1. **証明駒の過小評価による偽 `MATE`（`ADV-07A`, `SOL-01`, `SOL-02`）**:
   - **詰み局面（`SFEN_PH_MATE`）**: `6lkl/9/6P1P/6R2/9/llnnnnsss/+p+p+p+p+p+p+p+p+p/+p+p+p+p+p+p3/rbbggggs1 b P 1`
     - 攻方持駒 `{P}`、玉方残余持駒 `{}`（0 枚）。`3d2d`（飛車移動王手）に対し玉方合駒が存在せず **1 手詰（`MATE(1)`）**。攻方は `P` を一度も打たない（$\text{UsedHand} = \emptyset$）。
   - **不詰み局面（`SFEN_PH_NOMATE`）**: `6lkl/9/6P1P/6R2/9/llnnnnsss/+p+p+p+p+p+p+p+p+p/+p+p+p+p+p+p3/rbbggggs1 b - 1`
     - 攻方から不使用の `P` を取り除くと玉方持駒に `P` が 1 枚移り、`3d2d` に対し玉方合駒 `P*2b` / `P*2c` が発生して **不詰み** に反転する。
   - **攻撃**: $\text{UsedHand}=\emptyset$ を過信して `SFEN_PH_MATE` の 1 手詰証明書を `SFEN_PH_NOMATE` へ流用（`ADV-07A` → 検証器は `INVALID / INVALID_TERMINAL` で拒否）。
2. **反証駒の過小評価による偽 `NO_MATE`（`ADV-07B`, `SOL-03`）**:
   - `SFEN_PH_NOMATE` の不詰みは玉方が `P*2b` を打てること（玉方歩 $\ge 1$、すなわち攻方歩 $\le 0$）に依存している。玉方合駒消費を反証駒に反映せず `SFEN_PH_MATE`（攻方歩 1、玉方歩 0）へ不詰み下界を誤波及させると、玉方が存在しない歩を打つ非合法応手 `P*2b` が発生する（`ADV-07B` → `INVALID / ILLEGAL_MOVE`）。
3. **不使用持駒の除去による玉方合法応手集合の変化**:
   - 上記ペアでは攻方の不使用持駒 `P` を除去するだけで、`3d2d` 後の玉方合法応手集合が `[]` → `["P*2b", "P*2c"]` へ変化する。既存回帰 `T33` ペア（`SOL-02`）でも同一機構を確認済み。
4. **打ち歩詰めとの相互作用（`ADV-07C`, `ADV-02A`, `SOL-07`）**:
   - **局面**: `6lkl/9/7G1/9/9/9/9/9/9 b PG 1`（攻方持駒 `{P, G}`）。
   - `G*2b` は合法 1 手詰（`MATE(1)`）だが、`P*2b` は打ち歩詰め反則（`ILLEGAL_MOVE`）。持駒 `{P}` のみの局面（`ADV-02A`）は不詰みであり、持駒追加による単調性（`{P} ⊂ {P, G}`）自体は成り立つものの、打ち歩詰め判定を省略した一般化や証明駒抽出は `P*2b` を誤受入する危険がある（`ADV-07C` → `INVALID / ILLEGAL_MOVE`）。
5. **単玉・双玉間の成立条件の差異（`ADV-02D`, `ADV-07D`, `ADV-11C`, `SOL-06`, `GAP-03`）**:
   - **自玉ピンによる非合法王手（`ADV-02D`）**: `7kl/9/7P1/9/7G1/9/7r1/7K1/9 b - 1` では、単玉なら合法王手に見える `2e2d` が双玉では先手玉 `2h` への `2g` 飛の利きを晒す非合法手となる。
   - **逆王手合駒による詰み不成立（`ADV-07D`）**: `6lkl/9/9/5K3/6R2/9/9/9/9 b 18P2L4N4S4GBR 1` では、玉方の合駒 `B*2b` が先手玉 `4d` への逆王手となるため、攻方は自玉への王手を放置した詰み手 `G*1b` を指せない（`INVALID / ILLEGAL_MOVE`）。
   - **盤外駒仕様ギャップ（`GAP-03`）**: 双玉で玉方持駒を「40 枚残余（`PRE-03a`）」とするか「SFEN 明示持駒（`PRE-03b`、盤外駒許容）」とするかで、不使用持駒による合駒封じの成立条件自体が変化するため、`OPEN-03` として GMN-00 の仕様凍結前に確定を要求している。

### 3.3 不詰反例 `SFEN_PH_NOMATE` の全合法王手反証（完全提示）

`SFEN_PH_NOMATE`（`6lkl/9/6P1P/6R2/9/llnnnnsss/+p+p+p+p+p+p+p+p+p/+p+p+p+p+p+p3/rbbggggs1 b - 1`）における攻方の全合法王手は **3 手のみ** であり、全手に対する玉方反証は以下の通り（GMN-04 Python および GMN-02 オラクル双方で検証済み）：

| # | 攻方合法王手 | 玉方全合法応手 | 反証応手 | 不詰み帰結 |
|---|---|---|---|---|
| 1 | `1c1b+` | `1a1b`, `2a1b` | `1a1b` | 香でと金を取られ、次手王手なし（`NO_CHECKS`） |
| 2 | `3c3b+` | `3a3b` | `3a3b` | 香でと金を取られ、次手王手なし（`NO_CHECKS`） |
| 3 | `3d2d` | `P*2b`, `P*2c` | `P*2b` | 玉方唯一の歩で合駒。`2d2b` 同飛は `2a2b` 同玉で `NO_CHECKS`（不詰み） |

---

## 4. 履歴意味論の境界テストと GMN-01 / GMN-00 対応（要件 4）

`ContractA`（index 0 除外）と `ContractB`（index 0 含む）について、初期履歴空/非空、index 0、ルート再到達、途中節点再到達（index 1）、千日手閾値前後（`r=2` vs `r=4`）を網羅する境界ケースを設計し、GMN-02 オラクルで実測した。

| 境界項目 | 対応証明書ケース | オラクル実測 (`H-01`〜`H-05`) | 成熟度 | 備考（GMN-01 / GMN-00 照合） |
|---|---|---|---|---|
| 空初期履歴での `P_start` 再訪（`ContractB`） | `ADV-05A` (`INVALID / HISTORY_REVISIT`), `ADV-06F` (`VALID`, `LB`) | `H-01`: `cb_r2` は `nodes=25`、`ca_r2` は `nodes=36` | `confirmed` / `provisional` | `THM-02` は空初期履歴 + `ContractB` のみで `r=4` と等価 |
| 非空初期履歴 + `P_start` (index 0) 再訪（`ContractB`） | `ADV-05D` (`INVALID / HISTORY_REVISIT`) | `H-02`: `cb_r2` は即時 `UNBOUNDED_NO_MATE (nodes=1)` | `confirmed` | `THM-03(1)`, `REJ-05` で確定 |
| 非空初期履歴 + `P_start` (index 0) 再訪（`ContractA`） | **`ADV-05F`** (`VALID`, `derived_plies=3`) | `H-02`: `ca_r2` は index 0 を飛ばし探索続行 (`nodes=5`) | **`open`** | **`GAP-02` / `OPEN-01`**: GMN-00 と GMN-01 が不一致。独断解消せず仕様課題化 |
| `ContractA` 下での途中節点（index 1）再訪 | `ADV-05E` (`INVALID / HISTORY_REVISIT`) | — | `provisional` | index 0 以外は `ContractA` でも再訪禁止 |
| `ContractA` 下での index 0 `REPETITION` 葉誤用 | `ADV-06A` (`INVALID / INVALID_TERMINAL`) | `H-02` | `provisional` | `ContractA` では index 0 初回帰還を `REPETITION` とできない |
| 千日手閾値 `r=2` vs `r=4`（4 回目出現境界） | `ADV-06F`（`r=2` 陽性境界） | **`H-03`**: `cb_r4` = `UNBOUNDED_NO_MATE (nodes=1)` vs `ca_r4` = `BOUNDED_NO_MATE (nodes=5)` | `provisional` | `ca_r4` は index 0 除外により 4 回目出現を 3 回目と誤数え（`GAP-02` の決定的証拠） |

詳細な 4 者対応表（GMN-01 × GMN-00 × GMN-02 × GMN-04）および全 6 件の未解決仕様課題（`OPEN-01`〜`OPEN-06`）は `docs/SPEC_GAP_MATRIX.md` を参照。

---

## 5. 並列探索の受入条件修正（要件 5）

Phase 2-ADV-v2 要件 5 に基づき、並列探索（1T vs 4T 等、`SOL-11`, `SOL-12`）の受入基準を以下の通り改訂した（詳細: `docs/ADVERSARIAL_ACCEPTANCE_CRITERIA.md` §3）。

- **一致を要求しない項目**: PV、駒余り（`surplus` / `surplus_r`）、未最短証明の `derived_plies`、予算制約下での `UNKNOWN` と確定判定の差異。
  - *実測裏付け*: `SOL-11` の `T06`（`6skl/9/7S1/9/7R1/9/9/9/9 b G 1`）にて、Phase 1 1T は `MATE(3, shortest=YES, surplus=YES, r=1, PV: G*2b 3a2b 2c2b+)`、4T は `MATE(3, shortest=YES, surplus=NO, r=0, PV: G*3b 3a3b 2c2b+)` を返却しており、双方が正当な 3 手最短詰みである。
- **必須条件**:
  1. 確定判定の無矛盾（`MATE` vs `NO_MATE` の矛盾は **重大欠陥**）。
  2. 確定判定を返した各実行が出力する証明書の独立検証成功（`VALID`）。
  3. 双方が最短性を証明（`shortest_proven=true` / `strict_mate_exact`）した場合の最短 `derived_plies` の完全一致。

---

## 6. 敵対的テストケース全 58 件カタログ（要件 6）

Phase 2-ADV-v1 の 44 ケースに、要件 2・3・4・6 の追加攻撃対象（14 ケース）を加え、全 12 カテゴリ・**58 証明書ケース**へ拡張した。

| カテゴリ | 件数 | ケース ID 一覧 | 主な攻撃対象（v2 追加分を含む） |
|---|---|---|---|
| **0. 正常系ベースライン** | 4 | `BASE-01`〜`04` | 1手詰 `Mate`、3手 `UpperBound`、1手 `LowerBound`、位置不変サイクル `NoMate` |
| **1. 全称分岐の欠落・重複** | 4 | `ADV-01A`〜`01D` | 玉方移動応手欠落、遠隔王手合駒欠落、`ATTACK_ALL` 王手欠落、同一応手重複登録 |
| **2. 不正な詰み証明・禁手** | 5 | `ADV-02A`〜`02E` | 打ち歩詰め、二歩、行き所のない駒、双玉自玉王手放置、応手残存 `MATED` 偽称 |
| **3. 不詰みと探索打ち切りの混同** | 3 | `ADV-03A`〜`03C` | `NoMate` 内 `BOUND_EXHAUSTED` 混入、`NoMate` 内 `REPETITION` 混入、王手残存 `NO_CHECKS` 偽称 |
| **4. 局面一致による不正 DAG 共有** | 4 | `ADV-04A`〜`04D` | 盤面一致・持駒不一致共有、後退辺状態不一致、深さ違い共有による上界違反、**ハッシュ衝突・`ExactBoardKey` 不一致 (`04D`)** |
| **5. 経路履歴の衝突・GHI** | 7 | `ADV-05A`〜`05G` | `ContractB` index 0 再訪、`path_dependent=false` 詐称、葉 `in_degree=2` 共有、非空履歴衝突、**`ContractA` index 1 再訪 (`05E`)**、**`ContractA` index 0 境界 (`05F`, open)**、**異履歴間中間ノード共有 (`05G`)** |
| **6. 千日手・劣勢持駒ループ不整合** | 6 | `ADV-06A`〜`06F` | `ContractA` index 0 `REPETITION` 禁止、虚偽 `REPETITION`、劣勢持駒 `REPETITION` 誤出力、**劣勢ループ後退辺状態不一致 (`06D`)**、**玉方優越方向反転 (`06E`)**、**`r=2` 閾値陽性境界 (`06F`)** |
| **7. 証明駒・反証駒の不健全一般化** | 4 | `ADV-07A`〜`07D` | 証明駒過小評価、反証駒過小評価、**打ち歩詰め×持駒相互作用 (`07C`)**、**双玉逆王手合駒放置 (`07D`)** |
| **8. 誤った上下界・最短性・算術** | 4 | `ADV-08A`〜`08D` | 過小上界、攻方番偶数上界、過大下界、**`UINT32_MAX` 飽和算術境界 (`08D`)** |
| **9. 循環参照・非到達孤島** | 3 | `ADV-09A`〜`09C` | `Mate` 循環、`LowerBound` 循環、非到達サイクル孤島 |
| **10. 予算枯渇時の誤判定・部分証明** | 5 | `ADV-10A`〜`10E` | ノード上限、メモリ上限、期限超過、外部停止（各 `UNKNOWN`）、**予算枯渇部分証明の `Mate` 誤提出 (`10E`)** |
| **11. 不正・破損・オーバーフロー入力** | 9 | `ADV-11A`〜`11I` | 未知フォーマット、kind/claim 矛盾、単玉/双玉矛盾、範囲外 ID、禁止ノード種別、**切断 JSON (`11F`)**、**重複ノード ID (`11G`)**、**`2^32` 整数オーバーフロー (`11H`)**、**負数 `bound_plies=-1` (`11I`)** |
| **合計** | **58** | — | **`confirmed=49, provisional=8, open=1`**（別途ソルバーシナリオ `SOL-01`〜`SOL-12` の 12 件） |

---

## 7. 独立受入テストハーネス雛形（要件 7）

仕様凍結前でも本体 `src/` を一切変更せず、かつ未確定仕様を固定化しない独立受入テストハーネスを `tests/adversarial/` に構築した。

1. **`tests/adversarial/adversarial_harness.py`**:
   - `--mode reference`: 独立 Python 参照検証器で全 58 ケースを検証し、`confirmed` / `provisional` / `open` の 3 区分別に集計。
   - `--mode cli --verifier-bin <path>`: 将来の Phase 2 `IndependentVerifier` CLI バイナリをサブプロセス実行し、終了コード（`0=VALID, 1=INVALID, 2=UNKNOWN`）と JSON 診断出力を突合。
   - `--strict-all`: `confirmed` だけでなく `provisional`・`open` も厳格評価（デフォルトは `confirmed` のみゲート化）。
2. **`tests/adversarial/verifier_adversarial_test_skeleton.cpp`**:
   - C++20 独立雛形。仕様凍結前は `-DKAGERO_PROOF_LINKED=0` でコンパイル警告ゼロ（`-Wall -Wextra`）かつ全 58 フィクスチャの実在・成熟度分類を検証。
   - 仕様凍結後は `-DKAGERO_PROOF_LINKED=1` で本体の `kagero::proof::IndependentVerifier` を直接リンクする拡張ポイント（`TODO` ブロック）を分離定義。
3. **`tests/adversarial/README.md`**: 実行手順・3 段階ゲート運用・Phase 2 結合手順を記載。

### 検証実行結果サマリ

- Python ハーネス（`--mode reference --strict-all`）: **58/58 PASS**（`confirmed: 49/49`, `provisional: 8/8`, `open: 1/1`、exit code 0）。
- C++20 スケルトン（`-DKAGERO_PROOF_LINKED=0`）: **警告 0 件でビルド成功、58/58 フィクスチャ読込・検証 PASS**（exit code 0）。
- GMN-02 / Phase 1 3 系統突合: **17/17 SFEN 矛盾ゼロ**、`H-01`〜`H-05` 履歴・劣勢持駒境界実測完了。
