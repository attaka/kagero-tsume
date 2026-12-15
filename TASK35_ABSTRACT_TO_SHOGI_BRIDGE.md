# TASK-35：抽象数学と実将棋実装の接続報告書

- **作成日**: 2026-12-16
- **担当**: GMN-01（独立数学研究・監査責任者）
- **対象**: `formal/KageroPhase2.lean` の抽象定理と 9×9 実将棋 / KT（C++）/ RT（Rust）/ `tsume-lab` 実装の接続計画

---

## 1. 未証明ギャップ G-01〜G-06 の依存関係・優先順位・解消計画

| ID | ギャップ概要 | 依存元 | 優先度 | 解消計画（Phase 2F〜4） |
| --- | --- | --- | --- | --- |
| **G-05** | RT 側 `value_lower_bound` DAG 抽出未実装（`LengthBounds.lower` のみ） | なし（ゲート B ブロッカー） | **P0** | RT 側 `tt_dfpn.rs` 等から `ATTACK_ALL` / `DEFEND_CHOICE` / `BOUND_EXHAUSTED` を含む `tsume.cert.v1` DAG を生成し、KT `verifier.cpp` で相互検証する。 |
| **G-04** | 無制限不詰み閉位置戦略正規化器（`NO_MATE` 完全接続） | なし（Stage 2C/2D） | **P0** | ループ許容型 `DisproofCertificate` / `NoMateCertificate` と Lean 定理 `thm_08_nomate_soundness`（`IsClosedDefenderSet`）の1対1対応を独立検証器で確認する。 |
| **G-01** | 抽象 `Game Pos` と 9×9 実将棋規則（二歩・打ち歩詰め・行き所のない駒・4回千日手）の同型性未証明 | 基礎層（他全ギャップの前提） | **P1** | Lean 4 上で小盤面または 9×9 `ExactBoardKey`・合法手生成の純粋関数モデルを定義し、`tsume_oracle` とのプロパティテストおよび主要不変条件（王手放置禁止・打ち歩詰め除外）の形式化を段階的に進める。 |
| **G-06** | C++ / Rust 実装と Lean モデルの形式的洗練（Refinement）未実施 | G-01 | **P1** | 整数境界（`SatBound` の `UINT32_MAX` 飽和）・ハッシュ衝突非許容（`ExactBoardKey` 完全一致検査）を契約テスト（変異テスト 27/27 等）で継続担保しつつ、重要アルゴリズム（`AncUnion`, `Dep(v)`）の仕様抽出を進める。 |
| **G-03** | RT 持駒包絡の多項式変換と `ProofDag` 共有条件 | G-01 | **P2** | `thm_05_hand_dominance_pos` を履歴付き条件および `ExactBoardKey` の優越半順序へ拡張し、打ち歩詰め・二歩例外の厳密ガード条件を Lean で証明する。 |
| **G-02** | 単一共通起点 9×9 実将棋 GHI 反例（`OPEN-01`）・単一共通プレフィックス反例（`THM-06`） | G-01 | **P2** | `tsume_oracle` を用いた構成的反例探索を継続する（未発見を非存在の証明として扱わない方針を維持）。 |

---

## 2. Lean 抽象ゲームと 9×9 実将棋の対応に必要な定理・仮定の明示

`formal/KageroPhase2.lean` における `Game Pos` の定理（34個、0 `sorry`）を 9×9 実将棋へ適用するには、以下の **橋渡し仮定（Bridge Assumptions）** が成立している必要がある（現時点ではテスト・監査により経験的に担保されており、Lean 上の機械証明は未了＝G-01）：

1. **有限分岐性と合法手一致（`ASM-BRIDGE-01`）**:
   `G.succ p` が `rules::generate_legal_checks(p)`（`turn = ATK` 時）および `rules::generate_legal_evasions(p)`（`turn = DEF` 時）と集合として一致すること（特に `uchifuzume == FORBIDDEN` のときの歩打ち詰み除外を含む）。
2. **詰み判定の完全性（`ASM-BRIDGE-02`）**:
   `G.isMated p = true` が「`turn = DEF` かつ王手状態かつ `generate_legal_evasions(p).empty()`」と必要十分であること。
3. **状態同値性と正規化（`ASM-BRIDGE-03`）**:
   `ExactBoardKey` の等値性が盤面・手番・両者持駒の完全一致を表し、空きスロットや不可視ビットによる偽不一致・偽一致を起こさないこと（`ExactBoardKey::normalize_unused_slots()` の正当性）。
4. **4回千日手と `ContractB` の対応（`ASM-BRIDGE-04`）**:
   空初期履歴でのルート同値性定理（`root_equiv_empty`）が、実将棋の4回同一局面千日手規則の下でも、2回再訪（攻方敗北契約）を無限ループ回避に用いる限り同一の勝敗・最短手数を与えること。

---

## 3. 全予算の価値保存と実装上の履歴状態・循環処理の監査

1. **全予算の価値保存（`thm_27_global_value_preservation` / `thm_33_global_exact_preservation`）の適用範囲**:
   この定理は位置ゲーム上の無サイクル帰納的勝利述語 `PriceWins` に対して証明されている。一方、実際の 9×9 将棋探索では千日手（循環）が存在し、履歴スタック $\text{hist}$ を伴う `WHistB` 上で評価される。
2. **実装接続時の必須不変条件**:
   - **循環回避（千日手）との干渉**: 無駄合縮約によってコストが $1 \to 0$ になっても、辺の遷移先局面自体は不変であるため、**履歴再訪（`p ∈ hist`）の有無は縮約前後で変化しない**。ただし、ある経路で千日手回避のために選ばれた手と別経路の手が異なるとき、履歴依存 TT からの値流用は `S5` ガード（$P_{\text{now}} \subseteq P_{\text{proof}}$）と縮約状態一致の両方を満たす場合にのみ健全である。
   - **高さ上限と `SatBound` の整合**: `PriceWins` の戦略木高さ `h` は「無限ループを含まない有限詰み戦略木」を保証する一方、探索深さ・コスト予算 `n` は `SatBound` の有限値 $d \le \text{UINT32\_MAX}-1$ に対応する。

---

## 4. KT・RT・`tsume-lab` で共通利用できる数学契約の抽出

3者で共有し、単一の真実源（Single Source of Truth）とすべき数学契約は以下の4点に集約される：

1. **履歴契約とルート同値契約（`ContractB` / `ContractA`）**:
   `initial_sfen` + `initial_history_moves` の5条件、および途中節点での経路依存性（`Dep(v) ≠ ∅` 共有禁止・`AncUnion` 検査）。
2. **`SatBound` 案1下界契約**:
   `BOUND_EXHAUSTED` の `¬IsMated` 必須検査 + `Finite(0)` + `proven_lb(root) >= Finite(d)`（`BOUNDARY-SB-01/02` を共通適合テストとする）。
3. **価格付き無駄合契約（`PriceWins` + 逐次再評価 + `S5` ガード）**:
   3値判定（`Futile` / `NonFutile` / `Unknown`）、逐次再評価による大域価値保存、`mudaai.v1` における `reduction_order` 明示義務。
4. **Layer 0〜2 階層分離と `tsume.cert.v1` / `sakui.cert.v1` 交換契約**:
   基本モデル（`none_base_model`）の最短手数 $M^*(P_0)$ と、無駄合縮約後手数・作意本線・無余詰証明をプロトコルヘッダで厳密に分離し、`tsume-lab` が相互検証できる共通インターフェースを維持する。
