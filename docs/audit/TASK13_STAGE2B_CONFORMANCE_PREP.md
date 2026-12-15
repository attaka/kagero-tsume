# TASK-13：Stage 2B 適合性検証準備報告書

- **作成担当**: GMN-03（相互運用性・仕様整合性 独立監査責任者）
- **提出先**: 主任エージェント（GMN-00）
- **成果物**: 再現可能実行マニフェスト [conformance_manifest_v1.json](file:///Users/ataka/kagero-tsume/docs/audit/conformance_manifest_v1.json)（スキーマ `kagero.conformance_manifest.v1`）

---

## 1. 統合実行マニフェストの構成（実測済み vs 未実測の厳密分離）

`docs/audit/conformance_manifest_v1.json` に、GMN-00 `b4d88dc`（47 ケース）∪ GMN-04 `fe41c063`（61 ケース）の ID 衝突・重複解消済み **63 ケース** に TASK-07 新設識別ケース **`CONF-02G-BE-MATED`**（1 ケース）を加えた **全 64 ケース** と **全 28 変異体** を機械可読形式で固定した。

| 指標 | 参照検証器（GMN-04 `fe41c063` Python）での実測状況 | Stage 2B C++ 本体（`src/proof/verifier.cpp`）での実測状況 |
| --- | --- | --- |
| **適合性ケース（全 64 件）** | GMN-04 収録 61 件中 `confirmed` 52 件・`provisional` 8 件・`open` 1 件を実測済み。GMN-00 専用 2 件（`CONF-08E-HEADER`, `CONF-11F-SCOPE`）は仕様定義済み、`CONF-02G-BE-MATED` は Lean 4 / TASK-07 理論証明済み（未生成）。 | **0 / 64 件（全面未実測・Stage 2B 実装待ち）** |
| **変異体テスト（全 28 種）** | **27 / 27 種（100.0%）KILLED** 実測済み（`fe41c063`）。新設 1 種（`M02_SKIP_BOUND_EXHAUSTED_MATED`）は未実測。 | **0 / 28 種（全面未実測・Stage 2B 実装待ち）** |

> **厳守事項**: 参照検証器（Python）の合格をもって Stage 2B C++ 本体の合格とみなすことを厳禁とする。`conformance_manifest_v1.json` 内のすべての項目は `reference_verifier_status` と `stage2b_cpp_status` を独立フィールドで管理している。

---

## 2. Stage 2B 重点監査 4 領域と必須検証ケース

Stage 2B 実装（`verifier.hpp`, `verifier.cpp`, `cert_json.cpp`）完了後、以下の 4 領域を最優先で独立監査する。

| 重点領域 | 対象ケース（正規 ID） | 対象変異体 | 重点確認ポイント |
| --- | --- | --- | --- |
| **1. `SatBound` 下界・飽和境界** | `CONF-BASE-03`, `CONF-02G-BE-MATED`, `CONF-03D-EMPTY-ALL`, `CONF-08C`, `CONF-08D-OVERFLOW`, `CONF-08E-HEADER`, `CONF-11H`, `CONF-11I` | `M02_ALLOW_EMPTY_ATTACK_ALL`, `M02_SKIP_BOUND_EXHAUSTED_MATED`, `M07_ALLOW_OVERFLOW_U32`, `M07_ALLOW_NEGATIVE_BOUND`, `M08_SKIP_LB_CHECK` | ・玉方 `BOUND_EXHAUSTED` で `Legal_def != ∅` 必須<br>・`sat_add1(MAX_FINITE)` → `UNKNOWN (VERIFY_BOUND_OVERFLOW)`<br>・ヘッダ `d == UINT32_MAX` → `INVALID (MALFORMED_HEADER_OR_SFEN)` |
| **2. 未知バージョン・JSON 構文** | `CONF-11A`, `CONF-11F-JSON`, `CONF-11F-SCOPE`, `CONF-11B`, `CONF-11C`, `CONF-11G`, `CONF-11J` | `M09_IGNORE_VERSION`, `M09_IGNORE_CLAIM`, `M09_IGNORE_KING_MODE`, `M09_IGNORE_DUP_NODE_ID`, `M03_SKIP_PIECE_CONSERVATION` | ・未知 `format_version` は `UNKNOWN (exit 2)`<br>・`kagero.cert.v2` に未知フィールドがあっても Stage 1 で `UNKNOWN` を優先返却（`2A-02`） |
| **3. `ContractA` 隔離と互換** | `CONF-05F`, `CONF-06A`, `CONF-05A..05G` | `M04_SKIP_MATE_REVISIT`, `M04_IGNORE_PREFIX_HIST`, `M04_SKIP_PATH_DEP_CHECK` | ・`ProfileScope::CORE_V1`: `ContractA` → **`UNKNOWN (UNSUPPORTED_PROFILE)`**<br>・`ProfileScope::KAGERO_INTERNAL`: `CONF-05F = VALID`, `CONF-06A = INVALID`、線形最適化禁止 |
| **4. 4 段階評価順序・予算** | `CONF-11A`, `CONF-10A..10E`, `CONF-11E` | `M09_ALLOW_FORBIDDEN_KIND`, `M09_IGNORE_BUDGET` | ・(1) JSON 構文・`format_version` → (2) 未知フィールド・`profile` → (3) ヘッダ・SFEN・`claim_scope`・`bound_plies` → (4) DAG・規則・局面遷移<br>・予算 4 種（ノード/メモリ/時間/外部停止）がすべて `UNKNOWN` |

---

## 3. Stage 2B 適合性実行手順（再現プロトコル）

1. Stage 2B 独立検証器バイナリ（`DfPnSolver`/TT 非リンク、`clang++ -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined`）をビルドする。
2. `docs/audit/conformance_manifest_v1.json` を入力として全 64 ケースを `ProfileScope::CORE_V1` および `ProfileScope::KAGERO_INTERNAL` の双方で実行し、全ケースの `status`・`failure_kind`・終了コード（`0/1/2`）を照合する。
3. 28 変異体の各単一欠陥トグル（またはテストハーネス変異ビルド）を実行し、**28/28（100.0%）KILLED**・偽受入 0 件を実測記録する。
4. 全項目合格後、`stage2b_cpp_status` を `MEASURED_PASS` へ更新した監査記録を GMN-00 へ提出する。
