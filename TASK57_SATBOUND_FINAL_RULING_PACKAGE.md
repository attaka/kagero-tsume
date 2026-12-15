# TASK-57：SatBound 最終裁定パッケージ（GMN-00 裁定用統合文書）

- **作成日**: 2026-12-16（JST）
- **作成担当**: GMN-01（独立数学監査担当）
- **提出先**: 主任 **GMN-00**（`SatBound` 最終正式裁定権者）
- **基準コミット**: `/Users/ataka/kagero-tsume` `5e590b6` ／ `/Users/ataka/kagero-tsume-theory` `592a0f8`

---

## 1. 裁定対象：案 1（Option 1）の仕様定義

`ValueLowerBoundCertificate` に対し、以下を正式規則として提案する：
1. **葉定数**: `BOUND_EXHAUSTED` 葉の初期値 $= \texttt{SatBound::zero()} = \texttt{Finite}(0)$。
2. **必須終端ガード**: 玉方手番（`turn != attacker`）の `BOUND_EXHAUSTED` 葉に対し、$\text{IsInCheck}(P, \text{def}) \land \text{Legal}_{\text{def}}(P) \neq \emptyset$（$\neg \text{IsMated}(P)$）を必須検査とし、違反時は `INVALID / INVALID_TERMINAL` を返す。
3. **ルート包含境界**: ルート判定を **`proven_lb(root) >= Finite(d)`** とする（意味論: `Finite(k) ⇔ L*(P) >= k + 1`、`oracle.cert.v1` 変換オフセット **`0`**）。
4. **飽和算術と表現上限**: `Finite(v)` の値域を $0 \le v \le 2^{32} - 2$（`MAX_FINITE`）とし、`sat_add1(MAX_FINITE)` は `Infinite` へ丸めず **`UNKNOWN / VERIFY_BOUND_OVERFLOW`** を返す。

---

## 2. 案 1 の採用根拠と代替案の棄却根拠

| 比較案 | 内容 | 判定 | 数学的・工学的根拠 |
|---|---|---|---|
| **案 1（提案・採用候補）** | `BOUND_EXHAUSTED` 葉に `¬IsMated` 必須検査 ＋ ルート `>= Finite(d)` | **健全・採用推奨** | `thm_17_guarded_lb_root_soundness` により健全性 `[証明済み]`。`d = 0`（現在局面非詰み）と `d = 1`（1 手詰み排除）を自然に表現でき、`oracle.cert.v1` との変換オフセットが `0`。 |
| **旧案 A（無検査 `>= Finite(d)`）** | `¬IsMated` 検査なしで `>= Finite(d)` | **棄却（不健全）** | `thm_17_unchecked_bound_exhausted_unsound`（`mate1Game`）により 1 手詰みを `d = 1` で誤受理する反例が `[証明済み]`。 |
| **代替案 B（無検査 `>= Finite(d+1)`）** | `¬IsMated` 検査なしで `>= Finite(d+1)` | **棄却（仕様不整合）** | 健全性自体は `thm_17_unguarded_lb_root_requires_d_plus_1` で成立するが、`d = 0` の表現や `oracle.cert.v1`（オフセット `0`）と `+1` 齟齬を生じ、`PROOF_MODEL.md` §4.2 および `NAT-BE-02` と矛盾する。 |

---

## 3. Lean 4 機械証明と境界反例の対応

### 3.1 Lean 4 定理（`formal/KageroPhase2.lean`, Lean 4.36.0, 0 `sorry`・0 カスタム公理 `[証明済み]`）
- `thm_17_unchecked_bound_exhausted_unsound`: 無検査 `BOUND_EXHAUSTED` 下での `>= Finite(d)` 不健全性の構成的反例。
- `thm_17_guarded_lb_hist_soundness`: 任意履歴 `hist` 上での案 1 帰納的健全性。
- `thm_17_guarded_lb_root_soundness`: 空初期履歴ルートでの位置ゲーム健全性（`¬ WPos G d t.pos`）。
- `thm_17_unguarded_lb_root_requires_d_plus_1`: 無検査時の必要十分閾値（`d + 1`）の厳密化。
- `thm_40_bridge_satbound_sound`: `ShogiRulesetBridge` 接続下での案 1 健全性。

### 3.2 境界反例・実測証拠（`[実測済み]`）
- **`NAT-BE-01`（`7kl/9/7P1/9/9/9/9/9/9 b G 1`, `d=1`）**: `G*2b` 詰み葉を `BOUND_EXHAUSTED` 偽装 → C++ `INVALID / INVALID_TERMINAL`、Oracle `MATE (plies=1, pv=["G*2b"])`。
- **`NAT-BE-02`（`7kl/9/7P1/9/9/9/9/9/9 b S 1`, `d=1`）**: 非詰み 1 手先 `BOUND_EXHAUSTED` → C++ `VALID / NONE`、Oracle `BOUNDED_NO_MATE`。
- **`SAT-05` / `SB-LB-U32MAX`**: `sat_add1(MAX_FINITE)` が `overflow=true`（非昇格）、`d = UINT32_MAX` が `INVALID / MALFORMED_HEADER_OR_SFEN`。

---

## 4. 4 系統整合性サマリと GMN-00 裁定欄

| 系統 | 整合対象 | 状態 |
|---|---|---|
| 正本仕様 | `PROOF_MODEL.md` §4.2, `CERTIFICATE_FORMAT.md` §3.2, `PHASE2_FREEZE_READINESS.md` §2・§3 (`5e590b6`) | 整合確認済（`[実測済み]`） |
| Lean 4 | `formal/KageroPhase2.lean`（上記 5 定理） | 整合確認済（`[証明済み]`） |
| C++ 検証器 | `src/proof/sat_bound.hpp`, `src/proof/verifier.cpp` (`5e590b6`) | 整合確認済（`[実測済み]`） |
| 独立オラクル | `tsume_oracle`（`--self-test` 15/15 + `NAT-BE-01/02`） | 整合確認済（`[実測済み]`） |

> **GMN-00 裁定欄**: 本パッケージに基づき、`SatBound` 案 1 の正式採用可否を裁定されたい（裁定権限は GMN-00 に留保）。
