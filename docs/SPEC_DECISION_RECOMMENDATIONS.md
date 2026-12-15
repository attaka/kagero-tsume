# SPEC_DECISION_RECOMMENDATIONS — 未解決仕様（OPEN-01〜06）裁定支援報告書

- **作成担当**: GMN-04（独立反例探索・敵対的テスト設計）
- **提出先**: 主任エージェント（GMN-00）
- **監査フェーズ**: Phase 2-ADV-v3（TASK-01）
- **権限境界**: 本書は裁定材料の整理と推奨案の提示に留め、**正式仕様の最終裁定および凍結は GMN-00 に委ねる**。
- **突合参照元**:
  - **GMN-01**: `REPETITION_EQUIVALENCE_THEOREM.md`, `TT_REUSE_CONTRACT_MATRIX.md`, `PHASE2_THEORY_REPORT.md`
  - **GMN-02**: `/Users/ataka/kagero-tsume-oracle/oracle/tsume_oracle`（`225e241`、`H-01`〜`H-05` 実測）
  - **GMN-03**: `docs/interop/CORE_PROFILE.md`, `CERTIFICATE_COMPATIBILITY_MATRIX.md`, `DIFFERENTIAL_TEST_REPORT.md`（RT `c3ead9d` 実測）
  - **GMN-00**: `docs/PHASE2_INTEGRATED_REVIEW.md`, `PHASE2_BLOCKERS.md`, `PHASE2_DECISIONS.md`（`5c2f0ce`）

---

## 1. 裁定に先立つ 2 つの厳密な区別

### 1.1 `ContractA` / `ContractB` の「ルート同値性」と「途中節点・経路単位の非同値性」

GMN-01 の `REPETITION_EQUIVALENCE_THEOREM.md`（`THM-REP-01`, `THM-REP-02`, `LEM-REP-01`）および GMN-02 の `H-01`〜`H-03` 実測により、以下の 2 層を混同してはならないことが確定している。

| 層 | 成立・不成立 | 数学的・実測的根拠 | 設計上の帰結 |
|---|---|---|---|
| **空初期履歴のルートゲーム価値**（勝敗・最短手数 $L^*$） | **完全同値** (`[PROVEN]`) | `THM-REP-02`: アトラクタ階数 $\alpha(p)$ が厳密単調減少するため（`LEM-REP-01`）、空初期履歴 $\pi_0 = [p_0]$ のルートでは $\mathcal{G}_{\mathrm{pos}}$, `ContractB`, `ContractA`, $\mathcal{G}_{\mathrm{hist}}^{(4)}$ の勝敗および最短手数が完全一致する。 | 空初期履歴ルートに限れば、`ContractB` で証明した勝敗・最短手数は `PerpetualCheck(4)` と一致する（`ASM-REP-01`〜`04` 下）。 |
| **経路単位の終端判定・途中節点・非空初期履歴** | **厳密に非同値** (`[DISPROVEN]`) | `THM-REP-01`: 生存経路集合は $\Pi(\text{B}) \subsetneq \Pi(\text{A}) \subsetneq \Pi(r \ge 3) \subsetneq \Pi(\text{pos})$。<br>`H-02`（1 周期・2 回目出現）で `cb_r2=UNBOUNDED_NO_MATE(1)` vs `ca_r2=BOUNDED_NO_MATE(5)`。<br>`H-03`（3 周期・4 回目出現）で `cb_r4=UNBOUNDED_NO_MATE(1)` vs `ca_r4=BOUNDED_NO_MATE(5)`。 | **証明書検証器は経路単位で動作するため、`ContractA` と `ContractB` は明確に別仕様である**。`ContractA` は RT `proof_history.rs` 互換用の外部規約（`[SOLVER-ASSUMPTION]`）として隔離すべき。 |

### 1.2 劣勢持駒ループカット（`hand_ge`）の健全性条件

GMN-01 の `TT_REUSE_CONTRACT_MATRIX.md`（表 2.1〜2.3）および `COR-02`, `THM-05`, `THM-06`, `THM-07` に基づき、劣勢持駒カットが健全となる条件と証明書化不可の境界を厳密に分離する。

- **探索内部でルート健全となる条件（`COR-02`）**: (1) 無駄合排除なし基本モデル $\mathcal{M}_0$、(2) 駒総数 40 枚保存則 `PRE-03a`（単玉 `remaining`）、(3) **空初期履歴**、(4) 攻方手番での攻方劣後（$H_A' \subsetneq H_A$）・玉方手番での逆方向（$H_D' \supsetneq H_D$）を厳密に守る、(5) 外部祖先依存（`path_dep == true`）の結果を局面キーのみの TT に格納しない（`N4`, `L4`）。
- **証明書（`kagero.cert.v1`）で禁止される理由（`AD-06`, `BLK-04`, `ADV-06C/06D`, `H-05`）**: 劣勢持駒ループの終端は祖先と `ExactBoardKey` が一致しないため、`REPETITION` 葉または位置不変後退辺として出力することは**定義違反**である。証明書出力時は (1) 独立健全規則の明示導入、(2) 厳密一致のみでの再構築、(3) **`UNKNOWN` 降格**のいずれかに限定する。

---

## 2. `OPEN-01`〜`OPEN-06` 選択肢比較および推奨案

### `OPEN-01`（`GAP-02` / `BLK-02` / `ADV-05F` [open]）: `ContractA`（index 0 除外）の扱い

| 選択肢 | 健全性 | 完全性 | 実装コスト | 互換性（GMN-02 / RT） |
|---|---|---|---|---|
| **案 A（推奨）: `kagero.cert.v1` / `core.v1` は `ContractB` を既定・正規とし、`ContractA` は `core.v1` 対象外（`UNKNOWN: UNSUPPORTED_PROFILE`）または明示的オプトイン互換モードへ隔離** | 高（`THM-REP-02`・`BLK-02` と完全整合） | 高（空初期履歴ルートでは `THM-REP-02` で `ContractA`/`r=4` と同値） | 低（検証器の分岐削減） | RT 側 `proof_history.rs` も `ContractB` をサポート済み（`DIFFERENTIAL_TEST_REPORT.md` で `histB=true` 実測確認）。`ADV-05F` は `ContractB` 基準なら `INVALID`、オプトイン隔離なら `UNKNOWN (UNSUPPORTED_PROFILE)`。 |
| **案 B: `ContractA` と `ContractB` を同格サポート維持** | 中（`ContractA` を `r=4` と誤解する余地が残る） | 高 | 中（`is_index0` 特別分岐を全パスに維持） | RT 互換性は高いが、`H-03` で `ca_r4` が本将棋 4 回千日手と乖離する罠を抱え続ける。 |

- **GMN-04 推奨**: **案 A**（GMN-00 `CERTIFICATE_COMPATIBILITY_MATRIX.md` §3 の `contract_a -> UNKNOWN (UNSUPPORTED_PROFILE)` 方針と整合）。

---

### `OPEN-02`（`GAP-01` / `BLK-01`）: 非空 `initial_history_moves` 下での `strict_mate_exact`（最短性確定）

| 選択肢 | 健全性 | 完全性 | 実装コスト | 互換性 |
|---|---|---|---|---|
| **案 A（推奨）: 非空 `initial_history_moves` での `strict_mate_exact` および位置的 `no_mate` 昇格を仕様上明示禁止（`conditional_on_initial_history` のみ許可）** | **完全**（`THM-01`, `THM-11`, `THM-12` 遵守） | 非空履歴時は条件付き上界・下界のみ（理論上最適） | 極低（`initial_history_moves.empty()` 検査 1 行） | GMN-00 `BLK-01`・GMN-03 `CORE_PROFILE.md` と完全一致。 |
| **案 B: 非空履歴でも `UB(n) + LB(n-2)` なら `strict_mate_exact` を許可** | **破綻**（`THM-01` により位置的最短手数 $L_{\mathrm{pos}}^*$ と乖離する） | — | — | 不可（健全性違反）。 |

- **GMN-04 推奨**: **案 A**。

---

### `OPEN-03`（`GAP-03` / `BLK-03`）: 双玉モード（`dual_king`）の玉方持駒定義（`remaining` vs `explicit`）

| 選択肢 | 健全性 | 完全性 | 実装コスト | 互換性（GMN-02 / RT） |
|---|---|---|---|---|
| **案 A（推奨）: `core.v1` は `single_king` + `remaining` に限定し、Kagero 内部 `dual_king` は `PRE-03a`（40 枚保存則＋優越無効）として `kagero.cert.v1` 内部拡張に分離** | 高（`BLK-03` で駒数超過 SFEN を `ADV-11J` で拒否、優越誤適用を防止） | 単玉・双玉ともに Phase 1 互換を維持 | 低（現行 Phase 1 と整合） | RT `Board::from_sfen` は `explicit` であり（`PH_NOMATE`, `TV-08` で実測確認）、`core.v1` 分離（`AD-07`）により Kagero 単独凍結を阻害しない。 |
| **案 B: `kagero.cert.v1` で `defender_hand_mode: remaining | explicit` の双方を Phase 2 から実装** | 高（ただし `PRE-03b` 時は `M3`/`N2`/`L2` で双方向持駒不等式が必須） | 最高 | 高（SFEN パーサ・検証器・証明駒ロジック全分岐） | 将来の `extended.dual_king.v1` 向けだが Phase 2 単独凍結のスコープ過大。 |

- **GMN-04 推奨**: **案 A**（GMN-00 `AD-07`, `BLK-03` と完全整合）。

---

### `OPEN-04`（`GAP-05` / `BLK-05` / `ADV-05B, 05C, 05G, 06F` [provisional]）: `ValueLowerBound` 内の `REPETITION` 葉許容

| 選択肢 | 健全性 | 完全性 | 実装コスト | 互換性 |
|---|---|---|---|---|
| **案 A（現行維持）: `DEF-09b`（`REPETITION` 葉許容 + 検証器独立の `Dep(v)` 計算 + `in_degree <= 1` 十分条件）** | 高（`THM-11` で健全性証明済み、`ADV-05B/05C/05G` で偽装拒否） | 高（千日手枝を含む深さ下界をコンパクトに表現可能） | 中（`Dep(v)` 伝播と `in_degree` 検査） | RT `PositionalDefenderStrategy` への変換は理論上不能（`CERTIFICATE_COMPATIBILITY_MATRIX.md` §2 記載の通り `UNKNOWN` 隔離）。 |
| **案 B（単純化）: `DEF-09a`（純有界、`REPETITION` 葉禁止）** | 最高（`THM-04` により完全経路独立） | 中（千日手枝を `BOUND_EXHAUSTED` まで展開する必要があり DAG サイズ増大） | 低（履歴・`path_dependent` 検査不要） | 経路非依存のため外部変換適性は高いが、長手数千日手分岐で証明サイズが増大する。 |

- **GMN-04 推奨**: **案 A（Kagero Phase 2 内部検証 `kagero.cert.v1` として現行案維持）**。ただし `TT_REUSE_CONTRACT_MATRIX.md` §4 の通り、「`path_dependent` はソルバ宣言フラグであり、検証器は `Dep(v)` を独立計算する」「`in_degree <= 1` は必要条件ではなく健全な十分条件である」ことを仕様書に明記すべき。

---

### `OPEN-05`（`GAP-07` / `ADV-08B` [provisional]）: ルート手番（攻方番）および `bound_plies` 奇数限定

| 選択肢 | 健全性 | 完全性 | 実装コスト | 互換性 |
|---|---|---|---|---|
| **案 A（推奨）: `kagero.cert.v1` ではルートを攻方手番限定、`value_upper_bound` の `bound_plies` を奇数限定（`value_lower_bound` は非負整数、実質奇数を推奨）として明示固定** | 高（`PRE-04a`, `ADV-08B` と整合） | 詰将棋の全標準問題を網羅 | 極低 | GMN-02 オラクル・GMN-03 `CORE_PROFILE.md`・RT すべて攻方手番ルート前提で一致。 |
| **案 B: 玉方手番ルート（偶数手数）を `v1` から許容** | 中（初期王手状態・応手義務の境界ケースが急増） | 高（部分木単体検証に便利） | 中〜高 | `CORE_PROFILE.md` §1 と非整合（`v2` 拡張向き）。 |

- **GMN-04 推奨**: **案 A**（`ADV-08B` を `confirmed` へ昇格可能）。

---

### `OPEN-06`（`G-4` / `AD-08` / `BLK-05` / `ADV-08D, 11H, 11I`）: `SatBound` 飽和算術と `bound_plies` 整数境界

| 選択肢 | 健全性 | 完全性 | 実装コスト | 互換性 |
|---|---|---|---|---|
| **案 A（推奨）: GMN-00 `AD-08` の `SatBound`（`Infinite | Finite(0..UINT32_MAX-1)`）を採用し、`bound_plies < 0`・`bound_plies > UINT32_MAX` を `MALFORMED_HEADER_OR_SFEN`、`bound_plies == UINT32_MAX` に対し有限 `proven_lb` を `BOUND_VIOLATION` とする** | **完全**（`UINT32_MAX + 1` ラップアラウンドおよび `Finite(UINT32_MAX)` と `Infinite` の混同を完全排除） | 完全 | 低（タグ付き構造体 1 つ） | `ADV-08D`, `ADV-11H`, `ADV-11I` の全 3 件と完全一致。 |
| **案 B: 生 `uint32_t` で `UINT32_MAX` を無限大センチネルとして兼用** | 低（`bound_plies = UINT32_MAX` 入力や `+1` 加算で誤飽和・ラップアラウンドの温床） | — | 低 | 推奨不可。 |

- **GMN-04 推奨**: **案 A**（`AD-08` に完全準拠）。

---

## 3. 裁定完了後のテスト成熟度移行見通し

GMN-00 により `OPEN-01`〜`OPEN-06` が上記推奨案（案 A）で正式裁定された場合、現在隔離している `provisional`（8 件）および `open`（1 件）は以下のように確定（`confirmed`）へ移行できる：
- `OPEN-01` 確定後: `ADV-04C`, `ADV-05E`, `ADV-05F`, `ADV-06A` の期待値を `ContractB` 専用またはオプトイン契約に合わせて確定。
- `OPEN-04` 確定後: `ADV-05B`, `ADV-05C`, `ADV-05G`, `ADV-06F` を `confirmed` へ昇格。
- `OPEN-05` 確定後: `ADV-08B` を `confirmed` へ昇格。
