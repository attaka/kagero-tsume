# PHASE2A_INDEPENDENT_AUDIT — Stage 2A (`fd690fb`) 独立受入監査報告

- **監査担当**: GMN-04（Phase 2 実装独立受入監査責任者）
- **提出先**: 主任 GMN-00
- **監査日時**: 2026-12-16（JST）
- **監査対象**: ブランチ `feat/phase2a-proof-types` コミット **`fd690fbd33af5666ed69b32d5eaa02f8e870cc96`**
  - `src/proof/board_key.hpp`（130行）
  - `src/proof/sat_bound.hpp`（89行）
  - `src/proof/types.hpp`（633行）
  - `tests/test_phase2a.cpp`（313行）
- **基準仕様**: 正式凍結仕様 `b4d88dc8be74c35c0d031b3e0f5e3eceb0409e25`（凍結記録 `5faf988`）
- **受入判定**: **`REJECT`**（**P0: 0 / P1: 0 / P2: 2 / P3: 2**）
- **区分**: 本体 Stage 2A 実装に対する **`IUT` 独立監査**（`REF-PASS` と厳密分離。本体 `src/` への介入・修正は一切未実施）

---

## 1. 監査サマリと合否根拠

Stage 2A の基盤設計（`ExactBoardKey` 98バイト無パディング完全一致比較、`SatBound` 飽和非昇格、`VerificationFailureKind` 13+8 種マッピング、`PRE-03a` 駒保存則・打ち歩/行き所のない駒/二歩/非手番王手検査）は全体として高品質であり、付属単体テスト `tests/test_phase2a.cpp` は `clang++ -std=c++20 -Wall -Wextra -Wpedantic -fsanitize=address,undefined` で警告 0・ASan/UBSan エラー 0 で通過した。

しかし、独立再現テストにより **Stage 2B / 2F のプロファイル分離および非空履歴受理を直接破綻させる P2 欠陥 2 件** を検出したため、Stage 2A ゲートは **`REJECT`** とし、修正後の再監査を要求する。

---

## 2. 検出欠陥一覧（P0〜P3）

| ID | 重要度 | 対象箇所 | 欠陥概要 | 影響 |
|---|---|---|---|---|
| **`P2-01`** | **P2（Blocking）** | `src/proof/types.hpp:313-336` (`validate_header_metadata`) | `ProfileScope::CORE_V1` で非空 `initial_history_moves` を `UNKNOWN (UNSUPPORTED_PROFILE)` として拒否せず **`VALID`** を返却する | `core.v1`（空接頭辞必須・ゲート A/B 境界）の Fail-Closed 契約違反。Stage 2F 相互運用テストで破綻 |
| **`P2-02`** | **P2（Blocking）** | `src/proof/types.hpp:396-548` (`parse_sfen_checked`) | `expected_attacker` が「攻方色（単玉配置・`remaining` 補完基準）」と「`initial_sfen` 時点の手番（`key.turn`）」を兼務しており、奇数手の `initial_history_moves`（$P_{\text{start}}$ 手番が玉方、$P_0$ 手番が攻方）が `MALFORMED_HEADER_OR_SFEN` で誤拒否される | `CERTIFICATE_FORMAT.md` §2（`initial_sfen` は $P_{\text{start}}$、`attacker` は $P_0$ の手番）との不整合。Stage 2B で奇数長非空履歴の合法証明書を処理不能 |
| **`P3-01`** | **P3（推奨修正）** | `src/proof/sat_bound.hpp:19-20` (`SatBound`) | コメントで「外部から不正 `SatBound` を構築不可」と宣言し `static_assert(!std::is_aggregate_v<SatBound>)` を置いているが、`kind` / `value` が `public` のため `s.value = UINT32_MAX` で不変条件を容易に破壊可能 | 不変条件の形骸化。`kind_` / `value_` の `private` 化＋ゲッタ提供で解消可能 |
| **`P3-02`** | **P3（推奨修正）** | `src/proof/types.hpp:480-481` (`parse_sfen_checked`) | 手番トークンで大文字 `"B"` / `"W"` を受理している | 厳格 USI SFEN（小文字 `"b"` / `"w"` のみ）より緩く、不正入力テストや RT/GMN-02 との境界差になり得る |

---

## 3. 再現データおよび実測結果

以下を `/tmp` 上の独立監査ドライバから `fd690fb` のヘッダに対して直接コンパイル・実行し、全 4 件の再現を確認した。

### 3.1 `P2-01` 再現（`CORE_V1` での非空履歴誤受理）
```cpp
CertificateHeader h;
h.initial_sfen = "4k4/9/4P4/9/9/9/9/9/9 b G 1";
h.initial_history_moves = {"7g7f"};
h.claim_scope = ClaimScope::CONDITIONAL_ON_INITIAL_HISTORY;
auto r = validate_header_metadata(h, ProfileScope::CORE_V1);
```
- **実測**: `status=VALID kind=NONE`
- **期待**: `status=UNKNOWN kind=UNSUPPORTED_PROFILE`（`core.v1` は空接頭辞 `initial_history_moves.empty()` が必須）
- **修正要件**: `validate_header_metadata` のステップ (2)（`check_ruleset_support` 直後、ステップ (3) の `claim_scope` 検査前）にて `scope == ProfileScope::CORE_V1 && !h.initial_history_moves.empty()` を `UNKNOWN (UNSUPPORTED_PROFILE)` で拒否すること。

### 3.2 `P2-02` 再現（奇数長 `initial_history_moves` の $P_{\text{start}}$ 誤拒否）
```cpp
// P_start は後手番 ('w')、1手進めた P_0 が先手（攻方 BLACK）となる合法接頭辞
auto r = parse_sfen_checked("4k4/9/4P4/9/9/9/9/9/9 w G 1", Ruleset::core_v1(), Color::BLACK);
```
- **実測**: `status=INVALID kind=MALFORMED_HEADER_OR_SFEN msg="SFEN turn must match attacker"`
- **期待**: 攻方 `attacker`（単玉配置・`remaining` 補完対象）と、$P_{\text{start}}$ 時点の期待手番 `expected_start_turn`（`initial_history_moves.size() % 2 == 0 ? attacker : opp(attacker)`）を分離して受理すること。なお $P_{\text{start}}$ の「非手番玉が既に王手されていないこと」検査は `opp(key.turn)` 基準のままで整合する。

### 3.3 `P3-01` / `P3-02` 実測
- `P3-01`: `SatBound s = SatBound::zero(); s.value = UINT32_MAX;` → `s.is_valid() == false`（不変条件迂回を確認）。
- `P3-02`: `parse_sfen_checked("4k4/9/4P4/9/9/9/9/9/9 B G 1", ...)` → `status=VALID`（大文字 `"B"` 受理を確認）。

---

## 4. `SatBound` `d` / `d+1` および `ADV-06F` に関する注記（指示事項 1 連動）

- `src/proof/sat_bound.hpp:84-87` の `meets_lower_bound(proven_lb, d)` は凍結仕様 `b4d88dc:PROOF_MODEL.md` §4.2 の記述通り `proven_lb >= Finite(d)` を実装している（`d` 対 `d+1` の GMN-00 最終裁定は未発出のため、**`ADV-06F` は引き続き `provisional` 維持**とし、裁定後に再検証する）。
- **Stage 2B への健全性引継ぎ条件**: `BOUND_EXHAUSTED = Finite(0)` かつ `meets_lower_bound(proven_lb, d) := (proven_lb >= Finite(d))` が健全であるための必要十分条件は、**Stage 2B 検証器が `PROOF_MODEL.md` §2 の終端排他規則（`BOUND_EXHAUSTED` 葉では `MATED` / `REPETITION` / `NO_CHECKS` がすべて偽であること、すなわち玉方なら $\text{Legal}_{\text{def}}(P) \neq \emptyset$）を厳格強制すること**である。この検査が抜けると 1 手詰局面に対して `ValueLowerBound(d=1)` が偽受理されるため、Stage 2B 変異テストの必須確認項目として記録する。

---

## 5. Stage 2A 再監査での通過条件

1. **`P2-01` 修正**: `ProfileScope::CORE_V1` + 非空 `initial_history_moves` が `UNKNOWN (UNSUPPORTED_PROFILE)` を返すこと（単体テスト追加含む）。
2. **`P2-02` 修正**: `parse_sfen_checked` が `attacker` と `expected_start_turn`（または `initial_history_moves.size()`）を分離し、奇数長接頭辞の $P_{\text{start}}$ を正しく受理しつつ、`P_0` 手番不一致は確実に `INVALID` とすること。
3. （推奨）`P3-01`（`SatBound` メンバ非公開化）・`P3-02`（手番トークン厳格小文字化）の解消。
4. 修正コミット上で `tests/test_phase2a.cpp` が `-Wall -Wextra -Wpedantic -fsanitize=address,undefined` で全件 PASS すること。
