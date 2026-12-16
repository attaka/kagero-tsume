# Kagero-Tsume Phase 2 設計判断・外部成果受入台帳（PHASE2_DECISIONS — 改訂反映版）

本書は、Phase 2 における基準点固定、主要アーキテクチャ決定（ADR）、および外部担当（GMN-01〜04）からの成果受入判定を記録する台帳である。

---

## 1. 基準点（2026-12-15 固定）

| 項目 | 参照先 | 状態 |
| --- | --- | --- |
| Kagero ローカル `main` | `f986517`（Phase 1 `70e47bd` + Step 0 `96aea62`） | **固定・凍結** |
| Kagero Phase 2 仕様当初ベース | `docs/phase2-proof-spec` 上の `fd196e2` | **保存** |
| 統合監査基準 | `docs/phase2-proof-spec` 上の `5c2f0ce` | **保存・条件付き受入済み** |
| RT 開発基準点 | `/Users/ataka/rust-tsume/rust-tsume` @ `c3ead9d` | **本体未変更・維持** |
| 独立参照オラクル基準点 | `/Users/ataka/kagero-tsume-oracle` @ `225e241` | **維持** |

---

## 2. 主要アーキテクチャ決定記録（ADR）

| ID | 決定事項 | 根拠・背景 | 状態 |
| --- | --- | --- | --- |
| **AD-01** | **Zero-Trust 3 コンポーネント分離**（`DfPnSolver` / `CertificateExtractor` / `IndependentVerifier`） | 探索結果と証明結果を独立管理し、探索 TT・`pn/dn`・優越を一切信用しない（`THM-01`〜`THM-12`）。 | 改訂反映 |
| **AD-02** | **`src/kagero_tsume.cpp` の単一所有者（GMN-00）原則** | 複数担当の同時編集競合と探索ホットパス退行を防止するため。 | 運用確定 |
| **AD-03** | **共有 TCB の 3 層防御** | 素朴合法手差分＋全幅オラクル（`225e241`）＋RT 相互照合（`c3ead9d`）で共倒れを防止。 | 改訂反映 |
| **AD-04** | **`NoMateCertificate` の位置不変戦略への純化** | `BOUND_EXHAUSTED`・`REPETITION` 葉を全面禁止し、空初期履歴下の閉じた位置不変戦略のみ受理（`THM-08`）。 | 改訂反映 |
| **AD-05** | **`kagero.cert.v1` と `tsume.cert.v1` の規格分離（3 層モデル）** | 内部 Phase 2 検証は `kagero.cert.v1`、外部相互交換は `tsume.cert.v1`（3 層分離）。未証明変換・未知規格・予算枯渇は `UNKNOWN`。 | 改訂反映（`BLK-06`） |
| **AD-06** | **`hand_ge` 劣勢持駒ループカットの証明書非混入契約** | `hand_ge` カット依存候補は独立健全規則認証／厳密再構築／`UNKNOWN` 降格のみ許可し、`REPETITION` 葉変換を禁止。 | 改訂反映（`BLK-04`） |
| **AD-07** | **Kagero Phase 2 単独凍結ゲートと RT 完全相互運用ゲートの分離** | RT `Board::from_sfen` の `explicit` 仕様や外部下界出力未実装が Kagero 単独凍結を阻害しないよう両ゲートを分離。 | 改訂反映（`BLK-03`/`06`） |
| **AD-08** | **`SatBound` 飽和算術と `ATTACK_ALL` 非空保証** | `UINT32_MAX` 誤飽和を `Infinite \| Finite(0..UINT32_MAX-1)` で防止し、空 `ATTACK_ALL` の空虚真を排除。 | 改訂反映（`BLK-05`） |

---

## 3. 外部担当成果受入ログ（GMN-01〜04）

| 提出物ID | 担当 | 対象成果物 / コミット | 判定 | 判定理由・仕様反映 |
| --- | --- | --- | --- | --- |
| **`IN-GMN01-01`** | GMN-01 | `PHASE2_THEORY_REPORT.md`（v2） | **改訂反映済み** | `GAP-01`〜`04`・`THM-01`〜`12`・`CNT-01`〜`08` を `PROOF_MODEL.md` へ全面反映（`BLK-01`〜`05`）。 |
| **`IN-GMN02-01`** | GMN-02 | `/Users/ataka/kagero-tsume-oracle/oracle/` (`225e241`) | **採用（継続）** | `O01`〜`O14`、網羅 242 局面、差分 396 実行 0 不一致。Phase 2G 照合基盤。 |
| **`IN-GMN03-01`** | GMN-03 | `/Users/ataka/gmn03_interop/` + RT `c3ead9d` | **条件付き採用（ゲート分離）** | 3 層分離採用。`/tmp` 実測により RT `explicit` 差を確認し `core.v1` 限定・ゲート分離を確定。 |
| **`IN-GMN04-01`** | GMN-04 | `PHASE2_ADVERSARIAL_TESTS.md` + 44 件 + `SOL-01`〜`12` | **採用・回帰必須化** | `ADV-06C / CNT-01` を必須回帰へ格上げし、全 44 件を `PHASE2_TEST_PLAN.md` へ統合。 |

---

## 4. 蓄積懸案の正式裁定台帳（RULING-01〜RULING-10：2026-12-16 確定）

| 裁定ID | 対象案件・課題 | 正式裁定内容 | 適用対象 |
|---|---|---|---|
| **RULING-01** | `SatBound` 意味論 | Option 1（`Finite(k) ⇔ L*(P) >= k + 1`）に統一確定。 | `sat_bound.hpp`, `verifier.cpp`, `extractor_lb.cpp` |
| **RULING-02** | `2B-01` (`path_dependent` 要件) | Option A：`path_dependent` 必須要件は `VALUE_LOWER_BOUND` のみ。`MATE` / `VALUE_UPPER_BOUND` は非巡回 DAG 上の祖先禁止で健全性を担保。 | `PROOF_MODEL.md`, `verifier.cpp` |
| **RULING-03** | `M13` / `5e590b6` | `M13` `EQUIVALENT` 宣言を撤回（`M13A=KILLED`、`M13B..D=未検証`）。`5e590b6` の `HOLD` 裁定を維持。 | `M13` 調査・実験ブランチ |
| **RULING-04** | `PRE-2C-P1-01` & `FMT-2C-01` | `extractor_mate.cpp` の独自 SFEN パーサを廃止し `parse_sfen_checked` へ統一。`ProofStore::certificate_to_json` を `std::optional<std::string>` 化し、`UNKNOWN`/未対応 `ruleset` で `std::nullopt` を返す fail-closed 化。 | `extractor_mate.{hpp,cpp}`, `kagero_tsume.cpp` |
| **RULING-05** | `PRE-2D-P0-01` (P0) | `ShortestProofIntegrator::integrate` にて SatBound Option 1 に基づき `!lb.is_finite() \|\| lb.value() >= ub` を `REJECTED_CONTRADICTION`、`(ub % 2 == 1) && (lb.value() == ub - 1 \|\| (ub >= 3 && lb.value() == ub - 2))` を `SHORTEST_CERTIFIED` に修正。純粋関数 `classify_shortest_bounds(uint32_t ub, SatBound lb)` を抽出し、23ケース真理値表・`DISC-2D-01..04`・`MC01..MC10` を必須回帰化。 | `extractor_lb.{hpp,cpp}`, `test_phase2d.cpp` |
| **RULING-06** | `TCB-PATH-1/2/5`, `PRE-2E-P2-01..04` | `ExtractionStatus::{EXTRACTED, FAILED, BUDGET_EXHAUSTED}` を導入し抽出ステータスと `VerificationStatus::VALID` を分離。`ShortestProofIntegrator::integrate` に `NO_MATE` 統合（`UB + NO_MATE -> REJECTED_CONTRADICTION`、`NO_MATE` 単独 -> `LB_ONLY` + `Infinite`）を追加。`strict_hint_only` の `UNKNOWN` 維持を確定。 | `types.hpp`, `extractor_{mate,lb,nomate}.{hpp,cpp}`, `kagero_tsume.cpp`, `tests/` |
| **RULING-07** | Stage 2F 移動合ショートカット | Stage 2F/2G v1 における移動合の代数的ショートカットは全面不許可（全探索的再評価のみ許可）。 | `PHASE2F_MUDAAI_SPEC.md` §8 |
| **RULING-08** | Stage 2G O5 代表手順タイブレーク | (1) 変化長最長 → (2) 駒余りなし優先 → (3) 盤上移動優先（非駒打ち）→ (4) USI ASCII 辞書順 に確定。 | `PHASE2G_SAKUI_PREP.md` §2 O5 |
| **RULING-09** | Stage 2G `COMPLETE_SAKUI_CERTIFIED` 条件 | O1〜O4 すべてが `VALID` の場合のみ返却可。RT 側 Gate B は別ゲートとして分離維持。 | `PHASE2G_SAKUI_PREP.md` §3 |
| **RULING-10** | `TASK-2D-PERF` (`9039066`) | `RULING-05` 反映およびサニタイザ検証完了まで `exp/phase2d-lb-perf` に据え置き。 | `exp/phase2d-lb-perf` |
