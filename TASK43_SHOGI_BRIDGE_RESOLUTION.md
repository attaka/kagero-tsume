# TASK-43：`ShogiRulesetBridge` の仮定解消計画と実装監査

- **作成日**: 2026-12-16
- **担当**: GMN-01（独立数学研究・監査責任者）
- **対象**: `formal/KageroPhase2.lean` (`ShogiRulesetBridge`)、KT (`kagero-tsume/src/proof/verifier.cpp`)、RT (`rust-tsume/src/movegen.rs`, `check.rs`, `proof.rs`)

---

## 1. `ASM-BRIDGE-01..04` と G-01 / G-06 の証明義務

`formal/KageroPhase2.lean` の `ShogiRulesetBridge` で分離した橋渡し仮定を解消するための具体的証明義務は以下の通り：

| 仮定 / ギャップ | 具体的証明義務 | 現状のステータス |
| --- | --- | --- |
| **`ASM-BRIDGE-01`（合法手生成一致）** | `generate_legal_checks(k, r)` / `generate_legal_evasions(k, r)` が将棋公式規則（王手放置禁止・二歩・打ち歩詰め・行き所のない駒）と集合として同値であること。 | **`[未証明]`**（`tsume_oracle` との差分テストのみ） |
| **`ASM-BRIDGE-02`（詰み終端一致）** | `is_in_check(k, def) && evasions.empty()` が「詰み状態」と必要十分であること（`thm_40_bridge_mated_iff` は `B.toGame.isMated` との接続のみ証明済み）。 | **`[条件付き証明済み]`** |
| **`ASM-BRIDGE-03`（状態遷移・同値性）** | `ExactBoardKey::normalize_unused_slots()` と `apply_move` が盤面・手番・持駒の完全な遷移関数であり、不可視ビットによる偽一致・偽不一致がないこと。 | **`[未証明]`**（C++ 単体テスト・RT PR `#206` で経験的検証） |
| **`ASM-BRIDGE-04`（4回千日手と `ContractB`）** | 実将棋の4回千日手規則と `WHistB`（2回再訪敗北）の空初期履歴ルート同値性（連続王手の千日手との整合を含む）。 | **`[未証明]`** |
| **`G-06`（実装洗練）** | C++（`verifier.cpp`）/ Rust（`movegen.rs`, `proof.rs`）の整数演算・ビットマスク（`STEP_MASK`, `SLIDE_MASK`）・オーバーフロー処理が純粋仕様を忠実に洗練していること。 | **`[未証明]`** |

---

## 2. C++ / Rust 実装の対応監査（読み取り専用）

1. **KT（`kagero-tsume/src/proof/verifier.cpp`）**:
   - `generate_pseudo_legal_moves`（L55–155）：二歩（`pawn_file[x]`）、行き所のない駒（`must_promote`）、歩・香・桂・銀・金・角・飛の移動と成・不成を生成。
   - `generate_shogi_legal_moves`（L240–250）：`apply_move` 後に `!is_in_check(nk, k.turn)`（王手放置禁止）を検査。
   - `generate_legal_checks`（L256–273）：`is_in_check(nk, def)` を検査し、`r.uchifuzume == FORBIDDEN` のとき `m.is_drop && m.drop_pt == PAWN && generate_legal_evasions(nk, r).empty()` で打ち歩詰めを除外。
   - `BOUND_EXHAUSTED`（L662–673）：`st.turn != atk` のとき `is_in_check` と `!evasions.empty()` を検査。
2. **RT（`rust-tsume/src/movegen.rs`, `check.rs`, `proof.rs`）**:
   - PR-1（`dfd3d6b`, `46dd9bc`）にて3層合法手生成と `ExactPosition` 不変条件を整備済み。
   - ただし `PHASE2_FREEZE_READINESS.md` 記録の通り、RT 側 SFEN パーサの先行ゼロ持駒バグ等（`INT-GAP-01`）が別ゲートとして管理されている。

---

## 3. 実装同値性証明と有限差分テストの厳密区別

- **有限差分テスト（`tsume_oracle` / `INTEROP-01` / 変異テスト）**は、特定の有限個（例：63局面・700局面・27変異体）に対する「反例未発見」を報告するのみであり、**全合法局面（約 $10^{70}$ 通り）に対する実装同値性の数学的証明ではない**。
- 実装同値性を `[証明済み]` に引き上げるには、Lean 4 上で 9×9 盤面・駒種・利きテーブルの純粋仕様を定義し、C++/Rust の生成アルゴリズムとの等価性を直接証明する（または検証済みコード抽出を行う）必要がある。現時点ではこれを **`[未証明]`（G-01 / G-06）** として明示的に維持する。
