# Kagero-Tsume Phase 2 仕様書・段階的実装計画（PHASE2_SPEC）

本書は、Phase 2（証明基盤の整備）のアーキテクチャ境界、信頼基盤（TCB）、`rust-tsume` との整合性、および `2A`〜`2G` の段階的実装計画を定義する。

関連仕様書：
- 数学的証明モデル：`docs/PROOF_MODEL.md`
- 証明書型・シリアライズ仕様：`docs/CERTIFICATE_FORMAT.md`
- 検証・テスト計画：`docs/PHASE2_TEST_PLAN.md`

---

## 1. 基本原則と責務分離

Phase 2 では、探索器を信頼しない（Zero-Trust Solver）アーキテクチャへ移行し、以下の 3 コンポーネントの責務を厳格に分離する。

| コンポーネント | 責務 | 参照を許可される状態 | 禁止事項 |
| --- | --- | --- | --- |
| **探索器 (`DfPnSolver`)** | 詰み・不詰み・有界手数の候補発見 | `TT`, `BoundedTT`, 優越判定, `pn/dn`, 段階合駒展開, ヒューリスティック | 未検証結果を確定済みとして外部公開すること |
| **証明書生成器 (`CertificateExtractor`)** | 探索結果（TT・探索記録）から `MateCertificate` / `ValueUpperBoundCertificate` / `ValueLowerBoundCertificate` / `NoMateCertificate` を抽出・構築 | 探索器の `TT` / `BoundedTT` / 盤面遷移 | 独立検証器を通さずに証明書を有効とみなすこと |
| **独立検証器 (`IndependentVerifier`)** | 証明書と初期局面・規則のみから数学的正当性を再検証し `VerificationResult` を返却 | 初期局面 SFEN、規則セット、証明書データ、検証用予算（ノード/時間/メモリ/停止フラグ） | **探索 TT、探索順序、優越関係、探索ヒューリスティック、探索時 `pn/dn` 値を一切参照してはならない** |

### 結果公開の契約
- 公開される `MATE` は、独立検証器が `MateCertificate` または `ValueUpperBoundCertificate` に対して `VerificationStatus::VALID` を返した場合のみ確定とする。
- 公開される最短手数確定（`shortest_proven = true` / `strict_mate_exact`）は、**手数上界証明書（$\le n$）** と **手数下界証明書（$n=1$ または $\text{NoMate}_{\le n-2}$）** の双方が独立検証器で `VALID` となった場合のみ確定とする。
- 公開される無制限 `NO_MATE` は、独立検証器が `NoMateCertificate` に対して `VerificationStatus::VALID` を返した場合のみ確定とする（抽出・検証失敗または予算切れの場合は `UNKNOWN` へ降格する）。

---

## 2. 独立検証器の設計と信頼基盤（TCB）

### 2.1 独立検証器の保証事項
1. **TT 非依存検証**: `DfPnSolver` インスタンスおよび置換表を一切受け取らず、純粋関数 `verify_certificate(const Certificate&, const VerifyBudget&)` として実行可能であること。
2. **合法手の完全再生成と網羅性検査**: 証明書に記載された着手集合を信頼せず、各局面で合法手集合（`generate_checks` / `generate_evasions`）を再生成し、OR/AND ノードごとの存在性・全件網羅・重複なし・余剰なしを検査する。
3. **不正証明の確実な拒否 (`INVALID`)**: 非合法手、欠落分岐、重複/余剰分岐、不正終端（王手でない `MATED`、残り手数 $>0$ での `BOUND_EXHAUSTED`、無制限不詰みでの `BOUND_EXHAUSTED`）、不正サイクル、履歴再到達違反（`HISTORY_REVISIT`）、経路依存ノードの共有（`PATH_DEPENDENT_SHARING`）、手数境界違反をすべて `INVALID` とする。
4. **リソース不足の分離 (`UNKNOWN`)**: 検証ノード数・検証時間・検証メモリ・外部停止フラグに達した場合は `INVALID` ではなく `VerificationStatus::UNKNOWN`（`VERIFY_*_LIMIT` / `VERIFY_EXTERNAL_STOP`）を返す。
5. **PV 整合性の保証**: 検証器自身が証明書から代表 PV（攻方最短・玉方最長ミニマックス）を導出し、探索器の出力 PV との整合性を保証する。

### 2.2 信頼基盤（Trusted Computing Base: TCB）の明示
Phase 2 では、独立検証器は既存の `Position`（盤面表現・`do_move`/`undo_move`・`parse_sfen`・`generate_checks`・`generate_evasions`・`in_check`）を**共有 TCB**として使用する。

この共有 TCB の健全性を担保するため、以下を必須とする：
- TCB 境界（`Position` の規則判定・合法手生成）を独立検証器コード上で明示的にコメント・区分けする。
- テストスイートにおいて、**独立した別実装の合法手・全幅 AND/OR オラクル**（および `rust-tsume` との相互照合）により、共有 TCB の合法手生成・打ち歩詰め・二歩・ピン判定・千日手判定を継続検証する（`docs/PHASE2_TEST_PLAN.md` 参照）。
- 将来（Phase 8 モジュール化時）は、TCB 最小カーネルと独立検証器を探索器から独立バイナリ／ライブラリとして分離ビルド可能な構造にする。

---

## 3. `rust-tsume` との整合性と未確認事項

ローカルの `/Users/ataka/rust-tsume/rust-tsume` を調査した結果、以下を確認した：
- **確認済み（整合設計済み）**:
  - `ProofDag`（`src/proof.rs`）: アリーナ配列（`ProofId(u32)`, `MATED_ID = 0`, `Mated / Attack / Defend`）構造。
  - 履歴契約（`src/proof_history.rs`）: `HistoryContract::{ContractA, ContractB}` および `HistoryVerdict::{Accepted, PositionallyInvalid, Revisit}`。
  - 無制限不詰み証明（`src/tt_dfpn.rs`）: `DisproofCertificate { attacker, choices, or_nodes, and_nodes }` による玉方不変戦略モデルと TT 非依存リプレイ検証。
  - 境界証明・認証ステータス（`src/convention.rs`）: `LengthBounds { lower, upper }` と `CertificationStatus::{CertifiedExact, CertifiedUpperBound, Uncertified, Unknown}`。
  - 中断契約: `Control` / `StopReason` による予算超過・停止の `Err(StopReason)` 分離。
- **未確認・今後の協議事項（推測で固定しない項目）**:
  - `rust-tsume` 側における外部ファイル出力用 JSON/バイナリスキーマの公式仕様および `ValueLowerBoundCertificate` 単独の外部シリアライズ形式は現行コード上では未確認。
  - したがって Kagero-Tsume 側では `kagero.cert.v1` JSON スキーマを明確にバージョン管理したうえで定義し、Phase 2F/Phase 7 で `rust-tsume` 向け相互変換アダプタを別途検証する。

---

## 4. 段階的実装計画（`2A`〜`2G`）

**注意**: Phase 2 本体の実装は本仕様書の独立レビュー `APPROVE` 取得後にのみ開始する。

| 段階 | 名称 | 主な実装内容 | 依存 | 受入条件（AC） | 検証方法 |
| :---: | --- | --- | :---: | --- | --- |
| **2A** | 数学的仕様と型契約 | `CertificateHeader`, `ProofDag`, `MateCertificate`, `NoMateCertificate`, `ValueUpperBoundCertificate`, `ValueLowerBoundCertificate`, `VerificationResult`, `VerifyBudget` の型定義と不変条件アサーション | 仕様 `APPROVE` | 警告 0 でビルド通過；全型の基本構築・境界値・シリアライズ往復の単体テスト PASS | `--self-test` 新規ユニットテスト、`-Wall -Wextra -Werror` |
| **2B** | 独立検証器 | TT 非依存 `IndependentVerifier` 実装（詰み・上界・下界・無制限不詰みの全検証規則、履歴契約 A/B、DAG 非循環・経路依存共有禁止、`VerifyBudget` 中断 `UNKNOWN`） | 2A | 手組み正常証明書を全種 `VALID`、改ざん・欠落・サイクル・履歴違反・経路依存共有を全種 `INVALID`、予算枯渇を `UNKNOWN` と判定 | 正常系・異常系・改ざん系・予算中断系テスト、ASan/UBSan |
| **2C** | 詰み証明書生成 | `DfPnSolver` の詰み探索結果から `MateCertificate` / `ValueUpperBoundCertificate` を抽出し `IndependentVerifier` で検証・PV 導出する経路を統合 | 2B | 全詰みテスト局面で TT 非依存の `MateCertificate` が `VALID` となり、出力 PV・上界手数が一致；未検証時は `UNKNOWN` 降格 | 既存 52 件 + 証明書生成テスト、1T/4T 整合、`formal-52` 上界検証 |
| **2D** | 有界不詰み・手数境界証明 | 有界探索の `dn == 0` から `ValueLowerBoundCertificate` を抽出・独立検証し、`UB == LB`（上界証明書＋下界証明書双方 `VALID`）でのみ `shortest_proven = true` とする契約を確立 | 2C | 最短手数確定局面で上界・下界双方の証明書が独立 `VALID`；下界証明書抽出失敗・予算切れ時は `strict_mate_upper_bound` に留まる | 3〜11 手詰スイート、有界不詰み改ざんテスト、独立オラクル照合 |
| **2E** | 無制限不詰み証明 | 無制限探索の `dn == 0` から閉じた玉方不変戦略 `NoMateCertificate` を抽出・独立検証（`BOUND_EXHAUSTED` 全面禁止、千日手ループ許容） | 2B | 全不詰みテスト局面（打歩詰・逃れ・連続王手千日手）で `NoMateCertificate` が `VALID`；戦略欠落・抽出失敗時は `UNKNOWN` 降格 | `T02`, `T12`, `T13`, `T16` 等不詰みスイート、改ざんテスト |
| **2F** | ProofDag 共有・永続化・外部検証 API | 安全な DAG 共有圧縮（経路依存ノード除外）、JSON (`kagero.cert.v1`) 入出力、CLI 外部検証コマンド（`--export-cert`, `--verify-cert`）実装 | 2C, 2D, 2E | エクスポートした JSON 証明書を別プロセス `--verify-cert` で TT ゼロ状態から再検証し 100% 一致；改ざん JSON を拒否 | CLI ラウンドトリップテスト、メモリ・サイズ計測、`formal-52` 証明書出力確認 |
| **2G** | 差分検証・攻撃的テスト・独立レビュー | 独立オラクル差分検証、ファジング／攻撃的改ざんスイート、ASan/UBSan/TSan、`formal-52` 前後性能比較、別コンテキスト独立レビュー | 2F | 全必須テスト・Sanitizer PASS、攻撃的改ざん 100% 拒否、`formal-52` 判定退行ゼロ、独立レビュー `APPROVE` | 全テスト＋Sanitizer＋ベンチマーク＋独立レビューゲート |
