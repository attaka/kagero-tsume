# Phase 2 Stage 2A 独立数学監査報告

- **監査担当**: GMN-01（Phase 2 独立数学監査責任者）
- **監査対象**: コミット `fd690fb`, `d93fdc5`（`src/proof/sat_bound.hpp`, `src/proof/board_key.hpp`, `src/proof/types.hpp`, `tests/test_phase2a.cpp`）
- **基準仕様**: `b4d88dc`（`docs/PROOF_MODEL.md`, `docs/CERTIFICATE_FORMAT.md`）
- **監査結論**: **APPROVE（条件付き次工程引継あり）**
- **重大所見**: P0: 0件 / P1: 0件 / P2: 1件（Stage 2B/2D への必須引継事項） / P3: 2件

---

## 1. 監査対象と検証環境

- **ビルド・単体テスト実行**:
  - コマンド: `clang++ -std=c++20 -Wall -Wextra -Werror tests/test_phase2a.cpp -o /tmp/test_phase2a && /tmp/test_phase2a`
  - 結果: 警告 0・エラー 0、`test_phase2a: ALL PASSED`
- **Lean 4 対応検証**:
  - `formal/KageroPhase2.lean`（Lean `v4.36.0`）にて `SatBoundThreshold` を含む全 16 定理が `sorry` 0件でコンパイル通過。

---

## 2. コンポーネント別数学監査

### 2.1 `src/proof/sat_bound.hpp`（SatBound 算術と境界安全性）
- **型不変条件**: `SatBound` は `Kind::FINITE | Kind::INFINITE` の直和であり、`MAX_FINITE = UINT32_MAX - 1` に制限される。コンストラクタと `finite_unchecked` が `private` 化され、`!std::is_aggregate_v<SatBound>` が `static_assert` されているため、外部から不正な `Finite(UINT32_MAX)` を生成できない。
- **飽和加算とオーバーフロー分離**: `sat_add1` は `Infinite` を `Infinite` に保ち、`Finite(MAX_FINITE)` に対して `overflow = true` を返して **決して `Infinite` に昇格させない**（`ADV-08D` 契約を厳密に遵守）。
- **閾値判定**: `BOUND_EXHAUSTED_LB = SatBound::zero()`、`meets_lower_bound(proven_lb, d)` は `d > MAX_FINITE` を拒否し、`proven_lb >= Finite(d)` を判定する。TASK-17 の結論（案 1）により、Stage 2B/2D で `BOUND_EXHAUSTED` 葉の $\neg \mathrm{IsMated}(P)$ 検査が実装される前提の下で健全である。

### 2.2 `src/proof/board_key.hpp`（完全局面キーの一意性）
- **構造と一意性**: `ExactBoardKey` は 81 マス盤面（`Piece` 8-bit）・先手持駒（7種）・後手持駒（7種）・手番（`Color`）の 4 要素から成り、`static_assert(sizeof(ExactBoardKey) == 98)` によりパディングゼロを保証している。
- **Zobrist 衝突回避**: 等価比較 `operator==` は全 98 バイトの厳密比較であり、`ExactBoardKeyHash` はバケット索引専用として分離されている。THM-DAG-01 / `PosInjective` の前提である「完全局面の厳密同値性」を満たす。
- **正規化**: `normalize_unused_slots()` および `is_normalized()` により、未使用スロット `hand[0]` と駒エンコード上位ビットが検査可能となっている。

### 2.3 `src/proof/types.hpp`（ヘッダ・SFEN・ルールセット検証）
- **失敗分類の網羅性**: `VerificationFailureKind` は `INVALID` 13種・`UNKNOWN` 8種に完全分割され、`failure_status` が全域写像として定義されている。
- **評価順序**: `validate_header_metadata` は `CERTIFICATE_FORMAT.md` §2 の 4段階評価順序（1. `format_version` $\to$ `UNKNOWN(UNSUPPORTED_FORMAT_VERSION)`、2. `ruleset/profile` $\to$ `UNKNOWN(UNSUPPORTED_PROFILE)`、3. `claim`/`bound_plies`/`claim_scope` 整合 $\to$ `INVALID(MALFORMED_HEADER_OR_SFEN)`）を忠実に実装している。
  - `NO_MATE` + 非空 `initial_history_moves` の拒否（`ADV-11F`）
  - `VALUE_UPPER_BOUND` の奇数制約 $1 \le U \le \mathrm{UINT32\_MAX} - 2$（`ADV-08B`/`ADV-08E`）
  - `VALUE_LOWER_BOUND` の $0 \le d \le \mathrm{UINT32\_MAX} - 1$
- **PRE-03a SFEN 検証 (`parse_sfen_checked`)**:
  - `single_king`（攻方玉 0・玉方玉 1）および `dual_king`（先後各 1）を `Ruleset` に応じて厳密検査。
  - 先手攻方・後手攻方の双方について、`TOTAL_PIECES` からの減算により受方持駒を対称に補完し、駒種別上限超過を拒否。
  - 初期局面の二歩・行き所のない駒・非手番玉への王手放置（`is_square_attacked_naive`）を拒否。

---

## 3. 指摘事項（P0〜P3）

| 重要度 | 対象 | 内容と要求事項 |
|---|---|---|
| **P0** | — | なし |
| **P1** | — | なし |
| **P2** | `sat_bound.hpp` / Stage 2B・2D 引継 | `meets_lower_bound(proven_lb, d)` は `BOUND_EXHAUSTED` 葉で $\neg\mathrm{IsMated}(P)$（`turn == DEF ⇒ Legal_def(P) ≠ ∅`）が保証されることを前提に健全となる。Stage 2B/2D の `DagVerifier` 実装時にこの葉検査が欠落すると P0 不健全性となるため、次段階の必須ゲートとする。 |
| **P3** | `board_key.hpp` | `ExactBoardKey` を外部証明書から復元する Stage 2B パーサでは、`is_normalized()` を明示的にアサートまたは検証すること。 |
| **P3** | `types.hpp` (`is_square_attacked_naive`) | 現時点では初期局面検証のみに使用されており健全だが、Stage 2B で本格 `MoveGen` を導入した後は、`is_square_attacked_naive` との一致テスト（ランダム合法/違法局面）を追加することが望ましい。 |

---

## 4. 総合判定

Stage 2A（`fd690fb`, `d93fdc5`）は、`b4d88dc` の数学仕様および安全契約と完全に整合しており、**APPROVE** とする。
