# TASK-21：Stage 2A / 2B 最終独立受入監査報告書

- **作成日**: 2026-12-16（JST）
- **作成担当**: GMN-03（相互運用・適合性検証責任者）
- **提出先**: 主任 GMN-00
- **監査対象固定コミット**: `kagero-tsume` **`9a94a0a1f67290c8f9051804ecf70bd788f19854`**（`feat/phase2b-independent-verifier` `HEAD`）
- **突合基準**:
  - GMN-00 正本凍結仕様 `b4d88dc` / 凍結記録 `5faf988`
  - GMN-01 理論・Lean `846f1f9`
  - GMN-02 独立オラクル `9ad2e9f`
  - GMN-04 独立監査・拡張変異レジストリ `be82218`
- **最終受入判定勧告**: **Stage 2A：`HOLD`（条件付き未達） / Stage 2B：`HOLD`（未達項目あり）**。自己承認は行わず、最終裁定権は主任 GMN-00 に留保する。

---

## 1. Stage 2A 残存指摘（`P2-01`, `P2-02`/`2A-01`, `P3-01`, `P3-02`）と Stage 2B P1（`2B-01`）の解消状況

固定コミット `9a94a0a` の実コードおよび GMN-04 独立回帰スイート `test_phase2a_independent_audit.cpp` の直接実行により確認した結果を以下に示す。

| 指摘 ID | 重要度 | 対象箇所（`9a94a0a`） | 解消状況 | 実測根拠 |
|---|---|---|---|---|
| **`2A-01` (`P2-02`)** | P2 | `src/proof/types.hpp:219-275`, `src/proof/verifier.cpp:443-447` | **部分解消（検証器層は解消／Stage 2A 3 引数 API は既定値残存）** | `9a94a0a` で `expected_turn_override` を追加し `verifier.cpp:446` は `start_turn` を明示渡し済み。ただし 3 引数呼出 `parse_sfen_checked(sfen, ruleset, attacker)` は依然 `expected_turn = attacker` にフォールバックするため、無改変の GMN-04 `test_phase2a_independent_audit.cpp` では `REG-P2-02a/b` および `MAT-09..16`（計 10 件）が FAIL する |
| **`P2-01`** | P2 | `src/proof/types.hpp:267-273` | **未解消** | `ProfileScope::CORE_V1` 下で非空 `initial_history_moves` を拒否しない（`REG-P2-01a/b` FAIL） |
| **`P3-01`** | P3 | `src/proof/sat_bound.hpp:20-21` | **未解消** | `Kind kind` / `uint32_t value` が `public` メンバのまま外部書換可能（`REG-P3-01` FAIL） |
| **`P3-02`** | P3 | `src/proof/types.hpp:562-563` | **未解消** | `parse_sfen_checked` が SFEN 手番の大文字 `"B"` / `"W"` を受理（`REG-P3-02a/b` FAIL） |
| **`2B-01`** | P1 | `src/proof/cert_json.cpp:534-544` | **未解消（GMN-00 裁定待ち）** | 全証明書種別で `path_dependent` を必須としており、生 JSON `NAT-01` が `INVALID / MALFORMED_HEADER_OR_SFEN` で失敗（TASK-20 参照） |

---

## 2. 固定コミット `9a94a0a` 上の全スイート再実測結果（判定一致・失敗理由一致を分離集計）

ビルド条件: `clang++ -std=c++20 -O2 -Wall -Wextra -Wpedantic`（単体テストは `-fsanitize=address,undefined` 有効）。

| テストスイート | 入力形態 | 総件数 | 判定一致 (`status_match`) | 失敗理由一致 (`reason_match`) | 実測詳細・不一致内訳 |
|---|---|---:|---:|---:|---|
| **`tests/test_phase2a.cpp`**（同梱） | C++ API | — | ALL PASS | ALL PASS | ASan/UBSan クリーン |
| **`tests/test_phase2b.cpp`**（同梱：47 件＋オラクル差分 10 件＋構造試験） | C++ ハーネス（`VerifyLimits` 注入あり） | 47 + 10 | **47/47**, **10/10** | **47/47**, **10/10** | ASan/UBSan クリーン |
| **GMN-04 `test_phase2a_independent_audit.cpp`** | C++ API（無改変） | 33 | **18 / 33** | — | FAIL 15 件：`P2-01`×2, `P2-02`（3 引数 API）×10, `P3-01`×1, `P3-02`×2。`SAT-01..10` は 10/10 PASS |
| **同梱 47 件（`docs/phase2_adversarial_dataset/manifest.json`）** | 無加工生 JSON（既定 `VerifyLimits`） | 47 | **42 / 47** | **42 / 47** | 差分 5 件：`ADV-10A..D`×4（テスト毎の `VerifyLimits` 注入前提のため既定値では `VALID`）、`ADV-08D`（`INVALID/BOUND_VIOLATION` vs 期待 `UNKNOWN/VERIFY_BOUND_OVERFLOW`） |
| **GMN-04 敵対的 61 件（`kagero-tsume-adv/.../manifest.json`）** | 無加工生 JSON（アダプタなし） | 61 (`confirmed=60`, `open=1`) | **51 / 61** | **9 / 61** | 旧スキーマ（`claim_scope` / `defender_hand_mode` 欠落）のため 52 件がヘッダ解析段階で `INVALID/MALFORMED_HEADER_OR_SFEN` となる。**判定一致のみ見ると 51/61 に見えるが、失敗理由一致は 9/61**（アダプタ経由の理由一致検証が別途必要） |
| **GMN-04 ネイティブ直接 10 件（`NAT-01..08`, `NAT-BE-01/02`）** | 無加工生 JSON（アダプタなし） | 10 | **9 / 10** | **9 / 10** | 唯一の不一致は `NAT-01`（`2B-01`）。D1（`NAT-BE-01`）・D2（`NAT-BE-02`）は判定・理由とも完全一致 |

---

## 3. 変異テスト整合（基本 28 変異体・拡張 35 変異体）と未実測の明示

GMN-04 `be82218:docs/phase2_adversarial_dataset/stage2b_mutant_registry.json` と突合した変異テスト状況を以下に示す。

| 区分 | 変異体総数 | 参照検証器（Python, `fe41c063`） | C++ 実装 `9a94a0a` への実測 | 未実測 / 未検出の内訳 |
|---|---:|---:|---:|---|
| **基本 27 変異体**（`M01`〜`M09`） | 27 | **27 / 27 Kill**（`REF-PASS`、IUT 根拠ではない） | **0 / 27（未実測）** | C++ ソースへの変異注入ハーネス未実行 |
| **基本 28 変異体**（上記 27 + `M10_SKIP_BE_NOT_MATED` 等 TASK-13 構成） | 28 | — | **0 / 28（未実測）** | 同上 |
| **拡張 35 変異体**（基本 27 + 新規 8：`M10`×2, `M11`×2, `M12`×2, `M13`×2） | 35 | — | **0 / 35（未実測）** | 新規 8 変異体のうち **`M12_SKIP_CORE_V1_EMPTY_HIST`** は `P2-01` 未解消のため現時点で生存（未検出）確定。`M12_CONFLATE_PSTART_ATTACKER` は 3 引数 API 経路で生存 |

### 3.1 新規 8 変異体（`be82218`）の登録確認

1. `M10_SKIP_BE_NOT_MATED`（Killer: `NAT-BE-01`）— `9a94a0a` は `NAT-BE-01` 検出済（C++ 変異注入は未実測）
2. `M10_SKIP_BE_TERM_ORDER`（Killers: `NAT-BE-01`, `ADV-01E`）— 未実測
3. `M11_SKIP_EVAL_ORDER_VER_FIRST`（Killer: `NAT-07`）— `9a94a0a` は `NAT-07` 検出済（変異注入は未実測）
4. `M11_SKIP_UNKNOWN_FIELD_REJECT`（Killer: `NAT-04`）— `9a94a0a` は `NAT-04` 検出済（変異注入は未実測）
5. `M12_SKIP_CORE_V1_EMPTY_HIST`（Killers: `REG-P2-01a`, `REG-P2-01b`）— **`P2-01` 未解消のため現時点で未検出確定**
6. `M12_CONFLATE_PSTART_ATTACKER`（Killers: `REG-P2-02a/b`, `MAT-09..16`）— **3 引数 API 経路で未解消**
7. `M13_ALLOW_MISSING_HEADER_FIELDS`（Killers: `NAT-02`, `NAT-03`, `NAT-05`）— `9a94a0a` は全 3 件検出済（変異注入は未実測）
8. `M13_ALLOW_MALFORMED_DAG_OR_JSON`（Killers: `NAT-08`, `ADV-11D`, `ADV-11G`）— `NAT-08` 検出済（変異注入は未実測）

---

## 4. Stage 2A / 2B 最終受入判定と解除条件（HOLD 維持）

現時点の `9a94a0a` は中核アルゴリズム（DAG 検証、案 1 `SatBound`、厳格 JSON パース、同梱 47 件＋オラクル差分 10 件）で高い完成度に達しているが、以下の未解消・未実測事項が残るため **Stage 2A / 2B ともに受入 `HOLD` を維持**する。

### 解除に必要な残件（優先度順）
1. **GMN-00 正式裁定コミット（TASK-19）**: `SatBound` 案 1 の正本仕様（`docs/PROOF_MODEL.md` §4.2, `docs/PHASE2_FREEZE_READINESS.md` §3）への反映と、`2B-01`（`path_dependent` 案 A / 案 B）の裁定確定。
2. **Stage 2A 残存 3 件（+ `P2-02` API 整理）の解消**: `P2-01`（`CORE_V1` 非空履歴拒否）、`P3-01`（`SatBound` カプセル化）、`P3-02`（大文字 `"B"`/`"W"` 拒否）、および `parse_sfen_checked` における `attacker` と `expected_turn` の明確分離により、GMN-04 `test_phase2a_independent_audit.cpp` を **33/33 PASS** とすること。
3. **ネイティブ直接 10 件の完全一致**: `2B-01` 裁定・修正後に `NAT-01..08`, `NAT-BE-01/02` で **判定一致 10/10・失敗理由一致 10/10** を達成すること。
4. **C++ 実装に対する拡張 35 変異体の実測（35/35 Kill）**: 参照検証器（Python）ではなく、固定コミット上の C++ `verifier.cpp` / `cert_json.cpp` / `types.hpp` に対する変異テストを実測完了すること。
5. **未決事項の明示管理**: `ADV-05F`（`open=1`）は現行どおり非公式ゲート（監視対象）として隔離維持する。
