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
