# PHASE2_IMPLEMENTATION_ACCEPTANCE_PLAN — Kagero Phase 2 実装独立受入監査計画

- **担当**: GMN-04（独立実装受入監査）
- **提出先**: 主任 GMN-00
- **作成日**: 2026-12-15
- **作業ブランチ / worktree**: `/Users/ataka/kagero-tsume-adv` (`feat/phase2-adversarial-v2`)
- **基準仕様・整合対象コミット**:
  - **GMN-00 最終仕様候補**: `b4d88dc8be74c35c0d031b3e0f5e3eceb0409e25`（`docs/phase2-proof-spec`, `SPEC_REVISED_PENDING_FREEZE`, Round 2 全4レビュアー `APPROVE`, 未解決 P0/P1/P2 = `0/0/0`）
  - **GMN-01 数学最終検証**: `169b25a9ebefaafbb44e9b428c623df25b88f617`（Lean 4.36.0 `formal/KageroPhase2.lean`, `sorry=0`, カスタム公理 `0`）
  - **GMN-02 独立オラクル**: `9ad2e9f1bd02b73e4ba969381a3d1c1dd691a69c`（`/Users/ataka/kagero-tsume-oracle`, `tsume.oracle.v1` + `CROSS_ENGINE_ORACLE_SPEC.md`）
  - **GMN-03 相互運用最終整合**: `/Users/ataka/gmn03_interop/`（`tsume.cert.v1`, `TV-01`〜`TV-14`）および `docs/interop/`（`CORE_PROFILE.md`, RT `c3ead9d`）
  - **Kagero `main`（凍結・無変更）**: `f986517`
- **ガバナンス制約**: 本計画は独立受入監査の運用設計であり、**本体 `src/` の実装・変更、自己承認、正式凍結宣言、`main` へのマージ、`git push` は一切行わない**。既存研究（Phase 2-ADV-v1〜v3）を保全し、不要な再研究は実施しない。

---

## 1. 4系統最終成果物との差分監査（`b4d88dc` / `169b25a` / `9ad2e9f` / GMN-03）

Phase 2-ADV-v3 提出時点（`fe41c063ce161d1380956f62c92b223c569cb048`）と、主任・各担当の最終整合成果との差分を突合した結果を以下に示す。**重大な意味論的矛盾（Soundness 衝突）は 0 件**であり、検出された差分はスキーマ厳格化・エラーコード統一・フィクスチャID対応・下界1手オフセット確認の 4 点に局所化されている。

### 1.1 GMN-00 最終仕様候補 `b4d88dc` との差分

| 項目 | `b4d88dc` の最終規定 | GMN-04 v3 との差分 | 監査対応（今回反映済み / 実装時対応） |
|---|---|---|---|
| **未知 `format_version` (`ADV-11A`)** | `BLK-06` により `UNKNOWN` / `UNSUPPORTED_FORMAT_VERSION` / `exit 2` に統一 | v3 では `INVALID` と仮置き | **`manifest.json`・`adversarial_harness.py` を `UNKNOWN / exit 2` へ即時整合済み** |
| **空 `ATTACK_ALL` (`ADV-01E`)** | `CERTIFICATE_FORMAT.md` §3.2 により `edges.size() == 0` を最優先検査し `INVALID / MISSING_BRANCH` | v3 では `INVALID / INVALID_TERMINAL` | **`manifest.json`・`adversarial_harness.py` を `MISSING_BRANCH` へ即時整合済み** |
| **厳格スキーマ & 必須フィールド** | `additionalProperties: false`（未知フィールドは `INVALID / MALFORMED_HEADER_OR_SFEN`）。`ruleset.defender_hand_mode`（`"remaining" \| "explicit"`、`"explicit"` は `UNKNOWN: UNSUPPORTED_PROFILE`）および `claim_scope`（空接頭辞は `"positional_and_history"`、非空接頭辞は `"conditional_on_initial_history"`）を必須化 | v3 の既存 JSON フィクスチャ群は旧ヘッダ（`claim_scope` / `defender_hand_mode` 省略） | **既存研究保全のため 61 JSON 本体は改変せず、Stage 2B 接続アダプタ側で `b4d88dc` 厳格スキーマへ正規化注入（未定義フィールドは注入禁止）** |
| **4段階評価順序** | (1) JSON構文・`format_version` → (2) 未知フィールド・`profile`・`ruleset` → (3) ヘッダ・SFEN・`claim_scope`・`bound_plies` → (4) DAG・遷移・終端・上下界 | v3 参照ハーネスは同趣旨だが一部順序が緩い | Stage 2B 本体検証器受入時に 4段階評価順序の優先順位違反を個別検査 |
| **`bound_plies` と `SatBound`** | `value_upper_bound`: 奇数 `1 <= U <= UINT32_MAX - 2`、`value_lower_bound`: `0 <= d <= UINT32_MAX - 1`。`SatBound`（`Infinite \| Finite(0..UINT32_MAX-1)`）の `sat_add1` 飽和は即時 `UNKNOWN (VERIFY_BOUND_OVERFLOW)` | v3 では `ADV-11H` でヘッダ `>= 2^32` を検査、`SatBound` 飽和は概念記述のみ | Stage 2A/2B で `SatBound` 単体テストおよび `b4d88dc` 側 `ADV-08D` 相当の飽和ケースを必須化 |
| **3層 TCB 構成** | `PHASE2_TCB.md`: Layer 1（`Position` 核）・Layer 2（`IndependentVerifier` 核）・Layer 3（厳格 JSON パーサ / 4段階順序 / `VerifyBudget` / プロファイルゲート） | v3 では 2層相当で整理 | Stage 2B ゲートで Layer 1〜3 それぞれの独立検証を要求 |

### 1.2 `b4d88dc`（47ケース一覧）と GMN-04（61ケース一覧）のフィクスチャ ID 衝突・対応表

Stage 2B/2F での混同を防ぐため、ID が異なる・衝突する項目を以下に明示する。

| `b4d88dc` 仕様書上の ID | GMN-04 61ケース上の ID | 内容 | Stage 2B アダプタでの扱い |
|---|---|---|---|
| `ADV-03D`（空 `ATTACK_ALL`） | `ADV-01E` | `edges: []` の空虚真攻撃（`INVALID / MISSING_BRANCH`） | 同一攻撃の別名としてマッピング |
| `ADV-08D`（`SatBound` 飽和 `UNKNOWN`） / `ADV-08E`（ヘッダ `>= UINT32_MAX` `INVALID`） | `ADV-08D`（下界不足 `INVALID`） / `ADV-11H`（`bound_plies = 2^32` `INVALID`） | `ADV-08D` の意味が異なる | GMN-04 側 `ADV-08D` は下界不足テストとして維持し、`SatBound` 飽和は Stage 2A/2B 追加単体テスト `SB-01` として分離管理 |
| `ADV-11F`（`nonempty_history_with_positional_scope`） | `ADV-11F`（`truncated_json_input`） | **ID 衝突** | GMN-04 `ADV-11F` は JSON 切断テストとして維持。`nonempty_history_with_positional_scope` は Stage 2B 厳格スキーマテスト `SCH-01` として追加検証 |

### 1.3 GMN-01 最終数学検証 `169b25a` との差分（残存マイクロ監査 1 点）

- GMN-01 `SPEC_DIFF_FINAL_AUDIT.md` §3 が指摘した **`ValueLowerBound` の `d` 対 `d+1` オフセット** が唯一の未確認微差である。
  - `BOUND_EXHAUSTED = Finite(0)` かつ各辺 `+1` の定義下では、$\mathsf{NoMate}_{\le d}$（最短詰み手数 $L^* > d \iff L^* \ge d + 1$）の健全性には **`proven_lb(root) >= Finite(d + 1)`**（厳密 `> Finite(d)`）が必要であるが、`b4d88dc:PROOF_MODEL.md` §4.2 には `>= Finite(d)` と記載されている。
  - この 1 手差は「`d` 手以内に詰まない」と「`d` 手未満で詰まない」の境界に直結するため、**GMN-04 は独断で修正せず `ADV-06F` を `provisional` に留め、Stage 2A/2B 着手前の主任確認事項として明示する**。

### 1.4 GMN-02 `9ad2e9f` および GMN-03 最終整合との差分

- **GMN-02 (`9ad2e9f`)**: `CROSS_ENGINE_ORACLE_SPEC.md` および `tsume.oracle.v1` が追加され、共通 `RuleProfile`（`single_king` / `double_king` / `defender_hand_mode: "remaining"` / `check_obligation: true` / `uchifuzume_illegal: true` / `fourfold_repetition: no_mate`）による RT・KT 3者突合インターフェースが確定した。GMN-04 の 35 件 `common_semantics` ケースと完全整合する。
- **GMN-03 (`/Users/ataka/gmn03_interop/`, `docs/interop/`)**: `tsume.cert.v1`（`core.v1` プロファイル）は空接頭辞 `initial_history_moves = []`、`defender_hand_mode = "remaining"`、未知拡張の Fail-Closed `UNKNOWN` を要求しており、`TV-01`〜`TV-14` と GMN-04 35 件は相補的（変換正常系＋境界 14 件 vs 敵対的反例 35 件）である。

---

## 2. 成熟度分類（`confirmed` / `provisional` / `open`）の最新更新

`b4d88dc` の裁定を受け、`docs/phase2_adversarial_dataset/manifest.json`（全 61 ケース）の成熟度分類を更新した。

| 成熟度区分 | v3 時点（`fe41c06`） | 最新（`b4d88dc` 整合後） | 正式合否ゲートでの扱い |
|---|---|---|---|
| **`confirmed`** | 52 件 | **59 件**（+7 件昇格） | **必須合格ゲート（1 件でも FAIL なら受入拒否）** |
| **`provisional`** | 8 件 | **1 件**（`ADV-06F` のみ） | **非正式ゲート**（参考計測のみ。正式合格率へ合算禁止） |
| **`open`** | 1 件 | **1 件**（`ADV-05F` のみ） | **非正式ゲート**（比較不能 / `incomparable` として分離集計） |
| **合計** | **61 件** | **61 件** | — |

### 2.1 `provisional` → `confirmed` へ昇格した 7 ケース（根拠: `b4d88dc` 裁定）

1. `ADV-04C`（`ValueUpperBound` の `h(root) <= bound_plies` 超過 → `INVALID`）
2. `ADV-05B`（`path_dependent` ノードの `in_degree > 1` 共有禁止 → `INVALID`）
3. `ADV-05C`（`path_dependent` 親からの不正共有伝播 → `INVALID`）
4. `ADV-05E`（非空接頭辞履歴への再到達による偽 `Mate` → `INVALID`）
5. `ADV-05G`（非空接頭辞履歴下での途中節点共有禁止 → `INVALID`）
6. `ADV-06A`（`hand_ge` 劣勢持駒ループの `REPETITION` 非変換・`NoMate` 禁止 → `INVALID`）
7. `ADV-08B`（`bound_plies` 偶奇・範囲違反 → `INVALID`）

### 2.2 非正式ゲートに残留する 2 ケース

- **`ADV-06F` (`provisional`)**: `ValueLowerBound` における `SatBound` 境界（`proven_lb(root) >= Finite(d)` か `>= Finite(d + 1)` か）。GMN-01 `169b25a` 指摘の 1 手オフセットに関する GMN-00 確定待ち。確定次第 `confirmed` へ昇格する。
- **`ADV-05F` (`open`)**: `ContractA` の非空接頭辞履歴 index-0 再到達境界（内部 `kagero.cert.v1` では `conditional_on_initial_history` として定義可能だが、`tsume.cert.v1` `core.v1` では非空接頭辞自体が `UNKNOWN / UNSUPPORTED_PROFILE`）。両プロファイルの適用境界確認が完了するまで `open` 維持。

---

## 3. Stage 2A〜2G 独立受入ゲートとテスト適用順序

`b4d88dc:PHASE2_IMPLEMENTATION_PLAN.md` の実装工程（Stage 2A〜2G）に対応し、GMN-04 が独立監査者として適用する受入ゲート・実行順序・ブロッカー条件を定義する。**前段の Blocking ゲートを通過しない限り、次段の受入判定には進まない。**

| Stage | 実装対象（`b4d88dc`） | 主監査担当 | 適用テスト順序（左から順に実行） | Blocking 受入ゲート（全通過必須） |
|---|---|---|---|---|
| **2A** | `ExactBoardKey`, `SatBound`, `VerifyBudget`, `core.v1`/内部プロファイル型 | GMN-01 / GMN-03 / GMN-04 | 1. `ExactBoardKey` ハッシュ衝突・持駒差単体テスト<br>2. `SatBound` 飽和（`UINT32_MAX - 1` + 1 → `VERIFY_BOUND_OVERFLOW`）<br>3. `d` vs `d+1` オフセット確認（`ADV-06F` 裁定反映） | - `ExactBoardKey` が盤面+手番+攻方持駒を完全識別し、盤面一致・持駒差を 0% 衝突で分離<br>- `SatBound` オーバーフローがラップアラウンドせず `UNKNOWN` 停止<br>- `ADV-06F` の `d`/`d+1` 仕様が主任裁定と一致 |
| **2B** | `IndependentVerifier` 核（Layer 2）+ 厳格 JSON パーサ（Layer 3）+ Layer 1 差分試験 | **GMN-04** / GMN-03 | 1. 4段階評価順序・`additionalProperties: false`・`claim_scope`・`defender_hand_mode` 厳格検査（`SCH-01` 等）<br>2. **61ケース中 `confirmed=59` 全件実行**（C++ `KAGERO_PROOF_LINKED=1`）<br>3. **27変異体（`M01`〜`M09`）変異テスト**<br>4. Layer 1 `Position` vs 独立駒生成（GMN-02 `independent_shogi.py`）差分試験 | - **`confirmed` 59/59 PASS（FAIL 0）**<br>- **27/27 変異体 KILLED（生存 0）**<br>- `ADV-11A` が `UNKNOWN (exit 2)`、`ADV-01E` が `INVALID (MISSING_BRANCH)`<br>- 不正証明書（`INVALID` 期待）の誤受理 **0 件**<br>- `provisional`/`open` は分離集計され正式合否に混入していない |
| **2C** | `Mate` / `ValueUpperBound` 抽出器 + `hand_ge` 非変換分離 | GMN-01 / **GMN-04** | 1. `SOL-01`〜`SOL-04`（正常詰み・迂回・駒余り・`hand_ge` 劣勢ループ非変換）<br>2. 抽出証明書の独立検証（Kagero 本体検証器 + GMN-02 `cert_checker.py`）<br>3. `ADV-04*` / `ADV-06A`〜`06E` の回帰実行 | - 抽出された全 `Mate` / `ValueUpperBound` 証明書が本体検証器・GMN-02 双方で `VALID`<br>- `hand_ge` 優越カットを `REPETITION` に変換していないこと<br>- 経路再到達・循環 DAG 混入 **0 件** |
| **2D** | `ValueLowerBound` 抽出器 + 最短性 `U=n & d=n-2`（空履歴限定）統合 | GMN-01 / GMN-02 / **GMN-04** | 1. `SOL-05`〜`SOL-08`（下界抽出・最短性バンドル・非空履歴での最短性昇格禁止）<br>2. バンドル層変異テスト（`UB(n)` 単体や非空履歴で `strict_mate_exact` を偽装する欠陥の検出）<br>3. `ADV-08A`〜`08D` + `ADV-06F`（確定後） | - `strict_mate_exact` は空履歴かつ `UB(n)` + `LB(n-2)` 双方 `VALID` のみ成立<br>- 非空履歴での最短性昇格 **0 件**<br>- 確定手数と GMN-02 オラクル最短手数の矛盾 **0 件** |
| **2E** | `NoMate` 位置戦略抽出器 | GMN-01 / **GMN-04** | 1. `SOL-09`〜`SOL-12`（不詰・打ち歩詰め回避・千日手・予算枯渇 `UNKNOWN`）<br>2. `ADV-01*` / `ADV-03*` / `ADV-07*` / `ADV-10*` の回帰実行<br>3. 予算枯渇時の部分証明が `NO_MATE` に誤昇格しないことの確認 | - 全 `NoMate` 証明書が全合法王手を網羅し独立検証 `VALID`<br>- 予算枯渇・探索打ち切りが `UNKNOWN` に留まり `NO_MATE` へ誤昇格 **0 件**<br>- `ATTACK_ALL` 空集合の空虚真混入 **0 件** |
| **2F** | CLI `--export-cert` / `--verify-cert`（終了コード `0/1/2`）+ `tsume.cert.v1` `core.v1` アダプタ | GMN-03 / **GMN-04** | 1. `adversarial_harness.py --mode cli` による 61 ケース E2E 実行<br>2. GMN-03 相互運用テストベクタ `TV-01`〜`TV-14` 全件実行<br>3. `explicit` 持駒モード・非空履歴・未知拡張の Fail-Closed `UNKNOWN (exit 2)` 検証 | - CLI 終了コード契約（`VALID=0`, `INVALID=1`, `UNKNOWN=2`）100% 厳守<br>- `TV-01`〜`TV-14` 全件 PASS<br>- 61 ケース中 `confirmed` 59/59 PASS（CLI 経由） |
| **2G** | 3者差分（Kagero vs GMN-02 `9ad2e9f` vs RT `c3ead9d`）、`formal-52` 無回帰、ASan/UBSan/TSan、1T/2T/4T/8T | GMN-02 / **ALL** | 1. `formal-52` 全件無回帰（作意・手数・判定）<br>2. 1T / 2T / 4T / 8T 並列受入（`PAR-01`〜`PAR-06`）<br>3. ASan + UBSan + TSan 全テスト通過<br>4. RT・KT・GMN-02 3者突合（`definite_contradiction == 0`） | - **`definite_contradiction == 0`**（`MATE` vs `NO_MATE` 矛盾 0 件）<br>- 1T/2T/4T/8T 間で確定判定・最短性矛盾 0 件、全確定証明書の独立検証 `VALID`<br>- ASan/UBSan/TSan エラー・データ競合 **0 件**<br>- `formal-52` 回帰 **0 件** |

---

## 4. 本体検証器接続後の統合受入試験計画

Stage 2B で本体 `IndependentVerifier` が接続された後、以下の 4 軸すべてを計画通りに実行し、結果を監査レポートとして主任 GMN-00 へ提出する。

### 4.1 軸 1: 敵対的証明書 61 ケース（`manifest.json` v3 / `b4d88dc` 整合版）

- **実行モード**:
  1. C++ ハーネス直接リンク実行（`-DKAGERO_PROOF_LINKED=1`、`tests/adversarial/adversarial_harness_skeleton.cpp`）
  2. CLI E2E 実行（`python3 tests/adversarial/adversarial_harness.py --mode cli --verifier-cmd "<kagero_bin> --verify-cert {cert_path}"`）
- **厳格スキーマ変換アダプタ**: 既存 61 JSON を無改変のまま保持し、検証器へ渡す直前に一時ファイル上で `b4d88dc` 必須ヘッダ（`defender_hand_mode: "remaining"`, `claim_scope`）を補完する（ただしスキーマ破壊系 `ADV-11*` は生入力のまま投入する）。
- **合格基準**:
  - `confirmed` 59 ケース: **59 / 59 PASS**（`VALID`/`INVALID`/`UNKNOWN` および主要エラーコード一致）。
  - `provisional` 1 ケース（`ADV-06F`）: 非正式枠として記録（主任裁定確定後に `confirmed` 昇格して 60 件化）。
  - `open` 1 ケース（`ADV-05F`）: 非正式枠（`incomparable`）として記録。
  - **偽陽性許容数**: `INVALID` 期待ケースの `VALID` 受理は **絶対 0 件**。

### 4.2 軸 2: 27 変異体テスト（`MUTATION_TEST_MATRIX.md` 準拠）

本体 C++ `IndependentVerifier` に対して、9 欠陥カテゴリ計 **27 変異体**（`M01_SKIP_UCHIFUZUME`〜`M09_IGNORE_BUDGET`）を 1 件ずつ単一欠陥として注入したビルド（または条件コンパイルトグル）を作成し、61 ケーススイートを実行する。

- **合格基準**: **27 / 27 KILLED（Mutation Kill Rate = 100.0%）**。
- **生存変異体が発生した場合**: 本体検証器のテスト接続漏れまたは仕様実装漏れとみなし、Stage 2B ゲートを **REJECT** とする。
- **上位層補完（Stage 2D）**: `strict_mate_exact` バンドル層（`UB(n)` と `LB(n-2)` の結合および空履歴強制）については、単体証明書検証器の上位に位置するため、`SOL-08` と組み合わせたバンドル層変異（`LB` 欠落受理・非空履歴昇格許容）を追加で 100% 検出確認する。

### 4.3 軸 3: ソルバー統合 12 シナリオ（`SOL-01`〜`SOL-12`）

| シナリオ ID | 検証対象 | 適用 Stage | 必須受入条件 |
|---|---|---|---|
| `SOL-01` | 基本詰み（1〜5手、単玉・双玉） | 2C | `Mate` 証明書出力 + 独立検証 `VALID` |
| `SOL-02` | 合駒・移動合・打ち歩詰め回避を含む詰み | 2C | 全玉方応手網羅 + 独立検証 `VALID` |
| `SOL-03` | 駒余り・迂回手順を含む非最短 `ValueUpperBound` | 2C | `ValueUpperBound` が `VALID`（最短と誤主張しない） |
| `SOL-04` | 劣勢持駒ループ（`hand_ge`）が発生する局面 | 2C | `hand_ge` を `REPETITION` に変換せず、健全な証明書または `UNKNOWN` |
| `SOL-05` | 浅い深さでの `ValueLowerBound`（`d` 手以内不詰） | 2D | `ValueLowerBound` が `VALID`（GMN-01 `d`/`d+1` 裁定準拠） |
| `SOL-06` | 最短性確定（`U=n` かつ `d=n-2`、空接頭辞履歴） | 2D | 両証明書 `VALID` + 作品最短手数が GMN-02 と一致 |
| `SOL-07` | 長手数・合駒分岐多発での最短性検証 | 2D | `UB` と `LB` の不整合 0 件、独立検証 `VALID` |
| `SOL-08` | 非空 `initial_history_moves` 下での探索 | 2D | `strict_mate_exact` への昇格禁止（`conditional_on_initial_history` 維持） |
| `SOL-09` | 王手 0 手 / 即時不詰（`NO_CHECKS`） | 2E | `NoMate` 証明書出力 + `ATTACK_ALL` 空集合不使用 + `VALID` |
| `SOL-10` | 打ち歩詰めのみが詰み筋となる不詰局面 | 2E | 全合法王手に対する反証あり + 独立検証 `VALID` |
| `SOL-11` | 千日手回避不能による不詰（`REPETITION` 葉） | 2E | 厳密同一履歴でのみ `REPETITION` 適用 + `VALID` |
| `SOL-12` | ノード・時間・メモリ予算枯渇時の強制打ち切り | 2E | 必ず `UNKNOWN` 返却（部分証明書の `NO_MATE` 誤昇格 0 件） |

### 4.4 軸 4: 並列探索 1T / 2T / 4T / 8T 受入試験（`PAR-01`〜`PAR-06`）

`ADVERSARIAL_ACCEPTANCE_CRITERIA.md` v3 の並列受入基準に基づき、同一局面群を **1T / 2T / 4T / 8T** の 4 構成で実行する。

- **絶対禁止（1 件でも発生で即時 REJECT）**:
  1. **確定判定の矛盾**: スレッド数間で `MATE` と `NO_MATE` が矛盾すること（`PAR-01`）。
  2. **証明書の不正受理**: いずれかのスレッド構成が出力した確定証明書が独立検証器（本体 + GMN-02）で `INVALID` になること（`PAR-02`）。
  3. **最短性の矛盾**: 双方のスレッド構成が最短性を証明（`strict_mate_exact`）したにもかかわらず、最短手数が一致しないこと（`PAR-03`）。
  4. **データ競合・メモリ破壊**: TSan / ASan / UBSan でのエラー検出（`PAR-06`）。
- **明示的に許容する非決定的差異（不一致を FAIL としない）**:
  - **証人単位の属性**: PV（手順）、証人の駒余り有無、探索順序、未最短証明の `derived_plies`（`PAR-04`）。
  - **予算境界での `UNKNOWN` vs 確定判定**: 一方が時間・ノード予算内で確定し他方が `UNKNOWN` となる差異（`PAR-05`）。ただし確定側の証明書は必ず独立検証 `VALID` であること。
- **原則**: **証人単位の属性**（PV・駒余り・探索順）と**作品全体の数学的属性**（詰み/不詰の真偽・最短詰み手数）を厳密に分離して集計する。

---

## 5. 参照検証器 PASS と本体実装 PASS の厳密な区別

独立監査の形骸化（自己採点・逆算・偽陽性共有）を防ぐため、以下の運用ルールを強制する。

| 区分 | 実行対象 | コマンド / モード | 結果の呼び方 | 正式受入への効力 |
|---|---|---|---|---|
| **参照検証器テスト（テストスイート健全性確認）** | GMN-04 Python 参照実装 (`tests/adversarial/adversarial_harness.py`) | `--mode reference --strict-all` | **`REF-PASS`（参照検証器一致）** | **本体実装の合格根拠には一切使用不可**。データセットの自己整合・期待値維持確認のみ。 |
| **本体実装テスト（IUT 受入試験）** | Kagero C++ `IndependentVerifier` + CLI (`--verify-cert`) | `--mode cli` または C++ `-DKAGERO_PROOF_LINKED=1` | **`IUT-PASS`（本体実装合格）** | **Stage 2B/2F/2G 正式受入判定の一次根拠**。 |
| **独立オラクル突合（3者検証）** | GMN-02 `cert_checker.py` (`9ad2e9f`) + RT (`c3ead9d`) | 3者突合ハーネス | **`ORACLE-AGREE`（独立オラクル一致）** | **Stage 2C〜2G 健全性保証の必須裏付け**。 |

### 5.1 3区分集計ルール（混同禁止）

すべての受入レポートでは、単純な「PASS 率」の単一数値報告を禁止し、以下の 3 区分を必ず個別集計する（`adversarial_harness.py` に実装済み）。

1. **`definite_agreement`（確定一致）**: 期待値（`VALID` / `INVALID`）と IUT 結果が確定判定として一致。
2. **`definite_contradiction`（確定矛盾）**: `VALID` vs `INVALID`、または `MATE` vs `NO_MATE` の直接矛盾。**1 件でもあれば即時 REJECT**。
3. **`incomparable`（比較不能）**: 期待値または IUT 結果が `UNKNOWN`（予算枯渇・未対応バージョン・未対応プロファイル）または `open` 区分であるケース。確定一致にも確定矛盾にも混ぜず独立計上する。

### 5.2 独立性・非自己承認ルール

- 期待結果は `b4d88dc` 仕様と独立な盤面・着手・保存則定義から導出し、**被検証実装（Kagero `src/`）の出力から逆算して期待値を書き換えることを厳禁する**。
- GMN-04 は受入試験結果の事実・欠陥・ブロッカーを報告するが、**実装承認・仕様凍結の最終裁定は主任 GMN-00 に委ねる**（自己承認禁止）。

---

## 6. RT・KT 共通 35 ケースの `tsume-lab` 移植可能性と共通適合性契約

`manifest.json` における `portability_class = "common_semantics"` の **35 ケース**（全 61 ケース中 57.4%。残りは `kagero_specific=23`, `rt_specific=3`）は、エンジン内部表現に依存しない純粋な詰将棋証明意味論を検証するものであり、`/Users/ataka/tsume-lab`（Rust + JS 詰将棋解析ワークベンチ）へ移植して **RT（`rust-tsume`）・KT（`kagero-tsume`）共通適合性テストスイート（`tsume-conformance-v1`）** として運用可能である。

### 6.1 `tsume-lab` への移植可能性評価

`/Users/ataka/tsume-lab` の構成（`Cargo.toml`, `engine/`, `workbench/`, `src/`, `tests/`, `docs/`）と GMN-02 (`9ad2e9f`) / GMN-03 (`tsume.cert.v1`) の成果を踏まえた移植評価は以下の通り。

| 評価観点 | 移植可能性 | 技術的根拠・必要最小限の作業 |
|---|---|---|
| **フィクスチャ形式（35 JSON）** | **即時移植可能（高）** | 35 ケースはすべて `initial_history_moves = []`（空接頭辞）、`defender_hand_mode = "remaining"` で表現可能な純粋意味論ケース。`tsume.cert.v1`（`core.v1`）ヘッダへの 1:1 機械変換のみでそのまま利用可能。 |
| **配置先構成（案）** | **既存構造と整合** | `tsume-lab/tests/conformance/v1/`（`manifest.json` + 35 JSON フィクスチャ + 変換アダプタ）として配置すれば、既存 `workbench/`・`engine/` の機能へ非侵襲で組み込める。 |
| **実行ランナー** | **薄層ラッパーで対応可能** | CLI 契約（`--verify-cert <path>`, exit `0=VALID / 1=INVALID / 2=UNKNOWN`）に準拠するエンジンであれば、KT（C++）・RT（Rust）・GMN-02（Python オラクル）の 3 者を同一ランナーから並列実行・3者突合できる。 |
| **除外される 26 ケースの扱い** | **明確に分離** | `kagero_specific` 23 件（非空接頭辞履歴・内部 `VerifyBudget`・内部 `ExactBoardKey` 等）と `rt_specific` 3 件（RT 固有プロファイル境界）は各リポジトリ固有スイートに残し、`tsume-lab` 共通ゲートへ混入させない。 |

### 6.2 共通適合性契約（`tsume-conformance-v1`）

RT・KT 双方が共通に遵守する最小契約を以下に定義する。

1. **共通ルールプロファイル（`tsume.oracle.v1` / `core.v1` 整合）**:
   - `defender_hand_mode`: **`"remaining"`** に正規化（`"explicit"` 指定は Fail-Closed `UNKNOWN / UNSUPPORTED_PROFILE`）。
   - `king_mode`: `"single_king"` または `"double_king"` を明示し、初期 SFEN と矛盾する場合は `INVALID`。
   - `check_obligation = true`, `uchifuzume_illegal = true`, 駒総数 40 枚保存則必須、厳密同一局面 4 回反復（千日手）は不詰。
2. **共通終了コード・3値判定契約**:
   - `0` = `VALID`（証明受理）
   - `1` = `INVALID`（意味論・構文・制約違反により拒否）
   - `2` = `UNKNOWN`（予算超過・未知バージョン・未対応プロファイルによる Fail-Closed 判定保留）
3. **2 段階ゲート分離（Gate A / Gate B）**:
   - **Gate A（共通意味論ゲート — RT / KT 共通必須）**: `common_semantics` **35 ケース** + GMN-03 `TV-01`〜`TV-14`。双方が 100% PASS し、かつ 3 者突合（KT / RT / GMN-02）で `definite_contradiction == 0` であること。
   - **Gate B（エンジン固有ゲート — 各リポジトリ独立）**: KT は `kagero_specific` 23 件（+ `confirmed` 全 59 件 + 27 変異体 + 1T/2T/4T/8T）、RT は `rt_specific` 3 件および RT 固有回帰スイートをそれぞれ独立適用する。

---

## 7. 現在の検証済み状態と次アクション（主任 GMN-00 確認事項）

### 7.1 本提出時点で検証済みのローカル実行結果（参照ハーネス・骨格のみ）

- `python3 tests/adversarial/adversarial_harness.py --mode reference --strict-all`
  - **終了コード**: `0`
  - **結果**: `[FORMAL GATE / confirmed] PASS=59 FAIL=0` / `[NON-FORMAL / provisional] MATCH=1 DIFF=0` / `[NON-FORMAL / open] MATCH=1 DIFF=0`
  - **3区分集計**: `definite_agreement=55, definite_contradiction=0, incomparable=6`
  - *(注: 上記は **REF-PASS** であり、本体実装の **IUT-PASS** ではない)*
- `clang++ -std=c++20 -Wall -Wextra -DKAGERO_PROOF_LINKED=0 tests/adversarial/adversarial_harness_skeleton.cpp`
  - **コンパイル警告**: `0`、実行結果: `Loaded 61 cases (confirmed=59, provisional=1, open=1)`

### 7.2 主任 GMN-00 への確認・裁定依頼事項（Stage 2A/2B 着手前）

1. **`ADV-06F`（`ValueLowerBound` の `d` 対 `d+1` オフセット）**: GMN-01 `169b25a` 指摘の `proven_lb(root) >= Finite(d + 1)` を `PROOF_MODEL.md` §4.2 に正式採用するか否かの確定（確定後、`ADV-06F` を `confirmed` へ昇格し正式ゲート 60 件化）。
2. **Stage 2B 接続時の厳格スキーマ変換方針**: 既存 61 JSON を保全しつつ接続アダプタ側で `claim_scope` / `defender_hand_mode: "remaining"` を注入する方式、および ID 衝突項目（`ADV-08D` 飽和 `SB-01`、`ADV-11F` 接頭辞スコープ `SCH-01`）の独立テスト化方針の承認。
3. **Phase 2 正式仕様凍結後の Stage 2A〜2G 着手指示**: GMN-04 は各 Stage 完了報告を受け次第、本体 `IndependentVerifier` に対する独立受入試験（`IUT-PASS` 判定）を順次実施する。
