# TASK-09：`rust-tsume`（RT）改善仕様パッケージ（独立実装依頼仕様）

- **作成担当**: GMN-03（相互運用性・仕様整合性 独立監査責任者）
- **対象リポジトリ**: `attaka/rust-tsume`（基準コミット: `c3ead9db8dbfbaad260372dae2ccf8c79a2583d2`）
- **権限境界**: 本書は RT 側への独立した実装依頼仕様パッケージであり、**RT 本体のソースコードは一切変更していない**。
- **対象課題**: `INTEROP-01`（63 ケース三者実測）で検出された `INT-GAP-01`（5 件の異常 SFEN 受理：`I31`, `O32_C29..C32`）の根本解消と、ゲート B（Phase 2F 以降の完全相互運用）解除条件の確立。

---

## 1. 背景と契約分離の原則（実測根拠）

RT `c3ead9d` のソース監査により、以下の 2 層が未分離であることが判明している：

1. **SFEN 構文解析層（`src/board.rs:255-400`）**:
   - `Board::from_sfen` → `from_sfen_impl(sfen, true)` は盤面 9 段・手番・持駒種別上限・駒総数保存（`validate_material`）を検査する。
   - しかし持駒解析ループ（L344–360）が `let n = if count == 0 { 1 } else { count };` としているため、**`"0P"` のような先行ゼロ持駒がエラーにならず「歩 1 枚」として黙って受理される構文バグ**（`I31`）と、末尾の孤立数字（例: `"2"`）を黙殺する欠陥が存在する。
2. **局面合法性検証層（`src/counterfactual.rs:265-320`）**:
   - `validate_cf_position(&Board)` は既に二歩（`nifu`）・行き所のない駒（`is_immobile`）・玉枚数・駒総数を検査できるが、`counterfactual` モジュール内部に閉じており、公開 `Board` API・CLI・証明検証入口から呼ばれていない。また**非手番玉の王手放置禁止**が未実装である。

本仕様では、既存の合成ベンチマークや内部テスト（`from_sfen_unchecked` 等）を破壊しないよう、**「SFEN 構文解析契約」と「局面合法性検証契約」を厳密に分離**する。

---

## 2. 詳細実装仕様（`RT-PROP-01`〜`RT-PROP-03`）

### 2.1 `RT-PROP-01`：SFEN 持駒構文解析の厳格化（`src/board.rs`）

- **対象関数**: `Board::from_sfen_impl(sfen: &str, check_material: bool)`（`from_sfen` および `from_sfen_unchecked` の双方の構文解析部）
- **仕様変更**:
  1. 持駒トークン解析に `has_digits: bool` を導入する。
  2. 数字文字 `c` を読んだ際、`!has_digits && c == '0'` ならば即座に `Err(format!("leading zero in hand count: {}", parts[2]))` を返す（`0P`, `00P`, `01P` を全面拒否）。
  3. 駒文字を読んだ際、`has_digits && count == 1`（例: `1P`）の扱い：
     - **推奨（`core.v1` 厳格準拠）**: `1P` は標準 SFEN 仕様上非正規のため拒否する。もし既存 RT テストに `1P` を含むものがある場合は、`from_sfen` では先行ゼロのみ即拒否し、`validate_sfen_strict` / `core.v1` 入口で `1P` も拒否する 2 段階オプションを許可する。
  4. ループ終了時に `has_digits == true`（末尾に駒文字を伴わない数字、例: `2` や `P2`）ならば即座に `Err(format!("trailing digits in hand: {}", parts[2]))` を返す。
- **後方互換性**: すべての正当な SFEN（`0P` や末尾孤立数字を含まないもの）に対して **100% 後方互換**。`from_sfen_unchecked` の合成局面にも悪影響を与えない。

### 2.2 `RT-PROP-02`：独立局面合法性検証 API の抽出・公開（`src/board.rs` または新設 `src/position_validation.rs`）

- **新設公開型・関数**:
  ```rust
  #[derive(Debug, Clone, Copy, PartialEq, Eq)]
  pub enum PositionProfile {
      /// core.v1 互換: 単玉（攻方玉0・玉方玉1）+ remaining 補完前提
      TsumeCoreV1,
      /// 双玉詰将棋（攻方玉1・玉方玉1）
      DualKing,
      /// 汎用合法局面（玉方玉1・攻方玉0または1、counterfactual 互換）
      GeneralTsume,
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
- **必須検査項目（すべて実行）**:
  1. **駒総数保存則**: `validate_material` と同一の 40 枚駒種別上限（歩 18、香/桂/銀/金 4、角/飛 2）。
  2. **玉枚数制約**:
     - `TsumeCoreV1`: 攻方（`self.turn`）玉 0 枚、玉方（`self.turn.opp()`）玉 1 枚。
     - `DualKing`: 先手玉 1 枚、後手玉 1 枚。
     - `GeneralTsume`: 玉方玉 1 枚、攻方玉 0 または 1 枚（既存 `validate_cf_position` と完全互換）。
  3. **初期二歩禁止**: 先後それぞれ同一筋に成っていない歩（`PieceKind::Pawn`）が 2 枚以上存在しないこと。
  4. **行き所のない駒禁止**:
     - 先手：歩・香が 1 段目、桂が 1〜2 段目に存在しないこと。
     - 後手：歩・香が 9 段目、桂が 8〜9 段目に存在しないこと。
  5. **非手番玉の王手放置禁止**: `self.turn.opp()` の玉が盤上に存在する場合、`self.turn` 側の利きが玉位置に及んでいないこと（既存の利き判定関数 `check::is_in_check(self, self.turn.opp())` 等で検査）。
- **既存 `counterfactual::validate_cf_position` との関係**: `validate_cf_position` は内部で `Board::validate_legal_position(PositionProfile::GeneralTsume)` へ委譲可能（ただし `counterfactual` の既存テストが「非手番玉王手放置」を許容する合成局面を使っている場合は、`validate_cf_position` 側のみ `check_non_mover_in_check: false` オプションで互換維持すること）。

### 2.3 `RT-PROP-03`：証明検証 API・外部入口での 2 段階検証強制

- **強制対象入口**:
  1. 独立証明検証 API（`proof::verify_mate` / `verify_nomate` / `verify_value_upper_bound` / `verify_value_lower_bound` 等の公開エントリポイント）
  2. `tsume.cert.v1` / `core.v1` 相互運用アダプタおよび CLI の外部証明書検証モード
- **強制契約**:
  - SFEN 入力を受領した場合、必ず **(1) `Board::from_sfen(sfen)`** → **(2) `board.validate_legal_position(profile)`** の 2 段階検証を実行する。
  - いずれかで失敗した場合、探索・証明検証へ進まず即座に **`INVALID`（理由コード `MALFORMED_HEADER_OR_SFEN`）** を返す（`UNKNOWN` やパニックにしない）。
- **合成局面・既存ベンチマークへの影響**:
  - `Board::from_sfen_unchecked` は変更せず温存するため、既存のハッシュ性質テスト・合成コーパスベンチマークへの影響は **ゼロ**。
  - `Board::from_sfen` 自体は（`RT-PROP-01` のバグ修正を除き）従来通り盤面デシリアライズ＋駒総数検査に留めるため、既存の単体テストの破壊を最小化できる。

---

## 3. 異常 SFEN 回帰テスト仕様（必須 8 ケース）

RT 側の単体テスト（例: `tests/sfen_position_validation.rs`）へ以下の最低 8 ケースを追加する。

| テスト ID | 入力 SFEN | 欠陥内容 | `Board::from_sfen` 期待 | `validate_legal_position(TsumeCoreV1)` 期待 |
| --- | --- | --- | --- | --- |
| `RT-REG-01`（`I31`） | `4k4/9/4P4/9/9/9/9/9/9 b 0P 1` | 先行ゼロ持駒 | **`Err`（構文エラー）** | —（入口で拒否） |
| `RT-REG-02` | `4k4/9/4P4/9/9/9/9/9/9 b 2 1` | 末尾孤立数字 | **`Err`（構文エラー）** | —（入口で拒否） |
| `RT-REG-03`（`O32_C29`） | `4k4/9/4P4/9/4P4/9/9/9/9 b G 1` | 初期二歩（先手 5 筋） | `Ok`（構文は正当） | **`Err(InitialNifu)`** |
| `RT-REG-04`（`O32_C30`） | `4k3P/9/9/9/9/9/9/9/9 b G 1` | 行き所のない歩（1 段目） | `Ok` | **`Err(ImmobilePiece)`** |
| `RT-REG-05`（`O32_C31`） | `4k4/3N5/9/9/9/9/9/9/9 b G 1` | 行き所のない桂（2 段目） | `Ok` | **`Err(ImmobilePiece)`** |
| `RT-REG-06`（`O32_C32`） | `4k4/4P4/9/9/9/9/9/9/9 b G 1` | 非手番玉の王手放置 | `Ok` | **`Err(NonMoverKingInCheck)`** |
| `RT-REG-07` | `4k4/9/4P4/9/9/9/9/9/4K4 b G 1` | 単玉プロファイルで攻方玉あり | `Ok` | **`Err(InvalidKingCount)`**（`DualKing` なら `Ok`） |
| `RT-REG-08` | `4k4/9/4G4/9/9/9/9/9/9 b 4G 1` | 駒総数超過（金 5 枚） | **`Err`（`validate_material`）** | —（入口で拒否） |

---

## 4. KT・RT・独立オラクル三者差分検証条件（ゲート B 解除基準）

`RT-PROP-01..03` 実装後、以下の条件をすべて満たした時点で **ゲート B（Phase 2F+ 完全相互運用）** の前提条件達成と判定する。

1. **`INTEROP-01` 63 ケース再実測**:
   - `remaining` 合法 57 ケース：KT・RT・独立オラクル（`9ad2e9f`）の合法王手・合法応手集合が **57/57（100%）完全一致**。
   - 異常 SFEN 5 ケース（`I31`, `O32_C29..C32`）：3 者すべてが **`INVALID`（拒否）で 5/5（100%）完全一致**（`INT-GAP-01` 解消）。
   - `explicit` 1 ケース（`I12`）：RT 側 `explicit` と KT 側 `UNKNOWN (UNSUPPORTED_PROFILE)` の契約分離一致を確認。
2. **回帰ゼロ確認**: RT 側 `cargo test` 全パス、既存の合成局面ベンチマーク（`from_sfen_unchecked` 経由）に破壊なし。
3. **証明書相互検証（Phase 2F 接続後）**: `tsume.cert.v1` (`core.v1` スコープ) にて `MateCertificate` / `ValueUpperBoundCertificate` の相互 `VALID` 確認、および未対応ペイロード（RT 包絡型下界証明書等）の `UNKNOWN (UNSUPPORTED_PAYLOAD)` 隔離確認。
