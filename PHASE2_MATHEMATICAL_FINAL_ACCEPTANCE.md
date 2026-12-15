# Kagero-Tsume Phase 2 数学基盤 最終受入報告書（PHASE2_MATHEMATICAL_FINAL_ACCEPTANCE — TASK-16）

- **作成**: 独立数学研究担当（GMN-01）
- **基準固定点**: `e94c9fe`（GMN-00 仕様改訂） / `291951a`（GMN-01 理論 v4） / Lean 4.36.0 検証済みモデル
- **対象モデル**: 無駄合排除なし基本詰将棋モデル $\mathcal{M}_0$

---

## 1. 全定理・補題・契約の 6 区分最終分類と採用判定

| 分類 | 対象ID・項目 | 検証根拠 | Phase 2 実装前提としての採用判定 |
|---|---|---|---|
| **1. Lean 4 形式検証済み** | `wpos_mono` (`DEF-04`)、`histB_implies_pos` (`THM-02` 健全性)、`wpos_to_histB_inv` (`LEM-REP-01` 相当)、`pos_implies_histB_empty` / `root_equiv_empty` (`THM-02` / `THM-REP-02` 空履歴同値)、`thm_08_nomate_soundness` / `_hist_soundness` (`THM-08` 健全性)、`thm_05_hand_dominance_pos` (`THM-05` 抽象版)、`thm_dag_01_counterexample` (`THM-DAG-01`)、`thm_01_path1_wins` / `_path2_loses` (`THM-01`) | `leanprover/lean4:v4.36.0` でコンパイル通過（`sorry` 0 / 独自公理 0、`#print axioms` 記録済み） | **無条件採用可**（`formal/KageroPhase2.lean`） |
| **2. 紙上証明済み・形式検証未実施** | `LEM-01..03`, `THM-03`, `THM-04`, `THM-07`, `THM-08`（完全性）, `THM-09..12`, `COR-01..02`, `THM-REP-01`, `THM-REP-03`, `THM-DAG-02..05`, `THM-CERT-01..02`, `LEM-02`（$\mathcal{M}_0$ 打ち歩詰め保存）、TT 契約 `M1..M8`, `N1..N6`, `L1..L6` | `PHASE2_THEORY_REPORT.md` v4、`THEOREM_ASSUMPTION_MATRIX.md`、`MACHINE_CHECKABLE_CONTRACTS.md`、`TT_REUSE_FINAL_AUDIT.md` の厳密証明 | **条件付き採用可**（明示前提 `PRE-01..06` および `CNT-*` 遵守、特に `SatBound` の `d+1` オフセット確認を条件とする） |
| **3. 有界機械検証済み** | `CE-ABS-01`、`CE-DAG-01`、`CE-SHOGI-01`（`OPEN-01` 2開始局面 9×9 コア）、`CE-SHOGI-02`（`THM-06` 2開始局面 9×9 コア）、`REJ-01..16` / `ADV-*` 設計 | `scripts/verify_counterexamples.py --with-kagero`（独立 $\mathcal{M}_0$ オラクル + Kagero 終了コード `0`） | **回帰・防御テストの根拠として採用可** |
| **4. 実測による支持のみ** | Kagero vs GMN-02 (`225e241`) 396 実行一致、RT (`c3ead9d`) `/tmp` プローブ一致項目（`DIFFERENTIAL_TEST_REPORT.md`） | 有限テスト集合上の差分実測 | **健全性の証明としては不採用**（TCB バグ検知の補助証拠のみ） |
| **5. 未証明** | ・単一共通ルート 9×9 実将棋 `OPEN-01`（接頭辞4手・1,769ノード探索で未発見）<br>・単一共通プレフィックス 9×9 `THM-06`（458ノード探索で未発見）<br>・`ContractA` と `PerpetualCheck(4)` の同値性<br>・RT 持駒包絡 $\iff$ Kagero 履歴 DAG の多項式サイズ変換（`OPEN-02`） | `GHI_COUNTEREXAMPLES.md` §5、`REPETITION_EQUIVALENCE_THEOREM.md`、`CERTIFICATE_FORMAT.md` §1 | **実装前提として不採用（完全隔離）**。未解決のままでも保守的契約により安全な実装が可能 |
| **6. 反例により否定済み** | ・途中節点 `MATE` の経路独立性（`THM-01`, `CE-ABS-01`, `CE-SHOGI-01`）<br>・厳密千日手履歴ゲームでの持駒優越単調性（`THM-06`, `CE-SHOGI-02`）<br>・`ExtDisjoint + NodeAcyclic` のみによる一般 DAG 線形検証（`THM-DAG-01`, `CE-DAG-01`）<br>・`ContractA` と `ContractB` の経路単位終端一致 | 紙上反例 + Lean 4 証明（`THM-01`, `THM-DAG-01`）+ 独立オラクル検証 | **実装・最適化での使用を全面禁止** |

---

## 2. 凍結可能仕様と継続研究事項の分離

### 2.1 Phase 2 として凍結可能な仕様範囲（未解決研究に非依存）
以下の範囲は、上記「5. 未証明」に一切依存せず、Lean 4 検証済み・紙上証明済み基盤の上で **安全に凍結・実装着手が承認可能** である：
1. **`kagero.cert.v1` および独立検証器（`2A`, `2B`）**: `single_king` / `dual_king`（`PRE-03a` 駒保存則＋優越無効）、`ExactBoardKey`、非空 `ATTACK_ALL`、`SatBound`（`>= Finite(d+1)` 確認後）、`AncUnion(v) ∩ Reach(v) == ∅`（または `PosInjective` + 空履歴）、`Dep(v)` 追跡、`VALID` / `INVALID` / `UNKNOWN` 3 値分離。
2. **探索と証明の分離（`2C`, `2D`, `2E`）**: `hand_ge` カットを `REPETITION` 葉へ変換しない 3 択契約、`path_dep == true` エントリの局面キー TT 格納禁止（`N4`, `L4`）、空初期履歴限定の `strict_mate_exact`（`claim_scope`）。
3. **RT 相互運用（`2F` 以降・別ゲート）**: `tsume.cert.v1` `core.v1`（`single_king + remaining + contract_b`）への限定変換と、非対応時の `UNKNOWN` 返却。

### 2.2 研究継続事項（Phase 2 凍結から隔離）
1. 単一共通ルート 9×9 実将棋 `OPEN-01` / 単一共通プレフィックス `THM-06` の構成探索。
2. `THM-03`, `THM-09`〜`12`, `THM-DAG-02..05`, および将棋盤面規則 $\mathcal{M}_0$ の Lean 4 完全形式化。
3. `OPEN-02`（RT 持駒包絡の多項式サイズ変換可否）および `OPEN-03`（Phase 3 無駄合除外・Phase 4 完全性）。

---

## 3. 最終結論

Kagero-Tsume Phase 2 の数学基盤は、`291951a` および本最終検証工程（`TASK-12`〜`16`）により、**凍結可能範囲と未解決研究範囲の境界が完全に分離され、Lean 4 形式検証・独立オラクル検証・TT 契約監査・仕様差分監査の全工程を完了した**。`SPEC_DIFF_FINAL_AUDIT.md` §3 の `SatBound` 下界オフセット（`>= Finite(d + 1)`）を代理主任（`GMN-03`）と確認の上、Phase 2 単独仕様凍結の数学的根拠として最終受入を推奨する。
