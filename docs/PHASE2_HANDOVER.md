# Phase 2 代理主任引継ぎ記録（PHASE2_HANDOVER）

- **引継ぎ実施日**: 2026-12-15
- **代理主任（新任）**: GMN-03（旧：RT/Kagero 相互運用研究担当 → 代理主任兼務）
- **前任主任**: GMN-00（既存成果および未コミット改訂ドラフトを破棄せず全量継承）
- **権限・制約**:
  - 仕様の正式凍結、Phase 2 本体実装（`src/` 変更）、`main`（`f986517`）へのマージ、`git push` は禁止。
  - 最終承認権は研究責任者に留保する。
  - **自己承認禁止原則**: GMN-03 が過去に提出した相互運用研究成果を無条件に採用・自己承認しない。数学的主張は GMN-01、検証可能性は GMN-02、反例耐性は GMN-04 の独立レビュー対象とし、GMN-03 自身の成果物に対する最終独立監査は GMN-00 または別の独立エージェントに委ねる。

---

## 1. 引継基準コミット一覧

| リポジトリ / 対象 | ブランチ / ワークツリー | 基準 SHA | 役割・状態 |
| --- | --- | --- | --- |
| `kagero-tsume` | `main` | `f986517`（`f986517c68f9a5089cdf40c1bc4143fe39a44e6e`） | Phase 1 完了ベースライン（**変更禁止**） |
| `kagero-tsume` | `docs/phase2-proof-spec`（仕様候補ベース） | `fd196e2`（`fd196e24018c98c3ada44da06591bdcf7bfe4e1c`） | Phase 2 仕様候補基準点（追跡維持） |
| `kagero-tsume` | `docs/phase2-proof-spec`（計画基準点） | `e383763` | 並列計画・契約・決定台帳基準点 |
| `kagero-tsume` | `docs/phase2-proof-spec`（相互運用 5 文書） | `f4f1691` | GMN-00 `docs/interop/*` 5 文書収録 |
| `kagero-tsume` | `docs/phase2-proof-spec`（**統合監査 HEAD**） | **`5c2f0ce`**（`5c2f0ce354fddf13e54e23ee76016057179b91f4`） | GMN-00 統合監査 7 文書収録コミット |
| `attaka/rust-tsume` | `fix/issue164-analyze-line-decider` | **`c3ead9d`**（`c3ead9db8dbfbaad260372dae2ccf8c79a2583d2`） | RT 引継基準点（本体未変更） |
| `attaka/rust-tsume` | `main` / PR-1〜PR-4（参考観測） | `17ade61` / `46dd9bc`〜`cdf8d6b` | RT 実装済・開発中ブランチ（本体未変更） |
| `kagero-tsume-oracle` | `feat/independent-oracle`（GMN-02） | **`225e241`**（`225e2415bb87b1accfbf7e940944c3494b546dae`） | 独立全幅オラクル基準コミット（作業ツリーに未コミット更新あり） |
| `kagero-tsume-adv` | `feat/phase2-adversarial-v2`（GMN-04） | **`32bd2f4`**（`32bd2f450b78d59722bacd69886fdcf6bf215451`） | 統合監査（`5c2f0ce`）以降に更新された ADV-v2 最新コミット（58 ケース） |

---

## 2. 取得済み成果物および統合監査時点（`5c2f0ce`）との差分

### 2.1 GMN-00 統合監査成果 7 文書（`5c2f0ce` 収録・全量確認済）
1. `docs/PHASE2_BLOCKERS.md`（`BLK-01`〜`BLK-06`・非阻害 `OPEN-01`〜`03`・凍結ゲート 7 条件）
2. `docs/PHASE2_DECISIONS.md`（基準点・`AD-01`〜`AD-06`・外部受入ログ `IN-GMN01-01`〜`IN-GMN04-01`）
3. `docs/PHASE2_INTEGRATED_REVIEW.md`（6 認識論区分・履歴意味論 7 項目再監査）
4. `docs/PHASE2_REQUIREMENTS_TRACEABILITY.md`（`REQ-P2-01`〜`10`・旧 GMN-04 44 件マッピング）
5. `docs/interop/CERTIFICATE_COMPATIBILITY_MATRIX.md`（3 層分離・種別互換性・3 値分離）
6. `docs/interop/COUNTEREXAMPLE_CATALOG.md`（`CE-01`〜`CE-10`）
7. `docs/interop/DIFFERENTIAL_TEST_REPORT.md`（Kagero vs GMN-02 396 実行＋12 境界実測、対 RT 自動 CLI 未実施明記）

**`5c2f0ce` 以降の GMN-00 作業ツリー未コミット差分（継承保持中）**:
- `docs/CERTIFICATE_FORMAT.md`、`docs/PHASE2_SPEC.md`、`docs/PHASE2_TEST_PLAN.md`、`docs/PROOF_MODEL.md`、`docs/interop/DIFFERENTIAL_TEST_REPORT.md` の 5 文書に GMN-00 の改訂候補ドラフト（`BLK-01`〜`BLK-06` 解消向け、+307 / -425 行）が存在する。破棄せず、次工程の仕様改訂指示に基づき精査・統合する。

### 2.2 GMN-01（独立数学研究）最新成果物と差分
- `5c2f0ce` 監査時: `PHASE2_THEORY_REPORT.md` v2（`THM-01`〜`12`, `GAP-01`〜`09`, `OPEN-01`）。
- **`5c2f0ce` 以降の最新差分**（`/Users/ataka/kagero-tsume/` 作業ツリーに未追跡ファイルとして存在、21:50〜21:53 更新）:
  - `PHASE2_THEORY_REPORT.md`（121 KB、更新版）
  - `DAG_VALIDATION_THEOREM.md`（TASK-02: `GAP-04` の $O(|V|)$ 簡約は単射性 $\lambda : V \hookrightarrow \mathcal{P}$ を追加しないと DAG 内部再訪を排除できないことを再監査・`THM-DAG-02` 定理化）
  - `REPETITION_EQUIVALENCE_THEOREM.md`（TASK-01: $\mathcal{G}_{\mathrm{pos}}$・`ContractA`・`ContractB`・$r$ 回再訪ゲームの厳密比較）
  - `GHI_COUNTEREXAMPLES.md`（TASK-03: 抽象反例と実将棋 9×9 SFEN 反例の厳格分離構成）
  - `TT_REUSE_CONTRACT_MATRIX.md`（TASK-04: `THM-03`〜`07` による TT 格納・再利用の完全契約マトリクス）

### 2.3 GMN-02（独立参照オラクル）最新成果物と差分
- `5c2f0ce` 監査時: `feat/independent-oracle` @ `225e241`（`tsume_oracle`、`O01`〜`O14`、キュレーション 32 局面、網羅 242 局面、対 Kagero 396 実行 0 不一致）。
- **`5c2f0ce` 以降の最新差分**（`/Users/ataka/kagero-tsume-oracle/` 作業ツリーに未コミット更新あり、21:50〜21:58）:
  - `M oracle/src/tsume_oracle.cpp`（+242 / -40 行）
  - `?? oracle/verifier/cert_checker.py`, `oracle/verifier/independent_shogi.py`（独立 Python 証明書検証器）
  - `?? oracle/tests/ghi_research.py`, `oracle/tests/property_tests.py`

### 2.4 GMN-03（RT 相互運用研究）最新成果物と差分
- `5c2f0ce` 監査時: `/Users/ataka/gmn03_interop/`（4 文書＋JSON Schema＋`TV-01`〜`14`）。
- **`5c2f0ce` 以降の最新差分**（21:51〜21:52 更新）:
  - `TSUME_CERT_CONVERSION.md`（特定展開アルゴリズムの膨張 vs あらゆる DAG 下界 `[未証明]`、`REPETITION` 構造保存変換不能性 vs 位置不変証明存在性の厳密分離）
  - `TSUME_CERT_PROTOCOL.md`（3 値契約・6 境界ケース・Schema 適合単独 `VALID` 禁止・`UNKNOWN` 反証読み替え禁止・最小 Core 確定）
  - `TSUME_CERT_SEMANTICS.md`（最小 Core を `single_king`・`attacker="black"` に整合）
  - `INTEROP_HANDOFF_REPORT.md`（4 エージェント突合・8 必須項目総括）
- **監査上の扱い**: 代理主任自身の旧担当成果物であるため、自己承認せず GMN-01/02/04 および別独立監査の対象として扱う。

### 2.5 GMN-04（反例探索・敵対的テスト）最新成果物と差分
- `5c2f0ce` 監査時: 44 件データセット（`BASE-01`〜`04` ＋ `ADV-01A`〜`11E`）＋ `SOL-01`〜`12`。
- **`5c2f0ce` 以降の最新差分**（`/Users/ataka/kagero-tsume-adv` @ **`32bd2f4`**、21:56:40 コミット）:
  - データセットを **58 件**（`BASE-01`〜`04` ＋ 敵対的 **54 件**、`confirmed: 49`, `provisional: 8`, `open: 1 (ADV-05F)`）へ拡張。
  - 新規追加文書・ハーネス: `docs/ADVERSARIAL_ACCEPTANCE_CRITERIA.md`, `docs/CROSS_ORACLE_COMPARISON.md`, `docs/SPEC_GAP_MATRIX.md`, `tests/adversarial/adversarial_harness.py`, `tests/adversarial/verifier_adversarial_test_skeleton.cpp`。

---

## 3. 未解決事項・未証明事項・未実測事項・未取得項目

### 3.1 最優先解消対象：仕様凍結ブロッカー（`BLK-01`〜`BLK-06`）
| ID | 概要 | `5c2f0ce` 後の追加知見・留意点 |
| --- | --- | --- |
| **`BLK-01`** | 非空 `initial_history_moves` 下での `strict_mate_exact`・位置 `NoMate` 昇格禁止 | GMN-04 `SPEC_GAP_MATRIX` (`GAP-01`, `GAP-06`) と一致。改訂仕様での明文化要。 |
| **`BLK-02`** | `ContractA` と `PerpetualCheck(4)` / `ContractB` の分離 | GMN-01 `REPETITION_EQUIVALENCE_THEOREM.md` および GMN-04 `ADV-05F` (`open`) の最新結論を精査して裁定案を作成要。 |
| **`BLK-03`** | 双玉残余駒（`PRE-03a/b`）・玉方打ち歩詰め（`S5`）の一意規定と Core 隔離 | Core は `single_king` + `remaining` 固定で合意済。Kagero 内部 `dual_king` 規定を確定要。 |
| **`BLK-04`** | `DfPnSolver` の `hand_ge` 劣勢持駒ループカットの証明書非混入（`UNKNOWN` 降格） | GMN-01 `TT_REUSE_CONTRACT_MATRIX.md`・GMN-04 `ADV-06C/D/E` と突合し仕様・契約へ反映要。 |
| **`BLK-05`** | `Reach(v)` / `AncUnion` 計算量・飽和算術・空 `ATTACK_ALL` | **重要差分**: GMN-01 `DAG_VALIDATION_THEOREM.md`（`THM-DAG-02`）により、$O(|V|)$ 簡約には **単射性 $\lambda : V \hookrightarrow \mathcal{P}$** が必須と判明。未コミットドラフトにこれが正しく反映されているか再検証要。 |
| **`BLK-06`** | `kagero.cert.v1` vs `tsume.cert.v1` 境界・未対応形式の `UNKNOWN` 契約 | **要裁定矛盾**: 未知バージョン（`ADV-11A`）の `INVALID` (exit 1) vs `UNKNOWN` (exit 2) 統一が必要。 |

### 3.2 未証明事項・未実測事項・未精査項目（明示隔離）
- **未証明事項**:
  - `OPEN-01`（9×9 実将棋での途中節点 `MATE` 経路依存 SFEN — `GHI_COUNTEREXAMPLES.md` の最新到達点を次工程で確認）
  - `OPEN-02`（RT 持駒包絡テーブルからあらゆる `ProofDag` 表現全体に対する普遍的指数下界・予算内一般変換）
  - `OPEN-03`（`dual_king` / `explicit` / `PerpetualCheck(4)` / 無駄合除外 Phase 3 / 完全性 Phase 4）
- **未実測事項**:
  - `INTEROP-01`：RT `c3ead9d` に対する自動三者 CLI 合法手差分検証（RT バイナリ未生成・`src/` 変更禁止のため未実施）
- **現時点で本文未精査の最新差分（次工程で全文確認予定）**:
  - GMN-00 作業ツリー未コミット 5 文書の全文差分
  - GMN-01 最新 4 文書（`DAG_VALIDATION_THEOREM.md`, `REPETITION_EQUIVALENCE_THEOREM.md`, `GHI_COUNTEREXAMPLES.md`, `TT_REUSE_CONTRACT_MATRIX.md`）の本文詳細
  - GMN-02 未コミット更新（`oracle/src/tsume_oracle.cpp`, `oracle/verifier/*`, `oracle/tests/{ghi_research,property_tests,test_cases.json}`）
  - GMN-04 `32bd2f4` の追加 14 ケースおよび `CROSS_ORACLE_COMPARISON.md` / `ADVERSARIAL_ACCEPTANCE_CRITERIA.md`

---

## 4. 継承する設計判断と独立レビュー体制

- **継承 ADR**: `AD-01`（Zero-Trust 3 コンポーネント分離）、`AD-02`（`src/kagero_tsume.cpp` 単一所有者）、`AD-03`（共有 TCB 3 層防御）、`AD-04`（`NoMate` 位置不変純化）、`AD-05`（`kagero.cert.v1` / `tsume.cert.v1` 責務分離）、`AD-06`（`hand_ge` カット非混入・`UNKNOWN` 降格）をすべて継承する。
- **代理主任下の独立レビュー分担**:
  - **数学的主張・定理適用範囲**: GMN-01 による独立レビュー
  - **検証可能性・オラクル整合**: GMN-02 による独立レビュー
  - **反例耐性・敵対的ケース適合**: GMN-04 による独立レビュー
  - **GMN-03 自身（旧相互運用担当）成果物の最終独立監査**: GMN-00 または別の独立エージェントへ委任

---

## 5. 変更履歴

| 日時 | 担当 | 内容 |
| --- | --- | --- |
| 2026-12-15 21:51 | GMN-00 | `docs/phase2-proof-spec` へ統合監査 7 文書をコミット（`5c2f0ce`）。その後 5 仕様文書の改訂ドラフトを作業ツリーへ着手。 |
| 2026-12-15 21:50–21:58 | GMN-01 / 02 / 03 / 04 | 各独立担当が追加定理 4 文書（GMN-01）、独立検証器・プロパティテスト（GMN-02）、最終補強報告書（GMN-03）、ADV-v2 58 ケース（GMN-04 `32bd2f4`）を提出。 |
| 2026-12-15 22:00 | GMN-03（代理主任） | 代理主任引継ぎを受命。`5c2f0ce` 7 文書および各エージェント最新差分を確認し、`docs/PHASE2_HANDOVER.md` を作成（本体・`main` 無変更、未コミット改訂ドラフト継承保持）。 |
