# FINAL_ADVERSARIAL_REVIEW — Phase 2 仕様凍結・実装受入前 最終独立監査報告書（Phase 2-ADV-v3）

- **作成担当**: GMN-04（独立反例探索・敵対的テスト設計）
- **提出先**: 主任エージェント（GMN-00）
- **監査フェーズ**: Phase 2-ADV-v3（最終独立監査）
- **作業環境**: `/Users/ataka/kagero-tsume-adv`（専用ブランチ `feat/phase2-adversarial-v2`、本体 `src/` 変更ゼロ、`main` マージなし、`git push` なし）
- **権限境界**: 本監査は独立した反例・変異テスト・受入基準・裁定材料を提供するものであり、**正式仕様の最終裁定および凍結判断は GMN-00 に委ねる**。

---

## 1. 監査総括（TASK-01〜TASK-05 完了確認）

| タスク | 監査内容 | 主要成果物 | 結論・数値実績 |
|---|---|---|---|
| **TASK-01** | `OPEN-01`〜`06` の 4 者突合（GMN-01 / 02 / 03 / 00）と裁定支援 | `docs/SPEC_DECISION_RECOMMENDATIONS.md` | 全 6 件について健全性・完全性・実装コスト・互換性を比較整理。`ContractA/B` のルート同値 vs 経路非同値、および `hand_ge` 劣勢持駒カットの健全性条件を厳密分離。 |
| **TASK-02** | 敵対的テストの独立性監査（期待値独立性・暫定非合算・参照/実装分離・3 区分集計） | 本書 §2、`tests/adversarial/adversarial_harness.py`、`manifest.json` v3 | 全 61 ケースの期待値が公理・定理から独立導出されていることを確認。`provisional`/`open` を正式仕様合格から隔離し、参照/実装分離と 3 区分集計をハーネスへ実装。 |
| **TASK-03** | 27 変異体（9 欠陥カテゴリ）による検証器変異テスト実測と欠落補填 | `docs/MUTATION_TEST_MATRIX.md`、追加ケース 3 件（`ADV-01E`, `ADV-02F`, `ADV-11J`） | 既存 58 件で 24/27 (88.9%) 検出、生存した **3 変異体のみ** に対して最小 3 ケースを追加し **27/27 (100.0%) 検出**を実測確認。 |
| **TASK-04** | 並列探索（1T・2T・4T・8T）の受入基準強化と証人属性／作品属性の分離 | `docs/ADVERSARIAL_ACCEPTANCE_CRITERIA.md` v3 | `PAR-01`〜`06` を定義。PV・証人の駒余り・探索順序・未最短上界・予算 `UNKNOWN` 差を許容しつつ、確定矛盾・不正受理・最短性矛盾を厳格禁止。 |
| **TASK-05** | RT 移植可能性評価と両エンジン共通適合性テストスイート構成案 | `docs/CROSS_ENGINE_CONFORMANCE_SUITE.md`、`manifest.json` v3 | 全 61 件を **共通意味論 35 件 / Kagero 固有 23 件 / RT 固有 3 件** へ分類し、`tsume-conformance-v1`（Tier 1 / Tier 2 / Extensions）を設計。 |

---

## 2. TASK-02：敵対的テストの独立性監査結果

### 2.1 期待結果が被検証実装から逆算されていないことの確認
- **全 61 ケース（`expected_origin: "axiom_derived_independent"`）**: 期待値（`expected_status`, `expected_failure_kind`, `expected_derived_plies`）は、Phase 1 `src/kagero_tsume.cpp` の実行出力から逆算したものは **0 件**。すべて GMN-01 の数学定理（`PRE-01`〜`06`, `DEF-01`〜`10`, `LEM-01`〜`02`, `THM-01`〜`12`, `COR-01`〜`02`, `CNT-01`〜`08`, `REJ-01`〜`16`）および GMN-00 仕様文書（`PROOF_MODEL.md`, `CERTIFICATE_FORMAT.md`, `PHASE2_CONTRACTS.md`, `AD-04`, `AD-08`）から導出し、各ケースの `derivation_basis` に明記している。
- **盤面・合法手の 3 系統独立照合**: 全ユニーク SFEN について GMN-04 独立 Python エンジン・GMN-02 C++ 全幅オラクル（`225e241`）・Phase 1 ソルバー（1T/4T）を突合し、確定矛盾ゼロを確認済み（`CROSS_ORACLE_COMPARISON.md`）。

### 2.2 暫定仕様・未決仕様の正式合格への非混入
- `manifest.json` v3（全 61 件）の内訳は **`confirmed=52`, `provisional=8`, `open=1`**。
- `adversarial_harness.py` を改修し、`[FORMAL GATE / confirmed]`（52 件）のみを正式仕様 `PASS/FAIL` として計上し、`[NON-FORMAL / provisional]`（8 件）および `[NON-FORMAL / open]`（1 件: `ADV-05F`）は `MATCH/DIFF (excluded from formal spec PASS)` として完全に隔離した。

### 2.3 参照検証成功と実装検証成功の明確な区別
- ハーネス出力に `Verification Target` 行を明示し、`--mode reference` 実行時は `REFERENCE_VERIFIER (independent oracle, NOT implementation under test)` と表示する。Phase 2 `IndependentVerifier` が未実装である現時点で「実装合格」と誤認される経路を遮断した。
- C++20 スケルトン（`verifier_adversarial_test_skeleton.cpp`）も `-DKAGERO_PROOF_LINKED=0`（スケルトン構造確認）と `-DKAGERO_PROOF_LINKED=1`（実検証器リンク）をコンパイル時マクロで分離している。

### 2.4 確定一致・確定矛盾・比較不能の個別集計（実測値）
`adversarial_harness.py --mode reference --strict-all` の最新実測結果（61 ケース）：
- **`[FORMAL GATE / confirmed  ]`**: `PASS=52, FAIL=0`
- **`[NON-FORMAL  / provisional]`**: `MATCH=8, DIFF=0`（正式仕様 PASS へ非合算）
- **`[NON-FORMAL  / open       ]`**: `MATCH=1, DIFF=0`（正式仕様 PASS へ非合算）
- **3 区分集計（`Outcome Tally`）**:
  - `definite_agreement = 56`（確定 `VALID`/`INVALID` 一致）
  - `definite_contradiction = 0`（確定矛盾ゼロ）
  - `incomparable = 5`（予算停止 `UNKNOWN` 4 件 `ADV-10A`〜`10D` ＋ 仕様未決 `open` 1 件 `ADV-05F`）

---

## 3. TASK-03〜05 ハイライト

- **変異テスト（TASK-03）**: 9 欠陥カテゴリ・27 変異体に対し、v2（58 件）では `M01_SKIP_CHECK_OBLIGATION`（非王手 `ATTACK_OR`）、`M02_ALLOW_EMPTY_ATTACK_ALL`（空 `ATTACK_ALL` 空虚真・`AD-08`）、`M03_SKIP_PIECE_CONSERVATION`（40 枚超過 SFEN・`BLK-03`）の 3 変異体が生存していた。これら 3 件のみを補填する `ADV-02F`, `ADV-01E`, `ADV-11J` を追加し、**27/27 (100%) KILLED** を実測確認した（`MUTATION_TEST_MATRIX.md`）。
- **並列探索 1T/2T/4T/8T 受入基準（TASK-04）**: 「作品全体の数学的属性（詰み存在性・最短手数 $L^*$・証明書妥当性）」と「証人単位の属性（PV・証人の駒余り・探索順序・未最短上界）」を分離し、`PAR-01`〜`06` を確定した（`ADVERSARIAL_ACCEPTANCE_CRITERIA.md` v3）。
- **RT 移植可能性評価（TASK-05）**: 全 61 件を `common_semantics=35` / `kagero_specific=23` / `rt_specific=3` へ分類し、`tsume.cert.v1`（Layer 3）に基づく共通適合性テストスイート `tsume-conformance-v1` を設計した。Kagero 単独仕様凍結ゲートと RT 相互運用ゲートを分離する GMN-00 `AD-07` とも完全に整合する（`CROSS_ENGINE_CONFORMANCE_SUITE.md`）。

---

## 4. 主任 GMN-00 への最終所見（仕様凍結に向けて）

1. **Kagero Phase 2 単独仕様凍結の独立テスト基盤は準備完了**: 確定済み中核 52 ケース（＋ 27 変異体 100% 検出）および改訂並列基準（1T/2T/4T/8T）は直ちに Phase 2C/2G 受入テストへ転用可能な状態にある。
2. **凍結前に GMN-00 裁定が必要な項目**: `SPEC_DECISION_RECOMMENDATIONS.md` に整理した `OPEN-01`〜`06`（特に `OPEN-01`: `ContractA` 隔離と `OPEN-04`: `ValueLowerBound` 内 `REPETITION` 葉）の最終裁定をもって、残余 `provisional` 8 件・`open` 1 件を `confirmed` へ移行可能となる。
3. **本体未変更の保証**: 本監査を通じて `src/`・`Makefile`・`main` は一切変更しておらず、未確定仕様の固定化も行っていない。
