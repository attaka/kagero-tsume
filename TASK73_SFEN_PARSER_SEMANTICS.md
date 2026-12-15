# TASK-73：`OBL-62-SFEN-PARSER` 意味保存性監査

- **監査対象**: `d352ab7:src/proof/types.hpp:437-640`（`parse_sfen_checked`）、`board_key.hpp`（`ExactBoardKey`）
- **Lean 4 モデル**: `formal/KageroPhase2.lean`（Section `Task62BoardKeyAndSfen`, `thm_73_pre03a_hand_collision_witness`）
- **監査原則**: `[証明済み]`・`[全有限領域網羅実測]`・`[構文対応]`・`[未実装/未証明]` を厳密に区別する。

---

## 1. SFEN パーサ（`parse_sfen_checked`）の意味保存性監査表

| 監査項目 | 実装箇所 (`types.hpp`) | 検証内容と現状 | 検証水準 |
|---|---|---|---|
| **盤面・手番の意味保存** | L484-573 | 9段×9筋検証、駒文字 `PLNSGBRK`+成 `+`、手番 `b`/`w`、`expected_turn_override` 一致検査 | `[構文対応]`（駒トークン往復のみ `thm_62_sfen_token_roundtrip` で `[証明済み]`） |
| **駒数保存と不正駒コード排除** | L542-546, 617-622, `board_key.hpp` | `TOTAL_PIECES` 上限検査（`sum <= TOTAL_PIECES[pi]`）。256バイト `Piece` 領域は 29 有効 / 227 無効を全数確認 | `[構文対応]` + `[全有限領域網羅実測]`（`Piece` 単射性は `[証明済み]`） |
| **片玉／双玉の識別** | L554-565 | `SINGLE_KING`: 攻方玉 0・受方玉 1。<br>`DUAL_KING`: 先手玉 1・後手玉 1 | `[構文対応]` |
| **`ExactBoardKey` 正規化との整合性** | L473, 623-629 | デフォルト初期化で未使用スロット `hand[0] == 0` かつ `make_piece` は正規コードのみ生成。構造体正規化冪等性は `thm_62_normalize_idempotent` | `[証明済み]`（構造体正規化） / `[構文対応]`（パーサ側） |
| **不正入力・曖昧入力の拒否** | L454-552, 578-637 | 段幅 ≠ 9、連続数字、末尾 `+`、`+G`/`+K`、初期二歩・行き所のない駒、持駒先頭0・`count < 2`・重複駒種、非手番玉への王手放置を拒否 | `[構文対応]` |
| **JSON 証明書内局面との同値性** | `verifier.cpp:446`, `extractor_lb.cpp:458-467` | 両者とも `parse_sfen_checked` を通じて同一 `ExactBoardKey` を生成し、`operator==` で突合 | `[構文対応]` |
| **`parse` / `serialize` 往復性** | — | **`src/proof/` 内に SFEN シリアライザ（`format_sfen`）が存在しない** | **`[未実装]` / `[未証明]`** |
| **異なる意味を持つ局面の同一キー化防止** | L623-629 | **【監査発見事項】下記 §2 の `PRE-03a` 受方持駒上書き問題あり** | **`[反例発見]`**（`thm_73_pre03a_hand_collision_witness`） |

---

## 2. 発見された意味論上の不整合：`PRE-03a` 受方持駒の暗黙上書き（`OBL-62-SFEN-HAND-OVERRIDE`）

`types.hpp:617-630` において、`parse_sfen_checked` は以下の処理を行っている：

```cpp
const int sum = board_pt_count[pt] + explicit_black[pt] + explicit_white[pt];
if (sum > TOTAL_PIECES[pi]) {
    return malformed("total piece count exceeds standard limit");
}
if (expected_attacker == Color::BLACK) {
    key.black_hand[pi] = static_cast<uint8_t>(explicit_black[pt]);
    key.white_hand[pi] = static_cast<uint8_t>(TOTAL_PIECES[pi] - board_pt_count[pt] - explicit_black[pt]);
}
```

### 問題点（`thm_73_pre03a_hand_collision_witness` で形式化）
- `sum <= TOTAL_PIECES[pi]` を通過したあと、**受方持駒（`expected_attacker == BLACK` のときの `explicit_white[pt]`）の値は `key.white_hand[pi]` に反映されず、常に補数 `TOTAL_PIECES[pi] - board_pt_count[pt] - explicit_black[pt]` で上書きされる**。
- 結果として、盤面と攻方持駒が同じで「受方持駒表記だけが異なる 2 つの SFEN」（例：`"..." b P 1` と `"..." b Pp 1`）が、異なる意味（受方持歩 17 枚 vs 1 枚という入力意図）を持ちながら**同一の `ExactBoardKey` に写像される**。
- 詰将棋の `PRE-03a` 規約（「盤上と攻方持駒以外の残余駒はすべて受方持駒とみなす」）を厳格に運用するのであれば、以下のいずれかの明文化・修正が必要となる：
  1. **厳格拒否案（推奨）**: `explicit_defender[pt] != 0` かつ `explicit_defender[pt] != TOTAL_PIECES[pi] - board_pt_count[pt] - explicit_attacker[pt]` の入力を `MALFORMED_HEADER_OR_SFEN` として拒否する（補数と一致する明示、または受方持駒無表記のみ許可）。
  2. **明示的正規化規約案**: SFEN 受方持駒は `sum <= TOTAL` 検査後に常に `PRE-03a` 補数へ射影する正規化であることを正本仕様に明記する（ただしこの場合、非補数 SFEN に対する単射性は放棄される）。

---

## 3. 残余義務と解消条件

1. **`OBL-62-SFEN-HAND-OVERRIDE`**: 上記 `PRE-03a` 受方持駒不一致の拒否／射影方針の決定と実装。
2. **`OBL-62-SFEN-ROUNDTRIP`**: 正規化された `format_sfen(ExactBoardKey)` の実装と、`parse_sfen_checked(format_sfen(k)) == k` のテスト／形式検証。
3. **`OBL-62-SFEN-PARSER-TOTAL`**: `parse_sfen_checked` 文字列パーサ全体の Lean 形式化（現状はトークン往復 `[証明済み]` + 構造体正規化 `[証明済み]` + パーサ本体 `[構文対応]`）。
