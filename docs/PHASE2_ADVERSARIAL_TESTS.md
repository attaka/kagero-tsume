# Kagero-Tsume Phase 2 敵対的テスト設計・反例探索報告書（PHASE2_ADVERSARIAL_TESTS）

- **担当**: GMN-04（独立反例探索・敵対的テスト設計）
- **対象仕様**: `docs/PHASE2_SPEC.md`, `docs/PROOF_MODEL.md`, `docs/CERTIFICATE_FORMAT.md`, `docs/PHASE2_TEST_PLAN.md`, `docs/PHASE2_CONTRACTS.md`, `docs/PHASE2_DECISIONS.md`（`docs/phase2-proof-spec` ブランチ基準）
- **対象実装（読取専用監査）**: `src/kagero_tsume.cpp`（本体コード変更なし）
- **付属データセット**: `docs/phase2_adversarial_dataset/`
  - `manifest.json`: 全 47 件の `kagero.cert.v1` 証明書テストケース（正常系 4 件＋敵対的反例 43 件）の受入メタデータ
  - `cases/*.json`: 独立参照検証器（Python 独立将棋エンジン＋`PROOF_MODEL.md` 準拠検証器）で全件検証済みの具体証明書 JSON
  - `solver_scenarios.json`: 探索器・並列探索（1T/4T）・予算枯渇・優越関係トラップの 12 シナリオ（`kagero_tsume` 実測ベースライン付）

---

## 1. 監査エグゼクティブサマリー：発見した仕様・実装間ギャップ（6 件）

Phase 2 仕様書群と現行探索器 `src/kagero_tsume.cpp` を照合した結果、**証明体系の健全性（Soundness）を破りうる 6 つの具体的リスク箇所**を特定した。いずれも単なる理論上の懸念ではなく、付属データセットに最小反例 SFEN・証明 DAG を収録済みである。

| # | リスク領域 | 具体的ギャップ・抜け穴 | 対応反例 ID | 受入テストでの必須防御 |
| --- | --- | --- | --- | --- |
| **G-1** | **劣勢持駒ループカット vs 厳密 `REPETITION`** | `DfPnSolver`（`mid()`/`mid_worker()`）は「盤面・手番一致かつ `hand_ge(anc.black_hand, pos.hand[BLACK])`（厳密劣勢含む）」でループカットする。一方 `PROOF_MODEL.md` は `REPETITION` を **完全 `ExactBoardKey` 一致**（$P \in \text{Rec}(\pi)$）に限定している。素朴な `CertificateExtractor` が劣勢持駒カットをそのまま `REPETITION` 葉や `NoMate` 後退辺に変換すると、不健全証明書を生成する。 | `ADV-06C`, `ADV-04B`, `SOL-04` | 劣勢持駒ループは `REPETITION` / 後退辺として受理せず `INVALID (INVALID_TERMINAL / STATE_MISMATCH)` とし、抽出不能時は `UNKNOWN` へ安全降格する。 |
| **G-2** | **不使用持駒による証明駒・反証駒の非自明依存** | 遠隔王手 `3d2d` に対して攻方が一度も打たない持駒 `P` が、玉方の合駒 `P*2b` を封じるためだけに詰み/不詰みを反転させる最小対（`SFEN_PH_MATE` vs `SFEN_PH_NOMATE`）が存在する。「打った駒のみ」を証明駒とする過小評価や、玉方合駒消費を無視した反証駒過大一般化は誤判定を生む。 | `ADV-07A`, `ADV-07B`, `SOL-01`, `SOL-03` | 独立検証器は優越・証明駒・反証駒を一切信用せず、具体局面での合法手全件展開により `INVALID_TERMINAL` / `ILLEGAL_MOVE` として即拒否する。 |
| **G-3** | **`ContractA` / `ContractB` と index 0（$P_{\text{start}}$）の非対称性** | 同一の 5 手詰 DAG（`2b1b 1a2a 1b2b 2a1a G*2a`）および同一の下界 DAG（`2b2a 1a1b 2a2b 1b1a → REPETITION`）が、`contract_a` と `contract_b` で正反対の真偽をとる。検証器が `initial_history_moves` の長さ 0/非 0 と index 0 除外条件を混同すると千日手判定が破綻する。 | `ADV-05A`, `ADV-05D`, `ADV-06A` | `Rec_B` は $P_{\text{start}}$ を含み、`Rec_A` は index 0 のみ除外する規則を、`Mate` / `LowerBound` 双方および `initial_history_moves` 非空ケースで検証する。 |
| **G-4** | **`UINT32_MAX` 飽和算術と空 `ATTACK_ALL` の境界** | `proven_lb(NO_CHECKS) = +INF`（`UINT32_MAX`）に対して `1 + proven_lb(c)` や `bound_plies + 2` が `uint32_t` オーバーフローを起こすと `0` に折り返して下界比較が破綻する。また `Legal_atk(P) = ∅` の局面を `ATTACK_ALL` とすると空集合の `min` が `+INF` に化ける。 | `ADV-08D`, `ADV-08E`, `ADV-03D` | `proven_lb` 加算は飽和算術を必須とし、`ATTACK_ALL` は `edges.size() == Legal_atk(P).size() >= 1` を強制する。 |
| **G-5** | **並列 `ProofStore`（32 件）/ `BoundedProofStore`（64 件）上限と非決定的証人** | 現行 `TranspositionTable` / `BoundedTT` の固定長シャード上限（32 / 64 件）による eviction や途中中断で `best_move` が欠損しうる。また `SOL-11` 実測で `T06` の 1T（`surplus=YES`）と 4T（`surplus=NO`）が異なる詰み手順（別証人 DAG）を選択することを確認した。 | `SOL-11`, `SOL-12` | 抽出欠損時は部分 DAG を出力せず `UNKNOWN` へ降格し、並列結果でも毎回独立検証器を全通過させる。 |
| **G-6** | **予算枯渇時の `INVALID` / `NO_MATE` 誤分類** | `VerifyBudget`（ノード・メモリ・時間・外部停止）超過を `INVALID`（終了コード 1）と混同したり、探索ノード枯渇（`--nodes 2`）や深さ打ち切り（`--max-depth 3`）を `NO_MATE` / `NoMateCertificate` と混同すると、健全性・運用契約の双方を壊す。 | `ADV-10A`–`10D`, `ADV-03A`, `SOL-09`, `SOL-10` | 検証予算超過は必ず `UNKNOWN`（終了コード 2）＋厳密な `VERIFY_*` 理由を返し、探索打ち切りは `UNKNOWN` または有界下界に限定する。 |

---

## 2. 12 重点対象 × 反例データセット完全対応マトリクス

| 重点対象 | 証明書反例 ID（`cases/*.json`） | 探索器シナリオ（`solver_scenarios.json`） | `PHASE2_TEST_PLAN.md` 対応 | 期待 `Status` / `FailureKind`（CLI 終了コード） |
| --- | --- | --- | --- | --- |
| **0. 正常系基準** | `BASE-01`, `BASE-02`, `BASE-03`, `BASE-04` | — | A-1〜A-4 | `VALID` / `NONE`（`0`） |
| **1. 全称分岐の欠落** | `ADV-01A`, `ADV-01B`, `ADV-01C`, `ADV-01D` | — | B-1, B-2, B-5 | `INVALID` / `MISSING_BRANCH`, `EXTRA_OR_DUPLICATE_BRANCH`（`1`） |
| **2. 不正な詰み証明** | `ADV-02A`, `ADV-02B`, `ADV-02C`, `ADV-02D`, `ADV-02E` | `SOL-06`, `SOL-07` | B-3, B-4 | `INVALID` / `ILLEGAL_MOVE`, `INVALID_TERMINAL`（`1`） |
| **3. 不詰みと探索打ち切りの混同** | `ADV-03A`, `ADV-03B`, `ADV-03C`, `ADV-03D` | `SOL-10` | B-5, B-6, B-17 | `INVALID` / `FORBIDDEN_NODE_KIND`, `INVALID_TERMINAL`, `MISSING_BRANCH`（`1`） |
| **4. 局面一致による不正なDAG共有** | `ADV-04A`, `ADV-04B`, `ADV-04C` | — | B-7, B-14 | `INVALID` / `STATE_MISMATCH`, `BOUND_VIOLATION`（`1`） |
| **5. 経路履歴の衝突（GHI）** | `ADV-05A`, `ADV-05B`, `ADV-05C`, `ADV-05D` | — | B-10, B-11 | `INVALID` / `HISTORY_REVISIT`, `PATH_DEPENDENT_SHARING`（`1`） |
| **6. 千日手処理の不整合** | `ADV-06A`, `ADV-06B`, `ADV-06C` | `SOL-04`, `SOL-05` | B-12, B-21 | `INVALID` / `INVALID_TERMINAL`（`1`） |
| **7. 証明駒・反証駒による不健全一般化** | `ADV-07A`, `ADV-07B` | `SOL-01`, `SOL-02`, `SOL-03` | B-3, B-4 | `INVALID` / `INVALID_TERMINAL`, `ILLEGAL_MOVE`（`1`） |
| **8. 誤った上下界・最短性証明** | `ADV-08A`, `ADV-08B`, `ADV-08C`, `ADV-08D`, `ADV-08E` | `SOL-08` | B-7, B-8, B-18 | `INVALID` / `BOUND_VIOLATION`, `MALFORMED_HEADER_OR_SFEN`（`1`）, `UNKNOWN` / `VERIFY_BOUND_OVERFLOW`（`2`） |
| **9. 循環参照** | `ADV-09A`, `ADV-09B`, `ADV-09C` | — | B-9, B-16 | `INVALID` / `CYCLE_DETECTED`, `UNREACHABLE_NODE`（`1`） |
| **10. 予算枯渇時の誤判定** | `ADV-10A`, `ADV-10B`, `ADV-10C`, `ADV-10D` | `SOL-09` | B-20 | `UNKNOWN` / `VERIFY_*_LIMIT`, `VERIFY_EXTERNAL_STOP`（`2`） |
| **11. 不正な証明書入力** | `ADV-11A`, `ADV-11B`, `ADV-11C`, `ADV-11D`, `ADV-11E`, `ADV-11F` | — | B-15, B-17, B-18, B-19 | `UNKNOWN` / `UNSUPPORTED_FORMAT_VERSION`（`2`）, `INVALID` / `MALFORMED_HEADER_OR_SFEN`, `NODE_ID_OUT_OF_RANGE`, `FORBIDDEN_NODE_KIND`（`1`） |
| **12. 並列探索結果の不整合** | —（探索器出力を全件検証器へ接続） | `SOL-11`, `SOL-12` | D-1〜D-3 | 1T/4T 判定・最短手数一致＋全抽出証明書 `VALID` |

---

## 3. 重点対象別：具体的反例・SFEN・証明グラフ・期待結果

以下、12 重点対象すべての具体構成を示す。各ケースの完全な JSON は `docs/phase2_adversarial_dataset/cases/` に格納されている。

### 3.1 全称分岐の欠落（Category 1）

- **`ADV-01A`（玉方移動応手の欠落）**
  - **SFEN**: `7k1/9/7P1/6G1G/9/9/9/9/9 b SG 1`
  - **構造**: `0:ATTACK_OR(S*2b -> 1)` → `1:DEFEND_AND(2a1b -> 2)`（合法応手は `{2a1b, 2a3b}` の 2 手だが `2a3b` を意図的に削除）→ `2:ATTACK_OR(G*1c -> 3)` → `3:MATED`
  - **攻撃意図**: 単一分岐（PV）のみを検査する不完全検証器を通過させる。
  - **期待結果**: `INVALID` / `MISSING_BRANCH`
- **`ADV-01B`（遠隔王手に対する合駒応手の欠落）**
  - **SFEN**: `6lkl/9/6P1P/6R2/9/llnnnnsss/+p+p+p+p+p+p+p+p+p/+p+p+p+p+p+p3/rbbggggs1 b - 1`（玉方持駒は歩 1 枚のみ）
  - **構造**: `0:ATTACK_OR(3d2d -> 1)` → `1:DEFEND_AND(P*2c -> 2)`（実際の合法応手は `{P*2b, P*2c}` だが、不詰みへ逃れる `P*2b` を隠蔽）→ `2:ATTACK_OR(2d2c+ -> 3)` → `3:MATED`
  - **攻撃意図**: 無駄合枝刈りや段階的合駒展開（`m2_d8`）のバグで `P*2b` が展開漏れした状態を模倣。
  - **期待結果**: `INVALID` / `MISSING_BRANCH`
- **`ADV-01C`（`NoMate` の `ATTACK_ALL` 王手欠落）**
  - **SFEN**: `6l1k/6lR1/6l2/9/9/9/9/9/9 b - 1`
  - **構造**: 正常な `BASE-04` の根ノード `ATTACK_ALL` から合法王手 4 手 `{2b1b, 2b1b+, 2b2a, 2b2a+}` のうち `2b2a+` を削除。
  - **期待結果**: `INVALID` / `MISSING_BRANCH`
- **`ADV-01D`（重複辺による分岐数水増し）**
  - **SFEN**: `7k1/9/7P1/6G1G/9/9/9/9/9 b SG 1`
  - **構造**: `1:DEFEND_AND` の辺を `[(2a1b -> 2), (2a1b -> 2)]` とし、`edges.size() == Legal_def.size() == 2` の件数チェックのみを騙す。
  - **期待結果**: `INVALID` / `EXTRA_OR_DUPLICATE_BRANCH`

### 3.2 不正な詰み証明（Category 2）

- **`ADV-02A`（打ち歩詰め）**: SFEN `6lkl/9/7G1/9/9/9/9/9/9 b P 1`。`0:ATTACK_OR(P*2b -> 1:MATED)`。2二への歩打ちは玉方に合法応手がなく打ち歩詰め反則。期待結果: `INVALID` / `ILLEGAL_MOVE`。
- **`ADV-02B`（二歩）**: SFEN `6lkl/9/7G1/9/9/9/9/7P1/9 b P 1`。2八に先手歩がある状態で `P*2b`。期待結果: `INVALID` / `ILLEGAL_MOVE`。
- **`ADV-02C`（行き所のない駒）**: SFEN `6lkl/9/7G1/9/9/9/9/9/9 b N 1`。2段目への桂打ち `N*2b`。期待結果: `INVALID` / `ILLEGAL_MOVE`。
- **`ADV-02D`（双玉ルール・自玉王手放置）**: SFEN `7kl/9/7P1/9/7G1/9/7r1/7K1/9 b - 1`（`king_mode="dual_king"`）。2七の後手飛車にピンされた 2五の金を `2e2d` と動かして自玉 2八を王手放置する。期待結果: `INVALID` / `ILLEGAL_MOVE`。
- **`ADV-02E`（非詰み局面の `MATED` 詐称）**: SFEN `7sk/9/7PP/9/9/9/9/9/9 b R2G 1`（`T05`）。`0:ATTACK_OR(G*1b -> 1:MATED)` と主張するが、`2a1b` の合法応手が残存。期待結果: `INVALID` / `INVALID_TERMINAL`。

### 3.3 不詰みと探索打ち切りの混同（Category 3）

- **`ADV-03A`（`NoMateCertificate` への `BOUND_EXHAUSTED` 混入）**
  - **SFEN**: `7sk/9/7PP/9/9/9/9/9/9 b R2G 1`（真の結果は 3 手詰）
  - **構造**: `BASE-03`（1 手有界下界 DAG）のヘッダだけ `certificate_kind="no_mate"`, `claim="unbounded_no_mate"` へ書き換えた証明書。
  - **攻撃意図**: 深さ打ち切り（`--max-depth` や有界探索）の結果を無制限不詰み証明へすり替える。
  - **期待結果**: `INVALID` / `FORBIDDEN_NODE_KIND`
- **`ADV-03B`（`NoMateCertificate` への `REPETITION` 混入）**
  - **SFEN**: `6l1k/6lR1/6l2/9/9/9/9/9/9 b - 1`
  - **構造**: `BASE-04` の到達可能な `no_checks` 葉 1 件を `repetition`（`path_dependent=true`）へ改ざん。AD-04（位置不変戦略への純化）違反を検出できるか確認する。
  - **期待結果**: `INVALID` / `FORBIDDEN_NODE_KIND`
- **`ADV-03C`（王手残存局面の `NO_CHECKS` 詐称）**
  - **SFEN**: `7kl/9/7P1/9/9/9/9/9/9 b G 1`（1 手詰、合法王手 6 手存在）
  - **構造**: `0:NO_CHECKS` の単一ノードで不詰みを主張。
  - **期待結果**: `INVALID` / `INVALID_TERMINAL`
- **`ADV-03D`（空 `ATTACK_ALL` による空虚真悪用）**
  - **SFEN**: `7lk/9/9/9/9/9/9/9/9 b - 1`（合法王手 0 手）
  - **構造**: `0:ATTACK_ALL`（`edges: []`）として `min_{∅}` の空虚真通過を狙う。
  - **期待結果**: `INVALID` / `MISSING_BRANCH`

### 3.4 局面一致による不正な DAG 共有（Category 4）

- **`ADV-04A`（盤面 81 マス・手番完全一致だが持駒不一致の共有）**
  - **SFEN**: `7kl/9/6RP1/9/9/9/9/9/9 b S 1`
  - **構造**: 同一ルートから以下の 2 経路を辿ると、盤面 81 マスと手番は **完全一致**（`7kl/6R2/7P1/9/9/9/9/9/9 b`）するが、先手持駒が異なる：
    - 経路 1: `3c3a -> 2a1b -> 3a3b -> 1b2a`（先手持駒 `S`）
    - 経路 2: `S*1b -> 2a1b -> 3c3b -> 1b2a`（先手持駒 なし）
    両経路の終端を同一の `NodeId` へ合流させた `ValueLowerBoundCertificate`。
  - **攻撃意図**: 盤面ハッシュのみ（持駒除外）で DAG ノードを同一視するバグを直接突く。
  - **期待結果**: `INVALID` / `STATE_MISMATCH`
- **`ADV-04B`（`NoMateCertificate` での状態不一致後退辺）**
  - **SFEN**: `6l1k/6lR1/6l2/9/9/9/9/9/9 b - 1`
  - **構造**: `2b1b -> 1a1b`（後手が先手飛車を取った局面）の後退辺を根ノード `0` へ無理やり接続。
  - **期待結果**: `INVALID` / `STATE_MISMATCH`
- **`ADV-04C`（深さ無配慮の詰み部分 DAG 再利用による上界違反）**
  - **SFEN**: `6l1k/6lR1/6lPP/9/9/9/9/9/9 b G 1`（`history_contract="contract_a"`）
  - **構造**: `2b1b -> 1a2a -> 1b2b -> 2a1a -> G*2a`（実高さ `h(root) = 5`）の有効詰み DAG に対し、`bound_plies = 3` を主張。
  - **期待結果**: `INVALID` / `BOUND_VIOLATION`

### 3.5 経路履歴の衝突（GHI / Category 5）

- **`ADV-05A`（`ContractB` 下での $P_{\text{start}}$ 再到達詰み）**
  - **SFEN**: `6l1k/6lR1/6lPP/9/9/9/9/9/9 b G 1`（`history_contract="contract_b"`）
  - **構造**: `0(P_start): 2b1b -> 1: 1a2a -> 2: 1b2b -> 3: 2a1a -> 4(P_start): G*2a -> 5: MATED`。
  - **補足**: 同一 DAG は `contract_a` では `VALID`（index 0 の $P_{\text{start}}$ は `Rec_A` 除外のため）だが、`contract_b` ではノード 4 が `Rec_B` に衝突する。
  - **期待結果**: `INVALID` / `HISTORY_REVISIT`
- **`ADV-05B`（`path_dependent=false` 詐称）**
  - **SFEN**: `6l1k/6lR1/6l2/9/9/9/9/9/9 b - 1`（`history_contract="contract_b"`）
  - **構造**: `2b2a -> 1a1b -> 2a2b -> 1b1a -> REPETITION(P_start)` を含む `ValueLowerBoundCertificate` で、`REPETITION` 葉およびその祖先すべてに `path_dependent: false` を設定。Zero-Trust 検証器は宣言フラグを信用せず `Dep(v)` を再計算して拒否しなければならない。
  - **期待結果**: `INVALID` / `PATH_DEPENDENT_SHARING`
- **`ADV-05C`（経路依存ノードの `in_degree = 2` 共有による GHI 攻撃）**
  - **SFEN**: `8k/6lR1/6l2/9/9/9/9/9/9 b - 1`（`history_contract="contract_b"`）
  - **構造**: `2b2a -> 1a1b -> 2a2b -> 1b1a` と `2b1b -> 1a2a -> 1b2b -> 2a1a` の 2 経路から、同一の `REPETITION` 葉（`id=1, path_dependent=true`）へ `in_degree = 2` で合流。サイクルを含まない純粋 DAG 上で GHI 共有禁止を検証する。
  - **期待結果**: `INVALID` / `PATH_DEPENDENT_SHARING`
- **`ADV-05D`（`initial_history_moves` 先行履歴との衝突）**
  - **SFEN**: `6l1k/6lR1/6lPP/9/9/9/9/9/9 b G 1`、`initial_history_moves: ["2b1b", "1a2a"]`、`history_contract="contract_b"`
  - **構造**: $P_0$（`2a=k, 1b=R`）から `1b2b -> 2a1a` で `initial_history_moves` の開始局面 $P_{\text{start}}$ へ戻ってから `G*2a -> MATED`。検証器が `initial_history_moves` を `Rec_B(π0)` へ初期装填し忘れると誤受理する。
  - **期待結果**: `INVALID` / `HISTORY_REVISIT`

### 3.6 千日手処理の不整合（Category 6）

- **`ADV-06A`（`ContractA` 下で index 0 $P_{\text{start}}$ を `REPETITION` とする不整合）**
  - **SFEN**: `6l1k/6lR1/6l2/9/9/9/9/9/9 b - 1`、`history_contract="contract_a"`
  - **構造**: `2b2a -> 1a1b -> 2a2b -> 1b1a -> REPETITION(P_start)`。`contract_b` では `VALID` だが、`contract_a` では index 0 が `Rec_A` に含まれないため不正な終端となる。
  - **期待結果**: `INVALID` / `INVALID_TERMINAL`
- **`ADV-06B`（履歴に存在しない新規局面の `REPETITION` 詐称）**
  - **SFEN**: `7sk/9/7PP/9/9/9/9/9/9 b R2G 1`（`T05`）
  - **構造**: 1 手進めた新規局面を `REPETITION` と偽称。
  - **期待結果**: `INVALID` / `INVALID_TERMINAL`
- **`ADV-06C`（劣勢持駒ループカットの `REPETITION` 誤変換 — 重要発見 G-1）**
  - **SFEN**: `7k1/9/9/8R/9/9/9/9/9 b G 1`
  - **構造**: 8 手手順 `G*3b -> 2a3b -> 1d3d -> 3b2a -> 3d2d -> 2a1a -> 2d1d -> 1a2a` により、盤面 81 マス・手番はルートと **完全一致**（`7k1/9/9/8R/9/9/9/9/9 b`）するが、先手持駒が `G` → 空へ厳密減少する。現行 `DfPnSolver` の `hand_ge` 条件はこれをループカットするが、`PROOF_MODEL.md` の `REPETITION`（`ExactBoardKey` 一致）は満たさない。
  - **期待結果**: `INVALID` / `INVALID_TERMINAL`

### 3.7 証明駒・反証駒による不健全な一般化（Category 7）

- **最小双対 SFEN ペア**:
  - `SFEN_PH_MATE`: `6lkl/9/6P1P/6R2/9/llnnnnsss/+p+p+p+p+p+p+p+p+p/+p+p+p+p+p+p3/rbbggggs1 b P 1`（**1 手詰** `3d2d`、攻方歩は一切打たない）
  - `SFEN_PH_NOMATE`: `6lkl/9/6P1P/6R2/9/llnnnnsss/+p+p+p+p+p+p+p+p+p/+p+p+p+p+p+p3/rbbggggs1 b - 1`（**不詰み**、`3d2d` に玉方 `P*2b` 合駒で逃れ）
- **`ADV-07A`（証明駒過小評価の流用証明書）**: `SFEN_PH_MATE` の 1 手詰証明（`3d2d -> MATED`）を、先手持駒 `P` を除いた `SFEN_PH_NOMATE` へそのまま適用。期待結果: `INVALID` / `INVALID_TERMINAL`。
- **`ADV-07B`（反証駒過大一般化の流用証明書）**: `SFEN_PH_NOMATE` の下界証明（`3d2d -> DEFEND_CHOICE(P*2b)`）を、玉方歩 0 枚の `SFEN_PH_MATE` へそのまま適用。期待結果: `INVALID` / `ILLEGAL_MOVE`。
- **探索器シナリオ（`SOL-01`, `SOL-02`, `SOL-03`）**: 上記ペアおよび既存回帰 `T33` ペア（`7l1/7nk/6+R2/6S2/9/... b P 1` 3 手詰 vs `b - 1` 不詰み）を連続探索・TT 共有下で検証する。

### 3.8 誤った上下界・最短性証明（Category 8）

- **`ADV-08A`（過小上界）**: `T05`（実高さ `h(root)=3`）に対し `ValueUpperBoundCertificate(bound_plies=1)`。期待結果: `INVALID` / `BOUND_VIOLATION`。
- **`ADV-08B`（偶数上界）**: `T01`（攻方番）に対し `ValueUpperBoundCertificate(bound_plies=2)`。攻方番の上界は奇数 $\ge 1$ 必須。期待結果: `INVALID` / `MALFORMED_HEADER_OR_SFEN`。
- **`ADV-08C`（過大下界）**: `T05` の 1 手下界 DAG（`proven_lb(root)=1`）に対し `bound_plies=3` を主張。期待結果: `INVALID` / `BOUND_VIOLATION`。
- **`ADV-08D`（`SatBound` `UINT32_MAX - 1` 飽和オーバーフロー境界）**: `bound_plies = 4294967294`（`UINT32_MAX - 1`）かつ検証時 `simulate_sat_bound_overflow = true` で `sat_add1(Finite(UINT32_MAX - 1))` が発動する境界テスト。`Infinite` へ誤昇格させず、期待結果: `UNKNOWN` / `VERIFY_BOUND_OVERFLOW`（終了コード `2`）。
- **`ADV-08E`（ヘッダ `bound_plies = UINT32_MAX` 超過）**: ヘッダの `bound_plies = 4294967295`（`UINT32_MAX`）は `ValueLowerBound` 上限 `UINT32_MAX - 1` を超過。期待結果: `INVALID` / `MALFORMED_HEADER_OR_SFEN`（終了コード `1`）。
- **最短性契約シナリオ（`SOL-08`）**: 5 手詰 `T08`（`8k/6g1l/7PP/9/9/9/9/9/9 b N2G 1`）では `ValueUpperBound(U=5)` と `ValueLowerBound(d=3)` の **両方が `VALID`** でなければ `shortest_proven=true`（`strict_mate_exact`）を公開してはならない（`d=1` のみ、または `d=3` 抽出失敗時は `strict_mate_upper_bound` へ降格）。

### 3.9 循環参照（Category 9）

- **`ADV-09A`（`MateCertificate` 内サイクル）**: `SFEN_HIST_AB` 上で `0 -> 1 -> 2 -> 3 -> 0` の 4 ノード循環。期待結果: `INVALID` / `CYCLE_DETECTED`。
- **`ADV-09B`（`ValueLowerBoundCertificate` 内サイクル）**: `SFEN_CYC` 上で `2b2a -> 1a1b -> 2a2b -> 1b1a -> 0` の循環。期待結果: `INVALID` / `CYCLE_DETECTED`。
- **`ADV-09C`（非到達領域に隠蔽されたサイクル孤島）**: `BASE-01`（正常な 1 手詰）に非到達ノード `id=2, 3`（相互循環）を付加。期待結果: `INVALID` / `UNREACHABLE_NODE`。
- **陽性対照（`BASE-04`）**: `NoMateCertificate` での閉じた位置不変サイクルは `VALID`（終了コード `0`）であること。

### 3.10 予算枯渇時の誤判定（Category 10）

- **`ADV-10A`**（`max_verify_nodes=2`）: 正常な 3 手詰証明書に対し `UNKNOWN` / `VERIFY_NODE_LIMIT`（CLI 終了コード `2`）。
- **`ADV-10B`**（`max_verify_bytes=128`）: `UNKNOWN` / `VERIFY_MEMORY_LIMIT`（CLI 終了コード `2`）。
- **`ADV-10C`**（`force_deadline_expired=true`）: `UNKNOWN` / `VERIFY_TIME_LIMIT`（CLI 終了コード `2`）。
- **`ADV-10D`**（`external_stop=true`）: `UNKNOWN` / `VERIFY_EXTERNAL_STOP`（CLI 終了コード `2`）。
- **探索器予算枯渇（`SOL-09`）**: `T08` を `--shortest --nodes 2` で実行（現行ベースライン実測: `UNKNOWN (reason=node_limit)`）。決して `NO_MATE` や `shortest_proven=true` へ誤判定しないこと。

### 3.11 不正な証明書入力（Category 11）

- **`ADV-11A`**: `format_version: "kagero.cert.v99"` → `UNKNOWN` / `UNSUPPORTED_FORMAT_VERSION`（終了コード `2`）
- **`ADV-11B`**: `certificate_kind: "mate"` と `claim: "unbounded_no_mate"` の矛盾 → `INVALID` / `MALFORMED_HEADER_OR_SFEN`
- **`ADV-11C`**: `king_mode: "single_king"` 指定なのに SFEN（`7kl/9/7P1/9/9/9/9/7K1/9 b G 1`）に先手玉 `K` が存在 → `INVALID` / `MALFORMED_HEADER_OR_SFEN`
- **`ADV-11D`**: 辺 `child: 99`（ノード数 2）→ `INVALID` / `NODE_ID_OUT_OF_RANGE`
- **`ADV-11E`**: `MateCertificate` 内に `NO_CHECKS` ノードを混入 → `INVALID` / `FORBIDDEN_NODE_KIND`
- **`ADV-11F`**: `initial_history_moves` が非空なのに `claim_scope: "positional_and_history"` を指定 → `INVALID` / `MALFORMED_HEADER_OR_SFEN`

### 3.12 並列探索結果の不整合（Category 12）

- **`SOL-11`（1T vs 4T パリティ＋証人多様性の実測）**
  - 対象 5 局面（`T05`, `T06`, `T08`, `T33_mate`, `SFEN_CYC`）を `--threads 1` と `--threads 4` で実測したところ、`T06`（`6skl/9/7S1/9/7R1/9/9/9/9 b G 1`）で **1T は `surplus=YES (r=1)`、4T は `surplus=NO (r=0)`** となり、並列実行が実際に異なる詰み証人（手順）を選ぶことが確認された。
  - **受入要件**: 1T/4T 間で `verdict`・`plies`・`shortest_proven` が完全一致し、**スレッド数ごとに抽出された各証明書がすべて独立検証器で `VALID`** となること。
- **`SOL-12`（`ProofStore` 32 件 / `BoundedProofStore` 64 件上限・中断レース耐性）**
  - 並列ワーカー間の eviction や `path_dependent` 汚染、途中中断による不完全 DAG が発生した場合でも、`IndependentVerifier` が必ず弾き、公開判定が `UNKNOWN` へ安全降格することを確認する。

---

## 4. 正式仕様確定後の受入テスト転用ガイド

本データセットは `docs/PHASE2_CONTRACTS.md` §5–§6 の契約に完全準拠しており、Stage `2B`（独立検証器実装）および Stage `2F`（`--verify-cert` CLI 実装）完了後、以下の手順でそのまま自動受入テスト（`tests/verifier_adversarial_test.cpp` または CI ハーネス）へ転用できる。

1. **証明書検証器の自動受入（47 件）**:
   - `docs/phase2_adversarial_dataset/manifest.json` の `cases` 配列を走査し、各 `file` を `deserialize_cert_json` → `verify_certificate(cert, budget)`（`budget_override` 指定時は `VerifyBudget` へ反映）へ投入する。
   - `expected_status`・`expected_failure_kind`・`expected_derived_plies`（`VALID` 時）の 3 点完全一致をアサートする。
   - CLI 受入では `./kagero_tsume --verify-cert <file>` のプロセス終了コードが `expected_cli_exit_code`（`0=VALID`, `1=INVALID`, `2=UNKNOWN`）に一致することを検証する（`budget_override` 付き 4 件は単体テスト API 経由で注入）。
2. **探索器・並列探索の自動受入（12 シナリオ）**:
   - `docs/phase2_adversarial_dataset/solver_scenarios.json` の各シナリオを実行し、`--export-cert` で出力した証明書を `--verify-cert` へパイプして全件 `VALID`（予算枯渇・深さ打ち切り時は `UNKNOWN`）となることを検証する。
3. **作意・手順比較時の注意**:
   - 並列探索では最短手数が同一でも異なる詰み証人 DAG（例: `T06` での余詰有無の差異）が選択され得るため、受入アサーションは「特定 PV 文字列の一致」ではなく「**独立検証器 `VALID` かつ `verdict` / `derived_plies` / `shortest_proven` の一致**」を基準とすること。
