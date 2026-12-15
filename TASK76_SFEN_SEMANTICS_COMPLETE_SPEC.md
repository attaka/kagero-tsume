# TASK-76：SFEN 意味保存性の完全仕様化

**担当**: 独立数学監査担当 (`GMN-01`)
**基準コミット**: `9656154`（作業ブランチ `audit/phase2-theory`）
**対象**: `kagero-tsume` SFEN パーサ（`src/proof/types.hpp`）・シリアライザ・`ExactBoardKey`・証明書ルート局面結合

---

## 1. 4種類の SFEN 意味論の厳密分離

| 意味論 | 対象領域 | 持駒解釈 | 未使用領域の扱い | 出力の性質 |
| :--- | :--- | :--- | :--- | :--- |
| **通常将棋 SFEN** (`standard`) | 双玉（先後各1玉）＋40枚保存 | 盤面＋先後持駒が合計40枚と整合 | 未定義・不正トークンを拒否 | `[仕様定義]` |
| **詰将棋 SFEN (`PRE-03a`)** | 攻方単玉（または双玉）＋持駒補集合 | `def_hand[pi] = TOTAL[pi] - board[pi] - atk_hand[pi]` により上書き | 明示された受方持駒トークンを無視 | `[構文対応]`（`types.hpp:623-629`） |
| **厳格入力 SFEN** (`strict`) | 明示的な盤面・先手持駒・後手持駒・手番 | 先後双方の持駒を文字列そのまま保持（暗黙補集合上書きなし） | `board[81]` 範囲外・不正駒種・不正枚数は Fail-Closed | `[証明済み]`（`thm_76_strict_roundtrip`, `thm_76_strict_injective`） |
| **正規化入力** (`normalized`) | `ExactBoardKey` の正規表現領域 | `hand[0] = 0`（未使用スロット0埋め）＋有効駒コードのみ | `normalizeKey` により冪等射影（`thm_62_normalize_idempotent`） | `[証明済み]` |

---

## 2. `PRE-03a` 持駒上書きの情報消失と意味保存条件

### 2.1 `PRE-03a` による多対一写像と必要十分条件

`types.hpp:623-629` の `parse_sfen_checked` は、盤面 `board` と攻方持駒 `atkHand` のみを用いて受方持駒を `TOTAL[pi] - boardCount[pi] - atkHand[pi]` で上書きする。この写像 `pre03aMapKey` の衝突条件を Lean 4 で形式化し、必要十分条件を証明した。

- **`thm_76_sfen_collision_iff` `[証明済み]`**:
  $$\mathrm{pre03aMapKey}(\mathit{inp}_1) = \mathrm{pre03aMapKey}(\mathit{inp}_2) \iff \mathit{inp}_1.\mathrm{board} = \mathit{inp}_2.\mathrm{board} \land \mathit{inp}_1.\mathrm{atkHand} = \mathit{inp}_2.\mathrm{atkHand} \land \mathit{inp}_1.\mathrm{turn} = \mathit{inp}_2.\mathrm{turn}$$
- したがって、明示的な受方持駒 `defHand` が異なる2つの入力（例：`thm_73_pre03a_hand_collision_witness`）は、盤面・攻方持駒・手番が一致する限り**無条件に同一の `ExactBoardKey` へ潰れる**（情報消失）。

### 2.2 意味保存性が成立する十分条件

`PRE-03a` 上書きが元の意味論を保存するための必要十分条件は、入力 `inp` が**40枚補集合不変量**を満たすことである：
$$\forall \mathit{pi} \in \{1,\dots,7\},\quad \mathit{inp}.\mathrm{defHand}[\mathit{pi}] = \mathrm{TOTAL}[\mathit{pi}] - \mathrm{boardCount}(\mathit{inp}.\mathrm{board}, \mathit{pi}) - \mathit{inp}.\mathrm{atkHand}[\mathit{pi}]$$
通常詰将棋（「残りの駒はすべて受方の持駒」）ではこの条件が仮定されるため意味保存が成立するが、双玉・欠損駒・明示受方持駒指定（`--white-hand explicit` 等）を含む SFEN ではこの条件が破れ、受方持駒がサイレントに改変される。

---

## 3. SFEN パーサ・シリアライザの往復保存契約

`strict` 領域においては、盤面・先手持駒・後手持駒・手番のすべてを欠損なく保持するため、シリアライズとパースの往復保存性および単射性が成立する。

1. **往復保存性 (`thm_76_strict_roundtrip` `[証明済み]`)**:
   $$\mathrm{strictMapKey}(\mathrm{serializeStrictKey}(k)) = k$$
2. **単射性 (`thm_76_strict_injective` `[証明済み]`)**:
   $$\mathrm{strictMapKey}(\mathit{inp}_1) = \mathrm{strictMapKey}(\mathit{inp}_2) \iff \mathit{inp}_1 = \mathit{inp}_2$$
3. **トークン・駒コード往復 (`thm_62_piece_roundtrip`, `thm_62_sfen_token_roundtrip` `[証明済み]`)**:
   全28種の駒トークンおよび内部 `encodePiece` との双方向一意対応が確立済み。
4. **C++ 実装との残余ギャップ (`OBL-62-SFEN-HAND-OVERRIDE` `[未証明]` / `[構文対応]`)**:
   `kagero-tsume/src/proof/types.hpp` には `parse_sfen_checked` のみが存在し、対になる `format_sfen` シリアライザは未実装である。

---

## 4. 証明書のルート局面と利用者入力の結合保証

独立検証器が「利用者が指定した SFEN に対する証明書」を検証したと言い切るには、以下の**ルート局面結合契約（Root Binding Contract）**が必須である：

1. **ハッシュのみの結合の禁止**: `ExactBoardKey`（または `uint64_t` Zobrist ハッシュ）のみを証明書に記録しても、`PRE-03a` 衝突により異なる SFEN 入力を区別できない。
2. **結合条件**: 証明書ヘッダは「入力 SFEN 文字列（または正規化 `strict` SFEN）」と「使用した持駒モード（`complement` vs `explicit`）」を明示し、検証器は再パースした `ExactBoardKey` がルートノードの `ExactBoardKey` と一致することを検証しなければならない（不一致時は `STATE_MISMATCH` として Fail-Closed）。

---

## 5. 最小反例・回帰試験・`GMN-00` 裁定候補

### 5.1 最小反例

- **`thm_73_pre03a_hand_collision_witness` `[証明済み]`**:
  盤面歩0・攻方歩1・手番攻方の下で、受方歩0枚と受方歩1枚の異なる入力が `pre03aComplementKey` で同一キー（受方歩17枚）へ衝突する。

### 5.2 回帰試験仕様

| 試験 ID | 入力条件 | 期待動作 |
| :--- | :--- | :--- |
| `REG-SFEN-01` | 明示受方持駒付き SFEN を `strict` モードで読込 | `explicit` 持駒が保存され、補集合上書きされないこと |
| `REG-SFEN-02` | `PRE-03a` 補集合外（負の残駒数）となる不正 SFEN | サイレント飽和・負値ラップせず、パースエラー（Fail-Closed）となること |
| `REG-SFEN-03` | `strict` モードでの `format_sfen(parse_sfen_checked(s))` | 正規化後の再パース結果が元キーとビット単位で一致すること |

### 5.3 `GMN-00` 裁定候補

- **候補 A（推奨：明示モード分離）**: 詰将棋標準の `complement`（`PRE-03a`）と `explicit`（`strict`）を CLI／証明書ヘッダで明示分離し、証明書検証時はモード一致を必須化する。
- **候補 B（厳格統一）**: `parse_sfen_checked` の暗黙補集合上書きを廃止し、補集合展開を前処理ツール側へ分離する。
