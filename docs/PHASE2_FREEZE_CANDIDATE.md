# Kagero-Tsume Phase 2 仕様凍結候補書（PHASE2_FREEZE_CANDIDATE）

本書は、`docs/phase2-proof-spec @ 5c2f0ce` に対する条件付き受入指示に基づき、`BLK-01`〜`BLK-06` の仕様改訂および RT（`c3ead9d`）実測補強を完了した **Phase 2 仕様凍結候補** の全体像・ゲート分離・TCB 境界・完了条件を取りまとめたものである。

> **現在のステータス**: **SPEC_REVISED_PENDING_FREEZE（独立再監査・研究責任者凍結承認待ち）**
> 本書は正式凍結を宣言するものではなく、`GMN-01`〜`GMN-04` による独立再監査および研究責任者の最終凍結承認を仰ぐための凍結候補パッケージである。**Phase 2A〜2G の本体実装・`main` マージ・`git push` は未実施・保留中**である。

---

## 1. 固定基準点（2026-12-15 確認済み）

| リポジトリ / ブランチ | コミット SHA | 状態 |
| --- | --- | --- |
| Kagero `main` | `f986517` | 変更なし・凍結維持 |
| Kagero Phase 2 仕様当初ベース（`docs/phase2-proof-spec`） | `fd196e2` | 履歴保存 |
| Kagero 統合監査基準（`docs/phase2-proof-spec`） | `5c2f0ce` | 履歴保存 |
| RT (`rust-tsume`) | `c3ead9d` | `src/` 無変更・`/tmp` プローブのみ実施 |
| 独立参照オラクル (`feat/independent-oracle`) | `225e241` | 変更なし・維持 |

---

## 2. 凍結候補パッケージ構成文書

| 種別 | 文書パス | 役割 |
| --- | --- | --- |
| **数学仕様** | `docs/PROOF_MODEL.md` | 6 種命題、初期履歴 5 条件、千日手 4 体系分離、`core.v1`/双玉境界、`AncUnion`/`Reach`・計算量、`SatBound`、非空 `ATTACK_ALL` |
| **証明書仕様** | `docs/CERTIFICATE_FORMAT.md` | `kagero.cert.v1` 型定義、`claim_scope`、`tsume.cert.v1` 3 層分離、変換 4 概念、`INVALID`/`UNKNOWN` 厳格分離 |
| **実装計画** | `docs/PHASE2_SPEC.md` | Zero-Trust 分離、`hand_ge` 3 択、TCB 境界・3 層防御、ゲート分離、`2A`〜`2G` 段階計画 |
| **検証計画** | `docs/PHASE2_TEST_PLAN.md` | 全 44 件敵対スイート（`ADV-06C / CNT-01` 必須回帰含む）、予算中断 4 種、TCB 差分、Sanitizer |
| **差分検証** | `docs/interop/DIFFERENTIAL_TEST_REPORT.md` | Kagero vs GMN-02 (`225e241`) vs RT (`c3ead9d`) 三者比較、RT `/tmp` 実測、未実測項目の明示 |
| **ブロッカー** | `docs/PHASE2_BLOCKERS.md` | `BLK-01`〜`BLK-06` 解消根拠、`OPEN-01`〜`03`、7 条件ゲート評価 |
| **追跡性** | `docs/PHASE2_REQUIREMENTS_TRACEABILITY.md` | 要件・理論・仕様・テストの 1 対 1 追跡表 |
| **設計判断** | `docs/PHASE2_DECISIONS.md` | `AD-01`〜`AD-08` および `IN-GMN01-01`〜`IN-GMN04-01` 受入記録 |
| **差分一覧** | `docs/PHASE2_SPEC_DIFF.md` | `fd196e2` / `5c2f0ce` からの意味的差分一覧 |
| **凍結候補** | `docs/PHASE2_FREEZE_CANDIDATE.md` | 本書 |
| **再監査依頼** | `docs/PHASE2_INDEPENDENT_REVIEW_REQUEST.md` | `GMN-01`〜`GMN-04` への独立再監査依頼書 |

---

## 3. ゲートの明確な分離（Kagero Phase 2 単独 vs RT 完全相互運用）

| ゲート区分 | 対象範囲 | 凍結／通過条件 | 現在の状態 |
| --- | --- | --- | --- |
| **ゲート A: Kagero Phase 2 単独仕様凍結ゲート** | `kagero.cert.v1`、`IndependentVerifier`、TCB (`Position`)、`2A`〜`2G` 実装計画 | 1. `BLK-01`〜`BLK-06` の仕様上の解消<br>2. TCB 境界と 3 層検証計画の確定<br>3. 未証明事項（`ContractA` 同値・RT 持駒包絡変換等）の契約隔離<br>4. `GMN-01`〜`GMN-04` 独立再監査 `APPROVE` | **仕様改訂完了・再監査待ち** |
| **ゲート B: RT 完全相互運用ゲート** | `tsume.cert.v1` 外部アダプタ、RT 側 `remaining` プロファイル統一、RT 独立 `ValueLowerBound` 証明書出力 | 1. RT 側で `core.v1`（`remaining`）対応プロファイル提供<br>2. RT 側で `ValueLowerBound` 外部出力対応<br>3. `tsume.cert.v1` 相互ラウンドトリップ検証 | **Phase 2F 以降／別ゲートとして分離**（ゲート A を阻害しない） |

---

## 4. TCB 境界と依存関係（詳細は `docs/PHASE2_TCB.md`）

- **エンドツーエンド TCB**:
  1. `Position` 基盤（盤面表現、`parse_sfen`、`do_move` / `undo_move`、`in_check`、`generate_checks`、`generate_evasions`、打ち歩詰め・二歩・行き所のない駒・自玉王手放置判定）
  2. `IndependentVerifier` コア（構造・合法手網羅・`ExactBoardKey`・`AncUnion`/`Reach`・`Dep(v)`・`SatBound` 飽和算術・履歴 5 条件検証）
  3. 境界・予算・パーサ（厳格 JSON パーサ〔未知フィールド拒否〕、4 段階評価順、`VerifyBudget` 強制、`core.v1` / `tsume.cert.v1` 境界チェック）
- **TCB 外**: `DfPnSolver`、探索 TT / `BoundedTT`、`pn`/`dn`、優越判定、`hand_ge` 劣勢持駒カット、段階合駒展開、評価・並び替えヒューリスティック、`CertificateExtractor`。
- **共倒れ防止策**:
  1. 独立検証器は `DfPnSolver` および TT を一切参照しない純粋関数として実装（2B）。
  2. `generate_checks` / `generate_evasions` は素朴全疑似合法手フィルタとの単体差分テストを 2B で必須化。
  3. 独立全幅オラクル（`225e241`）および RT（`c3ead9d`）との三者比較で盤面・合法手規則の妥当性を継続照合（ただし三者一致は一般的健全性の証明ではない）。

---

## 5. 研究責任者指示の完了条件チェックリスト

| 確認項目 | 状態 | 根拠箇所 |
| --- | :---: | --- |
| 基準点（`f986517`, `fd196e2`, `5c2f0ce`, `c3ead9d`, `225e241`）の維持 | 充足 | 本書 §1、`git rev-parse` で確認 |
| `BLK-01`（6 命題分離・ルート同値性の正確化・初期履歴 5 条件・`claim_scope`） | 充足 | `PROOF_MODEL.md` §1.2, §3、`CERTIFICATE_FORMAT.md` §2 |
| `BLK-02`（4 体系分離・`PerpetualCheck(4)` 帰着条件再証明・未証明隔離） | 充足 | `PROOF_MODEL.md` §1.2 |
| `BLK-03`（`core.v1` 限定・Kagero 内部境界・`INVALID` vs `UNKNOWN`・`PRE-03a`） | 充足 | `PROOF_MODEL.md` §1.1、`CERTIFICATE_FORMAT.md` §2, §4 |
| `BLK-04`（`hand_ge` → `REPETITION` 変換禁止・3 択契約・`ADV-06C / CNT-01` 必須化） | 充足 | `PHASE2_SPEC.md` §1、`PHASE2_TEST_PLAN.md` §1 |
| `BLK-05`（`AncUnion`/`Reach`・一般/正規化計算量・`SatBound`・非空 `ATTACK_ALL`） | 充足 | `PROOF_MODEL.md` §4, §5、`CERTIFICATE_FORMAT.md` §3 |
| `BLK-06`（`kagero.cert.v1`/`tsume.cert.v1` 分離・3 層・4 概念・`UNKNOWN` 統一） | 充足 | `CERTIFICATE_FORMAT.md` §1, §4, §5 |
| RT（`c3ead9d`）`src/` 無変更での `/tmp` 実測補強・未実測明示・ゲート分離 | 充足 | `DIFFERENTIAL_TEST_REPORT.md`、`PHASE2_SPEC.md` §3 |
| 正式凍結・本体実装・`main` マージ・`git push` の非実施 | 充足 | 本書冒頭・Git 状態確認済み |
