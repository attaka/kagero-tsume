# Kagero-Tsume 改善ロードマップ

作意導出の実施順と評価方法は[作意と PV の一致を目指す開発計画](SAKUI_PV_PLAN.md)にまとめた。

## 1. 開発目的

Kagero-Tsume（陽炎詰）を、探索性能と数学的健全性を兼ね備えた詰将棋解析エンジンへ発展させる。

単なる強制詰みの発見にとどまらず、最短手数の厳密な証明、無駄合の判定、作意手順の導出、余詰・変長・非限定・駒余りの検出、および作品の完全性判定を最終目標とする。

rust-tsume（RT）とは独立した実装を維持し、相互検証によって両エンジンの健全性と探索性能を向上させる。

## 2. 基本方針

- 探索性能よりも判定の健全性を優先する。
- 未証明の結果を証明済みとして扱わない。
- 強制詰み、厳密最短手数、無駄合除外後の手数、作意、完全性をそれぞれ独立した主張として管理する。
- 探索アルゴリズムと証明検証器を分離する。
- 最適化によって数学的意味論を変更しない。
- RTとの共通仕様を整備する一方、探索実装の独立性を維持する。
- 既存機能の退行を防止し、変更ごとに回帰テストと独立レビューを実施する。

## 3. 各フェーズの進め方（必須プロセス）

各 Phase は専用ブランチ上で以下の 9 ステップを順に実施する。重大な健全性上の問題が見つかった場合は先へ進まず原因修正を優先する。

1. 現行仕様・実装・既知不具合の調査
2. 要求仕様と数学的契約の明文化
3. 受入条件とテストケースの策定
4. 実装
5. 単体・統合・回帰テスト
6. 性能比較
7. 独立レビュー
8. 指摘事項の修正および再レビュー
9. `main` への統合

---

## Phase 1：探索健全性の確立

- **優先度**：P1
- **目的**：既存実装の誤判定リスクを解消する。

### 実施項目
1. 探索深度制限への到達と数学的な不詰みを分離する。
2. ノード数・時間・メモリ等の制限に達した場合は、証明済みの結果を除き `UNKNOWN` として扱う。
3. 余詰検査における証明検証失敗を未確定分岐として正しく計上する。
4. 固定長 `MoveList` の容量超過による合法手の欠落を防止する。
5. 証明駒・反証駒・優越判定・TT・千日手処理の健全性を再監査する。
6. 通常探索・有界探索・単一スレッド・並列探索の4系統について、意味論の一致を確認する。
7. SFEN の入力検証および USI の状態管理を修正する。

### 完了条件
- 既知の誤判定および再現可能な健全性違反がすべて解消されていること。
- 探索制限を理由とする誤った `NO_MATE` が発生しないこと。
- 既存の回帰テストが全件成功すること。
- 新規不具合に対応した回帰テストが追加されていること。
- **状態**：完了・ローカル `main` マージ済み（`70e47bd`、Step 0 決定的タイムアウトテスト修正 `f986517`、全 52 件 PASS・ASan/UBSan/TSan PASS・`formal-52` 退行ゼロ・独立レビュー `APPROVE`）。

---

## Phase 2：証明基盤の整備

- **優先度**：P1
- **目的**：探索結果を独立して検証可能な証明へ変換する。
- **詳細仕様書**：
  - 数学的証明モデル：`docs/PROOF_MODEL.md`
  - 証明書型・シリアライズ仕様：`docs/CERTIFICATE_FORMAT.md`
  - 全体仕様・段階的実装計画：`docs/PHASE2_SPEC.md`
  - 検証・テスト計画：`docs/PHASE2_TEST_PLAN.md`

### 段階的実装計画（`2A`〜`2G`）
- **2A**：数学的仕様と型契約（`MateCertificate`, `NoMateCertificate`, `ValueUpperBoundCertificate`, `ValueLowerBoundCertificate`, `ProofDag`, `VerificationResult`）
- **2B**：TT 非依存の独立検証器＋TCB 単体検証（合法手再生成・網羅性・履歴契約・ゼロトラスト DAG 共有検証・リソース中断 `UNKNOWN` 分離）
- **2C**：詰み証明書生成（強制詰み・手数上界証明書の抽出と統合検証）
- **2D**：有界不詰み・手数境界証明（`ValueLowerBoundCertificate` 抽出と上界 $\text{Mate}_{\le n}$＋下界 $\text{NoMate}_{\le n-2}$ による最短確定）
- **2E**：無制限不詰み証明（閉じた位置不変・玉方不変戦略 `NoMateCertificate` の抽出と独立検証）
- **2F**：`ProofDag` 共有・JSON 永続化・外部検証 API（`--export-cert` / `--verify-cert`）
- **2G**：C++ オラクル＋RT 相互照合・22種攻撃的改ざんテスト・Sanitizer・`formal-52` 比較・独立レビュー

### 完了条件
- 詰み証明を外部へ出力できること。
- 最短手数の上界・下界を独立検証できること。
- 改ざんされた証明書を検証器が拒否すること。
- 証明できない結果を `UNKNOWN` として扱うこと。
- 証明書と出力 PV の整合性が保証されること。
- **状態**：ゲート A（Kagero 単独）完了・`main` マージ済み（`edbbf4f`）。仕様凍結 `b4d88dc`（`docs/PHASE2_FREEZE_RECORD.md`）、`2A`〜`2F` 実装、Stage C 独立最終監査承認（`docs/stage_c_remediation/`：75 ケース敵対的データセット、`--export-cert` / `--verify-cert`、35/35 変異 KILLED、Sanitizer・`-DNDEBUG` 全構成通過）。`2G` のうち C++ オラクル照合・改ざんテスト・Sanitizer は Stage C で実施済み。RT 完全相互運用（ゲート B）は Phase 7 で継続する。

### Phase 2 からの持ち越し課題（Stage C 残存証明義務 `PO-01`〜`PO-06`）
`docs/stage_c_remediation/STAGE_C_FINAL_RULINGS.md` の残存義務を以下へ割り当てる。いずれも現行の公開入口では `IndependentVerifier` と fail-closed により誤判定は遮断済み。

| ID | 内容 | 割当先 |
|---|---|---|
| `PO-01` | `ExactBoardKey`・合法手生成の Lean ⇔ C++ refinement 機械証明 | 理論トラック（Phase 8 と並行） |
| `PO-02` | DAG 上 `Dep(v)` 伝播と Lean 木帰納法定理の同値性機械証明 | 理論トラック（Phase 8 と並行） |
| `PO-03` | 探索中 `ST_PROVEN` 再利用の `THM-03(1)` 直接保証、または TT 再設計 | **後続フェーズ**（Phase 6 では現状固定。2026-12-18 裁定、`PHASE6_SPEC.md` 項目 8） |
| `PO-04` | USI 初期履歴の探索引渡しと BTT 再入世代管理 | **後続フェーズ**（Phase 6 では現状固定。2026-12-18 裁定、`PHASE6_SPEC.md` 項目 7） |
| `PO-05` | 移動合の代数的ショートカット許容条件と無駄合認定の一般証明（候補B v1 はショートカット禁止） | **独立研究課題・一般証明未完了**。Phase 3 の実局面評価とは別ゲート |
| `PO-06` | 超長手数・大合駒空間（`D59`）の性能改善。`D35` 最短性 `UNKNOWN`（`R6`）も含む | Phase 6 |

---

## Phase 3：無駄合・作意導出の形式化

- **優先度**：P1
- **目的**：現行の `NominalExclusionSolver` を数学的仕様に基づいて再整理する。
- **状況**：調査完了（`docs/PHASE3_SURVEY.md`）、論点 D1〜D7 裁定済み（2026-12-17、候補B採用）、確定仕様 `docs/PHASE3_SPEC.md`。実装は同 §7 の順に、3-1 辺価格（#10）、3-2 対の分類器・D_nominal 評価器・バンドル `kagero.bundle.v1`（#11）、3-3 CLI 統合（`Nominal :` 行・`--json`・検証済み bundle の保存。#14・#15、KT-INSTANT-007〜012）まで main に統合済み。3-4（旧 `MudaaiCertifier::certify`〔証明書全体を受ける縮約入口〕の削除。呼び出し側は KT-INSTANT-014 で移行済み、残存なし。`certify_graph`・`verify_contraction_chain`・`MudaaiCandidateExtractor` は試験・stage_c ツールが使う値保存チェック／抽出として残す）まで完了。外部 oracle・RT 照合・stage_c 全体の検証は未実施。KT-INSTANT と Phase の対応は `docs/GPT_INSTANT_IMPLEMENTATION_PLAN.md`。
- **CLI 統合（KT-INSTANT-007）**：`docs/PHASE3_SPEC.md` §4.5 に候補Bの起動案、4フィールドの表示と JSON、検証失敗・探索中断・保存失敗の扱いを記載。CLI は 008〜012 で実装済み。暫定 3000 ms、併用禁止フラグ、保存エラーの終了コードの所有者承認は未確認。
- **作意の境界**：候補B v1 は合駒対の認証と D_nominal の上下界まで。`SakuiEst` 等の作意候補・慣習判定は運用値（`OPERATIONAL` / `UNKNOWN`）に限定し、網羅性・一意性・作品完全性の証明は Phase 4 の別課題。移動合は実局面で候補Bにより評価し、PO-05 の一般証明／代数的短縮を適用しない。

### 実施項目
- 無駄合の判定については、単なる手順短縮や探索上のヒューリスティックと、証明済みの無駄合除外を明確に区別する。
- RT で整備している無駄合の形式的契約および R0 同値関係との対応を明文化し、採用する規則を確定する。
- 以下の結果を独立して管理する：
  - 厳密な強制詰み手数
  - 無駄合除外後の手数
  - 無駄合除外の根拠
  - 作意候補手順
  - 作意候補の網羅性
  - 数学的に確定した作意手順
- 特に、移動合、連続合、中合、取得した合駒を後続手順で使用する局面について重点的に検証する。

### 完了条件
- 無駄合除外の根拠を局面・着手単位で提示できること。
- 有効な合駒を誤って除外しないこと。
- 作意候補と確定済み作意が区別されていること。
- 予算切れや証明不足を明示できること。

### Phase 3 受入条件と試験

仕様は [PHASE3_SPEC.md §6](PHASE3_SPEC.md#6-受入条件)。以下は試験の対応であり、受入結果ではない。3-2（分類器・評価器・検証器）と 3-3（CLI 統合）の受入は対象コミットと実行結果をそれぞれ記録する。

| 条件 | 対応試験 |
|---|---|
| 6.1 simGame | `tests/test_phase3b.cpp`: `Abstract_simGame_both_yes_nominal_1_certified` |
| 6.1 複数捕獲・未知・無限・区間 | 同 `Abstract_one_capture_yes_makes_mudaai`, `Abstract_all_captures_no_valid_interposition`, `Abstract_unknown_and_no_gives_unknown`, `Abstract_infinite_value_is_no`, `Abstract_unknown_pair_certified_when_bounds_meet`, `Abstract_unknown_pair_gap` |
| 6.2 打合・有効合・移動合・駒再利用 | 同 `Pos_drop_mudaai_nominal_2_certified`, `Pos_valid_interposition_nominal_equals_strict`, `Pos_moving_interposition_mudaai`, `Pos_captured_piece_reused_actual_position` |
| 6.2 予算不足 | 同 `Acceptance_budget_nominal_gap_or_unknown`, `Budget_extractions_degrade_soundly`, `Budget_external_stop_unknown`, `Budget_unclassified_pairs_keep_strict_ub`。慣習判定の予算不足は `tests/test_cli_args.py` の `nm_budget`（`nominal_budget_exhausted`） |
| 6.3 変異 | `tests/test_phase3b.cpp`: `Mutant_ub_zero_edge_not_yes`, `Mutant_forged_no_record`, `Mutant_proof_hash_mismatch`, `Mutant_yes_lower_bound_of_other_pair`, `Mutant_yes_lower_bound_unpriced`, `Mutant_v2_relabeled_v1` |
| 6.4 並列・回帰 | `tests/test_cli_args.py` の `synthetic_matrix_shortest_{shortest}_threads_{threads}`（打合 1 局面の通常／最短 × 1T／4T）、`make test`（self-test、phase2a〜f、phase3a〜b、CLI） |
| 6.5 RT 照合 | 任意。`priced_graph` との照合結果がなければ未実施と記録する |

受入では `make test` と Phase 3 の試験結果に加え、完了例の分類・区間・状態の比較、`verified=NO` 件数、時間切れ件数を記録する。CLI の 4 条件試験では strict status は通常 `UB_ONLY`、最短 `CERTIFIED` を期待する。現行試験の打合 1 局面以外の比較や `verified=NO` の集計は、この表だけでは保証しない。`make test` は外部 oracle 比較をスキップする。外部 oracle と RT 照合を実行しなければ未実施と記録する。

- **3-2 受入**：対象 `1b17bc5508ddc9f64decda834a05e9263507c11f`。Phase 3A 18/18、3B 66/66、抽象・合成・変異を確認。追加の `Acceptance_budget_nominal_gap_or_unknown` を含む `05c061d` の試験は 3B 67/67。MCP の `make_test` と `diff_check` は対象 `1b17bc5` で成功。
- **3-3 受入**：同対象で `make test` 成功、CLI 119/119。打合・移動合・取得駒再利用・有効合の各局面について通常／最短 × 1T／4T の分類・区間・状態と根拠が一致し、28 条件の出力に `verified=NO` は 0 件。nominal の理由は none 18 件、time_limit 8 件、node_limit 2 件。低予算時の convention UNKNOWN と nominal UNKNOWN も確認。外部 oracle と RT 照合は未実施。制限予算下の strict 状態はスレッド数によって変わり得る。

---

## Phase 4：作品の完全性判定

- **優先度**：P1
- **目的**：現行の Composition Evaluation を拡張し、代表手順上の候補評価から、作品全体の完全性を検証する仕組みへ発展させる。

### 検査対象
- 余詰
- 変長
- 変化同手数
- 最終手非限定
- 途中手非限定
- 駒余り
- 成・不成の同値性
- 無駄合
- 千日手
- 単玉・双玉における規則差異

各判定について、根拠となる局面、着手、変化手順、適用規則および証明書を出力する。

### 完全性判定の分類
- `Complete`：完全性が証明された
- `CompleteWithNotes`：採用規則上許容される注記付きで完全
- `Incomplete`：不完全性が証明された
- `Unknown`：判定に必要な証明が不足している

確認できた不完全性がある場合は `Incomplete` を優先し、不完全性が未確認でも必要な証明が不足している場合は `Unknown` とする。

### 完了条件
- 完全性判定の根拠を第三者が再検証できること。
- 代表 PV の検査だけで完全性を確定しないこと。
- 既知の不完全作品を正しく分類できること。
- 未検証分岐が残る作品を完全と判定しないこと。

---

## Phase 5：探索予算・性能計測の標準化

- **優先度**：P2
- **目的**：探索、証明検証、最短化、無駄合判定、作意候補列挙、完全性判定を含めた予算管理を一元化する。

### 実施項目
- ノード数、実行時間、メモリ使用量、スレッド数、TT 容量について明確な契約を定義し、各処理の消費量を計測する。
- ベンチマークについては、標準出力の正規表現解析に依存する方式を廃止し、構造化された JSON 出力へ移行する。
- RT と同一の作品集合・ハードウェア・探索条件を使用し、以下を比較する：
  - 解題率、強制詰み証明率、最短手数認証率、作意一致率、完全性判定一致率
  - 探索ノード数、探索時間、証明検証時間、ピークメモリ使用量、NPS
- 評価対象には formal-50、長編詰将棋、既知の難問、合成回帰局面を含める。

- **状況**：5-1（`kagero.result.v1` に `stats` を追加、`bench/run_kagero_bench.py` を JSON 読みへ移行）まで。仕様と未実施項目は `docs/PHASE5_SPEC.md`。

---

## Phase 6：探索性能の向上

- **優先度**：P2
- **目的**：健全性を維持したうえで、Kagero-Tsume の独自性である高速探索を強化する。

### 重点研究対象
- ARM NEON による合法手生成の高速化
- 証明駒・反証駒の最適化
- TT のメモリ効率およびキャッシュ効率
- df-pn+ の閾値制御
- 合駒の段階的展開
- 並列探索効率
- 有界探索間の証明再利用
- GHI 対策
- 長編詰将棋における探索空間削減
- PGO・LTO による実行性能の改善

各最適化について有効・無効を切り替えられる構成とし、アブレーションテストによって寄与を定量化する。最適化前後で判定および証明の意味論が変化しないことを確認する。

- **状況**：**閉じた（未測定・未実施の項目あり）**。完了条件と項目別の状態は `docs/PHASE6_SPEC.md`（§9 に閉じ方）。未測定は ARM NEON、clang PGO・LTO、8 スレッド以上、長編局面集合（`PO-06`）。`PO-03`・`PO-04` は後続フェーズ。6-1（切り替え `--opt-off`、アブレーション試験とハーネス `bench/run_ablation.py`）と 6-2（並列・TT 容量・PGO の測定、`bench/run_sweep.py`）、6-3・6-4（主 TT・有界 TT の優越判定の切り替え）まで。

---

## Phase 7：RTとの相互検証およびTsumeLab連携

- **優先度**：P2
- **目的**：Kagero-Tsume と RT を独立した探索エンジンとして維持し、共通の検証基盤を構築する。

### 実施項目
- 両エンジン間で以下を比較可能とする：合法手集合、強制詰み判定、最短手数、証明書、無駄合判定、作意候補、完全性判定。
- 不一致が発生した場合は、自動的に対象局面・着手・探索設定・証明書を保存し、最小再現局面の抽出および回帰テスト化を行う。
- TsumeLab については、共通 JSON API を介して両エンジンと連携させ、盤面、PV、変化手順、探索結果、無駄合除外の根拠、完全性判定およびエンジン間の不一致を可視化する。
- なお、両エンジンの結果が一致したことのみをもって、数学的な正しさが証明されたとはみなさない。

---

## Phase 8：保守性・開発基盤の改善

- **優先度**：P2〜P3
- **目的**：現在の単一ファイル構成について、既存機能と性能を維持しながら段階的に責務を分離する。

### 推奨モジュール構成
- `core`：基本型・盤面・持駒
- `movegen`：合法手生成
- `search`：通常探索・有界探索・並列探索
- `tt`：置換表・優越判定
- `certificate`：証明書
- `verifier`：独立検証器
- `rules`：詰将棋規則・形式的契約
- `nominal`：無駄合除外・作意導出
- `composition`：完全性判定
- `protocol`：CLI・USI・JSON API
- `tests`：単体・統合・回帰テスト
- `bench`：性能評価

あわせて、CI、Sanitizer、静的解析、設計ドキュメント・API 仕様を整備する。

### 先行実施済み
- Linux（gcc / clang + libstdc++）ビルド対応、`make test`（self-test + `tests/test_phase2{a..f}` + CLI）。
- GitHub Actions CI（`.github/workflows/ci.yml`）：PR ごとに gcc / clang の `make test`（ccache 使用）。ASan+UBSan の `make test` と TSan の self-test は nightly・手動実行・PR ラベル `full-ci` で実行。
- 1T / 並列探索本体の統合（`mid_impl<PAR>` / `mid_bounded_impl<PAR>`）。通常探索と有界探索の 2 本体は残る。
