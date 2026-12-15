# TASK-62：SFEN・盤面表現・BoardKey の数学的整合性

- **基準リポジトリ／コミット**: `/Users/ataka/kagero-tsume` (`5e590b6`), `/Users/ataka/kagero-tsume-theory` (`60cd107` 拡張)
- **形式化ファイル**: `formal/KageroPhase2.lean` (`section Task62BoardKeyAndSfen`)
- **判定**: `[証明済み]`（駒エンコード単射性・SFEN駒トークン往復性・`BoardKeySpec` 正規化冪等性・正規化済み同値性）／`[仮定依存]`（C++ `parse_sfen_checked`・メモリレイアウト対応）

---

## 1. 検証対象（`5e590b6:include/kagero/board_key.hpp`, `types.hpp`）

- **駒エンコーディング** (`Piece`):
  - `0` = 空マス
  - bit 4 = 手番色（`0 = BLACK`, `1 = WHITE`）
  - bits 0..3 = `PieceType`（`1..14`: `PAWN..DRAGON`）
  - bits 5..7 = `0`
- **`ExactBoardKey`** (`board_key.hpp`):
  - `board[81]`（81 bytes） + `black_hand[8]`（8 bytes） + `white_hand[8]`（8 bytes） + `turn`（1 byte） = 98 bytes（ゼロパディング）。
  - `is_normalized()` は `black_hand[0] == 0 && white_hand[0] == 0`、有効な `turn`、および各 `board[i]` が有効な駒コード（`0` または有効な `Piece`）であることを検証する。
- **駒数定数**: `TOTAL_PIECES = {0, 18, 4, 4, 4, 4, 2, 2, 2}`。

---

## 2. Lean 4 形式検証結果（`formal/KageroPhase2.lean`）

| 定理名 | 検証内容 | ステータス | 依存公理 |
| :--- | :--- | :--- | :--- |
| `thm_62_piece_roundtrip` | `pt ≠ .none` に対し `decodePiece (encodePiece c pt) = some (c, pt)` | `[証明済み]` | `propext` |
| `thm_62_piece_injective` | `encodePiece c1 pt1 = encodePiece c2 pt2` ⇒ `c1 = c2 ∧ pt1 = pt2`（非空駒コードの単射性） | `[証明済み]` | `propext` |
| `thm_62_sfen_token_roundtrip` | 全28種の SFEN 駒トークン（`"P".."r"`, `"+P".."+r"`）のエンコード・デコード往復性 | `[証明済み]` | `propext` |
| `thm_62_sfen_token_injective` | 同一 SFEN トークンを出力する 2 つの `(Color, PieceType)` は同一（トークン単射性） | `[証明済み]` | `propext` |
| `thm_62_normalize_idempotent` | `normalizeKey (normalizeKey k) = normalizeKey k`（正規化の冪等性） | `[証明済み]` | `propext, Classical.choice, Quot.sound` |
| `thm_62_normalized_ext` | `IsNormalizedKey k1 ∧ IsNormalizedKey k2` のもと、`board`・`hand[1..7]`・`turn` の一致から `k1 = k2`（未使用スロット `hand[0]` の分離） | `[証明済み]` | `propext, Quot.sound` |

---

## 3. 領域分離と C++ 実装対応の独立分類

### 3.1 数学的に分離された不変条件

1. **合法な表現領域と未使用領域の正規化**:
   - `black_hand[0]` と `white_hand[0]` は `PT_NONE` に相当する未使用領域であり、正規化されていなければ同一盤面でもバイト表現が分岐し得る。`thm_62_normalized_ext` により、`is_normalized()` 領域上では `hand[1..7]`・`board[0..80]`・`turn` の一致が `ExactBoardKey` 全体の等価性（単射性）を保証することを証明した。
2. **履歴依存情報の分離**:
   - `ExactBoardKey` は盤面・持駒・手番のみを保持し、手数・過去手順・千日手履歴（`hist`）を含まない。したがって `BoardKey` はマルコフ状態空間 `Pos` の同値類代表元であり、履歴依存述語 `WHistB G d p hist` における `hist` とは直交する（TASK-58 / TASK-64 と整合）。

### 3.2 C++ 実装対応の独立分類

| 義務ID | 内容 | 区分 | 備考 |
| :--- | :--- | :--- | :--- |
| `OBL-62-SFEN-STRING` | 盤面段区切り `/`・空きマス数値 `1..9`・持駒数値・手番 `"b"/"w"`・手数フィールドの C++ `parse_sfen_checked` 全構文往復性 | `[仮定依存]` | 駒トークン単体は `[証明済み]`。文字列全体パーサは C++ 単体試験対象 |
| `OBL-62-STRUCT-PADDING` | `ExactBoardKey` の 98 バイト配置と `memcmp`/ハッシュにおけるパディング不在 | `[仮定依存]` | C++ `static_assert(sizeof(ExactBoardKey) == 98)` 等でコンパイル時保証すべき領域 |
| `OBL-62-TOTAL-PIECES` | `TOTAL_PIECES = {0, 18, 4, 4, 4, 4, 2, 2, 2}` による盤面＋持駒総数保存 | `[仮定依存]` | ドロップ・駒取り保存則自体は `thm_58_piece_conservation_drop/capture` で `[証明済み]` |

---

## 4. 結論

駒エンコード・SFEN駒トークンの往復性および単射性、未使用スロット `hand[0]` を正規化する `normalizeKey` の冪等性、ならびに正規化領域上の `BoardKeySpec` 単射性は Lean 4 上で `[証明済み]` である。C++ の文字列全体パーサおよび構造体パディング保証は `[仮定依存]` として明確に分離した。
