# TASK-24：欠陥修正要求書および受入ゲート仕様（GMN-00／代理主任 引渡し用）

- **作成日**: 2026-12-16
- **作成担当**: GMN-04（Phase 2 実装 独立受入監査責任者）
- **対象固定コミット**: `kagero-tsume` `9a94a0a1f67290c8f9051804ecf70bd788f19854`（`feat/phase2b-independent-verifier`）
- **現在の独立監査判定**: **Stage 2A `REJECT` 維持 / Stage 2B `REJECT` 維持**（最終裁定は GMN-00 に委ねる）
- **前提制約**: 既存テスト期待値の緩和・変更による合格化を禁止する。修正確認は必ず**固定コミット**を `git archive` で隔離展開した再現環境で実施する。

---

## 1. 修正必須欠陥一覧（5件：Stage 2A 4件＋Stage 2B 1件）

| 欠陥 ID | 重要度 | 対象段階 | 該当ファイル・行（`9a94a0a`） | 最小再現ケース |
| --- | :---: | :---: | --- | --- |
| **`P2-01`** | **P2** | Stage 2A | `src/proof/types.hpp:296-328` (`validate_header_metadata`) | `REG-P2-01a/b/c`（`core.v1` + 非空 `initial_history_moves`） |
| **`P2-02`（3引数API残存）** | **P2** | Stage 2A | `src/proof/types.hpp:520-575` (`parse_sfen_checked`) | `REG-P2-02a/b`, `MAT-09..16`（計10件・奇数長初期履歴での3引数呼出） |
| **`P3-01`** | **P3** | Stage 2A | `src/proof/sat_bound.hpp:20-21` (`struct SatBound`) | `REG-P3-01`（`public` メンバ書換による不変条件破壊） |
| **`P3-02`** | **P3** | Stage 2A | `src/proof/types.hpp:562-563` (`parse_sfen_checked`) | `REG-P3-02a/b`（SFEN 手番の大文字 `"B"` / `"W"` 誤受理） |
| **`2B-P2-01`** | **P2** | Stage 2B | `src/proof/cert_json.cpp:404-414` (`parse_certificate_json`) | `NAT-03_missing_defender_hand_mode.json` / `SJ-MISS-RS-defender_hand_mode` |

> **補足（GMN-00 裁定待ち事項 `2B-01`）**: `cert_json.cpp:534-544` の `dag.nodes[*].path_dependent` 必須性については、GMN-03 `a53d178`（`TASK20`）が **案 A（`value_lower_bound` のみ必須、`mate`/`value_upper_bound`/`no_mate` は省略可・既定 `false`）** を推奨している。GMN-04 側では全 `NAT-01..07` に `path_dependent: false` を明示して個別欠陥を隔離済みであり、`2B-01` の最終仕様は GMN-00 の裁定に従う。

---

## 2. 欠陥別：最小再現ケース・根本原因・修正要求・合格条件

### 2.1 `P2-01`（`CORE_V1` 非空履歴の未拒否）
- **最小再現ケース**: `test_phase2a_independent_audit.cpp` の `REG-P2-01a/b`（`ProfileScope::CORE_V1`, `initial_history_moves = {"2a1a"}`, `claim_scope = CONDITIONAL_ON_INITIAL_HISTORY`）。
- **根本原因**: `types.hpp:296-328` の `validate_header_metadata` が `check_ruleset_support(h.ruleset, scope)` のみを呼び、`scope == ProfileScope::CORE_V1 && !h.initial_history_moves.empty()` を `UNKNOWN / UNSUPPORTED_PROFILE` として拒否していない。
- **修正要求**: `validate_header_metadata` の Step 2（プロファイル検査）内で `scope == ProfileScope::CORE_V1 && !h.initial_history_moves.empty()` の場合に `VerificationFailureKind::UNSUPPORTED_PROFILE`（`status = UNKNOWN`）を返却すること。
- **合格条件**: `REG-P2-01a/b` 全件 PASS、かつ修正後に変異体 `M12_SKIP_CORE_V1_EMPTY_HIST` を再注入した際に **KILLED** となること。

### 2.2 `P2-02`（`parse_sfen_checked` 3引数 API における `P_start.turn` と `attacker` の混同残存）
- **最小再現ケース**: `test_phase2a_independent_audit.cpp` の `REG-P2-02a/b` および `MAT-09..16`（奇数長初期履歴で `P_start.turn != attacker` の局面を3引数 `parse_sfen_checked(sfen, ruleset, attacker)` で検証）。
- **根本原因**: `9a94a0a` で第5引数 `expected_turn_override` が追加され `verifier.cpp:446` は修正されたが、既定引数呼出では依然 `expected_turn_override.value_or(expected_attacker)` となり、攻方色と開始局面手番が暗黙同一視される。
- **修正要求**: `expected_turn`（開始局面手番）を `attacker`（攻方色）から API 契約上明確に分離し（暗黙の `attacker` フォールバック廃止または明示的 `initial_history_len` / `expected_turn` 必須化）、3引数 API が `P_start.turn != attacker` を不当拒否しない設計へ整理すること。
- **合格条件**: `test_phase2a_independent_audit.cpp` の `REG-P2-02`・`MAT-01..16`（16組合せ全件）PASS、かつ Stage 2B 生 JSON `NAT-09` が `VALID/NONE` かつ変異体 `M12_CONFLATE_PSTART_ATTACKER` が **KILLED**。

### 2.3 `P3-01`（`SatBound` 不変条件のカプセル化欠如）
- **最小再現ケース**: `test_phase2a_independent_audit.cpp` の `REG-P3-01`（`SatBound` の `public` メンバ `kind` / `value` への直接書換により `Finite(UINT32_MAX)` や不正状態が構成可能）。
- **根本原因**: `src/proof/sat_bound.hpp:20-21` で `Kind kind` および `uint32_t value` が `public` メンバとして露出している。
- **修正要求**: `kind_` / `value_` を `private` メンバとし、工場関数（`finite(uint32_t)`, `infinite()`）と読み取りアクセサのみで構築・参照可能にすること。
- **合格条件**: `REG-P3-01` および `SAT-01..10` 全件 PASS、コンパイル時カプセル化確認。

### 2.4 `P3-02`（SFEN 手番の大文字 `"B"` / `"W"` 誤受理）
- **最小再現ケース**: `test_phase2a_independent_audit.cpp` の `REG-P3-02a/b`（手番トークン `"B"` または `"W"` の SFEN）。
- **根本原因**: `src/proof/types.hpp:562-563` で大文字 `"B"` / `"W"` を許容する分岐が残存している。
- **修正要求**: SFEN 仕様（小文字 `"b"` / `"w"` のみ有効）に厳密準拠し、`"B"` / `"W"` を `INVALID / MALFORMED_HEADER_OR_SFEN` で拒否すること。
- **合格条件**: `REG-P3-02a/b` 全件 PASS。

### 2.5 `2B-P2-01`（`ruleset.defender_hand_mode` 省略時の暗黙補完による `NAT-03` 誤受理）
- **最小再現ケース**: `docs/phase2_adversarial_dataset/native_direct/NAT-03_missing_defender_hand_mode.json`（および TASK-26 `SJ-MISS-RS-defender_hand_mode`）。
- **根本原因**: `src/proof/cert_json.cpp:404-414` が `std::string dhm_str = "remaining";` と初期化した上で `defender_hand_mode` が欠落していてもエラーを返さず暗黙に `"remaining"` を補完している。
- **修正要求**: `defender_hand_mode` を他の `ruleset` 必須4項目と同様に `get_req_str(rs_obj, "defender_hand_mode", dhm_str)` で必須検証し、欠落時に `INVALID / MALFORMED_HEADER_OR_SFEN` を返すこと。
- **合格条件**:
  1. 生 JSON `NAT-03` が `INVALID / MALFORMED_HEADER_OR_SFEN` で拒否されること。
  2. TASK-26 厳格 JSON 網羅試験（69件）の `missing_field` 23/23 が判定・理由ともに完全一致すること。
  3. 修正後に変異体 `M13_ALLOW_MISSING_HEADER_FIELDS` を再注入した際に **KILLED** となること。

---

## 3. 修正後 受入再監査ゲート（全件必須・期待値無変更）

固定コミット受領後、以下の 5 ゲートをすべて通過した場合のみ GMN-04 は Stage 2A / 2B の `APPROVE` 勧告を行う：

| ゲート | 実行対象 | 合格基準 |
| --- | --- | --- |
| **G-2A** | `test_phase2a_independent_audit.cpp`（ASan/UBSan） | **33 / 33 PASS**（ASan/UBSan 異常 0） |
| **G-2B-NAT** | ネイティブ生 JSON 11件（`NAT-01..09`, `NAT-BE-01/02`、アダプタなし） | **判定一致 11/11・理由一致 11/11** |
| **G-2B-JSON** | `run_strict_json_audit.py`（69件、アダプタなし、ASan/UBSan） | `missing_field` **23/23**、全体 **判定一致 69/69**（ASan/UBSan 異常 0） |
| **G-2B-ADV** | `manifest.json` 61件（Confirmed 60 + Open 1、欠陥修復ゼロ） | Confirmed **判定一致 60/60**（理由差は評価順仕様のみ） |
| **G-2B-MUT** | 拡張 35 変異体（`M01`〜`M13`、既存欠陥2件の再注入含む） | **35 / 35 KILLED（100.0%）**・`SURVIVED = 0`・`UNVERIFIABLE = 0` |
