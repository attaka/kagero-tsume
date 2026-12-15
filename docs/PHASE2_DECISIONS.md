# Kagero-Tsume Phase 2 設計判断・外部成果受入台帳（PHASE2_DECISIONS）

本書は、Phase 2 における基準点固定、主要アーキテクチャ決定、数学的追加確認事項、および外部担当（GMN-01〜04）からの成果受入判定（採用／不採用／修正採用）を記録する台帳である。

---

## 1. 基準点（2026-12-15 時点）

| 項目 | 参照先 | 状態 |
| --- | --- | --- |
| Kagero ローカル `main` | `f986517`（Phase 1 `70e47bd` + Step 0 `96aea62`） | **固定・凍結** |
| Kagero Phase 2 仕様候補 | `docs/phase2-proof-spec` 上の `fd196e2` | **未凍結・改訂候補作成待ち** |
| 相互運用研究文書（5 本） | `docs/phase2-proof-spec` 上の `f4f1691`（`docs/interop/*`） | **条件付き受入・統合監査中** |
| RT 開発基準点 | `/Users/ataka/rust-tsume/rust-tsume` @ `c3ead9d` | **本体未変更・維持** |

---

## 2. 主要アーキテクチャ決定記録（ADR）

| ID | 決定事項 | 根拠・背景 | 状態 |
| --- | --- | --- | --- |
| **AD-01** | **Zero-Trust 3 コンポーネント分離**（`DfPnSolver` / `CertificateExtractor` / `IndependentVerifier`） | 探索 TT・`pn/dn`・優越・`path_dependent` フラグを一切信用せず、検証器単独で正当性を保証するため（`THM-01`〜`THM-12`）。 | 暫定承認 |
| **AD-02** | **`src/kagero_tsume.cpp` の単一所有者（GMN-00）原則** | 複数担当の同時編集競合と探索ホットパス退行を防止するため。 | 運用確定 |
| **AD-03** | **共有 TCB の 3 層防御** | 素朴合法手差分（GMN-02）＋全幅オラクル（`225e241`）＋RT 相互照合（GMN-03）で共倒れを防止。 | 暫定承認 |
| **AD-04** | **`NoMateCertificate` の位置不変戦略への純化** | `BOUND_EXHAUSTED`・`REPETITION` 葉を全面禁止し、閉じた位置不変戦略グラフのみ受理（`THM-08`, `ADV-03A`, `ADV-03B`）。 | 暫定承認 |
| **AD-05** | **`kagero.cert.v1`（内部検証用）と `tsume.cert.v1`（外部交換用）の責務分離** | 内部 Phase 2 検証器は `kagero.cert.v1` を対象とし、`tsume.cert.v1` 3 層分離は外部アダプタで対応。未対応表現は `UNKNOWN`。 | 監査反映 |
| **AD-06** | **劣勢持駒ループカットの証明書非混入契約** | `DfPnSolver` の `hand_ge` カットは `REPETITION`（`ExactBoardKey` 一致）と異なるため（`ADV-06C`）、抽出不能時は `UNKNOWN` へ降格する（`BLK-04`）。 | 監査反映 |

---

## 3. 外部担当成果受入ログ（GMN-01〜04）

| 提出物ID | 担当 | 対象成果物 / コミット | 照合対象仕様 | 判定 | 判定理由・根拠（定理ID / 反例ID / テストID） |
| --- | --- | --- | --- | --- | --- |
| **`IN-GMN01-01`** | GMN-01 | `PHASE2_THEORY_REPORT.md`（v2） | `PROOF_MODEL.md`, `CERTIFICATE_FORMAT.md` (`fd196e2`) | **修正採用（反映予定）** | `PRE-01`〜`06`, `THM-01`〜`12`, `COR-01`〜`02`, `CNT-01`〜`08`, `REJ-01`〜`16` を全面採用。`GAP-01`〜`04`（空初期履歴前提・`ContractA` 分離・双玉駒保存則・$O(\|V\|)$ 簡約）を `BLK-01`〜`05` として仕様改訂へ反映予定。9×9 実盤面 `THM-01` は `[UNPROVEN]` (`OPEN-01`) として隔離。 |
| **`IN-GMN02-01`** | GMN-02 | `/Users/ataka/kagero-tsume-oracle/oracle/` (`feat/independent-oracle` @ `225e241`) | `PHASE2_SPEC.md` §2.2, `PHASE2_TEST_PLAN.md` | **採用（継続拡張）** | 独立 9×9 ルール・全幅探索オラクルとして採用。`O01`〜`O14`（ASan+UBSan 含む）、キュレーション 32/32、網羅 242 局面（PV 84/84）、対 Kagero `f986517` 396 実行 0 不一致を確認。`S3`（`exact` vs `inferior_hand`）等の比較機能を今後の `INTEROP-01` / `2G` へ統合。 |
| **`IN-GMN03-01`** | GMN-03 | `/Users/ataka/gmn03_interop/`（4 文書 + Schema + `TV-01`〜`14`） | `CERTIFICATE_FORMAT.md`, `docs/interop/*` (`f4f1691`) | **条件付き採用** | 3 層分離（Layer 1/2/3）と RT 実コード（`c3ead9d` / PR-1〜4）解析を採用。`tsume.cert.v1` の `payload.positional_envelope.v1` は Phase 2 初期では未対応（`UNKNOWN` 返却）とし、双方向変換性は未証明仮説（`BLK-06`）として契約に混入させない。 |
| **`IN-GMN04-01`** | GMN-04 | `docs/PHASE2_ADVERSARIAL_TESTS.md` + `docs/phase2_adversarial_dataset/`（44 件 + 12 シナリオ） | `PHASE2_TEST_PLAN.md`, `CERTIFICATE_FORMAT.md` | **採用** | `BASE-01`〜`04` ＋ `ADV-01A`〜`11E`（全 44 件）および `SOL-01`〜`12` を Phase 2B/2F/2G の公式受入スイートとして採用。特に `G-1`（`ADV-06C` 劣勢持駒カット）、`G-2`（`ADV-07A/B` 不使用持駒）、`G-4`（`ADV-08D` 飽和算術、`ADV-03C` 空 `ATTACK_ALL`）、`G-5`（`SOL-11` 1T/4T 異証人）を `BLK-04`/`BLK-05` へ反映。 |
