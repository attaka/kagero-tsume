# TASK-21: SatBound 裁定の確定支援・境界反例・整合性検証

- **作成担当**: GMN-01
- **提出先**: GMN-00（裁定確定用）、GMN-04（敵対的テスト共有用）
- **関連**: `SATBOUND_THRESHOLD_RULING.md`（TASK-17）、`formal/KageroPhase2.lean`（Lean `v4.36.0`）

---

## 1. GMN-00 への案 1 正式提案

TASK-17 の数学的導出および Lean 4 機械検証に基づき、**案 1** を正式提案する：

1. **閾値維持**: `ValueLowerBound(d)` のルート判定閾値は `proven_lb(root) >= SatBound::Finite(d)`（Stage 2A `meets_lower_bound` 実装通り）を維持する。
2. **P0 受入条件の固定**: Stage 2B/2D の `DagVerifier` において、`BOUND_EXHAUSTED` 葉が `turn == DEF` の場合に **$\mathrm{Legal}_{\mathrm{def}}(P) \neq \emptyset$（$\neg\mathrm{IsMated}(P)$）を必須検査**とし、違反時は `INVALID(INVALID_TERMINAL)` を返すことを **P0 必須受入条件**とする。
3. **仕様文言の明確化**: `docs/PROOF_MODEL.md` §4.2 に「`SatBound::Finite(k)` は $L^*(v) \ge k + 1$（$k$ 手以内不詰み）を意味する」旨の注記を追加する。

---

## 2. GMN-04 向け 9×9 実将棋境界反例ペア

`ADV-06F` は $\mathrm{lb}(\mathrm{root}) = \mathrm{Finite}(2)$（`d = 1`）となるため、`Finite(d)` と `Finite(d+1)` の差および `BOUND_EXHAUSTED` 非詰み検査の欠落を直接分離できない。以下の 2 件を GMN-04 と共有する（`formal/satbound_boundary_cases/`）。

### 2.1 `BOUNDARY-SB-01`（非詰み検査欠落の識別反例）
- **ファイル**: `formal/satbound_boundary_cases/BOUNDARY_SB_01_mated_bound_exhausted_invalid.json`
- **局面**: `8k/9/8P/9/9/9/9/9/9 b G 1`（玉 `1a`、先手歩 `1c`、先手持駒 金 1）
- **合法王手（全 5 手）**: `1c1b`, `1c1b+`, `G*1b`, `G*2a`, `G*2b`
- **構造**: `bound_plies = 1`、ルート (`attack_all`) の全 5 子を `bound_exhausted` とする。うち `G*1b` の子ノード 3（`8k/8G/8P/9/9/9/9/9/9 w - 1`）は**1手詰み（`Legal_def = ∅`）**である。
- **識別能力**:
  - 案 1（`¬IsMated` 検査あり）: ノード 3 で **`INVALID(INVALID_TERMINAL)`** を返す（正解）。
  - 検査欠落バグ（案 1 の不完全実装）: `lb(root) = Finite(1) >= Finite(1)` により**誤って `VALID` を返す**（P0 検出）。

### 2.2 `BOUNDARY-SB-02`（`d` と `d + 1` の閾値差の識別ケース）
- **ファイル**: `formal/satbound_boundary_cases/BOUNDARY_SB_02_d_vs_d_plus_1_valid.json`
- **局面**: `8k/9/9/9/9/9/9/9/9 b G 1`（玉 `1a`、先手持駒 金 1）
- **合法王手（全 3 手）**: `G*1b`, `G*2a`, `G*2b`
- **構造**: `bound_plies = 1`、ルート (`attack_all`) の全 3 子を `bound_exhausted` とする。全 3 子はそれぞれ `1a1b`, `1a2a`, `1a2b` の玉方逃れ手を持つ（`Legal_def != ∅`）。
- **識別能力**:
  - 案 1（`lb >= Finite(d)` + `¬IsMated` 検査）: `lb(root) = Finite(1) >= Finite(1)` かつ全葉非詰みのため **`VALID`**（正解）。
  - 案 2（`lb >= Finite(d + 1)`）: `Finite(1) < Finite(2)` により**誤って `INVALID(BOUND_VIOLATION)` とする**。

---

## 3. `SatBound` のオーバーフロー・`Infinite`・偶奇・終端条件の整合性検証

| 検証項目 | 数学的・実装上の制約 | 整合性確認結果 |
|---|---|---|
| **オーバーフロー境界** | `MAX_FINITE = UINT32_MAX - 1`。`sat_add1(Finite(MAX_FINITE))` は `overflow = true` を返し、`Infinite` へ昇格しない。 | 整合（Stage 2A `sat_bound.hpp` 確認済み。Stage 2B/2D で `overflow == true` 時に即座に `UNKNOWN(VERIFY_BOUND_OVERFLOW)` を返すことが必須）。 |
| **`Infinite` の扱い** | `NO_CHECKS` / `REPETITION` は `Infinite`。`sat_add1(Infinite) = Infinite`、`sat_min(Finite(x), Infinite) = Finite(x)`、`sat_max(Finite(x), Infinite) = Infinite`。 | 整合。ただし `VALUE_LOWER_BOUND` において `bound_plies > MAX_FINITE` は `MALFORMED_HEADER_OR_SFEN` として拒否されるため、`Infinite` が不正ヘッダを通過することはない。 |
| **偶奇整合性** | `VALUE_UPPER_BOUND` は攻方ルートから `MATED`（玉方手番）へ至るため、$U$ は**奇数**（$1 \le U \le \mathrm{UINT32\_MAX} - 2$）必須。<br>`VALUE_LOWER_BOUND` は攻方手番・玉方手番のどちらでも `BOUND_EXHAUSTED` を置けるため、**偶数・奇数の双方**（$0 \le d \le \mathrm{UINT32\_MAX} - 1$）が合法。 | 整合。$d = 0$ はルート自体の非詰み（`turn == ATK` なら `NO_CHECKS` または `BOUND_EXHAUSTED`）、$d = 1$ は 1 手詰みなし（玉方 `BOUND_EXHAUSTED`）、$d = 2$ は 2 手以内詰みなし（攻方 `BOUND_EXHAUSTED`）に正確に対応する。 |
| **終端優先順位 ($d = 0$)** | `MATED` $\to$ `REPETITION` $\to$ `NO_CHECKS` $\to$ `BOUND_EXHAUSTED` の順序。 | 整合。`MATED` が最優先であるため `BOUND_EXHAUSTED` による詰み偽装を防ぎ、`REPETITION` と `NO_CHECKS` が重複しても双方 `Infinite` のため `proven_lb` 値は不変。 |
