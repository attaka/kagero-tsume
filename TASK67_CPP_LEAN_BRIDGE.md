# TASK-67：C++実装とLeanモデルの橋渡し

- **対象 C++ 実装**: `/Users/ataka/kagero-tsume` コミット `5e590b6`（`src/proof/verifier.cpp`, `src/proof/board_key.hpp`, `src/proof/types.hpp`, `src/proof/verifier.hpp`）
- **対象 Lean モデル**: `/Users/ataka/kagero-tsume-theory/formal/KageroPhase2.lean`（Section `Task61GeometricVerification`, `Task62BoardKeyAndSfen`, `Task63UchifuzumeCompleteness`）
- **監査原則**: `[証明済み]`（Lean 4 形式証明）、`[全有限領域網羅実測]`（C++ 実コードの全有限入力網羅テスト）、`[構文対応]`（コード読解による対応確認）、`[未証明]` を厳密に分離する。

---

## 1. 項目別対応・検証水準マトリクス

| 検証対象 | C++ 実装箇所 (`5e590b6`) | Lean モデル / 定理 | 検証水準 | 解消された義務 / 残余義務 |
|---|---|---|---|---|
| `STEP_MASK[2][15]` と座標幾何の同値性 | `verifier.cpp` 匿名名前空間 `STEP_MASK` | `thm_61_step_mask_equiv_geo`（240通り） | `[証明済み]` + `[全有限領域網羅実測]` | `OBL-61-STEP` 表データ同値性解消 |
| `SLIDE_MASK[2][15]` と座標幾何の同値性 | `verifier.cpp` 匿名名前空間 `SLIDE_MASK` | `thm_61_slide_mask_equiv_geo`（240通り） | `[証明済み]` + `[全有限領域網羅実測]` | `OBL-61-SLIDE` 表データ同値性解消 |
| 飛・角・香の遮蔽物・逆方向利き対称性 | `verifier.cpp:41-65` (`is_square_attacked_naive`) | `thm_61_opp_dir_neg`, `thm_61_attack_ray_symmetry` | `[証明済み]` + `[全有限領域網羅実測]` | `OBL-61-RAY` 解消（ループ境界は `[構文対応]`） |
| 桂馬（`KNIGHT`）の跳躍・盤端境界 | `verifier.cpp:106-123` (`dx ∈ {-1, 1}`, `dy = ±2`) | `geo_can_reach_empty`（C++ 実測側） | `[全有限領域網羅実測]` + `[構文対応]` | `181,440` 回の盤上全マス検証で一致 |
| 盤端境界・自駒遮蔽・敵駒捕獲 | `verifier.cpp:113-163` (`0 <= tx, ty < 9`) | C++ 実測プローブ | `[全有限領域網羅実測]` + `[構文対応]` | 盤外逸脱ゼロ確認 |
| 成り（`promote` / `must_promote` / `in_promo_zone`） | `verifier.cpp:27-39, 120-163`, `board_key.hpp:35-65` | C++ 実測プローブ（全 15 駒種・16,456 移動） | `[全有限領域網羅実測]` + `[構文対応]` | `OBL-61-PROMO` 実測解消 |
| 持ち駒（`black_hand[8]` / `white_hand[8]`）と駒保存 | `board_key.hpp:84-135`, `verifier.cpp:234-257` | `thm_58_piece_conservation_drop`, `thm_58_piece_conservation_capture` | `[証明済み]` + `[構文対応]` | `OBL-B03a` 算術保存は証明済み |
| 二歩（`nifu`）および行き所のない駒の打ち禁 | `verifier.cpp:69-99` (`pawn_file[9]`, `must_promote`) | C++ 実測プローブ（`162` 盤面 + 桂香銀 `6` 系統） | `[全有限領域網羅実測]` + `[構文対応]` | `OBL-61-DROP` 実測解消 |
| `Piece` エンコード・`ExactBoardKey` 正規化 | `board_key.hpp:20-33, 98-127` | `thm_62_piece_roundtrip`, `thm_62_piece_injective`, `thm_62_normalize_idempotent`, `thm_62_normalized_ext` | `[証明済み]` + `[全有限領域網羅実測]` | `OBL-62-KEY` 解消（`sizeof == 98` 含め確認） |
| SFEN 駒トークン往復性 | `verifier.cpp` SFEN パーサ | `thm_62_sfen_token_roundtrip`, `thm_62_sfen_token_injective` | `[証明済み]`（トークン） / `[構文対応]`（文字列全体） | `OBL-62-SFEN` 部分解消（パーサ全体は未形式化） |

---

## 2. C++ 全有限領域網羅実測の生ログと検証内訳 `[全有限領域網羅実測]`

コミット `5e590b6` の `src/proof/{board_key.hpp, sat_bound.hpp, types.hpp, verifier.hpp, verifier.cpp}` をリンクし、純粋な座標幾何仕様（`geo_step`, `geo_slide`, `geo_can_reach_empty`）と C++ 実装（`rules::generate_shogi_legal_moves`, `detail::is_square_attacked_naive`, `ExactBoardKey::is_normalized`, `make_piece`, `promote_pt`, `unpromote_pt`）を全有限入力で突合した。

### 2.1 実行コマンドと生出力

```text
$ clang++ -std=c++20 -O2 -I/tmp/task67_probe /tmp/task67_probe/verifier.cpp /tmp/task67_probe/probe_task67.cpp -o /tmp/task67_probe/probe_bin && /tmp/task67_probe/probe_bin
sizeof_ExactBoardKey=98 piece_valid=29 piece_invalid=227 rt_ok=28 attack_checks=181440 promo_checks=16456 nifu_checks=162 drop_deadend_checks=6
```

### 2.2 各実測項目の網羅性

1. **`sizeof(ExactBoardKey) == 98`**: `board[81] + black_hand[8] + white_hand[8] + turn(1)` でパディング 0 バイトをコンパイル時 `static_assert` で確認。
2. **全 256 バイト `Piece` 領域 (`piece_valid=29, piece_invalid=227`)**: `0x00`（空）および先手 14 種・後手 14 種の計 29 値のみが `ExactBoardKey::is_normalized()` を通過し、残り 227 値が拒否されることを全数検査。
3. **`make_piece` / `piece_color` / `piece_type` 往復 (`rt_ok=28`)**: 先後 2 × 駒種 14 = 28 通り全数で往復一致。
4. **`attack_checks=181440`**: 2 手番 × 14 駒種 × 81 開始マス × 80 到達先マスの全 181,440 組合せについて、`generate_shogi_legal_moves` の盤上移動到達集合、`is_square_attacked_naive` の利き判定、および純粋座標幾何 `geo_can_reach_empty` が完全一致。
5. **`promo_checks=16456`**: 盤上移動が生成される全 16,456 ケースで、`in_promo_zone`（先手 `y <= 2`、後手 `y >= 6`）と `must_promote`（歩香の最終段、桂の奥2段）に基づく成・不成の生成有無が完全一致。
6. **`nifu_checks=162`**: 2 手番 × 81 マスに自歩を置いた全盤面で、歩打ちが同一筋 (`tx == fx`) と最終段 (`ty == 0` / `8`) を除いた `8 × 8 = 64` マスのみに生成されることを全数確認。
7. **`drop_deadend_checks=6`**: 香（72マス）・桂（63マス）・銀（81マス）の持ち駒打ち生成数を先後各 3 種＝6 系統で全数確認。

---

## 3. 解消範囲と残存する C++ ↔ Lean ギャップ（`OBL-IMPL-01`）

- **解消された範囲**:
  - ビットマスク定数（`STEP_MASK`, `SLIDE_MASK`）、駒コード、SFEN 駒トークン、正規化冪等性、駒保存の算術、および 1 駒単位の盤上移動・成り・打ち禁（二歩・行き所なし）の C++ 実測網羅は完全に担保された。
- **残存するギャップ（`[未証明]` / `[構文対応]` 止まり）**:
  1. `verifier.cpp` の **C++ AST から Lean への機械的抽出は未実施**（`OBL-IMPL-01`）。したがって、「複合盤面（多駒遮蔽・ピン・王手放置フィルタ）を含む C++ ループ全体が `ShogiRulesetBridge` の任意の入力でバグを持たない」ことは依然として `[構文対応]`＋テスト依存である。
  2. `parse_certificate_json` 等の JSON / SFEN 文字列パーサ全体の全入力域形式証明は未実施（`OBL-62-SFEN-PARSER`）。
  3. C++ `Ruleset` の `DUAL_KING` における受方逆王手打ち歩詰め仕様差（TASK-68 参照）。
