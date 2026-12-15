# TASK-54：固定コミット `5e590b6` に対する敵対的境界値・飽和算術・下界閾値・健全性／完全性検証

- **監査対象**: `/Users/ataka/kagero-tsume` コミット `5e590b683ff50397d46227723490590c643604e2`
- **監査担当**: GMN-01（独立数学監査担当）
- **作成日**: 2026-12-16（JST）

---

## 1. 境界値・飽和算術の検証結果

### 1.1 `SatBound` 飽和算術（`src/proof/sat_bound.hpp`）
- **表現域**: `Finite(v)` は $0 \le v \le \text{MAX\_FINITE} = 2^{32} - 2 = 4294967294$。`SatBound::finite(UINT32_MAX)` は `std::nullopt` を返し、`kind_` / `value_` は `private` カプセル化されている（`REG-P3-01` `[実測済み]`）。
- **オーバーフロー非昇格（`[証明済み]`・`[実測済み]`）**:
  - `sat_add1(Finite(MAX_FINITE))` は `overflow = true` を返し、決して `Infinite` へ昇格しない（`SAT-05` で無模擬実測済み）。
  - `verifier.cpp` は `add_res.overflow == true` で即座に `UNKNOWN / VERIFY_BOUND_OVERFLOW` を返す。
  - `sat_add1(Infinite)` は `overflow = false, Infinite` を返す（`SAT-06`）。
- **比較・閾値**:
  - `meets_lower_bound(proven_lb, d)` は `d > MAX_FINITE` に対して（`proven_lb == Infinite` でも）`false` を返し、`validate_header_metadata` でも `d > MAX_FINITE` を `INVALID / MALFORMED_HEADER_OR_SFEN` で事前拒否する（`SB-LB-U32MAX` `[実測済み]`）。

### 1.2 `value_upper_bound`・`value_lower_bound`・`d=0` 境界（`[実測済み]`）
`audit_probe_5e590b6`（19 件・ASan/UBSan）にて全件期待通り動作することを確認した：
- `value_lower_bound`: `d = 0`（`BOUND_EXHAUSTED` 根）→ 攻方手番・`NO_CHECKS` 局面含め `VALID`（`proven_lb = Finite(0)`）、`d = 1` → `INVALID / BOUND_VIOLATION`、`d = MAX_FINITE`（`NO_CHECKS` 葉）→ `VALID`、`d = UINT32_MAX` → `INVALID / MALFORMED_HEADER_OR_SFEN`。
- `value_upper_bound`: `U = 0, 2, UINT32_MAX - 1`（偶数）, `UINT32_MAX` → `INVALID / MALFORMED_HEADER_OR_SFEN`、最大奇数 `U = UINT32_MAX - 2`（`4294967293`）→ `VALID`。
- `REPETITION` 葉境界: 空初期履歴根への `REPETITION` 葉 → `INVALID / INVALID_TERMINAL`、4 手循環初期履歴根への `REPETITION` 葉 → `VALID`（`Infinite`）。

---

## 2. 健全性（Soundness）と完全性（Completeness）の混同有無監査

| 項目 | 健全性（Soundness） | 完全性（Completeness） | 混同の有無・隔離状態 |
|---|---|---|---|
| **SatBound 案 1 (`ValueLowerBound`)** | **`[証明済み]`**: `VALID` なら $\neg W_d^{\mathrm{pos}}(P_0)$ が必ず成立（`thm_17_guarded_lb_root_soundness`） | 有限深さ打ち切り・`MAX_FINITE` 上限により不完全（表現超過は `UNKNOWN / VERIFY_BOUND_OVERFLOW`） | 混同なし。`Finite(MAX_FINITE)` 超過を `Infinite` に丸めず `UNKNOWN` 隔離。 |
| **`NoMateCertificate`** | **`[証明済み]`**: `VALID` なら無制限不詰み（`thm_08_nomate_soundness`） | 位置不変閉戦略のみ受理するため、履歴条件付き不詰み（`THM-01` / `ADV-05D`）には不完全 | 混同なし。非空履歴の `no_mate` を `INVALID` 拒否し、`REPETITION` 葉も禁止。 |
| **`ADV-08D`（`simulate_sat_bound_overflow`）** | `sat_add1(MAX_FINITE)` 本体のオーバーフロー検出は `SAT-05` で無模擬検証済み | $2^{32}-1$ 節点 JSON が物理構築不能なためテストハーネスで予算注入 | 混同なし。`ACTING_LEAD_STAGE2AB_FIX_AND_MUTATION_REPORT` §2.2 で非注入 42 件と注入 5 件が明示分離されている。 |
| **`ATTACK_ALL` 空分岐** | 空分岐禁止により空虚真を排除（`MISSING_BRANCH`） | 合法王手 0 件局面は `NO_CHECKS` 葉で表現（完全性損失なし） | 混同なし。 |
