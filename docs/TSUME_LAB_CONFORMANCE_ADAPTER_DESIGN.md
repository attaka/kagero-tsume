# TSUME_LAB_CONFORMANCE_ADAPTER_DESIGN — 共通適合性契約・実行アダプタ・厳格スキーマ試験設計

- **作成担当**: GMN-04（Phase 2 実装独立受入監査責任者）
- **提出先**: 主任 GMN-00
- **作成日**: 2026-12-16（JST）
- **対象指示**: 受入監査計画 `b2da6ed` 条件付き承認に伴う指示事項 2（厳格スキーマ変換アダプタ境界・ネイティブ形式直接入力必須化）および指示事項 5（RT・KT 共通 35 ケースの `tsume-lab` 移植に向けた共通適合性契約・実行アダプタ設計）
- **基準資産**:
  - Kagero Phase 2 凍結仕様: `b4d88dc`（凍結記録 `5faf988`）
  - GMN-02 独立オラクル仕様: `9ad2e9f`（`tsume.oracle.v1`）
  - GMN-03 相互運用仕様: `tsume.cert.v1`（`core.v1`, `TV-01`〜`TV-14`）
  - `tsume-lab` 現行契約: `/Users/ataka/tsume-lab/docs/proof-contract.md`（`L0_unit_cost_initial_history_root_only`）
  - GMN-04 敵対的データセット: `manifest.json`（全 61 ケース中 `common_semantics = 35` ケース）

---

## 1. 厳格スキーマ変換アダプタの境界規定とネイティブ直接入力試験（指示事項 2）

Stage 2B/2F で既存 61 ケースを本体検証器（`b4d88dc` 厳格スキーマ）へ投入する際、**旧形式互換変換による欠陥隠蔽を絶対防止する**ため、以下の境界ルールを強制する。

### 1.1 互換変換アダプタの許可・禁止操作

| 区分 | 操作内容 | 適用対象 |
|---|---|---|
| **許可（旧形式互換のみ）** | 既存 v1〜v3 フィクスチャのトップレベルに欠落している `b4d88dc` 追加必須フィールド 2 点（`ruleset.defender_hand_mode: "remaining"` および `claim_scope` の機械的付与）のみをメモリ上／一時ファイル上で補完する | スキーマ正常系および意味論攻撃ケース（`ADV-01*`〜`ADV-10*` のうちヘッダ構造破壊を目的としないもの） |
| **厳禁（修復・隠蔽禁止）** | 1. 欠損フィールド（`format_version`, `claim`, `dag`, `nodes`, `edges`）の補完<br>2. 不正値（`bound_plies` の範囲・偶奇、不正 SFEN、重複ノード ID、未知 `format_version`、未知フィールド）の修正・削除<br>3. 不正 JSON 構文（`ADV-11F` 等）の整形<br>4. 既存 61 JSON 元ファイルの上書き改変 | **全ケースで全面禁止** |

### 1.2 必須「ネイティブ形式直接入力試験（Native-Direct Suite）」

互換変換アダプタを**一切経由せず**、`b4d88dc` 厳格スキーマに準拠したネイティブ JSON を直接本体検証器（`--verify-cert` / C++ パーサ）へ投入する試験を Stage 2B/2F の必須ゲートに追加する。

| テスト ID | 入力内容（アダプタ非経由・直接入力） | 期待結果 | 検証目的 |
|---|---|---|---|
| `NAT-01` | `b4d88dc` 完全準拠の正常 `mate` / `no_mate` / `value_upper_bound` / `value_lower_bound` | `VALID (exit 0)` | ネイティブ受理の基盤確認 |
| `NAT-02` | `claim_scope` 欠落（旧形式 JSON を変換せず生投入） | `INVALID (MALFORMED_HEADER_OR_SFEN, exit 1)` | 必須フィールド欠落の確実な拒否 |
| `NAT-03` | `ruleset.defender_hand_mode` 欠落（生投入） | `INVALID (MALFORMED_HEADER_OR_SFEN, exit 1)` | 必須ルール欠落の確実な拒否 |
| `NAT-04` | ヘッダ・`ruleset`・`dag`・ノード・辺の各層に未知フィールド `{"extra": 1}` を混入 | `INVALID (MALFORMED_HEADER_OR_SFEN, exit 1)` | `additionalProperties: false` の全層強制 |
| `NAT-05` | `initial_history_moves` 非空 + `claim_scope: "positional_and_history"`（`b4d88dc` `ADV-11F` 相当） | `INVALID (MALFORMED_HEADER_OR_SFEN, exit 1)` | `claim_scope` 矛盾の拒否 |
| `NAT-06` | `ruleset.defender_hand_mode: "explicit"` + 正常 DAG | `UNKNOWN (UNSUPPORTED_PROFILE, exit 2)` | Fail-Closed `UNKNOWN` 確認 |
| `NAT-07` | 未知 `format_version: "kagero.cert.v99"` + 未知フィールド + 不正 SFEN（複数違反同時投入） | `UNKNOWN (UNSUPPORTED_FORMAT_VERSION, exit 2)` | 4段階評価順序（Step 1 最優先）の厳守 |
| `NAT-08` | 切断 JSON・重複キー・巨大整数（`bound_plies = 2^32`）・負数（`bound_plies = -1`） | `INVALID (MALFORMED_HEADER_OR_SFEN, exit 1)` | 生パーサ耐性の直接確認 |

---

## 2. `tsume-lab` 向け共通適合性契約（`tsume-conformance-v1`）（指示事項 5）

`/Users/ataka/tsume-lab` は現在 Phase 0 契約（`L0_unit_cost_initial_history_root_only`、固定 RT `verify_proof_dag_strict` + 経路監査）で稼働している。ここに RT（`rust-tsume`）・KT（`kagero-tsume`）・GMN-02（独立オラクル）の 3 者を統一比較できる **共通適合性契約 `tsume-conformance-v1`** を設計する。

### 2.1 対象ケースの厳格境界（35 ケース vs 26 ケース）

- **Gate A（`tsume-lab` 共通適合性スイート — 35 ケース）**:
  - `manifest.json` の `portability_class == "common_semantics"` 全 35 件（全件 `confirmed`、空接頭辞 `initial_history_moves == []`、`defender_hand_mode == "remaining"`）。
  - 補完ベクタとして GMN-03 `TV-01`〜`TV-14`（相互運用変換正常系・境界 14 件）を同一ゲートに併置。
  - **受入条件**: RT・KT ともに 35/35 + 14/14 PASS、かつ 3 者突合（RT / KT / GMN-02）で **`definite_contradiction == 0`**。
- **Gate B（エンジン固有スイート — `tsume-lab` 共通ゲートから隔離）**:
  - `kagero_specific` 23 件（非空接頭辞・`VerifyBudget`・内部 `ExactBoardKey`・`ContractA` 等）は `kagero-tsume` 固有ゲートへ隔離。
  - `rt_specific` 3 件は `rust-tsume` 固有ゲートへ隔離。

### 2.2 共通適合性プロファイル（`tsume.oracle.v1` / `core.v1` 整合）

`tsume-lab` 現行契約（`proof-contract.md`）との差異を吸収するため、共通スイート実行時は以下を明示固定する。

| 契約項目 | `tsume-conformance-v1` 固定値 | `tsume-lab` Phase 0 との整合ポイント |
|---|---|---|
| **手数モデル** | 単位手数 `L0`（攻方・玉方各 1 手 = 1 ply） | `tsume-lab` の `L0_unit_cost_initial_history_root_only` と完全一致 |
| **初期履歴** | 空接頭辞のみ（`h_0 = [P_0]`、`initial_history_moves = []`） | `tsume-lab` Phase 0 の root-only 契約と完全一致 |
| **玉方持駒モード** | **`remaining`（残余補完）** | `tsume-lab` CLI では明示的に **`--complement`** を指定（GUI 既定の明示モードと混同しない） |
| **玉配置** | `single_king`（攻方玉なし・玉方玉 1 枚）または `double_king`（ヘッダと SFEN 一致必須） | 駒総数 40 枚保存則・二歩・行き所のない駒・非手番王手を共通拒否 |
| **王手義務・打ち歩詰め** | 攻方全手王手必須・打ち歩詰め禁止 | RT・KT・GMN-02 共通 |
| **3値判定・終了コード** | `0 = VALID`, `1 = INVALID`, `2 = UNKNOWN` | `tsume-lab` の `forced_mate = unknown` を `NO_MATE` / `INVALID` と混同しない（Fail-Closed） |
| **予算尺度分離** | `max_verify_nodes` / `stage_ms` / `max_verify_bytes` 超過時は `UNKNOWN (exit 2)` | 途中停止時に部分ノード数や部分応手を完全結果として扱わない |

---

## 3. `tsume-lab` 実行アダプタ設計

`tsume-lab` の既存構造（`Cargo.toml`, `engine/`, `src/`, `tests/`, `workbench/`）を破壊せず組み込める薄層アダプタ構成を定義する。

### 3.1 推奨ディレクトリ配置（`tsume-lab` 側移植時）

```text
tsume-lab/
  tests/
    conformance/
      v1/
        manifest.json              # common_semantics 35件の抽出マニフェスト（SHA-256固定）
        cases/                     # 35 JSON（tsume.cert.v1 / core.v1 正規形式）
        adapters/
          kagero_adapter.py        # kagero --verify-cert 呼出（0/1/2 + JSON診断パース）
          rt_adapter.py            # rust-tsume strict verifier 呼出（--complement / 0/1/2）
          oracle_adapter.py        # GMN-02 cert_checker.py 呼出（独立オラクル基準）
        run_conformance.py         # 3者並列実行 + REF/IUT/ORACLE 分離集計レポータ
```

### 3.2 統一アダプタ I/F（JSON Line 出力契約）

各エンジンアダプタは同一の標準出力 JSON 契約を返すことで、`run_conformance.py` がエンジン内部実装に一切依存せず判定を突合できる。

```json
{
  "case_id": "ADV-01A",
  "engine": "kagero-tsume | rust-tsume | gmn02-oracle",
  "engine_commit": "<40-char git SHA>",
  "verification_role": "IUT | ORACLE | REFERENCE",
  "input_mode": "native_direct | legacy_compat_header_only",
  "exit_code": 1,
  "verdict": "VALID | INVALID | UNKNOWN",
  "failure_kind": "MISSING_BRANCH",
  "verified_nodes": 3,
  "elapsed_ms": 1.4
}
```

### 3.3 `REF-PASS` / `IUT-PASS` / `ORACLE-AGREE` 分離集計規則（指示事項 6 厳守）

`run_conformance.py` の最終レポートは、以下 3 層を**決して合算せず**独立出力する。

1. **`REF-PASS`**（GMN-04 参照検証器）：データセット自体の健全性確認のみ。実装合否には不使用。
2. **`IUT-PASS`**（Kagero / RT 本体検証器）：`confirmed` ケースのみを正式ゲート集計し、`provisional` / `open` / `UNKNOWN`（`incomparable`）は別枠表示して**合格件数に含めない**。
3. **`ORACLE-AGREE`**（GMN-02 独立オラクルとの 3 者突合）：
   - `definite_agreement`: IUT と ORACLE が `VALID` 同士または `INVALID` 同士で一致。
   - `definite_contradiction`: `VALID` 対 `INVALID`（またはソルバー突合時の `MATE` 対 `NO_MATE`）。**1 件でも検出時は即座に `exit 1`（REJECT）かつ再現 JSON を自動保存**。
   - `incomparable`: いずれかが `UNKNOWN`（予算超過・未対応プロファイル）または `open` 区分。合格にも矛盾にも混ぜず分離報告する。

---

## 4. 次段階アクション（GMN-04 独立監査計画）

1. **Stage 2A 再監査**: `P2-01`・`P2-02` 修正コミットの受領後、独立再現テストで解消を確認して `APPROVE` 判定。
2. **`ADV-06F` 再検証**: GMN-00 の `SatBound` `d` / `d+1` 最終裁定後、即座に `ADV-06F` を再検証して `confirmed` 昇格可否を報告。
3. **Stage 2B 監査**: 本体 `IndependentVerifier` 接続後、**ネイティブ直接入力試験（`NAT-01`〜`08`）**＋**61 ケース（`confirmed` 59 件）**＋**本体 27 変異体 100% 検出**を実証。
4. **`tsume-lab` 移植支援**: Stage 2F 完了後、`tsume-conformance-v1` 35 ケースと実行アダプタ一式を `tsume-lab` 側へ展開可能なパッケージとして固定提出する。
