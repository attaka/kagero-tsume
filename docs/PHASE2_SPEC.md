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
| **独立検証器 (`IndependentVerifier`)** | 証明書と初期局面・規則のみから数学的正当性を再検証し `VerificationResult` を返却 | `initial_sfen`, `initial_history_moves`, 規則セット, 証明書データ, `VerifyBudget`（ノード/時間/メモリ/停止フラグ） | **探索 TT、探索順序、優越関係、探索ヒューリスティック、探索時 `pn/dn` 値、および証明書内の未検証フラグ（`path_dependent` 等）を信頼してはならない** |

### 結果公開の契約
- 公開される `MATE` は、独立検証器が `MateCertificate` または `ValueUpperBoundCertificate` に対して `VerificationStatus::VALID` を返した場合のみ確定とする。
- 公開される最短手数確定（`shortest_proven = true` / `strict_mate_exact`、最短手数 $n$ 奇数）は、**手数上界証明書（$\text{Mate}_{\le n}$）** と **手数下界証明書（$n=1$、または `bound_plies = n - 2` の $\text{NoMate}_{\le n-2}$）** の双方が独立検証器で `VALID` となった場合のみ確定とする。
- 公開される無制限 `NO_MATE` は、独立検証器が `NoMateCertificate` に対して `VerificationStatus::VALID` を返した場合のみ確定とする（抽出・検証失敗または予算切れの場合は `UNKNOWN` へ降格する）。

---

## 2. 独立検証器の設計と信頼基盤（TCB）

### 2.1 独立検証器の保証事項
1. **TT 非依存検証**: `DfPnSolver` インスタンスおよび置換表を一切受け取らず、純粋関数 `verify_certificate(const Certificate&, const VerifyBudget&)` として実行可能であること。
2. **合法手の完全再生成と網羅性検査**: 証明書に記載された着手集合を信頼せず、各局面で合法手集合（`generate_checks` / `generate_evasions`）を再生成し、OR/AND ノードごとの存在性・全件網羅・重複なし・余剰なしを検査する。
3. **ゼロトラスト構造・履歴・境界検証**:
   - 全ノード到達可能性（孤立ノード禁止 `UNREACHABLE_NODE`）、全流入エッジの `ExactBoardKey` 一致（`STATE_MISMATCH`）。
   - 詰み DAG ではボトムアップ $\text{Reach}(v)$ により全経路の $\text{Rec}(\pi) \cap \text{Reach}(v) = \emptyset$ を検証（`HISTORY_REVISIT`）。
   - 有界不詰み DAG ではボトムアップ `proven_lb(v)` と `Dep(v)` を自ら算出し、`path_dependent: false` 偽装・経路依存共有（`PATH_DEPENDENT_SHARING`）・異なる $d_{\text{req}}$ からの境界不足（`BOUND_VIOLATION`）を確実に拒否する。
   - 無制限不詰みでは `BOUND_EXHAUSTED` および `REPETITION` 葉を全面禁止（`FORBIDDEN_NODE_KIND`）し、閉じた位置不変戦略のみを受理する。
4. **リソース不足の分離 (`UNKNOWN`)**: 検証ノード数・検証時間・検証メモリ・外部停止フラグ・内部容量超過に達した場合は `INVALID` ではなく `VerificationStatus::UNKNOWN`（`VERIFY_*_LIMIT` / `VERIFY_EXTERNAL_STOP`）を返す。
5. **PV 整合性の保証**: 検証器自身が証明書から代表 PV（攻方最短・玉方最長ミニマックス）を導出し、探索器の出力 PV との整合性を保証する。

### 2.2 信頼基盤（Trusted Computing Base: TCB）の明示と共倒れ防止
Phase 2 では、独立検証器は既存の `Position`（盤面表現・`do_move`/`undo_move`・`parse_sfen`・`generate_checks`・`generate_evasions`・`in_check`）を**共有 TCB**として使用する。

探索器と検証器が同一の合法手生成器を共有することによる**共倒れリスク**を防ぐため、以下を 3 層で実施する：
1. **TCB 境界の明示**: 独立検証器コード上で TCB 呼び出し箇所を明確に区分けする。
2. **TCB 単体差分テスト（Stage 2B 必須）**: `generate_checks` / `generate_evasions` の出力を、独立した素朴な全疑似合法手生成＋王手・合法性フィルタの出力と、ランダム局面およびエッジケース局面（打歩詰・二歩・ピン・両王手・遠隔合駒・単玉/双玉）で全件一致突合する。
3. **別実装相互照合（Stage 2F/2G 必須）**:
   - C++ 内独立全幅 AND/OR オラクル（探索・TT・証明書抽出バグ検出用）
   - `rust-tsume`（別言語・別盤面・別合法手生成による **TCB 共倒れ検出用**）との相互照合。
4. 将来（Phase 8 モジュール化時）は、TCB 最小カーネルと独立検証器を探索器から独立バイナリ／ライブラリとして分離ビルド可能な構造にする。

---

## 3. `rust-tsume` との整合性と未確認事項

ローカルの `/Users/ataka/rust-tsume/rust-tsume` を調査した結果、以下を確認した：
- **確認済み（整合設計済み）**:
  - `ProofDag`（`src/proof.rs`）: アリーナ配列（`ProofId(u32)`, `MATED_ID = 0`, `Mated / Attack / Defend`）構造。
  - 履歴契約（`src/proof_history.rs`）: `HistoryContract::{ContractA, ContractB}` および `HistoryVerdict::{Accepted, PositionallyInvalid, Revisit}`。
  - 無制限不詰み証明（`src/tt_dfpn.rs`）: `DisproofCertificate { attacker, choices, or_nodes, and_nodes }` による閉じた位置不変・玉方不変戦略モデルと TT 非依存リプレイ検証。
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
| **2A** | 数学的仕様と型契約 | `CertificateHeader`, `ProofDag`, `MateCertificate`, `NoMateCertificate`, `ValueUpperBoundCertificate`, `ValueLowerBoundCertificate`, `VerificationResult`, `VerifyBudget` の型定義と JSON スキーマ往復 | 仕様 `APPROVE` | 警告 0 でビルド通過；全型の基本構築・境界値・シリアライズ往復の単体テスト PASS | `--self-test` 新規ユニットテスト、`-Wall -Wextra -Werror` |
| **2B** | 独立検証器＋TCB単体検証 | TT 非依存 `IndependentVerifier` 実装（全 4 種証明、ボトムアップ `Reach(v)`/`proven_lb(v)`/`Dep(v)`、履歴契約 A/B、孤立ノード禁止、`VerifyBudget` 中断 `UNKNOWN`）＋素朴全合法手フィルタによる TCB 単体突合 | 2A | 手組み正常証明書を全種 `VALID`、改ざん 22 パターンを全種 `INVALID`、予算枯渇 4 パターンを `UNKNOWN` と判定；TCB 単体突合 100% 一致 | 正常系・22種改ざん・予算中断・TCB単体テスト、ASan/UBSan |
| **2C** | 詰み証明書生成 | `DfPnSolver` の詰み探索結果から `MateCertificate` / `ValueUpperBoundCertificate` を抽出し `IndependentVerifier` で検証・PV 導出する経路を統合 | 2B | 全詰みテスト局面で TT 非依存の `MateCertificate` が `VALID` となり、出力 PV・上界手数が一致；未検証時は `UNKNOWN` 降格 | 既存 52 件 + 証明書生成テスト、1T/4T 整合、`formal-52` 上界検証 |
| **2D** | 有界不詰み・手数境界証明 | 有界探索の `dn == 0` から `ValueLowerBoundCertificate` を抽出・独立検証し、上界 $\text{Mate}_{\le n}$ と下界 $\text{NoMate}_{\le n-2}$（または $n=1$）の双方 `VALID` でのみ `shortest_proven = true` とする契約を確立 | 2C | 最短手数確定局面で上界・下界双方の証明書が独立 `VALID`；下界証明書抽出失敗・予算切れ時は `strict_mate_upper_bound` に留まる | 3〜11 手詰スイート、有界不詰み改ざんテスト、独立オラクル照合 |
| **2E** | 無制限不詰み証明 | 無制限探索の `dn == 0` から閉じた玉方不変戦略 `NoMateCertificate` を抽出・独立検証（`BOUND_EXHAUSTED` / `REPETITION` 全面禁止、閉包サイクル許容） | 2B | 全不詰みテスト局面（打歩詰・逃れ・連続王手千日手）で `NoMateCertificate` が `VALID`；戦略欠落・抽出失敗時は `UNKNOWN` 降格 | `T02`, `T12`, `T13`, `T16` 等不詰みスイート、改ざんテスト |
| **2F** | ProofDag 共有・永続化・外部検証 API | 安全な DAG 共有圧縮（経路依存ノード除外）、JSON (`kagero.cert.v1`) 入出力、CLI 外部検証コマンド（`--export-cert`, `--verify-cert`）実装 | 2C, 2D, 2E | エクスポートした JSON 証明書を別プロセス `--verify-cert` で TT ゼロ状態から再検証し 100% 一致；改ざん JSON を拒否 | CLI ラウンドトリップテスト、メモリ・サイズ計測、`formal-52` 証明書出力確認 |
| **2G** | 差分検証・攻撃的テスト・独立レビュー | C++ 全幅オラクル＋`rust-tsume` 相互照合（TCB 検証）、攻撃的改ざんスイート、ASan/UBSan/TSan、`formal-52` 前後性能比較、別コンテキスト独立レビュー | 2F | 全必須テスト・Sanitizer PASS、攻撃的改ざん 100% 拒否、`formal-52` 判定退行ゼロ、独立レビュー `APPROVE` | 全テスト＋Sanitizer＋ベンチマーク＋独立レビューゲート |
