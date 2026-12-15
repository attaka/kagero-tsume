# TASK-19: Lean 4 形式検証と実装契約の対応表

- **作成担当**: GMN-01
- **検証環境**: Lean `v4.36.0` (`formal/lean-toolchain`), `formal/KageroPhase2.lean`
- **検証状態**: コンパイル成功（終了コード 0）、`sorry` 0件、`admit` 0件、カスタム公理 0件

---

## 1. Lean 4 定理一覧と `#print axioms` 実測結果

| セクション | Lean 定理名 | 依存公理（`#print axioms` 実測） | 証明対象 |
|---|---|---|---|
| `PositionalAndHistory` | `wpos_mono` | なし | $W_d^{\mathrm{pos}}$ の手数単調性 |
| `PositionalAndHistory` | `histB_implies_pos` | なし | 任意履歴での健全性 ($W_d^{(B)} \implies W_d^{\mathrm{pos}}$) |
| `PositionalAndHistory` | `wpos_to_histB_inv` | `propext`, `Classical.choice`, `Quot.sound` | 祖先非詰み不変条件 |
| `PositionalAndHistory` | `pos_implies_histB_empty` | `propext`, `Classical.choice`, `Quot.sound` | 空履歴での完全性 ($W_d^{\mathrm{pos}} \implies W_d^{(B)}(\emptyset)$) |
| `PositionalAndHistory` | `root_equiv_empty` | `propext`, `Classical.choice`, `Quot.sound` | ルート同値性定理 (THM-02 / THM-REP-02) |
| `NoMateStrategyGraph` | `thm_08_nomate_soundness` | なし | 閉玉方不変集合による無制限不詰み健全性 (THM-08) |
| `NoMateStrategyGraph` | `thm_08_nomate_hist_soundness` | なし | 同上の履歴付きゲーム版 (THM-03(2)) |
| `HandDominance` | `thm_05_hand_dominance_pos` | なし | 位置ゲームにおける持駒優越単調性 (THM-05) |
| `Counterexamples` | `thm_dag_01_counterexample` | `propext`, `Quot.sound` | `PosInjective` 欠如 DAG の反例 (THM-DAG-01) |
| `Counterexamples` | `thm_01_path1_wins` | `propext`, `Classical.choice`, `Quot.sound` | 途中節点 GHI 反例・勝ち経路 (THM-01) |
| `Counterexamples` | `thm_01_path2_loses` | `propext`, `Classical.choice`, `Quot.sound` | 途中節点 GHI 反例・負け経路 (THM-01) |
| `SatBoundThreshold` | `thm_17_unchecked_bound_exhausted_unsound` | `propext`, `Quot.sound` | `¬IsMated` 未検査時の `Finite(d)` 閾値不健全性反例 |
| `SatBoundThreshold` | `thm_17_guarded_lb_hist_soundness` | `propext`, `Quot.sound` | `¬IsMated` 検査ありでの `Finite(d)` 履歴下界健全性 |
| `SatBoundThreshold` | `thm_17_guarded_lb_root_soundness` | `propext`, `Classical.choice`, `Quot.sound` | 同上のルート下界健全性 |
| `SatBoundThreshold` | `thm_17_unguarded_lb_hist_requires_d_plus_1` | `propext`, `Quot.sound` | `¬IsMated` 未検査時は `Finite(d+1)` が健全 |
| `SatBoundThreshold` | `thm_17_unguarded_lb_root_requires_d_plus_1` | `propext`, `Classical.choice`, `Quot.sound` | 同上のルート版 |

---

## 2. 形式証明と実装契約・ソースコードの対応表

| 数学定理 / 契約 | Lean 形式化 | 仕様書 (`b4d88dc`) | 実装対応 (`src/proof/*` 等) |
|---|---|---|---|
| **THM-02 / THM-REP-02**（ルート同値性） | `root_equiv_empty` | `PROOF_MODEL.md` §2 | `CERTIFICATE_FORMAT.md` §2 (`initial_history_moves = []` のみ `POSITIONAL_AND_HISTORY`) |
| **THM-01**（途中節点 GHI 経路依存） | `thm_01_path1_wins`, `thm_01_path2_loses` | `PROOF_MODEL.md` §3 | `VerificationFailureKind::PATH_DEPENDENT_SHARING` |
| **THM-08**（閉戦略グラフによる無制限不詰み） | `thm_08_nomate_soundness` | `PROOF_MODEL.md` §4.1 | `NO_MATE` 証明書（`initial_history_moves = []` 必須、`BOUND_EXHAUSTED` 禁止） |
| **THM-DAG-01**（DAG 共有条件 `PosInjective`） | `thm_dag_01_counterexample` | `PROOF_MODEL.md` §5 | `ExactBoardKey` (`board_key.hpp`) による完全局面一意化＋共有時 `path_dependent = false` |
| **THM-05**（位置ゲーム持駒優越単調性） | `thm_05_hand_dominance_pos` | `PROOF_MODEL.md` §6 | TT / 優越判定（`REMAINING` モード、位置ゲームのみ） |
| **TASK-17**（`SatBound` 下界閾値） | `thm_17_guarded_lb_root_soundness`, `thm_17_unchecked_bound_exhausted_unsound` | `CERTIFICATE_FORMAT.md` §3.2 #3, `PROOF_MODEL.md` §4.2 | `SatBound` (`sat_bound.hpp`), `BOUND_EXHAUSTED_LB = zero()`, Stage 2B/2D 葉非詰み検査 |

---

## 3. 未証明仮定・公理・実装依存条件の明示

Lean 4 の抽象モデル `Game Pos` から実際の 9×9 詰将棋検証器への橋渡しには、以下の**未形式化（実装・監査で担保する）橋渡し仮定**が存在する。

1. **実将棋ルールへの `Game Pos` 具体化**:
   - 二歩、打ち歩詰め禁止、駒の動き、成り・不成、王手義務（`Checks(P)`）、非詰み判定 `IsMated(P)` が、現実の将棋規則と一致していること（Lean では `Game Pos` の抽象関数として仮定）。
2. **`ExactBoardKey` と実局面の全単射性**:
   - `ExactBoardKey`（98 バイト）が盤面・先後持駒・手番の完全表現であり、SFEN パース (`parse_sfen_checked`) と指し手適用が総駒数保存・正規性を壊さないこと。
3. **Contract A/B と実将棋千日手規則（`r = 4`）のギャップ**:
   - `Lean` で形式化されているのは `ContractB`（2回目同一局面で攻方失敗）であり、実将棋の4回千日手（`r = 4`）との同値性は、攻方が同一状態循環から脱出できない「連続王手の千日手」構造と無回路有限領域の仮定に依存する（`PROOF_MODEL.md` で保守的に分離済み）。
4. **DAG 展開の木同値性（`PosInjective` + `NodeAcyclic`）**:
   - `ValidLBTree` は有限木として帰納法を行っている。DAG 上での評価値が展開木の評価値と一致することは、DAG の非循環性（`CYCLE_DETECTED`）と `PosInjective`（または `path_dependent` 隔離）によって保証される。
5. **`SatBound` の有限ビット幅（`UINT32_MAX - 1`）**:
   - Lean では `Nat`（非有界自然数）上の `SatBoundVal` を扱っている。実装の 32-bit 境界は `sat_add1` の `overflow` 検出 $\to$ `UNKNOWN(VERIFY_BOUND_OVERFLOW)` によって健全に隔離される。

---

## 4. 数学的証明と有界テストの厳密な区別

| 検証手法 | 保証できる範囲 | 保証できない範囲（混同禁止） |
|---|---|---|
| **Lean 4 形式証明** | 抽象モデル `Game Pos` 上の**全称命題**（任意の手数 $d$、任意の有限/無限状態空間サイズ、任意の合法グラフ構造） | 実将棋 `MoveGen` C++ コードの実装バグ、`UINT32_MAX` 境界処理 |
| **C++ 単体テスト (`test_phase2a.cpp`)** | `SatBound` オーバーフロー、`ExactBoardKey` 98B レイアウト、SFEN パーサの既知境界入力に対する動作 | 全入力空間に対する網羅性 |
| **敵対的テスト (`ADV-01`〜`ADV-12`, Python オラクル)** | 既知の反例パターン・仕様違反証明書を検証器が正しく拒絶すること | 未知の GHI 構造が存在しないことの証明（反例未発見は不在証明にならない） |
| **未解決・保留事項（将来研究へ分離）** | — | 1. 単一共通ルート 9×9 実将棋 GHI 反例 (`OPEN-01`)<br>2. RT 持駒包絡の多項式時間変換<br>3. `M0`（実将棋全ルール）の Lean 完全形式化 |
