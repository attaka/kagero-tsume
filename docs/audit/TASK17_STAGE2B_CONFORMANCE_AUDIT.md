# TASK-17：Stage 2B 独立適合性検証報告書

- **作成担当**: GMN-03（相互運用・適合性検証責任者・自己承認禁止）
- **提出先**: 主任エージェント（GMN-00）
- **検証対象**: `feat/phase2b-independent-verifier` 作業ツリー（**未コミット**：`src/proof/verifier.hpp`, `src/proof/verifier.cpp`, `src/proof/cert_json.cpp`, `src/proof/types.hpp`）
- **ビルド条件**: `clang++ -std=c++20 -O2 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined`（警告 0・ASan/UBSan エラー 0、`DfPnSolver`/TT 非リンクの独立バイナリ）

---

## 1. 独立実測サマリ（実測済み・不一致・未実測の厳密区分）

| テストスイート | 総件数 | 一致（PASS） | 不一致（FAIL） | ステータス・注記 |
| --- | ---: | ---: | ---: | --- |
| **GMN-00 正本 `b4d88dc`（生 JSON）** | 47 | **47** | **0** | **100% PASS**（`tests/test_phase2b.cpp` および独立ランナー双方で確認） |
| **GMN-04 `fe41c063`/`be82218`（最小ヘッダ＋`path_dependent` 補完）** | 61 | **61** | **0** | **100% MATCH**（`ADV-05F`, `ADV-06A`, `ADV-08D` 含む全件一致） |
| **GMN-01 `cb5f478` `BOUNDARY_SB_01/02`（`_audit_note` 除去＋`path_dependent` 補完）** | 2 | **2** | **0** | D1=`INVALID(INVALID_TERMINAL)`、D2=`VALID(NONE, lb=1)` 実測確認 |
| **GMN-04 `be82218` `NAT-01..08` + `NAT-BE-01`（生 JSON・無加工）** | 9 | **8** | **1**（＋理由不一致 1） | **`NAT-01` FAIL**（期待 `VALID` → 実測 `INVALID: MALFORMED_HEADER_OR_SFEN`）、**`NAT-BE-01` 理由不一致**（期待 `INVALID_TERMINAL` → 実測 `MALFORMED_HEADER_OR_SFEN`） |
| **28 変異体（C++ 本体変異テスト）** | 28 | **0（未実測）** | — | **全面未実測**（Stage 2B コミット固定＋C++ 変異ハーネス未実行） |

---

## 2. 重点監査 5 領域の実測評価

1. **評価順序（4 段階評価順）**:
   - `NAT-07`（未知 `format_version` ＋未知フィールド＋不正 SFEN 同時投入）に対し **`UNKNOWN (UNSUPPORTED_FORMAT_VERSION)`** を返却（Step 1 最優先を実測確認）。
   - `NAT-04`（未知フィールド混入）に対し **`INVALID (MALFORMED_HEADER_OR_SFEN)`**、`NAT-06`（`explicit`）に対し **`UNKNOWN (UNSUPPORTED_PROFILE)`** を返却確認。
2. **`SatBound` および算術オーバーフロー**:
   - `BOUNDARY_SB_01`（D1）で **`INVALID (INVALID_TERMINAL: BOUND_EXHAUSTED on MATED/non-check position)`**、`BOUNDARY_SB_02`（D2）で **`VALID (lb=1)`** を実測確認。
   - `ADV-08D`（`simulate_sat_bound_overflow = true`）で **`UNKNOWN (VERIFY_BOUND_OVERFLOW)`**、`ADV-08E`（ヘッダ `UINT32_MAX`）で **`INVALID (MALFORMED_HEADER_OR_SFEN)`** を実測確認。
3. **`ContractA` 隔離（`REC-03`）**:
   - `ADV-05F`: `KAGERO_INTERNAL` → **`VALID (NONE)`**、`CORE_V1` → **`UNKNOWN (UNSUPPORTED_PROFILE)`**。
   - `ADV-06A`: `KAGERO_INTERNAL` → **`INVALID (INVALID_TERMINAL)`**、`CORE_V1` → **`UNKNOWN (UNSUPPORTED_PROFILE)`**。
   - 両スコープで隔離契約と完全一致。
4. **未知バージョン（`ADV-11A`）**:
   - `UNKNOWN (UNSUPPORTED_FORMAT_VERSION, exit 2)` を実測確認。
5. **TCB 境界**:
   - `src/proof/` 全 6 ファイルの `#include` は C++ 標準ライブラリおよび `src/proof/` 内ヘッダのみ。`DfPnSolver`/TT 依存ゼロを確認。

---

## 3. 検出した不一致・未解決事項（Stage 2B 正式受入ブロッカー）

| ID | 重大度 | 内容 | 推奨対応 |
| --- | --- | --- | --- |
| **`2B-01`** | **P1（スキーマ不一致）** | `cert_json.cpp` が全ノードに `"path_dependent"` フィールドを必須要求しているため、`"path_dependent"` を省略した正当なネイティブ `mate` 証明書 **`NAT-01` が `INVALID (MALFORMED_HEADER_OR_SFEN)` で誤拒否**され、**`NAT-BE-01` が `INVALID_TERMINAL` に到達せず構文エラーで止まる**。 | GMN-00 にて `CERTIFICATE_FORMAT.md` のノードスキーマ（`path_dependent` は全ノード必須か、`value_lower_bound` 以外では省略時 `false` か）を確定し、`cert_json.cpp` と `NAT-*` の双方を一致させること。 |
| **`2B-02`** | **P1（未固定）** | Stage 2B 実装（`verifier.hpp/cpp`, `cert_json.cpp`, `tests/test_phase2b.cpp`）は作業ツリー上のみであり、コミット未固定。 | Stage 2B コミット固定後に最終 SHA 基準で全件再実測すること。 |
| **`2B-03`** | **P1（未実測）** | **28 変異体（GMN-04 27 種＋TASK-07 1 種）の C++ 本体変異テストが未実測**（0/28）。また GMN-04 拡張 35 変異体との突合も未実行。 | Stage 2B コミット固定後に C++ 本体で 28/28（および 35/35）100% 殺傷を実測すること。 |

**総合判定**: Stage 2B の検証コア品質は極めて高い（47/47 + 61/61 + D1/D2 実測一致）が、**`2B-01`（`NAT-01` 不一致）・`2B-02`（未コミット）・`2B-03`（28 変異体未実測）のため現時点では「条件付き保留（HOLD）」**とする。
