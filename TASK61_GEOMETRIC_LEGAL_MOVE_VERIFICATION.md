# TASK-61：実将棋合法手生成の幾何学的形式検証

- **基準リポジトリ／コミット**: `/Users/ataka/kagero-tsume` (`5e590b6`), `/Users/ataka/kagero-tsume-theory` (`60cd107` 拡張)
- **形式化ファイル**: `formal/KageroPhase2.lean` (`section Task61GeometricVerification`)
- **判定**: `[証明済み]`（9×9幾何定義とのビットマスク同値性・方向反転・線分遮蔽対称性）／`[仮定依存]`（C++実装コードとLean定義の構文的対応）

---

## 1. 検証対象（`5e590b6:src/proof/verifier.cpp` / `types.hpp`）

C++ 実装における駒の移動定義（`DX[8]`, `DY[8]`, `STEP_MASK[2][15]`, `SLIDE_MASK[2][15]`）と 9×9 盤面上の純粋座標幾何学的移動定義との同値性を検証した。

- **方向配列** (`verifier.cpp` L10–11):
  - `DX[8] = {0, 1, 1, 1, 0, -1, -1, -1}`
  - `DY[8] = {-1, -1, 0, 1, 1, 1, 0, -1}`
  - インデックス対応: `0:N(0,-1), 1:NE(1,-1), 2:E(1,0), 3:SE(1,1), 4:S(0,1), 5:SW(-1,1), 6:W(-1,0), 7:NW(-1,-1)`
- **ビットマスクテーブル** (`verifier.cpp` L13–25):
  - `STEP_MASK[0]` (BLACK): `{0x00, 0x01, 0x00, 0x00, 0xAB, 0xD7, 0x00, 0x00, 0xFF, 0xD7, 0xD7, 0xD7, 0xD7, 0x55, 0xAA}`
  - `STEP_MASK[1]` (WHITE): `{0x00, 0x10, 0x00, 0x00, 0xBA, 0x7D, 0x00, 0x00, 0xFF, 0x7D, 0x7D, 0x7D, 0x7D, 0x55, 0xAA}`
  - `SLIDE_MASK[0]` (BLACK): `{0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0xAA, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0xAA, 0x55}`
  - `SLIDE_MASK[1]` (WHITE): `{0x00, 0x00, 0x10, 0x00, 0x00, 0x00, 0xAA, 0x55, 0x00, 0x00, 0x00, 0x00, 0x00, 0xAA, 0x55}`
- **王手判定走査** (`types.hpp` L253–296 `is_square_attacked_naive`):
  - 対象マス `(tx, ty)` から方向 `d` に外向き走査し、逆方向 `opp_d = (d + 4) & 7` を用いて距離 1 なら `STEP_MASK`、距離 `≥ 1` なら `SLIDE_MASK` と照合し、最初の非空マスで停止する。桂馬は `knight_from_dy = (attacker == BLACK) ? 2 : -2`, `dx ∈ {-1, 1}` で別判定する。

---

## 2. Lean 4 形式検証結果（`formal/KageroPhase2.lean`）

| 定理名 | 検証内容 | ステータス | 依存公理 |
| :--- | :--- | :--- | :--- |
| `thm_61_opp_dir_neg` | `oppDir d = (d + 4) % 8` に対し `dirDx (oppDir d) = - dirDx d`, `dirDy (oppDir d) = - dirDy d`, `oppDir (oppDir d) = d` | `[証明済み]` | `propext, Quot.sound` |
| `thm_61_step_mask_equiv_geo` | 全240通り `(color ∈ {black, white}, pt ∈ 0..14, d ∈ Fin 8)` で `cppHasStep c pt d = geoCanStep c pt (dirDx d) (dirDy d)` | `[証明済み]` | `propext, Classical.choice, Quot.sound` |
| `thm_61_slide_mask_equiv_geo` | 全240通りで `cppHasSlide c pt d = geoCanSlide c pt (dirDx d) (dirDy d)` | `[証明済み]` | `propext, Classical.choice, Quot.sound` |
| `thm_61_attack_ray_symmetry` | 移動元 `(sx, sy)` から方向 `d` に `k ≥ 1` マス進んだ先 `(tx, ty)` への遮蔽判定 `rayClear` と、`(tx, ty)` から `oppDir d` への逆走査 `rayClear` の同値性 | `[証明済み]` | `propext, Classical.choice, Quot.sound` |

### 全駒種・成駒・盤端・遮蔽物の網羅性

1. **全駒種・先後・成駒**:
   - 歩 (`0x01`/`0x10`)、香 (`SLIDE 0x01`/`0x10`)、銀 (`0xAB`/`0xBA`)、金・と・杏・圭・全 (`0xD7`/`0x7D`)、玉 (`0xFF`)、角 (`SLIDE 0xAA`)、飛 (`SLIDE 0x55`)、馬 (`STEP 0x55` + `SLIDE 0xAA`)、龍 (`STEP 0xAA` + `SLIDE 0x55`) の全240通りのビット位置が、ビット演算を含まない純粋座標述語 `geoCanStep` / `geoCanSlide` と一致することを機械検証した。
   - 桂馬は `STEP_MASK`/`SLIDE_MASK` ともに `0x00` であり、先手 `(±1, -2)`・後手 `(±1, +2)` の跳躍規則が別分岐で扱われる構造を確認した。
2. **盤端・遮蔽物**:
   - `rayClear` により、途中のマス `1 .. k-1` の非空判定（遮蔽物停止）が順方向移動生成と逆方向王手走査で完全に一致することを証明した（`thm_61_attack_ray_symmetry`）。

---

## 3. 実装対応の残余証明義務

| 義務ID | 内容 | 区分 | 残余理由 |
| :--- | :--- | :--- | :--- |
| `OBL-61-CPP-TABLE` | `verifier.cpp` L10–25 の数値リテラルと Lean `cppStepMask`/`cppSlideMask` の一致 | `[仮定依存]` | C++ AST を直接 Lean へ取り込む自動抽出器が未接続 |
| `OBL-61-KNIGHT-BOUNDS` | 桂馬跳躍・打ち駒・二歩・行き所のない駒・盤端 `0 ≤ x, y < 9` 境界チェックのC++全分岐検証 | `[仮定依存]` | ビットマスク外の擬似合法手ループは C++ レベルの監査対象 |

---

## 4. 結論

`STEP_MASK` / `SLIDE_MASK` と 9×9 座標幾何定義の全240ケース同値性、および `is_square_attacked_naive` の逆方向走査・遮蔽対称性は Lean 4.36.0 上で `sorry` なしに `[証明済み]` である。C++ ソースコードとの構文的同値性のみ `[仮定依存]` として残る。
