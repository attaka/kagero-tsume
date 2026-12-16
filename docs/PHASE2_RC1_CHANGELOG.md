# Kagero-Tsume Phase 2 仕様改訂履歴（PHASE2_RC1_CHANGELOG）

- **対象版**: Phase 2 Specification Release Candidate 1（RC1・未凍結）
- **基準遷移**: `fd196e2`（仕様候補）→ `e383763`（並列計画）→ `f4f1691`（相互運用 5 文書）→ `5c2f0ce`（GMN-00 統合監査 7 文書）→ GMN-00 未コミット改訂ドラフト（`/tmp/phase2_rc1_preservation/gmn00_uncommitted_5docs.diff` に保全）→ **RC1（本改訂）**

---

## 1. RC1 での主要変更一覧

### TASK-00（研究成果の保全と固定）
- `docs/RESEARCH_ARTIFACT_LOCK.json` を新規作成し、Kagero `main`（`f986517`）、`docs/phase2-proof-spec`（`5c2f0ce`＋未コミット差分パッチ SHA-256）、RT（`c3ead9d` / `17ade61` / `cdf8d6b`）、GMN-01 最新 5 文書、GMN-02（`225e241`＋未コミット差分パッチ SHA-256）、GMN-03 最新 7 文書（未承認自己成果として明示）、GMN-04（`32bd2f4`）の全ファイル SHA-256・サイズ・依存関係を固定記録した。

### TASK-01（GMN-01 最新 5 文書の全文統合）
- `docs/PROOF_MODEL.md` へ以下を全面統合：
  - `REPETITION_EQUIVALENCE_THEOREM.md`: `THM-REP-01`（経路非同値性）、`THM-REP-02`（空初期履歴ルート同値性）、`COR-REP-01`（`ASM-REP-01..04` 下の実戦 4 回千日手対応）を明記し、途中節点・TT 再利用への不当拡張を禁止。
  - `DAG_VALIDATION_THEOREM.md`: `THM-DAG-01`（非単射非循環 DAG での $A_0$ 単独検査反例）、`THM-DAG-02/03`（`PosInjective` 単射性条件）を反映。さらに**単射性のみから検証器全体の無条件線形計算量を主張することを禁止**し、$|I|, |V|, |E|, \sum T_{\mathrm{legal}}, T_{\mathrm{hist}}$ の合算評価式を明記。
  - `GHI_COUNTEREXAMPLES.md`: 実将棋 9×9 盤面の機械検証済みコア（$p$: `9/9/9/7+R1/6gPP/6p1k/6lR1/6GBB/9 b - 1`）を非空初期履歴反例として収録し、単一共通起点版は `[UNPROVEN]`（`OPEN-01`）として厳格分離。
  - `TT_REUSE_CONTRACT_MATRIX.md`: `MATE`/`UB`/`NO_MATE`/`LB` の TT 格納・再利用・禁止条件表と、`path_dep` 1 bit フラグの表現力限界を統合。

### TASK-02（`BLK-01`〜`BLK-06` の裁定案反映）
- `BLK-01`: 非空 `initial_history_moves` 下での `strict_mate_exact`・位置 `NoMate` 発行禁止を `PROOF_MODEL.md` / `CERTIFICATE_FORMAT.md` / `PHASE2_SPEC.md` に明文化。
- `BLK-02`: `ContractB` を正規履歴仕様の第一候補とし、`ContractA`・$r$ 回再訪・実戦 4 回千日手を別意味論として分離。
- `BLK-03`: 40 枚駒総数保存則（`PRE-03a`）を標準モデルとし、単玉・双玉の残余駒計算を規定、`explicit`（`PRE-03b`）を別プロファイルへ分離。
- `BLK-04`: `hand_ge` 劣勢持駒カットの `REPETITION` 転用禁止と `UNKNOWN` 降格契約を明文化。
- `BLK-05`: 空 `ATTACK_ALL` の論理的導出（空全称は `NO_CHECKS`、空 `ATTACK_ALL` 禁止）および **飽和算術によるオーバーフロー隠蔽の厳禁**（検査付き算術＋`INVALID` 返却）を明文化（GMN-00 旧ドラフトの飽和加算案を修正）。
- `BLK-06`: `kagero.cert.v1` と `tsume.cert.v1` の責務分離、および構文エラーとバージョン未対応併存時の 4 段階判定順序を明文化（`ADV-11A` の `INVALID` vs `UNKNOWN` 統一は裁定待ちとして残置）。

### TASK-03 & TASK-04（GMN-02/04 統合および `INTEROP-01` 63 ケース実測）
- `docs/PHASE2_TEST_PLAN.md`・`docs/PHASE2_REQUIREMENTS_TRACEABILITY.md` を GMN-04 `32bd2f4`（`manifest.json` 全 61 ケース＋12 シナリオ）および 1T/2T/4T/8T 並列契約へ更新し、参照検証器成功と本体実装成功の分離、暫定仕様反例の非合格扱いを明文化。
- `docs/interop/DIFFERENTIAL_TEST_REPORT.md` に、Kagero `f986517`・RT `c3ead9d`・GMN-02 `225e241` の非侵襲外部アダプタによる **63 ケース三者自動合法手差分実測結果**（合法 `remaining` 57/57 完全一致、`explicit` ルール差 1 件、RT `c3ead9d` SFEN 前提検証欠落 5 件 `INT-GAP-01`）を記録。

### TASK-05 & TASK-06（実装ロードマップ・独立レビュー体制・凍結評価）
- `docs/PHASE2_IMPLEMENTATION_ROADMAP.md`（Stage 2A〜2G）および `docs/PHASE2_FREEZE_READINESS.md` を新規作成し、自己承認禁止・4 系統独立レビュー体制を明文化。
