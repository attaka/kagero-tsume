# TASK-14：`rust-tsume`（RT）改善パッケージ引渡し仕様書

- **作成担当**: GMN-03（相互運用性・仕様整合性 独立監査責任者）
- **対象リポジトリ**: `attaka/rust-tsume`（基準 SHA: `c3ead9db8dbfbaad260372dae2ccf8c79a2583d2`）
- **権限境界**: 本書は RT 実装担当へそのまま引き渡せる独立実装タスク分解パッケージであり、**RT 本体への変更は一切行っていない**。

---

## 1. 実装タスク分解（`RT-T1`〜`RT-T5`）

`RT-PROP-01..03` を独立してレビュー・テスト可能な 5 つの実装タスクへ分解する。

| タスク ID | 対応提案 | 対象ファイル（予定） | 実装内容 | 依存 |
| --- | --- | --- | --- | --- |
| **`RT-T1`** | `RT-PROP-01` | `src/board.rs`（`from_sfen_impl`） | 持駒パーサに `has_digits: bool` を追加。先行ゼロ（`!has_digits && c == '0'` → `0P`, `00P`, `01P`）および末尾孤立数字（ループ後 `has_digits == true` → `2`, `P2`）を `Err` で拒否。 | なし |
| **`RT-T2`** | `RT-PROP-02` | 新設 `src/position_validation.rs`（または `src/board.rs`）＋ `src/lib.rs` 再エクスポート | `PositionProfile`（`TsumeCoreV1`, `DualKing`, `GeneralTsume`）、`PositionValidationError`、`Board::validate_legal_position(&self, profile)` を実装（駒総数・玉枚数・初期二歩・行き所のない駒・非手番玉王手放置）。 | なし |
| **`RT-T3`** | `RT-PROP-02` 統合 | `src/counterfactual.rs` | `validate_cf_position` の重複検査（二歩・行き所のない駒・玉枚数・駒総数）を `RT-T2` 共通ロジックへ整理（既存 `counterfactual` テスト互換のため非手番玉王手放置チェックの有無は明示オプションで保持）。 | `RT-T2` |
| **`RT-T4`** | `RT-PROP-03` | `src/proof.rs`（独立検証入口）および `core.v1` 相互運用 CLI/アダプタ入口 | SFEN を受け取る公開検証入口で必ず `Board::from_sfen(sfen)` → `board.validate_legal_position(profile)` の 2 段階検証を強制し、失敗時は `INVALID (MALFORMED_HEADER_OR_SFEN)` を返却。 | `RT-T1`, `RT-T2` |
| **`RT-T5`** | 回帰・三者差分 | 新設 `tests/sfen_position_validation.rs` + `INTEROP-01` ハーネス | 異常 SFEN 回帰 8 ケース（`RT-REG-01..08`）を追加し、KT (`f986517` / Stage 2B+)・RT・独立オラクル (`9ad2e9f`) で `INTEROP-01` 63 ケースを再実測。 | `RT-T1`..`RT-T4` |

---

## 2. API 契約および後方互換性保証

### 2.1 公開 API 契約（`RT-T2`）
```rust
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum PositionProfile {
    TsumeCoreV1,   // 攻方玉 0・玉方玉 1（単玉 core.v1）
    DualKing,      // 先手玉 1・後手玉 1
    GeneralTsume,  // 玉方玉 1・攻方玉 0 または 1
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub enum PositionValidationError {
    InvalidKingCount { black: u32, white: u32, profile: PositionProfile },
    InitialNifu { color: Color, file: u8 },
    ImmobilePiece { color: Color, kind: PieceKind, square: Square },
    NonMoverKingInCheck { king_color: Color },
    MaterialExceeded { kind: HandKind, total: u32, max: u32 },
}

impl Board {
    pub fn validate_legal_position(
        &self,
        profile: PositionProfile,
    ) -> Result<(), PositionValidationError>;
}
```

### 2.2 後方互換性および合成局面への影響ゼロ保証
- **`Board::from_sfen(sfen)`**: 既存のシグネチャ（`Result<Board, String>`）を維持。`RT-T1` は明確な SFEN 構文バグ（`0P` を 1 枚と誤読する欠陥および末尾孤立数字）のみを修正するため、すべての正当な SFEN と **100% 後方互換**。
- **`Board::from_sfen_unchecked(sfen)`**: 駒総数チェックを省略する内部合成コーパス・ハッシュ性質テスト用エントリとして**一切破壊せず維持**（`validate_legal_position` も強制しない）。
- **`counterfactual::validate_cf_position`**: 既存呼び出し元・テストの期待挙動を破壊しない。

---

## 3. 回帰テスト・三者差分検証・受入条件（Exit Criteria）

### 3.1 必須単体回帰テスト（`RT-REG-01..08`）
1. `RT-REG-01`（`I31`）: `4k4/9/4P4/9/9/9/9/9/9 b 0P 1` → `from_sfen` が `Err`。
2. `RT-REG-02`: `4k4/9/4P4/9/9/9/9/9/9 b 2 1` → `from_sfen` が `Err`。
3. `RT-REG-03`（`O32_C29`）: 初期二歩 → `validate_legal_position` が `Err(InitialNifu)`。
4. `RT-REG-04`（`O32_C30`）: 1 段目の先手歩 → `Err(ImmobilePiece)`。
5. `RT-REG-05`（`O32_C31`）: 2 段目の先手桂 → `Err(ImmobilePiece)`。
6. `RT-REG-06`（`O32_C32`）: 非手番玉の王手放置 → `Err(NonMoverKingInCheck)`。
7. `RT-REG-07`: 双玉 SFEN を `TsumeCoreV1` で検証 → `Err(InvalidKingCount)`、`DualKing` なら `Ok`。
8. `RT-REG-08`: 金 5 枚超過 → `from_sfen` が `Err`。

### 3.2 三者差分検証および受入条件（ゲート B 解除基準）
- [ ] `cargo test` 全既存テストおよび `RT-REG-01..08` が 100% PASS（警告増加なし）。
- [ ] `INTEROP-01` 63 ケース三者実測（KT・RT・GMN-02 オラクル `9ad2e9f`）において：
  - `remaining` 合法 57 ケース：合法王手・合法応手集合 **57/57（100%）完全一致**。
  - 異常 SFEN 5 ケース（`I31`, `O32_C29..C32`）：3 者とも拒否で **5/5（100%）完全一致**（`INT-GAP-01` 完全解消）。
  - `explicit` 1 ケース（`I12`）：RT `explicit` と KT `UNKNOWN (UNSUPPORTED_PROFILE)` の契約分離一致を確認。
- [ ] 証明検証入口での異常 SFEN 投入がパニック・`UNKNOWN` ではなく **`INVALID (MALFORMED_HEADER_OR_SFEN)`** を返すことを実測確認。
