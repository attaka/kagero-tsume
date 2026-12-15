# TASK-58：実将棋完全双模倣研究（`ASM-BRIDGE-01..04` の分解と Lean 4 形式化）

- **作成日**: 2026-12-16（JST）
- **作成担当**: GMN-01（独立数学監査担当）
- **Lean 検証**: `formal/KageroPhase2.lean`（`Task58ShogiBridgeDecomposition`、Lean 4.36.0、0 `sorry`・0 カスタム公理）

---

## 1. `ASM-BRIDGE-01..04` の証明義務分解と形式化状況

| 仮定 ID | 対象責務 | 分解された最小証明義務 | 検証状態 | 根拠（Lean 定理 / 実測） |
|---|---|---|---|---|
| **`ASM-BRIDGE-01`** | 合法手生成の完全一致 | `OBL-B01a`（二歩・行き所のない駒）<br>`OBL-B01b`（自玉王手放置禁止）<br>`OBL-B01c`（全合法王手・逃れ手網羅）<br>`OBL-B01d`（打ち歩詰め除外 vs 打ち歩王手許容） | 接続構造・打ち歩詰め仕様：**`[証明済み]`**<br>9×9 盤面走査一致：**`[実測済み]` / `[未証明]`** | Lean: `thm_58_decomposed_implies_bisim`, `thm_58_uchifuzume_filter_sound`<br>実測: `oracle_differential_moves` 10/10 |
| **`ASM-BRIDGE-02`** | 手番・王手・詰み終端一致 | `OBL-B02a`（`turn` 一致）<br>`OBL-B02b`（`isInCheck` 定義一致 → `isMated` 一致） | 終端同値性導出：**`[証明済み]`**<br>利きビットマスク幾何：**`[実測済み]` / `[未証明]`** | Lean: `thm_40_bridge_mated_iff`, `thm_49_bridge_bisim_wpos` |
| **`ASM-BRIDGE-03`** | 状態表現・遷移保存 | `OBL-B03a`（`ExactBoardKey::is_normalized()`）<br>`OBL-B03b`（`PRE-03a` 駒総数保存）<br>`OBL-B03c`（`applyMove` 同態写像） | 駒打ち／駒取り保存則：**`[証明済み]`**<br>C++ 配列・メモリ操作一致：**`[実測済み]` / `[未証明]`** | Lean: `thm_58_piece_conservation_drop`, `thm_58_piece_conservation_capture`<br>実測: `test_phase2a` / `test_normalization_and_mutants` |
| **`ASM-BRIDGE-04`** | 履歴・千日手帰着 | `OBL-B04a`（空初期履歴 `WPos ↔ WHistB []`）<br>`OBL-B04b`（連続王手 4 回千日手への帰着） | 空初期履歴ルート同値：**`[証明済み]`**<br>C++ 4 回千日手実装：**`[実測済み]`** | Lean: `thm_58_decomposed_hist_equiv`, `root_equiv_empty`<br>実測: `tsume_oracle` `O08` |

---

## 2. 新規追加 Lean 4 定理（`formal/KageroPhase2.lean`、`[証明済み]`）

`section Task58ShogiBridgeDecomposition` にて以下 6 定理を新たに機械証明した：
1. `thm_58_decomposed_implies_bisim`: 分解義務 `DecomposedBridgeObligations B1 B2 R` が `BridgeBisim B1 B2 R` を導くこと。
2. `thm_58_decomposed_wpos_equiv`: 分解義務から全深さ `d` の位置ゲーム価値一致 `WPos B1.toGame d s1 ↔ WPos B2.toGame d s2` が従うこと。
3. `thm_58_decomposed_hist_equiv`: 分解義務から空初期履歴の履歴付き価値一致 `WHistB B1.toGame d s1 [] ↔ WHistB B2.toGame d s2 []` が従うこと。
4. `thm_58_piece_conservation_drop`: 持駒からの駒打ち遷移が `boardCount + handCount + oppHand = total` を保存すること。
5. `thm_58_piece_conservation_capture`: 盤上駒の捕獲遷移（成駒の不成化含む）が `boardCount + handCount + oppHand = total` を保存すること。
6. `thm_58_uchifuzume_filter_sound`: `uchifuzume == FORBIDDEN` が「歩打ちかつ次局面で詰み」の着手のみを除去し、非詰み歩打ち王手を保存すること。

---

## 3. C++ 実装との対応に残る仮定（`[未証明]` 境界の明示）

以下の具体コード詳細は Lean 4 の C++ AST/意味論検証対象外であり、独立オラクル差分試験（`oracle_differential_moves` 10/10、`INTEROP-01`）および ASan/UBSan テストによる経験的保証（`[実測済み]`）にとどまる：
1. `src/proof/verifier.cpp` の `STEP_MASK[2][15]` / `SLIDE_MASK[2][15]` ビットマスク表と 9×9 駒移動規則の座標幾何的同値性。
2. `generate_pseudo_legal_moves` の盤面走査・成強制（`must_promote`）・二歩判定ループの網羅性。
3. `parse_sfen_checked` の文字パースと `ExactBoardKey`（98 バイト固定長配列）への写像の単射性。
