# TASK-49：実将棋接続の形式検証と証明義務分解

- **作成日**: 2026-12-16
- **担当**: GMN-01（独立数学研究・監査責任者）
- **Lean 検証**: `formal/KageroPhase2.lean`（`Task49BridgeBisim`）

---

## 1. Lean で証明可能な部分と実装検証部分の分離

### 1.1 Lean 4 で形式化済みの部分 `[証明済み]`
`formal/KageroPhase2.lean`（`ShogiBridge` ＋ `Task49BridgeBisim`）にて、以下を機械証明した：
- **`BridgeBisim` 双模倣定理（`thm_49_bridge_bisim_wpos`, `thm_49_bridge_bisim_root_hist`）**：
  純粋仕様モデル `B1 : ShogiRulesetBridge S1 M1` と実装モデル `B2 : ShogiRulesetBridge S2 M2` の間に状態対応関係 `R : S1 → S2 → Prop` があり、最小義務（`turn_eq`, `check_eq`, `atk_fwd`, `atk_bwd`, `def_fwd`, `def_bwd`）を満たすならば、任意の深さ `d` で `WPos B1.toGame d s1 ↔ WPos B2.toGame d s2` および空初期履歴での `WHistB B1.toGame d s1 [] ↔ WHistB B2.toGame d s2 []` が完全に一致する。

### 1.2 実装検証が必要な最小証明義務への分解 `[未証明]`

| 仮定ID | 最小証明義務（Proof Obligation） | 検証手段（独立試験仕様） |
| --- | --- | --- |
| **`ASM-BRIDGE-01`** | **`OBL-B01a`（二歩・行き所のない駒）**：歩打時の筋チェックと 1・9 段（桂は 1・2・8・9 段）成強制の完全一致。<br>**`OBL-B01b`（王手放置禁止）**：擬似合法手適用後 `!is_in_check(nk, self)` の完全性。<br>**`OBL-B01c`（王手生成網羅）**：攻方 `legalChecks` が全王手（直接王手・空き王手・成り王手・打ち王手）を漏れなく生成すること。<br>**`OBL-B01d`（打ち歩詰め判定）**：`uchifuzume == FORBIDDEN` 時に `drop_pawn ∧ evasions.empty()` のみ除外（打ち歩王手は許可）。 | **`TEST-B01`**：1) 全駒種・全段・境界マス網羅単体テスト、2) 独立オラクル `tsume_oracle` との局面別全合法手集合一致試験（`INTEROP-01`）、3) 打ち歩詰め vs 打ち歩王手の境界 SFEN 群。 |
| **`ASM-BRIDGE-03`** | **`OBL-B03a`（状態正規化）**：`ExactBoardKey::normalize_unused_slots()` により盤面・手番・持駒が同値な局面が必ず同一キーに写ること。<br>**`OBL-B03b`（非衝突）**：異なる局面（盤上・持駒・手番）が同一キーへ写らないこと（Zobrist 単体ではなく完全キー比較）。<br>**`OBL-B03c`（遷移閉包性）**：`apply_move` が駒総数保存（`PRE-03a`）および盤外駒配列境界を破壊しないこと。 | **`TEST-B03`**：1) ランダム合法手順列による往復正規化・不変量テスト（駒総数保存）、2) JSON/SFEN デシリアライズ後の `is_normalized()` 強制検査（`AUD-2A-02`）、3) 変異テスト（`ADV-*`）。 |
| **`ASM-BRIDGE-04`** | **`OBL-B04a`（連続王手不変条件）**：全攻方手が王手である詰将棋では 4 回出現＝攻方反則負けのみ発生し引き分け千日手が発生しないこと。<br>**`OBL-B04b`（玉方再現誘導）**：`ContractB` の 2 回目再訪に対し、玉方が 4 回目出現まで同一応答を繰り返せること（`ASM-REP-03`）。 | **`TEST-B04`**：1) 連続王手千日手境界テスト（2回・3回・4回）、2) 非空履歴 `initial_history_moves` を持つ途中局面での `ContractB` 適用禁止／明示分離検査。 |
| **`G-06`** | **`OBL-G06a`（ビットマスク・利き）**：`STEP_MASK`, `SLIDE_MASK` 等のビット演算が 9×9 座標幾何と同値であること。<br>**`OBL-G06b`（整数境界）**：`SatBound` の `add1` / `min` がオーバーフローしない（または `VERIFY_BOUND_OVERFLOW` を返す）こと。<br>**`OBL-G06c`（探索無影響）**：TT・並列探索（1T〜8T）が証明 DAG の健全性を破壊しないこと。 | **`TEST-G06`**：1) `is_square_attacked_naive` と本格 `MoveGen::is_in_check` の全盤面・全駒配置整合試験（`AUD-2A-03`）、2) `INT32_MAX` 境界入力試験、3) 1T〜8T 決定性・外部検証器全通過試験。 |

---

## 2. 認識論的制約（有限テストの限界）

`TEST-B01`, `TEST-B03`, `TEST-B04`, `TEST-G06` の全件通過は、実装の信頼性を高める経験的証拠（`[実測済み]`）ではあるが、**全合法局面空間に対する全称命題（`ASM-BRIDGE-01/03/04`, `G-06`）の数学的証明（`[証明済み]`）ではない**。したがって、Lean 4 定理の最終適用ステータスは引き続き **`[条件付き証明済み]`** として維持する。
