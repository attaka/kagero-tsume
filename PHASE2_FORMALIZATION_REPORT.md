# Phase 2 形式検証可能性調査・実行報告書（PHASE2_FORMALIZATION_REPORT — TASK-12 確定版）

- **担当**: 独立数学研究担当（GMN-01）
- **対象ファイル**: [formal/KageroPhase2.lean](file:///Users/ataka/kagero-tsume/formal/KageroPhase2.lean)
- **固定ツールチェーン**: `leanprover/lean4:v4.36.0`（[formal/lean-toolchain](file:///Users/ataka/kagero-tsume/formal/lean-toolchain) に固定）
- **実行環境**: `/Users/ataka/.elan/toolchains/leanprover--lean4---v4.36.0/bin/lean`（終了コード `0`）

---

## 1. 形式検証の実行結果（TASK-12）

`formal/KageroPhase2.lean` を Lean 4.36.0 コンパイラで実際にコンパイルし、**`sorry` 0 件、`admit` 0 件、独自公理 0 件、循環依存 0 件** で全定理の型検査を通過した。

### 1.1 `#print axioms` 監査結果

| Lean 定理名 | 対応理論ID | `#print axioms` の出力 | 依存分類 |
|---|---|---|---|
| `KageroPhase2.wpos_mono` | `DEF-04` 単調性 | `does not depend on any axioms` | 構成的（無公理） |
| `KageroPhase2.histB_implies_pos` | `THM-02` / `THM-REP-02`（健全性方向） | `does not depend on any axioms` | 構成的（無公理） |
| `KageroPhase2.wpos_to_histB_inv` | `LEM-REP-01` 相当不変量 | `[propext, Classical.choice, Quot.sound]` | Lean 標準古典論理公理のみ |
| `KageroPhase2.pos_implies_histB_empty` | `THM-02` / `THM-REP-02`（完全性方向） | `[propext, Classical.choice, Quot.sound]` | Lean 標準古典論理公理のみ |
| `KageroPhase2.root_equiv_empty` | `THM-02` / `THM-REP-02`（ルート同値性） | `[propext, Classical.choice, Quot.sound]` | Lean 標準古典論理公理のみ |
| `KageroPhase2.thm_08_nomate_soundness` | `THM-08`（位置的無制限不詰み健全性） | `does not depend on any axioms` | 構成的（無公理） |
| `KageroPhase2.thm_08_nomate_hist_soundness` | `THM-03`(2) / `THM-08`（履歴付健全性） | `does not depend on any axioms` | 構成的（無公理） |
| `KageroPhase2.thm_05_hand_dominance_pos` | `THM-05`（位置ゲーム持駒優越単調性） | `does not depend on any axioms` | 構成的（無公理） |
| `KageroPhase2.thm_dag_01_counterexample` | `THM-DAG-01`（線形検証反例） | `[propext, Quot.sound]` | Lean 標準論理公理のみ |
| `KageroPhase2.thm_01_path1_wins` | `THM-01`（経路1詰み実証） | `[propext, Classical.choice, Quot.sound]` | Lean 標準古典論理公理のみ |
| `KageroPhase2.thm_01_path2_loses` | `THM-01`（経路2不詰み実証） | `[propext, Classical.choice, Quot.sound]` | Lean 標準古典論理公理のみ |

※ `sorryAx` は全定理を通じて **一切出現していない**。

---

## 2. 紙上証明と Lean 4 定理の仮定・結論・適用範囲の一致確認

| 定理 | 紙上証明の仮定・結論 | Lean 4 モデルの仮定・結論 | 一致性・差分メモ |
|---|---|---|---|
| `THM-02` / `THM-REP-02`（`root_equiv_empty`） | 空履歴 $\rho_0=(p_0)$ 下で $\mathsf{Mate}_{\mathrm{pos}}(p_0) \iff \mathsf{Mate}_{\mathrm{hist}}^{(B)}(p_0,(p_0))$ かつ手数一致（`PRE-01`, `PRE-05`） | 任意の `G : Game Pos` に対し `∀ d p, WPos G d p ↔ WHistB G d p []` | **完全一致（より一般的）**: Lean 版では `wpos_to_histB_inv` により `Pos` の有限性すら仮定せず、任意の型 `Pos` と手数上界 `d` について厳密同値を証明済み。 |
| `THM-08`（`thm_08_nomate_soundness` / `_hist_soundness`） | `DEF-07` 閉戦略グラフ $S$ が存在すれば $\forall d,\, p \notin W_d^{\mathrm{pos}}$ かつ任意の履歴で不詰み | `IsClosedDefenderSet G S → ∀ d p hist, S p → ¬ WHistB G d p hist` | **一致**: Lean 版は有限グラフの閉包性質を述語 `IsClosedDefenderSet` として抽象化。`ALG-01`（BFS 到達検査等の実装詳細）は対象外。 |
| `THM-05`（`thm_05_hand_dominance_pos`） | `LEM-02`（攻方合法手保存・玉方合法手逆包含）の下で $p \preceq p' \implies W_d^{\mathrm{pos}}(p) \subseteq W_d^{\mathrm{pos}}(p')$ | `Dominates G le → ∀ d p p', le p p' → WPos G d p → WPos G d p'` | **一致（抽象化）**: `LEM-02`（将棋特有の打ち歩詰め盤面依存性）を `Dominates` 仮定として分離。$\mathcal{M}_0$ 盤面への具体化は未実施。 |
| `THM-01`（`thm_01_path1_wins` / `_path2_loses`） | 一般到達ゲームで同一 $p$ の履歴依存反例が存在 | 6 頂点二部グラフ `ceGame` で `WHistB ceGame 3 4 [1,0]` と `∀ d, ¬ WHistB ceGame d 4 [3,2,0]` を構成 | **完全一致**: 反例の構成的検証完了。 |
| `THM-DAG-01`（`thm_dag_01_counterexample`） | `ExtDisjoint` + `NodeAcyclic` でも `PosInjective` なしでは内部重複を許す | 5 頂点リスト上で `ExtDisjoint ∧ V.Nodup ∧ ¬(V.map lab).Nodup` を構成 | **完全一致**。 |

---

## 3. Lean 4 未検証（隔離済み）事項

以下の定理・実装要素は今回の最小 Lean 4 モデルには含めておらず、**紙上証明または Python 独立オラクル検証の段階** として明確に隔離する：
1. **9×9 将棋ルール $\mathcal{M}_0$ の盤面・合法手・打ち歩詰め・`LEM-02` の具体形式化**（紙上証明 + `scripts/verify_counterexamples.py` 検証）。
2. **`ContractA`・`PerpetualCheck(4)`・`THM-REP-01` / `THM-REP-03`（`ContractA` と `ContractB` のルート同値性・4回千日手帰着）**（紙上証明済み・Lean 未実施）。
3. **一般 DAG の `AncUnion` 検証健全性/完全性（`THM-DAG-02`〜`05`）および TT 契約述語群（`M1..M8`, `N1..N6`, `L1..L6`）**（紙上証明済み・Lean 未実施）。
4. **`THM-09`〜`THM-12`（`ProofDag` 表現と最小不動点意味論の具体対応、最短性確定のパリティ則）**（紙上証明済み・Lean 未実施）。
