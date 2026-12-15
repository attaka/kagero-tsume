# Kagero-Tsume Phase 2 並列実装タスク計画（PHASE2_TASKS）

本書は、GMN-00（主任開発・仕様管理・統合管理）および並列担当（GMN-01〜04）による Phase 2（`2A`〜`2G`）のタスク分割、ファイル所有権、依存関係、および統合順序を定義する。

**重要制約**:
- 既存 `src/kagero_tsume.cpp` への変更は原則として **GMN-00 のみ** が担当する。
- 証明書型・独立検証器・シリアライズ・オラクル・テストは独立モジュールへ分離し、複数担当による同一ファイル競合を回避する。
- 現時点の基準点：`main = f986517`、Phase 2 仕様候補 = `fd196e2`（未凍結・未マージ）。仕様凍結承認後に `2A` 以降へ着手する。

---

## 1. タスク一覧（2A〜2G ＋ 外部研究・検証受入）

### 外部成果受入タスク（仕様凍結前〜並行実施）

| タスクID | 担当範囲 | 依存 | 専用ブランチ | 所有ファイル | 変更禁止ファイル |
| --- | --- | --- | --- | --- | --- |
| **EXT-GMN01** | 数学的独立研究（最短性 $n-2$、位置不変完全性境界、履歴還元条件、`AncUnion`、ContractA/B 監査） | 仕様候補 `fd196e2` | `research/gmn01-math` | `docs/intake/gmn01_math_review.md` | `src/**`, `docs/PROOF_MODEL.md` 等正本 |
| **EXT-GMN02** | 独立オラクル設計・実装（素朴全合法手フィルタ＋全幅 AND/OR オラクル） | 仕様候補 `fd196e2` | `feat/gmn02-oracle` | `tests/tcb_differential_test.cpp`, `tests/independent_oracle_test.cpp` | `src/kagero_tsume.cpp`, `src/proof/**` |
| **EXT-GMN03** | `rust-tsume` 互換性調査（`ProofDag` / `HistoryContract` / `DisproofCertificate` / `LengthBounds` JSON 相互変換） | 仕様候補 `fd196e2` | `feat/gmn03-rt-interop` | `tools/rt_interop/**`, `docs/intake/gmn03_rt_compat.md` | `src/kagero_tsume.cpp`, `src/proof/**` |
| **EXT-GMN04** | 反例探索・敵対的テスト（22 パターン改ざん＋ファジング生成＋エッジ局面収集） | 仕様候補 `fd196e2` | `test/gmn04-adversarial` | `tests/verifier_adversarial_test.cpp`, `tests/fixtures/certs/**` | `src/kagero_tsume.cpp`, `src/proof/**` |

---

### 本体実装タスク（仕様凍結後、段階統合）

#### `P2-2A-TYPES`: 証明書型契約・JSON シリアライズ基盤
- **担当範囲**: GMN-00
- **依存タスク**: 仕様凍結承認（`EXT-GMN01` 照合反映後）
- **入出力契約**: `docs/PHASE2_CONTRACTS.md` §2・§5（`CertificateHeader`, `ProofDag`, 4 種証明書型, `VerificationResult`, `VerifyBudget`, JSON 往復）
- **所有ファイル**: `src/proof/cert_types.hpp`, `src/proof/cert_json.hpp`, `src/proof/cert_json.cpp`, `tests/proof_types_test.cpp`, `Makefile`
- **変更禁止ファイル**: `src/kagero_tsume.cpp`（探索ロジック無変更）、`tests/tcb_*`, `tests/verifier_adversarial_*`
- **専用ブランチ**: `feat/p2-2a-types`
- **受入条件**: `-Wall -Wextra -Werror` 警告 0；全 4 種証明書の構築・境界値・JSON シリアライズ往復テスト PASS。
- **テスト方法**: `proof_types_test` 単体実行＋ASan/UBSan。
- **統合順序**: **Step 1**（`main` へ統合後、全後続ブランチのベースとなる）。

#### `P2-2B-TCB`: 共有 TCB アダプタ切り出し
- **担当範囲**: GMN-00
- **依存タスク**: `P2-2A-TYPES`
- **入出力契約**: `docs/PHASE2_CONTRACTS.md` §1（`ITcbPosition` / 盤面・合法手生成境界）
- **所有ファイル**: `src/proof/tcb_position.hpp`, `src/proof/tcb_position.cpp`（`Position` 最小カーネルのヘッダ分離または薄いアダプタ）, `src/kagero_tsume.cpp`
- **変更禁止ファイル**: `tests/tcb_*`, `tests/verifier_adversarial_*`, `tools/rt_interop/**`
- **専用ブランチ**: `feat/p2-2b-tcb`
- **受入条件**: 既存 `--self-test` 52/52 PASS、探索性能退行ゼロ、TCB 境界が `IndependentVerifier` から探索器・TT なしでリンク可能。
- **テスト方法**: 既存 52 件回帰＋単体リンク確認。
- **統合順序**: **Step 2**。

#### `P2-2B-VERIFIER`: TT 非依存独立検証器
- **担当範囲**: GMN-00
- **依存タスク**: `P2-2A-TYPES`, `P2-2B-TCB`
- **入出力契約**: `docs/PHASE2_CONTRACTS.md` §4（`verify_certificate(cert, budget)`、ボトムアップ `Reach(v)`/`AncUnion(v)`/`proven_lb(v)`/`Dep(v)`、`VerifyBudget`）
- **所有ファイル**: `src/proof/independent_verifier.hpp`, `src/proof/independent_verifier.cpp`, `tests/verifier_unit_test.cpp`
- **変更禁止ファイル**: `src/kagero_tsume.cpp`（探索器ヘッダ・TT の `#include` 自体を禁止）
- **専用ブランチ**: `feat/p2-2b-verifier`
- **受入条件**: 正常系（カテゴリ A）全 PASS、22 パターン改ざん（カテゴリ B）全 `INVALID`、4 パターン予算中断（カテゴリ C）全 `UNKNOWN`。
- **テスト方法**: `verifier_unit_test` + ASan/UBSan。
- **統合順序**: **Step 3**。

#### `P2-2B-TCB-DIFF` & `P2-2G-ADV`: TCB 単体差分テスト & 敵対的改ざん統合
- **担当範囲**: GMN-02（差分テスト）、GMN-04（敵対的テスト）、GMN-00（統合）
- **依存タスク**: `P2-2B-VERIFIER`, `EXT-GMN02`, `EXT-GMN04`
- **入出力契約**: `docs/PHASE2_CONTRACTS.md` §4・§6
- **所有ファイル**: `tests/tcb_differential_test.cpp`（GMN-02）、`tests/verifier_adversarial_test.cpp`（GMN-04）
- **変更禁止ファイル**: `src/kagero_tsume.cpp`, `src/proof/**`
- **専用ブランチ**: `feat/gmn02-oracle`, `test/gmn04-adversarial`
- **受入条件**: TCB 合法手と素朴フィルタがランダム・エッジ局面で 100% 一致；敵対的改ざん・ファズケースを 100% `INVALID`（または予算時 `UNKNOWN`）判定。
- **テスト方法**: 独立テストバイナリ実行＋ASan/UBSan。
- **統合順序**: **Step 4**（2C 着手前に TCB と検証器の健全性を確定）。

#### `P2-2C-MATE`: 詰み・上界証明書抽出と探索器統合
- **担当範囲**: GMN-00
- **依存タスク**: `P2-2B-VERIFIER`, `P2-2B-TCB-DIFF`
- **入出力契約**: `docs/PHASE2_CONTRACTS.md` §3（`CertificateExtractor::extract_mate`、`VERIFICATION_FAILED` 時 `UNKNOWN` 降格）
- **所有ファイル**: `src/proof/cert_extractor.hpp`, `src/proof/cert_extractor.cpp`, `src/kagero_tsume.cpp`
- **変更禁止ファイル**: `src/proof/independent_verifier.*`, `tests/tcb_*`, `tests/verifier_adversarial_*`
- **専用ブランチ**: `feat/p2-2c-mate`
- **受入条件**: 既存 52 件の全詰みケース（1T/4T）で `MateCertificate` / `ValueUpperBoundCertificate` が `VALID`、出力 PV 一致、`formal-52` 上界検証通過。
- **テスト方法**: `--self-test` 52+ 件、1T/4T 整合、TSan。
- **統合順序**: **Step 5**。

#### `P2-2D-LB`: 有界不詰み・手数境界証明統合
- **担当範囲**: GMN-00
- **依存タスク**: `P2-2C-MATE`
- **入出力契約**: `docs/PHASE2_CONTRACTS.md` §3（`extract_lower_bound`、$\text{Mate}_{\le n}$ + $\text{NoMate}_{\le n-2}$ 双方 `VALID` で `shortest_proven = true`）
- **所有ファイル**: `src/proof/cert_extractor.cpp`, `src/kagero_tsume.cpp`
- **変更禁止ファイル**: `src/proof/independent_verifier.*`, `tests/verifier_adversarial_*`
- **専用ブランチ**: `feat/p2-2d-lb`
- **受入条件**: 最短手数確定局面で上界・下界双方が独立 `VALID`；下界抽出失敗・予算切れ時は `strict_mate_upper_bound` に留まる。
- **テスト方法**: 3〜11 手詰スイート、下界予算中断テスト、独立オラクル照合。
- **統合順序**: **Step 6**。

#### `P2-2E-NOMATE`: 無制限不詰み戦略証明書統合
- **担当範囲**: GMN-00
- **依存タスク**: `P2-2B-VERIFIER`（`2C`/`2D` と並行開発可、統合は `2D` 後）
- **入出力契約**: `docs/PHASE2_CONTRACTS.md` §3（`extract_no_mate`、位置不変戦略、`BOUND_EXHAUSTED` / `REPETITION` 禁止）
- **所有ファイル**: `src/proof/cert_extractor.cpp`, `src/kagero_tsume.cpp`
- **変更禁止ファイル**: `src/proof/independent_verifier.*`
- **専用ブランチ**: `feat/p2-2e-nomate`
- **受入条件**: `T02`, `T12`, `T13`, `T16` 等の不詰みテストで `NoMateCertificate` が `VALID`；抽出不能（真の経路依存逃れ等）や打ち切り時は `UNKNOWN` 降格。
- **テスト方法**: 不詰みスイート、改ざんテスト、TSan。
- **統合順序**: **Step 7**。

#### `P2-2F-CLI-DAG`: DAG 圧縮・JSON 永続化・CLI 外部検証 API
- **担当範囲**: GMN-00（DAG 圧縮・CLI）、GMN-03（RT 相互変換アダプタ）
- **依存タスク**: `P2-2D-LB`, `P2-2E-NOMATE`, `EXT-GMN03`
- **入出力契約**: `docs/PHASE2_CONTRACTS.md` §5（`--export-cert`, `--verify-cert` 終了コード `0/1/2`）
- **所有ファイル**: `src/proof/dag_compressor.hpp`, `src/proof/dag_compressor.cpp`, `src/kagero_tsume.cpp`, `tools/rt_interop/**`（GMN-03）
- **変更禁止ファイル**: `tests/verifier_adversarial_*`, `tests/independent_oracle_*`
- **専用ブランチ**: `feat/p2-2f-cli-dag`, `feat/gmn03-rt-interop`
- **受入条件**: `--export-cert` 出力を別プロセス `--verify-cert`（TT ゼロ状態）で 100% 再検証 `VALID`；1 バイト改ざんで終了コード 1（`INVALID`）。
- **テスト方法**: CLI ラウンドトリップテスト、RT 相互変換テスト、`formal-52` 証明書出力確認。
- **統合順序**: **Step 8**。

#### `P2-2G-GATE`: 最終差分検証・性能比較・独立レビューゲート
- **担当範囲**: GMN-00（統合・ベンチ・最終ゲート）、GMN-02（全幅オラクル照合）、GMN-04（最終敵対的スイート）
- **依存タスク**: `P2-2F-CLI-DAG`
- **入出力契約**: `docs/PHASE2_TEST_PLAN.md` カテゴリ E および §2 品質ゲート
- **所有ファイル**: `tests/independent_oracle_test.cpp`, `docs/PHASE2_DECISIONS.md`（最終記録）
- **変更禁止ファイル**: ゲート通過後の無承認コード変更
- **専用ブランチ**: `chore/p2-2g-gate`
- **受入条件**: ASan/UBSan/TSan 全 PASS、全幅オラクル＋RT 照合 100% 一致、22+ 敵対的改ざん 100% 拒否、`formal-52`（4T 20M）で `f986517` 比判定退行ゼロ・重大性能退化なし、独立レビュー `APPROVE`。
- **テスト方法**: 全自動スイート＋Sanitizer＋`formal-52` ベンチ＋別コンテキストレビュー。
- **統合順序**: **Step 9（最終）** → 承認後ローカル `main` マージ（`git push` 禁止）。

---

## 2. 依存関係と統合順序サマリ

```text
[仕様候補 fd196e2] ──┬──> EXT-GMN01 (数学監査) ──┐
                     ├──> EXT-GMN02 (独立オラクル) ┼──> [仕様凍結・承認]
                     ├──> EXT-GMN03 (RT 互換調査)  │
                     └──> EXT-GMN04 (敵対的テスト) ┘
                                │
                                v
Step 1: P2-2A-TYPES (GMN-00)
  └──> Step 2: P2-2B-TCB (GMN-00)
         └──> Step 3: P2-2B-VERIFIER (GMN-00)
                ├──> Step 4: P2-2B-TCB-DIFF (GMN-02) & P2-2G-ADV (GMN-04)
                │      └──> Step 5: P2-2C-MATE (GMN-00)
                │             └──> Step 6: P2-2D-LB (GMN-00) ──┐
                └──> Step 7: P2-2E-NOMATE (GMN-00, 並行可) ──────┴──> Step 8: P2-2F-CLI-DAG (GMN-00 + GMN-03)
                                                                            └──> Step 9: P2-2G-GATE (全体検証 & 独立レビュー)
```
