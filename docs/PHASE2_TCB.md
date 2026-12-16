# Kagero-Tsume Phase 2 信頼計算基盤（TCB）境界定義書（PHASE2_TCB）

本書は、Kagero-Tsume Phase 2 における **エンドツーエンドの信頼計算基盤（Trusted Computing Base: TCB）** の範囲、TCB 外コンポーネントとの厳格分離、および共倒れ防止策を定義する。

---

## 1. エンドツーエンド TCB の定義

証明書の健全性（偽陽性 `MATE` / `NO_MATE` / 最短性・不正証明書の誤受理をゼロにすること）は、`Position` 単体ではなく以下の **3 層エンドツーエンド境界** に依存する。

| TCB 層 | 対象コンポーネント | 責務と信頼根拠 |
| --- | --- | --- |
| **第 1 層：将棋ルール・局面基盤** | `Position`（盤面・持駒表現、`ExactBoardKey` 生成、`parse_sfen`、`do_move` / `undo_move`、`in_check`、`generate_checks`、`generate_evasions`、打ち歩詰め・二歩・行き所のない駒・自玉王手放置判定、`remaining` 持駒補完・総枚数超過検証） | 素朴全疑似合法手フィルタとの単体差分テスト（2B）、独立参照オラクル（`225e241`）および RT（`c3ead9d`）との三者比較により検証。 |
| **第 2 層：独立検証器コア** | `IndependentVerifier`（`Mate` / `ValueUpperBound` / `ValueLowerBound` / `NoMate` の全ノード種別・辺網羅性検証、トポロジカル順 `AncUnion`/`Reach` 伝播、単一局面正規化判定、`Dep(v)` 計算および共有禁止判定、`SatBound` 飽和算術、`initial_history_moves` 5 条件検証） | 探索器・TT を一切参照しない純粋関数として実装（2B）。敵対データセット 47 件（`BASE-01`〜`04`, `ADV-01A`〜`11F`）で全件検証。 |
| **第 3 層：境界・構文解析・予算・相互運用ゲート** | 厳格 JSON パーサ（未知フィールド拒否）、4 段階評価順（`format_version` $\to$ `ruleset`/プロファイル $\to$ ヘッダ/`claim_scope`/SFEN 整合 $\to$ DAG 構造）、`VerifyBudget` 強制（ノード・メモリ・時間・外部停止・`SatBound` 飽和上限で確実に `UNKNOWN` を返却）、`core.v1` / `tsume.cert.v1` 変換時の命題同値性ゲート | `CERTIFICATE_FORMAT.md` §2, §4, §5 に基づく決定論的テスト（`ADV-10A`〜`10D`, `ADV-11A`〜`11F`, `TV-01`〜`TV-14`）。 |

---

## 2. TCB 外（Untrusted Components）の厳格分離

以下の探索・抽出コンポーネントは **すべて TCB 外** であり、いかなるバグ・最適化・ヒューリスティック・競合状態を含んでいても、TCB（`IndependentVerifier`）が健全性の防波堤となる：

- `DfPnSolver`（`mid()` / `mid_worker()`、並列探索ワーカー）
- 探索置換表（`TranspositionTable`, `BoundedTT`, `ProofStore`, `BoundedProofStore`）
- `pn` / `dn` ポテンシャル計算・合流・反証駒・証明駒計算
- **`hand_ge` 劣勢持駒ループカットおよび優越判定**
- 段階的合駒展開（`m2_d8` 等）・指し手オーダリング・ヒューリスティック
- `CertificateExtractor`（探索結果や `ProofStore` から証明書 DAG を構築する生成器）

> **原則**: `DfPnSolver` や `CertificateExtractor` が出力した結論は、TCB 内の `IndependentVerifier` が `VerificationStatus::VALID` を返すまで**確定結果（`MATE` / `NO_MATE` / `strict_mate_exact`）として公開してはならない**。検証に失敗または予算超過した場合は必ず `UNKNOWN` へ降格する。

---

## 3. 共倒れ防止策（`Position` 共有リスクの低減）

`Position` 実装は探索器と独立検証器で共有されるため、共通バグ（共倒れ）を防ぐために以下を必須化する：

1. **探索器・TT 非依存設計**: `IndependentVerifier` のヘッダおよび実装ファイルから `DfPnSolver` / `TT` / `BoundedTT` を `#include` しない（ビルド依存分離）。
2. **素朴全疑似合法手フィルタとの単体差分検証（2B 必須）**: 独立検証器またはテストコード内に、高速ビットボード最適化に依存しない素朴な全疑似合法手生成＋王手・打ち歩詰め・二歩・ピン判定を実装し、ランダム局面および境界局面（打歩詰・二歩・行所無・両王手・遠隔合駒・単玉/双玉）で `Position` の `generate_checks` / `generate_evasions` と全件一致検証を行う。
3. **三者差分継続検証（2G 必須）**: 独立参照オラクル（`225e241`）および RT（`c3ead9d`）との合法手・ルール突合を継続する（ただし三者一致は一般的数学的健全性の証明ではないため、検証器の単体テストと併用する）。
4. **コンパイル時・実行時サニタイザ**: `-Wall -Wextra -Werror` 警告 0 および ASan + UBSan + TSan エラー 0 を必須ゲートとする。
