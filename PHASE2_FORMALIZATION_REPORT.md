# 形式検証可能性調査報告書（PHASE2_FORMALIZATION_REPORT）
## Lean 4 による形式化可能性・独立モデル骨格および検証範囲の厳密区分（TASK-11）

- **作成**: 独立数学研究担当（GMN-01）
- **対象定理**: `THM-REP-02`（ルート同値性）、`THM-DAG-01..02`（DAG健全性）、`THM-03`（TT/証明再利用）
- **重要告知（環境事実）**: 本作業ホストには **Lean 4 コンパイラ（`lean` / `lake` / `elan`）がインストールされていない**。したがって、Lean 4 コンパイラによる機械的型検査・証明検査は **未実行（0件）** である。本報告書では、形式検証済みの範囲と紙上証明のみの範囲を厳格に区別する。

---

## 1. 検証レベルの厳密区分

| 検証レベル | 本ホストでの実施状況 | 対象範囲 |
|---|---|---|
| **Level 3: Lean 4 コンパイラ検査済み** | **0 件（未実施）** | `lean` / `lake` 未導入のため未検査 |
| **Level 2: 独立 Python $\mathcal{M}_0$ オラクル機械検証済み** | **実施済み（全合格）** | `CE-ABS-01`, `CE-DAG-01`, `CE-SHOGI-01`（2起点9×9）, `CE-SHOGI-02`（`scripts/verify_counterexamples.py`） |
| **Level 1: 紙上数学的証明（`PROVEN` / `CONDITIONAL`）** | **実施済み** | `LEM-01..03`, `LEM-DAG-01`, `THM-REP-01..02`, `THM-01..12`, `THM-DAG-01..04`, `THM-CERT-01..02` |

---

## 2. Lean 4 形式化可能性の評価

作成した最小形式モデル骨格：[formal/KageroPhase2.lean](file:///Users/ataka/kagero-tsume/formal/KageroPhase2.lean)

| 対象定理 | Lean 4 形式化難易度 | 必要なライブラリ / 基盤 | 骨格での状態 |
|---|---|---|---|
| `histB_implies_pos`（`THM-REP-02` 下界方向） | **低**（約 15 行） | Lean 4 標準 `Nat` 帰納法のみ（Mathlib 不要） | 骨格内に完全なタクティク証明を記述済み（**コンパイラ未検査**） |
| `LEM-REP-01` + `THM-REP-02` 上界方向 | **中**（約 120〜180 行） | 有限型 `[Fintype Pos]` または最小階数 $\alpha(p)$ の整礎帰納法（`Nat.find`） | 骨格では仮定 `h_finite_rank` として明示分離（**未形式化**） |
| `THM-DAG-01`（非単射反例存在） | **極低**（約 10 行） | 標準 `List.Nodup` のみ | 骨格内に具体的構成を記述済み（**コンパイラ未検査**） |
| `THM-DAG-02`（`PosInjective` 線形検証） | **中**（約 80〜120 行） | `List.Nodup` と `Function.Injective`、`Reachable` 帰納法 | 紙上証明のみ（**未形式化**） |
| `THM-03`（途中節点再利用・TT健全性） | **中高**（約 200 行） | リスト結合 `rho ++ pi` の非重複補題 + `List.Disjoint` | 紙上証明のみ（**未形式化**） |
| `THM-08`（戦略グラフ完全性・余帰納法） | **高**（約 300+ 行） | 有限集合上の距離帰納法（`Finset` / `Fintype`、Mathlib 推奨） | 紙上証明のみ（**未形式化**） |

---

## 3. 隠蔽なき未充足仮定・未形式化リスト

1. **ツールチェーン未導入**: `lean` 未導入のため、`formal/KageroPhase2.lean` 内のタクティク証明（`histB_implies_pos`, `thm_dag_01_counterexample`）であっても Lean 4 コンパイラによる最終型検査は完了していない。
2. **明示的仮定 `h_finite_rank`**: `pos_implies_histB_empty` において、$\alpha(p)$ の厳密減少性から単純経路性を導く部分は、形式化コスト（最小値存在とリスト重複不在の接続）を切り分けるため引数 `h_finite_rank` として明示的に露出させている（隠蔽 `axiom` や暗黙の `sorry` は不使用）。
3. **実将棋ルール $\mathcal{M}_0$ 全体**: 将棋の盤面・合法手生成・打ち歩詰め規則の Lean 4 形式化は Phase 2 スコープ外（`ASM-01` として TCB に隔離）。

---

## 4. Phase 2 への推奨方針
- Phase 2 実装着手の前提として、**Lean 4 による全定理機械証明は必須ではない**（紙上証明＋独立テストスイート `REJ-01..16`＋`scripts/verify_counterexamples.py` で実装契約は確定可能）。
- もし GMN-04 等で Lean 4 検証を後から追加する場合は、CI 環境へ `leanprover/lean4` を導入し、まず `formal/KageroPhase2.lean` の型検査と `h_finite_rank`（`LEM-REP-01`）の充填から着手するのが最小コストである。
