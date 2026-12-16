# TASK-19：SatBound 最終裁定監査報告書

- **作成日**: 2026-12-16（JST）
- **作成担当**: GMN-03（相互運用・適合性検証責任者）
- **提出先**: 主任 GMN-00
- **監査基準コミット**:
  - 正本凍結仕様（`docs/phase2-proof-spec`）: `b4d88dc8be74c35c0d031b3e0f5e3eceb0409e25`（凍結記録 `5faf988`）
  - GMN-01 理論・Lean 形式化: `206e95c` → `cb5f478` → `846f1f92c77d1bbf33659cb58a44f2a363cbad93`（`TASK26_SATBOUND_FINAL_AUDIT.md`, `formal/KageroPhase2.lean`）
  - GMN-02 独立オラクル: `9ad2e9f1bd02b73e4ba969381a3d1c1dd691a69c`（`oracle.cert.v1`）
  - GMN-00 Stage 2B C++ 実装（`feat/phase2b-independent-verifier` `HEAD`）: `9a94a0a1f67290c8f9051804ecf70bd788f19854`
  - GMN-04 敵対的・ネイティブ検証スイート: `be82218cc0ae57559c37eb982b5277b9a9475175`
- **監査結論**: **3 系統（Lean / 独立オラクル / C++ 実装）は案 1 で完全一致（3/3）。正本仕様書への GMN-00 正式裁定コミットが未確定のため、4 系統完全整合は未完（3/4 整合・1/4 裁定待ち）**。最終裁定権は主任 GMN-00 に留保する。

---

## 1. GMN-00 正式裁定コミットの確認状況

2026-12-16 時点で `kagero-tsume` の正本仕様文書（`docs/PROOF_MODEL.md`, `docs/CERTIFICATE_FORMAT.md`）は凍結コミット `b4d88dc` のままであり、**GMN-00 による `SatBound` 正式裁定補遺コミットは未実施（未コミット）**である。

- `docs/CERTIFICATE_FORMAT.md` §3 では既に `BOUND_EXHAUSTED` 葉（玉方手番）に対する `Legal_def(P) ≠ ∅`（非詰み検査）を要求している。
- 一方、`docs/PROOF_MODEL.md` §4.2 には `Finite(k) ⇔ L*(P) ≥ k + 1`（包含境界 `≥ Finite(d)` + `¬IsMated` 必須）の明示補遺が未反映であり、`docs/PHASE2_FREEZE_READINESS.md` §3 `REC-01` には旧案（`>= Finite(d + 1)`）の記述が残存している（GMN-01 `846f1f9:TASK26_SATBOUND_FINAL_AUDIT.md` §4.2 とも一致）。

---

## 2. 4 系統の意味論再突合（正本 / Lean / 独立オラクル / C++ 実装）

| 項目 | ① 正本仕様 (`b4d88dc`) | ② Lean 形式化 (`846f1f9`) | ③ 独立オラクル (`9ad2e9f`) | ④ C++ 実装 (`9a94a0a`) | 整合状態 |
|---|---|---|---|---|---|
| `BOUND_EXHAUSTED` 葉値 | `Finite(0)` | `Finite(0)` | 深さ消費残 `0` | `BOUND_EXHAUSTED_LB = SatBound::zero()` (`verifier.cpp:838`) | 4/4 一致 |
| `BOUND_EXHAUSTED` 非詰み検査 (`¬IsMated`) | `CERTIFICATE_FORMAT.md` §3 に記載、`PROOF_MODEL.md` §4.2 明示補遺待ち | `G.turn p = ATK ∨ G.isMated p = false` (`thm_17_guarded_lb_root_soundness`) | 玉方手番で合法応手なしを `MATE` 判定（`BOUND_EXHAUSTED` 不可） | `verifier.cpp:662-673` で `!is_in_check \|\| evasions.empty()` を `INVALID_TERMINAL` 拒否 | 3/3 実装・証明一致 / 正本補遺待ち |
| ルート下界判定閾値 | `>= Finite(d)`（`PROOF_MODEL.md` §4.2 補遺待ち、`FREEZE_READINESS.md` 旧記述残存） | `Finite(d) <= lbVal(T)`（案 1 健全かつ完全） | `bound_plies = d` 包含境界（オフセット `0`） | `meets_lower_bound(proven_lb[root_idx], *bound_plies)` (`verifier.cpp:941`, `>= Finite(d)`) | 3/3 一致 / 正本補遺待ち |
| `NO_CHECKS` / `REPETITION` 葉値 | `Infinite` | `Infinite` | `UNBOUNDED_NO_MATE` / 反復葉 | `SatBound::infinite()` | 4/4 一致 |
| 飽和算術・オーバーフロー | `UINT32_MAX` 予約、`Infinite` 非昇格 | `MAX_FINITE` 超過を `VERIFY_BOUND_OVERFLOW` 扱い | 整数厳密比較 | `MAX_FINITE = UINT32_MAX - 1`、`sat_add1` は `Infinite` 非昇格（`sat_bound.hpp`） | 4/4 一致 |
| `oracle.cert.v1` 変換オフセット | 未明記（補遺対象） | オフセット `0`（案 1 採用時） | 基準（オフセット `0`） | オフセット `0` | 3/3 一致 / 正本補遺待ち |

---

## 3. D1 / D2 識別反例の `9a94a0a` 上での再実測結果

固定コミット `9a94a0a` の `verify_certificate_json`（無加工の生 JSON 入力、`clang++ -std=c++20 -O2 -Wall -Wextra -Wpedantic`）および独立オラクル `9ad2e9f`（GMN-01 `846f1f9` 実測記録と突合）による再実測結果を以下に示す。

| 識別ケース | 役割（D1 / D2） | 局面・主張 | 案 1 期待結果 | 案 2 (`>= d+1`) 期待結果 | `9a94a0a` 生 JSON 実測 | 判定一致 / 理由一致 |
|---|---|---|---|---|---|---|
| **`NAT-BE-01`** | **D1（非詰み検査欠落の検出）** | 1 手詰み局面で詰み葉を `BOUND_EXHAUSTED` 偽装し `bound_plies = 1` を主張 | `INVALID` / `INVALID_TERMINAL` | `INVALID` / `BOUND_VIOLATION` | **`INVALID` / `INVALID_TERMINAL`** | **一致 / 一致** |
| **`NAT-BE-02`** | **D2（案 2 の不完全性の検出）** | 全王手に合法応手がある 1 手不詰み局面で高さ 1 の正当な `value_lower_bound`（`bound_plies = 1`） | `VALID` / `NONE` | `INVALID` / `BOUND_VIOLATION`（誤拒否） | **`VALID` / `NONE`** | **一致 / 一致** |
| **`BOUNDARY-SB-01`** | **D1（オラクル基準局面）** | `8k/9/8P/9/9/9/9/9/9 b G 1`, `bound_plies = 1`（`G*1b` が 1 手詰み） | オラクル `d=1` で `MATE` / 検証器は `INVALID_TERMINAL` | `BOUND_VIOLATION` | オラクル `MATE (plies=1, G*1b)` 確認済（`846f1f9`） | 案 1 と完全整合 |
| **`BOUNDARY-SB-02`** | **D2（オラクル基準局面）** | `8k/9/9/9/9/9/9/9/9 b G 1`, `bound_plies = 1`（全 3 王手に応手あり） | オラクル `d=1` で `BOUNDED_NO_MATE` / 検証器は `VALID` | `BOUND_VIOLATION`（誤拒否） | オラクル `BOUNDED_NO_MATE (d=1)` 確認済（`846f1f9`） | 案 1 と完全整合 |

- **実測結論**: `9a94a0a` は D1（`NAT-BE-01`）を `INVALID / INVALID_TERMINAL` で拒否し、D2（`NAT-BE-02`）を `VALID / NONE` で受理した。これは **案 1（`¬IsMated` 検査 + `>= Finite(d)`）の実装と一意に一致**する（旧仕様の欠陥でも案 2 でもない）。

---

## 4. 「4 系統」と「3 系統」の集計上の関係の明確化

TASK-15〜18 以降で混同が生じやすい「3 系統一致」と「4 系統一致」の集計定義を以下に厳密化する。

1. **3 系統（実装・証明・オラクル系）**:
   $$\text{3系統} = \{\text{② Lean 形式化 } (846\text{f1f9}),\ \text{③ 独立オラクル } (9\text{ad2e9f}),\ \text{④ C++ 検証器実装 } (9\text{a94a0a})\}$$
   - **現状**: **3 / 3（100%）整合済み**。いずれも案 1（`BOUND_EXHAUSTED` 非詰み検査必須 + ルート `>= Finite(d)` + `oracle.cert.v1` オフセット `0`）を採用している。
2. **4 系統（ガバナンス完全整合系）**:
   $$\text{4系統} = \text{3系統} \cup \{\text{① 正本凍結仕様書 } (\text{docs/PROOF\_MODEL.md},\ \text{docs/CERTIFICATE\_FORMAT.md},\ \text{docs/PHASE2\_FREEZE\_READINESS.md})\}$$
   - **現状**: **3 / 4 整合、1 / 4 未完（GMN-00 正式裁定コミット待ち）**。
   - **完了条件（GMN-00 への上申）**: 主任 GMN-00 が案 1 を正式裁定し、`docs/PROOF_MODEL.md` §4.2 への補遺追記および `docs/PHASE2_FREEZE_READINESS.md` §3 `REC-01` の旧記述（`d + 1`）是正をコミットした時点で初めて **4 / 4 完全整合**と認定できる。
