# TASK-40：Lean 形式検証の独立性強化監査報告

- **作成日**: 2026-12-16
- **担当**: GMN-01（独立数学研究・監査責任者）
- **対象**: `/Users/ataka/kagero-tsume-theory/formal/KageroPhase2.lean`（Lean `v4.36.0`、全39定理）

---

## 1. 全39定理の独立監査結果（仮定・結論・依存公理・健全性）

`formal/KageroPhase2.lean` を Lean `v4.36.0` でコンパイルし、全39定理（既存34定理＋新規 `ShogiBridge` 5定理）の `#print axioms` および仮定の非循環性・非空虚性を監査した。

- **`sorry` / `admit` / カスタム公理**: **0 件**（標準 Lean 公理 `propext`, `Classical.choice`, `Quot.sound` のみ使用、多くの定理は公理ゼロの構成的証明）。
- **循環仮定・過強仮定・空虚証明の検査**:
  - **非空虚性**：`ceGame`（6節点）、`mate1Game`（2節点）、`simGame`（4節点）、`thm_dag_01_counterexample` により、各反例定理・前提条件が実際に充足可能（空虚真でない）ことを具体モデルで裏付け済み。
  - **循環なし**：位置ゲーム（`WPos`）$\leftrightarrow$ 空履歴ゲーム（`WHistB ... []`）の等価性（`root_equiv_empty`）は、`wpos_to_histB_inv` による祖先不詰み不変量を用いた整礎帰納法で証明されており、循環論証はない。

### 主要定理群の依存関係と適用範囲

| セクション | 定理数 | 依存公理範囲 | 適用対象（抽象 vs 実将棋） |
| --- | --- | --- | --- |
| `PositionalAndHistory` | 5 | なし 〜 `{propext, Classical.choice, Quot.sound}` | 任意の有限分岐 `Game Pos`（`ShogiBridge` 経由で実将棋へ適用） |
| `NoMateStrategyGraph` | 2 | なし | 任意の有限分岐 `Game Pos` |
| `HandDominance` | 1 | なし | 任意の `Dominates G le` を満たす `Game Pos` |
| `Counterexamples` | 3 | `{propext, Quot.sound}` 〜 3公理 | 具体小規模モデル（`ceGame`, `V=[0..4]`） |
| `SatBoundThreshold` | 9 | なし 〜 3公理 | 任意の `Game Pos` 上の `LBTree` |
| `MudaaiTheory` | 7 | `{propext}` 〜 3公理 | `PriceWins` モデルと `simGame` |
| `MudaaiComposition` | 5 | なし 〜 3公理 | 任意の `Game Pos` 上の `PriceWins` と `simGame` |
| `CompositionAndSakui` | 6 | なし 〜 3公理 | `ExactPrice` / `ShortestPos` / `CookFreeAt` |
| `ShogiBridge`（新規） | 5 | なし 〜 `{propext, Quot.sound}` | `ShogiRulesetBridge State Move`（`ASM-BRIDGE-01..03` を型として明示） |

---

## 2. `ASM-BRIDGE-01..04` の形式化と未証明部分の明示

TASK-40 として `formal/KageroPhase2.lean` に `section ShogiBridge` を新設し、具体的な将棋規則インターフェース `ShogiRulesetBridge State Move`（`turn`, `isInCheck`, `legalChecks`, `legalEvasions`, `applyMove`）を定義した上で、以下を機械証明した：

- `thm_40_bridge_mated_iff`（`ASM-BRIDGE-02`）：`B.toGame.isMated s = true` と「`turn = def` かつ王手かつ応手空」の同値性。
- `thm_40_bridge_root_equiv`：具象将棋ゲームにおける空初期履歴ルート同値性。
- `thm_40_bridge_satbound_sound`：具象将棋ゲームにおける `SatBound` 案1健全性。
- `thm_40_bridge_nomate_sound`：具象将棋ゲームにおける閉防御集合の不詰み健全性。
- `thm_40_bridge_hand_dominance_pos`：具体規則上の `ShogiHandDominates B le` から `WPos B.toGame` の単調性を導出。

### 明示的に残存する未証明部分（`[未証明]`）
1. **9×9 C++/Rust 実装が `ShogiRulesetBridge` を忠実に実装していること（G-01 / G-06）**:
   `verifier.cpp` の `ExactBoardKey`、`generate_legal_checks`（二歩・打ち歩詰め・行き所のない駒除外）、`generate_legal_evasions` が将棋公式規則と一致することの Lean 上の証明は未実施（`tsume_oracle` との差分・変異テストで担保）。
2. **`ASM-BRIDGE-04`（4回千日手と `ContractB` の完全同値性）**:
   実将棋の4回同一局面千日手規則と `WHistB`（2回再訪）の同値性は、抽象到達可能性の最小不動点としては対応するが、連続王手の千日手等の将棋固有規則との完全な Lean 上の接続は未証明。
3. **単一共通起点 9×9 実将棋 GHI 反例（`OPEN-01` / `THM-06`）**:
   引き続き `[未証明]` として隔離維持する。
