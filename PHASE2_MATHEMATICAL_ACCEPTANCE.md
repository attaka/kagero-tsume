# Phase 2 数学基盤 最終受入判定書（PHASE2_MATHEMATICAL_ACCEPTANCE）

- **担当**: 独立数学研究担当（GMN-01）
- **対象**: Kagero詰将棋エンジン Phase 2（基本モデル $\mathcal{M}_0$：無駄合排除なし・全合法着手 1 手計数）
- **参照基準**: `PHASE2_THEORY_REPORT.md` v4、`THEOREM_DEPENDENCY_GRAPH.md`、`THEOREM_ASSUMPTION_MATRIX.md`、`MACHINE_CHECKABLE_CONTRACTS.md`、`PHASE2_FORMALIZATION_REPORT.md`、`counterexamples/ghi_counterexamples.json`、`scripts/verify_counterexamples.py`

---

## 1. 総合判定

Phase 2 の数学基盤は、**明示された適用前提（`PRE-01`〜`PRE-06`）および実装契約（`CNT-01`〜`CNT-08`, `CNT-CERT-01`〜`05`）を遵守する条件のもとで、Phase 2 実装仕様の数学的根拠として採用可能（条件付き受入 / Ready for Audited Implementation）** と判定する。

ただし、以下の 3 点は未解決または未機械検証のまま残存しているため、**「無条件にすべて証明済み」とは主張しない**：
1. **単一共通ルート 9×9 実将棋 GHI 反例（`OPEN-01` 単一ルート / `THM-06` 単一共通プレフィックス）**: 2 開始局面コア対は独立オラクルおよび Kagero で機械検証済みだが、単一共通局面 $p_0$ からの合法分岐構成は **`[UNPROVEN]`**。
2. **Lean 4 コンパイラによる機械的型検査（TASK-11）**: `formal/KageroPhase2.lean` の骨格は作成済みだが、ホスト環境に Lean 4（`lean` / `lake` / `elan`）が未導入のため、現時点の保証は **紙上証明 + Python 独立オラクル検証** に留まる（**Lean 4 未検証**）。
3. **仕様書側への `GAP-01`〜`GAP-04`（重大度 `High`）の反映**: 主任仕様書（`GMN-00`）および共通証明書仕様（`GMN-03`）側でこれらが契約として確定されて初めて、実装上の健全性が担保される。

---

## 2. 証明状態別サマリー（全定理・命題の分類）

| 分類 | 件数・代表ID | 意味と採用上の扱い |
|---|---|---|
| **`[PROVEN]`** | `LEM-01..03`, `THM-01`（抽象）, `THM-02`, `THM-03`, `THM-04`, `THM-05`, `THM-06`（抽象）, `THM-07`, `THM-08`, `THM-09`, `THM-10`, `THM-11`, `THM-12`, `COR-01`, `COR-02`, `THM-REP-01..03`, `THM-DAG-02..05`, `THM-CERT-01`, `THM-CERT-02`, `CE-ABS-01`, `CE-DAG-01`, `CE-SHOGI-01/02`（2開始局面コア） | $\mathcal{M}_0$ および明示前提の下で紙上証明完了（反例は `verify_counterexamples.py` で独立機械検証済み）。実装・検証器の設計根拠として直接採用可。 |
| **`[CONDITIONAL]`** | `CNT-01`〜`08`, `M1..M8`, `N1..N6`, `L1..L6`, `THM-REP-02` の実将棋4回千日手適用 | 明示された前提（空初期履歴、純粋 `path_dep == false`、`PosInjective`、駒保存 `PRE-03a` 等）が満たされる場合に限り健全。前提を欠く場合は必ず `DENY` / `UNKNOWN` へフォールバックすること。 |
| **`[DISPROVEN]`** | 途中節点 `MATE` の経路独立性（`THM-01`）、履歴ゲームでの持駒優越単調性（`THM-06`）、`ExtDisjoint + NodeAcyclic` のみによる一般DAG線形検証（`THM-DAG-01`）、`ContractA` と `ContractB` の経路単位終端一致 | 一般には偽であることが証明・反例構成済み。**これらに依存した最適化や証明再利用は禁止**。 |
| **`[UNPROVEN]`** | 単一共通ルート 9×9 実将棋 `OPEN-01`、単一共通プレフィックス 9×9 `THM-06`、`THM-REP-02` の Lean 4 機械検証完了 | 証明も反例構成も未完了。将来これを前提とする仕様変更は許可しない（ただし、健全性防御側では `THM-01` / `CE-SHOGI-01` により経路依存を仮定して防御済みのため、Phase 2 の安全性自体は阻害しない）。 |
| **`[SOLVER-ASSUMPTION]`** | `ASM-01`（ルールエンジン TCB）、`ASM-02`（`ContractA` の RT 互換位置づけ）、`CNT-08`（検証予算超過時 `UNKNOWN`）、Zobrist TT の探索専用位置づけ | 数学的定理ではなく運用・互換・TCB 仮定。独立検証器は Zobrist TT を一切信頼しない。 |

---

## 3. 各担当エージェント向け監査・引き継ぎチェックリスト

### 3.1 `GMN-00`（主任仕様策定）向け
1. **最短詰み確定の空履歴制約（`GAP-01`）**: `strict_mate_exact`（位置的最短手数 $L_{\mathrm{pos}}^*(P_0)$）の確定は `initial_history_moves = []` のみに限定し、非空履歴時は条件付き手数 $L_{\mathcal{C}}(P_0, \rho_0)$ と区別すること。
2. **`ContractA` の位置づけ（`GAP-02`）**: `ContractA` と 4 回千日手（`ContractB`）のルート同値性（`THM-REP-02`）は空初期履歴ルートでのみ成立し、途中経路では終端規則が異なるため、`ContractA` の外部互換性は `ASM-02` として明示分離すること。
3. **双玉の盤外駒規約（`GAP-03`）**: 双玉時に駒保存モデル（`PRE-03a`）を採るか盤外駒許容（`PRE-03b`）を採るかを一意確定すること（`PRE-03b` なら `ExactBoardKey` に $H_{\mathrm{def}}$ 必須、かつ劣後ループ枝刈りに双方向不等式 `CNT-04` 必須）。
4. **DAG 検証の `AncUnion` vs `PosInjective`（`GAP-04`）**: 一般DAGを許すなら厳密 `AncUnion`（ビット集合・参照カウント最適化）を採用し、線形検証を採るなら `PosInjective`（同一完全局面 1 ノード正規化）を構文制約として明記すること。

### 3.2 `GMN-02`（検証・敵対的テスト）向け
1. 独立オラクル `python3 scripts/verify_counterexamples.py` を用いて、`CE-ABS-01`, `CE-DAG-01`, `CE-SHOGI-01`, `CE-SHOGI-02` の再現性を独立監査可能。
2. `MACHINE_CHECKABLE_CONTRACTS.md` の `M1..M8`, `N1..N6`, `L1..L6` 境界例・反例、および `PHASE2_THEORY_REPORT.md` §8.2 の `REJ-01`〜`REJ-16` を敵対的テストスイートへ統合すること。
3. OOM / `VERIFY_*_LIMIT` 発生時に `INVALID` ではなく必ず `UNKNOWN` を返すテストケースを検証器テストに含めること。

### 3.3 `GMN-03`（共通証明書プロトコル `tsume.cert.v1`）向け
1. `value_lower_bound.bound_plies = d` が排他的下界 $\mathsf{BoundedNoMate}(d)$（$L^* > d \iff L^* \ge d + 1$、攻方番奇数 $d$ なら $L^* \ge d + 2$）であることを明記すること（`THM-CERT-01`）。
2. `PHASE2_THEORY_REPORT.md` §11.4 の空履歴・非空履歴間含意・禁止昇格行列、および §11.6 の打ち切り・資源枯渇・`INVALID` の不正昇格禁止（`CNT-CERT-05`）を仕様へ反映すること。

### 3.4 `GMN-04`（設計・実装）向け
1. 履歴付き探索の TT は `MACHINE_CHECKABLE_CONTRACTS.md` §2 の機械判定述語（`M1..M8`, `N1..N6`, `L1..L6`）に従い、外部祖先依存（`path_dep == true`）の `NO_MATE` / `LB(d)` を局面キー TT へ格納しないこと。
2. `bool path_dep` のみでは `THM-03`(4) の再利用可能条件（$\mathrm{Dep} \subseteq \mathrm{Anc}(\rho') \cup \{p\}$）を表現できないため、再利用を行う場合は `DepSet` を保持するか、`path_dep == true` 時の TT 格納・DAG 共有（`in-degree <= 1`）を一律禁止すること。
3. `VerifyBudget` 超過や OOM は `UNKNOWN` として扱い、反証や `INVALID` と混同しないこと。

---

## 4. 固定コミットによる監査手順

本 Phase 2 数学基盤はブランチ `docs/phase2-proof-spec` 上の固定コミットとして提出される。他エージェントは以下を実行して改変なしの固定状態および機械検証結果を再現できる：

```bash
git show --stat HEAD
python3 scripts/verify_counterexamples.py
python3 scripts/verify_counterexamples.py --with-kagero
```
