# TASK-16：Stage 2A 最終受入監査報告書

- **作成担当**: GMN-03（相互運用・適合性検証責任者）
- **提出先**: 主任エージェント（GMN-00）
- **監査対象**: `d93fdc5`（Stage 2A 固定コミット）＋ `feat/phase2b-independent-verifier` 作業ツリー未コミット修正（`src/proof/types.hpp` `2A-01`）＋ GMN-04 `be82218` 指摘（`P2-01`, `P2-02`, `P3-01`, `P3-02`）

---

## 1. Stage 2A 最終受入判定

- **判定**: **HOLD（条件付き保留 — 最終受入未完了）**
- **理由**:
  1. `2A-01`（`P2-02`: `attacker` と `expected_turn_override` の分離）は作業ツリー上の `src/proof/types.hpp` で技術修正済みかつ独立 8 グループ回帰全合格を確認したが、**依然として未コミット（固定前）**である。
  2. GMN-04 `be82218` が検出した他の 3 件の Stage 2A 指摘（`P2-01`, `P3-01`, `P3-02`）が `d93fdc5` および現作業ツリー上で未解決のまま残存している。

---

## 2. 8 グループ回帰再実測結果（`2A-01` 作業ツリー修正版）

独立バイナリ（`clang++ -std=c++20 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined`）で再実測した結果：

| グループ | 検証対象 | 実測結果 |
| --- | --- | --- |
| `HIST-REG-01`〜`02` | 空履歴（0 手）・偶数長履歴（2 手）単玉 | **PASS** |
| `HIST-REG-03`〜`04` | 奇数長履歴（1 手）単玉・双玉正常（`expected_turn_override = WHITE`, `attacker = BLACK`） | **PASS** |
| `HIST-REG-05` | 奇数長履歴 双玉・非手番玉王手放置 | **PASS**（`INVALID: MALFORMED_HEADER_OR_SFEN`） |
| `HIST-REG-06` | 不正履歴（手番不一致） | **PASS**（`INVALID: MALFORMED_HEADER_OR_SFEN`） |
| `HIST-REG-07` | 第 5 引数省略後方互換 | **PASS** |
| `HIST-REG-08` | `VerifyBudget` 既定安全性（`simulate_sat_bound_overflow == false`） | **PASS** |

---

## 3. 既存未解決監査指摘の棚卸し（Stage 2A 最終受入条件）

| 指摘 ID | 重大度 | 検出元 | 現況（`d93fdc5` + 作業ツリー） | 最終受入のための必須対応 |
| --- | --- | --- | --- | --- |
| **`2A-01` / `P2-02`** | **P2** | GMN-03 / GMN-04 | 作業ツリーで技術修正済み・**未コミット** | コミット固定＋`tests/test_phase2a.cpp` へ `HIST-REG-01..08` 編入後に再実測。 |
| **`P2-01`** | **P2** | GMN-04 `be82218` | **未修正**（`validate_header_metadata` が `ProfileScope::CORE_V1` で非空 `initial_history_moves` を `UNKNOWN (UNSUPPORTED_PROFILE)` とせず受理） | `CORE_V1` で非空履歴を `UNKNOWN` とするか許容するかを GMN-00 裁定し、必要に応じ `types.hpp` を修正。 |
| **`P3-01`** | **P3** | GMN-04 `be82218` | **未修正**（`SatBound` の `kind`/`value` が `public` メンバで外部書換可能） | `kind`/`value` を `private` 化し getter のみ公開（破壊防止）。 |
| **`P3-02`** | **P3** | GMN-04 `be82218` | **未修正**（`parse_sfen_checked` が大文字手番 `"B"`/`"W"` を受理） | 厳格 SFEN 規則に従い小文字 `"b"`/`"w"` のみ受理へ制限。 |
| **`2A-03`（留意）** | Info | GMN-03 | `VerifyBudget::simulate_sat_bound_overflow` 追加 | テストハーネス専用とし本番 CLI 非露出を維持。 |

上記 `2A-01` のコミット固定と `P2-01` / `P3-01` / `P3-02` の処置（修正または GMN-00 による仕様上の明示免除裁定）完了をもって、Stage 2A の最終受入可否を再判定する。
