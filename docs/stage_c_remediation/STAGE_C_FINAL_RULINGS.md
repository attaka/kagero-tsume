# GMN-00 Stage C 残存論点 正式裁定書（`STAGE_C_FINAL_RULINGS`）

- **裁定日**: 2026-12-16
- **裁定者**: GMN-00（主任）
- **基準 RC**: `9c5b6bf6d669b761684af6de2a9eb8b6aee5f8b1`
- **修正候補**: `85f158c0a1f5d593ca344a463c9c4ed47a330366`（`fix/stage-c-audit-remediation`）
- **拘束条件**: 本裁定に基づく AGY 実装および Codex（CDX）による独立再監査の完了前に、Stage C 正式承認・`main` マージ・Stage D 移行を行うことを禁止する。

---

## R1：C-01 敵対的データセット（47件版 / 61件版 / 和集合63ケース / `ADV-08D` / `native_direct`）

### 裁定
1. **47件版・61件版の仕様上の位置付け**:
   - **47件版**（`9c5b6bf` 同梱）は Stage 2B 初期回帰ベースライン、**61件版**（`409d58ef` 外部固定）は 35 変異テストおよび追加境界キラー（`ADV-01E`, `ADV-02F`, `ADV-07D`, `ADV-11G..J` 等）を含む拡張回帰セットと位置付ける。
2. **和集合 63 ケースの受入対象化**:
   - Stage C/D の必須受入対象は、47件版と61件版の**和集合 63 ケース**（共通 45 + 47件版固有 2 [`ADV-03D`, `ADV-08E`] + 61件版固有 16）に **`native_direct` 10 ケース**を加えた計 **73（`ADV-08D` 分離時は 74）ケース**とする。
   - `ADV-11F` については、両版の試験内容が異なるため（47件版: `nonempty_history_with_positional_scope`、61件版: `truncated_json_input`）、61件版を `ADV-11F` とし、47件版のケースを別 ID（`ADV-11F_POS_HIST`）として保全するか、両方を和集合に含めてどちらも `INVALID/MALFORMED_HEADER_OR_SFEN` で検証する（欠落禁止）。
3. **`ADV-08D` の期待値差異に関する正式裁定（正本仕様・数学的根拠・実行時意味論）**:
   - 現行実装に合わせるための期待値変更は禁止し、**正本仕様（`AD-08` / `RULING-01`: `SatBound = Infinite | Finite(0..UINT32_MAX-1)`）** に基づき以下のとおり裁定する。
   - **数学的根拠・実行時意味論**:
     - 47件版 `ADV-08D` は `bound_plies = 4294967294`（`SatBound::MAX_FINITE`、合法値）に対して `simulate_sat_bound_overflow: true` を与え、DAG 評価中の飽和加算オーバーフロー（`VERIFY_BOUND_OVERFLOW`）を検証する**実行時資源／算術上限テスト**である。よって期待値は **`UNKNOWN / VERIFY_BOUND_OVERFLOW`**（CLI exit `2`）が正当。
     - 61件版 `ADV-08D` は `bound_plies = 4294967295`（`UINT32_MAX > SatBound::MAX_FINITE`）かつ `budget_override: null` である。`AD-08` により有限 `bound_plies` の定義域は `[0, UINT32_MAX - 1]` に限定されているため、`4294967295` は DAG 評価（`BOUND_VIOLATION`）に到達する前段のヘッダ／構文検証で定義域外として拒否されるべき不正入力である。したがって 61件版の旧期待値 `INVALID/BOUND_VIOLATION` は `AD-08` 確定前の過渡的期待値であり、正本仕様上の正当な期待値は **`INVALID / MALFORMED_HEADER_OR_SFEN`**（CLI exit `1`、同一内容の `ADV-11H` と整合）である。
   - **裁定結論**: 両試験は異なる故障モードを検証するため上書き統合せず、**`ADV-08D`（`4294967294` + `simulate_sat_bound_overflow: true` → `UNKNOWN / VERIFY_BOUND_OVERFLOW`）** と **`ADV-08D_UINT32_MAX`（`4294967295`, `budget_override: null` → `INVALID / MALFORMED_HEADER_OR_SFEN`）** の 2 ケースに分離して両方必須化する。

### 最終受入マトリクス（C-01）

| 区分 | 件数 | ソース | 必須期待結果 |
|---|---:|---|---|
| 共通ケース（`ADV-08D`, `ADV-11F` 除く） | 43 | `9c5b6bf` / `409d58ef` | 各 `manifest.json` 期待値と 100% 一致 |
| 47件版固有 | 2 | `ADV-03D`, `ADV-08E` | `INVALID/MISSING_BRANCH`, `INVALID/MALFORMED_HEADER_OR_SFEN` |
| 61件版固有 | 16 | `ADV-01E`, `02F`, `04D`, `05E..G`, `06D..F`, `07C..D`, `10E`, `11G..J` | `409d58ef` 期待値と 100% 一致 |
| `ADV-08D`（分離2件） | 2 | `ADV-08D` (`4294967294`+sim) / `ADV-08D_UINT32_MAX` (`4294967295`) | `UNKNOWN/VERIFY_BOUND_OVERFLOW` / `INVALID/MALFORMED_HEADER_OR_SFEN` |
| `ADV-11F`（両方保全） | 2 | `ADV-11F` (truncated) / `ADV-11F_POS_HIST` (nonempty hist) | 両方 `INVALID/MALFORMED_HEADER_OR_SFEN` |
| `native_direct` | 10 | `NAT-01..08`, `NAT-BE-01..02` | 10/10 一致 |
| **合計** | **75** | （和集合63 + `ADV-08D`/`11F` 非破壊分離2 + `native_direct` 10） | **全件一致・`FAIL=0`** |

- **反例（現行放置時）**: 47件版のみでゲートを閉じると `ADV-01E`（空 `ATTACK_ALL`）・`ADV-02F`（非王手 `ATTACK_OR`）・`ADV-07D`（双玉逆王手合駒）が `test_phase2b` の回帰から漏れる。逆に 61件版の `ADV-08D` をそのまま採用すると `VERIFY_BOUND_OVERFLOW` 経路の回帰が消滅する。
- **影響範囲**: `docs/phase2_adversarial_dataset/`、`tests/test_phase2b.cpp`、`docs/PHASE2_TEST_PLAN.md`、`docs/PHASE2_RC_FINAL_RECONCILIATION.md`。

---

## R2：C-02 証明書 CLI（`--verify-cert` / `--export-cert`）

### 裁定
1. **実装時期**: **Stage D（`main` 統合）前に正式実装する**（`PHASE2_CONTRACTS.md` §5 および `PHASE2_SPEC.md` Stage 2F との契約整合を完了してから統合する）。
2. **`--verify-cert <path>` 契約**:
   - **TT 非初期化**: `DfPnSolver`・`TT` を一切確保・初期化せず、`IndependentVerifier` / `verify_certificate_json` のみを呼び出す（Zero-Trust 独立検証）。
   - **入力形式**: UTF-8 JSON ファイル（`kagero.cert.v1`）。`<path>` 欠落・空文字・読込不能・非存在ファイル・JSON 構文破損・必須フィールド欠損時は `VALID` 扱いせず異常終了する。
   - **出力形式（STDOUT）**: 構造化 JSON 1 オブジェクト（`status`, `failure_kind`, `certificate_kind`, `proven_lower_bound`, `proven_upper_bound`, `message` 等）を出力し、エラー詳細は `stderr` へ出す。
   - **終了コード**:
     - `0`: `VerificationStatus::VALID`
     - `1`: `VerificationStatus::INVALID`、または入力 JSON 構文破損・ファイル欠落／読込失敗
     - `2`: `VerificationStatus::UNKNOWN`（予算枯渇・`VERIFY_NODE_LIMIT`・`UNSUPPORTED_PROFILE`・`UNSUPPORTED_FORMAT_VERSION`・`VERIFY_EXTERNAL_STOP` 等）および CLI 引数不正
3. **`--export-cert <path>` 契約**:
   - **入力・証明書形式**: `--sfen <sfen>`（必須）および証明書種別指定（`--cert-kind mate|ub|lb|nomate`、省略時は探索結果に応じた既定種別または `--shortest` 統合モード時は UB/LB 出力規約に従う）。出力は `ProofStore::certificate_to_json` による `kagero.cert.v1` JSON 形式（`std::nullopt` 時は保存せず異常終了）。
   - **検証結果連携**: エクスポート前（または保存と不可分）に必ず `IndependentVerifier::verify` を実行し、`VerificationStatus::VALID` の場合のみ出力ファイルを確定する。`INVALID` / `UNKNOWN` / `ExtractionStatus != EXTRACTED` 時はファイルを生成・上書きせず非 0 終了（`INVALID` は `1`、`UNKNOWN`/引数不正/保存失敗は `2`）。
   - **上書き可否**: **既定では既存ファイルへの上書きを禁止（`O_EXCL` 相当の事前存在検査で `exit=2` 拒否）** とし、**`--force`（または `--overwrite`）明示指定時のみ `ProofStore::save_json_atomic` による一時ファイル＋原子置換を許可**する。
- **反例（未実装のまま統合時）**: `PHASE2_CONTRACTS.md` で公開契約されている `--verify-cert` が常に `exit=2` で失敗し、外部ツール・CDX 独立検証スクリプトから証明書単体検証ができない。
- **影響範囲**: `src/kagero_tsume.cpp` (`main`)、`tests/test_cli_args.py`、`docs/PHASE2_CONTRACTS.md`。

---

## R3：C-03 アルゴリズム健全性（TT `MATE` 再利用・`verify_proof=false`・TCB 境界・Lean 対応）

### 裁定
1. **C-03 の重大度再分類**: **P1（条件付き統合可・Stage D 前必須ガード適用対象）** とする。
   - *根拠*: 公開入口（CLI `--sfen` / `--self-test` / `--bench` / USI `go`）はすべて `cfg.verify_proof = true` を固定しており、後段の `verify_from_tt` + `IndependentVerifier` TCB により未検証または TT 汚染された `MATE` の外部返却は遮断されているため P0 ではない。ただし C++ API 境界に `verify_proof=false` の不整合と TT 到達集合非交差未検査の理論ギャップが残るため P1 として明示的に封じ込める。
2. **TT `MATE` 再利用の GHI・履歴依存性と到達集合非交差条件**:
   - `DfPnSolver` の探索 `TT` (`ST_PROVEN`) は固定長エントリであり $\mathrm{Rec}(\rho') \cap \mathrm{Reach}(\Pi_p) = \emptyset$（`THM-03(1)` / `M6`）を探索中に検査しない。
   - **裁定**: 空初期履歴（`path_.clear()`）の標準詰将棋入口に限定し、`DfPnSolver` は **非 TCB 候補探索器（`AD-01`）** として扱う。探索上の暫定結果（`TT` ヒット・`pn/dn`）と数学的に認証された結果（`IndependentVerifier == VALID`）を厳格に区別し、探索 TT への到達集合完全保持は後続フェーズの課題として分離する。
3. **`verify_proof=false` の許容範囲と禁止事項**:
   - CLI / USI / `--self-test` では **`verify_proof = true` を不変強制**（変更不可）。
   - C++ ライブラリ API において `cfg.verify_proof = false` が指定された場合：
     - **`cfg.generate_proof_cert = true` または `cfg.generate_shortest_proof = true` との併用を全面禁止**する（設定時は即座に `Verdict::UNKNOWN`, `strict_claim = "unknown"`, `proof_status = VerificationStatus::UNKNOWN` へ fail-closed）。
     - 証明書非生成かつ `verify_proof = false` の純粋探索呼び出し時のみ、返却値の `res.verified = false` および `res.strict_claim = "unverified_search_only"` を明示設定し、数学的保証なし（探索上の暫定結果）であることを呼び出し側へ明確化する。
4. **証明生成・検証失敗時の成功判定禁止**:
   - `extract_and_verify_proof_cert` において、抽出非成功（`ExtractionStatus != EXTRACTED`）、独立検証失敗（`VerificationStatus != VALID`）、`certificate_to_json == std::nullopt`、または `save_json_atomic` 失敗時は、**いかなる場合も `VALID`・`SHORTEST_CERTIFIED`・`proof_saved=true` を返してはならない**。
5. **独立検証器による健全性保証の成立条件**:
   - (a) 入力履歴が空（`CORE_V1`）または明示的履歴条件付き（`KAGERO_INTERNAL`）で `ExactBoardKey`（98B パディングゼロ）が厳密一致すること、(b) `DfPnSolver`/`TT` を一切参照せず `IndependentVerifier` が全合法手・`AncUnion ∩ Reach = ∅`・`Dep(v)`・`SatBound` を独立検証し `VerificationStatus::VALID` を返すこと、(c) 規則表現（`verifier.cpp`）と独立オラクル・35 変異が一致していること。
6. **未適用安全ガードパッチの採否**:
   - **`c03_minimal_safe_guard.patch` を採用し、さらに拡張適用する**。具体的には (1) `verify_proof=false` 時の `res.strict_claim = "unverified_search_only"` 明示、(2) `VALUE_UPPER_BOUND` 無界値遮断に加え、(3) **`verify_proof=false` と `generate_proof_cert` / `generate_shortest_proof` 併用時の入口 fail-closed 遮断** を `src/kagero_tsume.cpp` に実装する。
7. **Lean と C++ の対応証明の残存義務**:
   - `formal/KageroPhase2.lean` 内の定理検証（85 定理・`sorry` 0 件）は完了済みだが、C++ 実装（`ExactBoardKey`、盤面配列、合法手生成、DAG `Dep(v)`）が Lean の `ShogiRulesetBridge` / `ShogiHandDominates` の仮定を満たす**機械検証済み refinement 証明は未完了**であり、残存証明義務台帳に登録して後続の形式検証フェーズへ分離する（Stage D ブロッカーとはしない）。
- **反例（パッチ未適用時）**: `verify_proof = false` かつ `generate_shortest_proof = true` で 3手詰局面を解くと、`Verdict::MATE` でありながら `verified_max_plies == 0` のため UB 抽出が `MALFORMED_HEADER_OR_SFEN` で失敗し `LB_ONLY` を返す（`probe_c03_ghi_and_verify` で実測確認済み）。

---

## R4：D59 の受入基準

### 裁定
1. **原因の切り分け**:
   - `D59`（3,000,000 ノード・8 秒上限で `Verdict::UNKNOWN (reason=node_limit)`, 約 2.67 秒）は **探索性能上の未達（ノード予算到達による正常な fail-closed）** であり、証明健全性上の欠陥ではない。
2. **Stage C 受入基準での扱い**:
   - **Stage C の「完詰（`MATE`）必須受入条件」からは分離し、後続の探索性能改善フェーズ（Phase 3 以降）へ送る**。
   - ただし、Stage C においては「`D59` が 300 万ノード上限到達時に誤って `MATE` / `NO_MATE` / `VALID` へ昇格せず、**`Verdict::UNKNOWN (reason=node_limit)` かつ終了コード `0` で正常に fail-closed すること**」を健全性確認項目として記録する。
- **反例（混同時）**: 探索未達である `D59` を健全性ブロッカーに含めると、`AD-01`（資源枯渇時は必ず `UNKNOWN` に倒す）に反する探索器側の無制限探索や打切り緩和を誘発する。

---

## R5：CDX 独立監査指摘（`CDX-01`〜`CDX-05`・`C-03` 補足）

Codex 独立監査（対象 SHA `85f158c0a1f5d593ca344a463c9c4ed47a330366`、`REJECT` / `HOLD`）で検出された検証基盤欠陥および健全性確認事項を、以下のとおり Stage C 必須修正として取り込む。

1. **`CDX-01`（P2・必須修正）— ロック完全性検証の欠落**:
   - `verify_repro_lock.py` は構成一覧マニフェストをロック外（独立固定ハッシュ等、参考: `lock_completeness_candidate.patch`）で拘束し、必須ファイルの欠落・余剰がある場合は必ず非 0 終了すること。
2. **`CDX-02`（P2・必須修正）— 0件実行の成功扱い**:
   - `run_stage_c_suite.py` は実行件数 0 件・空 `--items`・未知項目・早期終了を PASS 扱いせず、即座に非 0 失敗とすること。
3. **`CDX-03`（P2・必須修正）— assertion マーカー欠落時の偽 PASS**:
   - ランナーは期待 assertion マーカーの存在・件数・処理完了を厳格検証し、欠落や異常出力時は必ず失敗に倒すこと。
4. **`CDX-04`（P2・必須修正）— 変異試験の異常終了混同**:
   - 変異実行プロセスが異常終了（例: exit `42`）・コンパイル不能・タイムアウト・`SKIP`/`UNKNOWN` となった場合、JSON 出力のみで `KILLED`/PASS 扱いすることを禁止し、真のテスト失敗（`KILLED`）と厳密分離すること。
5. **`CDX-05`（P3・必須明示）— `D27` 手数・証明確認**:
   - `D27` の追試では `MATE` 判定だけでなく、規範上の期待手数・検証範囲を明示し、独立証明検証（`VALID`）と手数を検査すること。
6. **`C-03` 補足（証明期限超過・`NO_MATE`・履歴対プローブ）**:
   - 証明期限超過時に内部 `MATE`（`verified=true`）と外部証明 `UNKNOWN` が併存する経路、および `NO_MATE` 経路を含め、全公開 API・CLI・USI 出力で「独立証明が `VALID` でない限り認証済み（`VALID` / `SHORTEST_CERTIFIED`）として外部公開されないこと」を保証すること。
   - 異なる到達履歴で同一局面に至る合法対に対する独立探索・証明書比較プローブを `probe_c03_ghi_and_verify` へ追加すること。

---

## R6：`D35` 最短性未証明（`shortest_status=UNKNOWN`）の受入基準

### 裁定
1. **原因の切り分け**:
   - `D35`（`4e2c90d` 自己検証）は 3,000,000 ノード・8 秒上限下で、`solve` 側が `MATE (verified=YES, plies=33, claim=strict_mate_upper_bound)`・`mate` 証明書 `VALID`、`shortest` 側が `MATE (verified=YES, plies=31, shortest=NO, claim=strict_mate_upper_bound)`・`value_upper_bound` 証明書 `VALID (proven_upper_bound=31)` を返しており、31 手未満を否定する下界のみが 300 万ノード上限で未証明となった。
   - したがって `D35` の `shortest_status=UNKNOWN` は **探索性能上の未達（ノード上限による誠実な fail-closed）** であり、証明健全性上の欠陥ではない。
2. **Stage C 受入基準での扱い**:
   - `D59`（`R4`）と同様に、**最短性下界の完全証明は Stage C 必須条件から分離して後続性能改善フェーズ（`PO-06`）へ送る**（予算拡大等による強制完証は行わない）。
   - Stage C における `D35` の受入条件は、(a) `solve` / `shortest` 双方の `MATE` および独立検証済み証明書（`mate` / `value_upper_bound`）が `IndependentVerifier == VALID` かつ正規局面結合（`cert_binding=OK`）を満たすこと（`mate_status=PASS`）、(b) 下界未証明のまま誤って `shortest=YES` / `strict_mate_exact` へ昇格せず `shortest=NO`・`claim=strict_mate_upper_bound`（`shortest_status=UNKNOWN`）で fail-closed すること、および (c) `summary.json` 上で `UNKNOWN` のまま明示記録し `PASS` へ偽装しないこととする。
- **反例（混同時）**: `D35` の未証明下界を健全性欠陥と混同すると、`D27` のような完全最短証明が成立する局面と、`AD-01` に従い誠実に `strict_mate_upper_bound` へ倒れる探索上限局面との区別が失われる。

---

## 最終受入条件一覧（Stage C ゲート閉鎖・Stage D 移行条件）

1. **C-01**: 和集合 75 ケース（63 ケース + `ADV-08D`/`11F` 非破壊分離 2 + `native_direct` 10）が Plain / ASan+UBSan / TSan / `-DNDEBUG` 全構成で `FAIL=0` であること。
2. **C-02**: `--verify-cert`（`0/1/2`・STDOUT JSON・TT 非初期化）および `--export-cert`（`--force` なし時上書き拒否、`VALID` のみ原子保存）が本実装され、`test_cli_args.py` 全件通過すること。
3. **C-03**: 拡張 `c03_minimal_safe_guard` 適用後、`probe_c03_ghi_and_verify` が通過し、`verify_proof=false` + 証明書生成併用が `UNKNOWN` へ fail-closed すること。
4. **C-04 / C-05 / C-06**: `-DNDEBUG` 全スイートが Plain と同一検査件数で通過、35/35 変異 KILLED、1T/4T/8T 並列ストレス（ASan+UBSan / TSan 含む）全通過、`REPRO_LOCK` 171 ファイル一致。
5. **D27 / D35 / D43 / D59**: `D27`（手数・証明検証含む）, `D35`, `D43` が `MATE` + 検証通過、`D59` が `UNKNOWN (reason=node_limit)` で誤判定なく fail-closed すること。
6. **CDX-01〜04 検証基盤修正**: `CDX-01`（ロック完全性）・`CDX-02`（0件/未知項目拒否）・`CDX-03`（assertion マーカー厳格検査）・`CDX-04`（変異異常終了分離）が修正され、対応する負試験がすべて確実に失敗すること。
7. **独立再監査**: 上記をすべて満たす確定 SHA に対し、**CDX（Codex）が `git archive` 隔離環境で全 30 項目・CLI 55 件の一括完走を含め独立再実行し、`APPROVE` を発行すること**。

---

## AGY 向け確定実装指示

ブランチ `fix/stage-c-audit-remediation` 上に、以下をすべて実装して新コミットを作成せよ（`main` マージ・`git push`・TCB 既存期待値の緩和は禁止）：

1. **`R1`（`C-01` データセット統合）**:
   - `docs/phase2_adversarial_dataset/` を 75 ケース構成（47件版 + 61件版和集合、うち `ADV-08D` は `ADV-08D` [`4294967294` + `simulate_sat_bound_overflow: true` → `UNKNOWN/VERIFY_BOUND_OVERFLOW`] と `ADV-08D_UINT32_MAX` [`4294967295` → `INVALID/MALFORMED_HEADER_OR_SFEN`] に分離、`ADV-11F` は 61件版 + `ADV-11F_POS_HIST` を併存）へ更新し、`tests/test_phase2b.cpp` の件数・検証対象を更新する。
2. **`R2`（`C-02` CLI 本実装）**:
   - `src/kagero_tsume.cpp` `main()` に `--verify-cert <path>`（TT 非初期化、`0=VALID / 1=INVALID・JSON破損・読込失敗 / 2=UNKNOWN・引数不正`、STDOUT JSON 出力）と `--export-cert <path>`（`--sfen` 必須、`--cert-kind` 対応、`IndependentVerifier == VALID` 時のみ保存、既定上書き拒否・`--force` 時 `save_json_atomic`）を実装し、`tests/test_cli_args.py` に正常系・異常系（上書き拒否・破損 JSON・`VALID/INVALID/UNKNOWN` 終了コード）を追加する。
   - `docs/PHASE2_CONTRACTS.md` の該当 CLI 仕様（上書き規則含む）を整合させる。
3. **`R3`（`C-03` 安全ガード拡張適用＋補足）**:
   - `c03_minimal_safe_guard.patch` を適用し、加えて `cfg.verify_proof == false && (cfg.generate_proof_cert || cfg.generate_shortest_proof)` の併用を入口で即座に `Verdict::UNKNOWN` / `VerificationStatus::UNKNOWN` へ fail-closed させるガードを追加する。
   - 証明期限超過時（内部 `MATE` / 外部 `UNKNOWN`）および `NO_MATE` 経路を含め、全公開 API・CLI・USI 出力で `IndependentVerifier != VALID` 時に認証済み表示されないことを検証する。
   - `tools/stage_c/probe_c03_ghi_and_verify.cpp` に上記回帰および履歴対比較プローブを追加する。
4. **`R5`（`CDX-01`〜`CDX-05` 修正）**:
   - `verify_repro_lock.py`（ロック外マニフェスト固定による完全性検査）、`run_stage_c_suite.py`（0件・未知項目・早期終了・マーカー欠落の失敗化）、変異ハーネス（異常終了・コンパイル不能・タイムアウトと `KILLED` の厳密分離）、および `D27` 手数・証明検査を実装し、負試験4件が確実に失敗（FAIL）することを確認する。
5. **自己再検証**:
   - 変更後の確定 SHA について `generate_repro_lock.py` を再生成し、`run_stage_c_suite.py --items all`（30 項目・CLI 55 件一括完走、Plain / PGO / `-DNDEBUG` / ASan+UBSan / TSan）を実行して全ログ・サマリを更新する。

---

## CDX（Codex）向け独立再監査条件

AGY が上記実装を完了し確定 SHA を発行した後、CDX は `git archive <確定SHA>` による完全隔離環境にて以下を独立検証せよ：

1. `verify_repro_lock.py` によるロック完全性および全件 SHA-256 一致確認（構成削除時に失敗することを含む）。
2. `run_stage_c_suite.py --items all` の同一実行完走（項目別 30 件・CLI 55 件、Plain / PGO / `-DNDEBUG` / ASan+UBSan / TSan）。
3. **R1 検証**: `test_phase2b` が新マニフェスト全 65 ケース（和集合+分離）＋ `native_direct` 10 件の計 75 ケースを全構成で `FAIL=0` 通過すること、`ADV-08D` と `ADV-08D_UINT32_MAX` の両方が期待どおり分離判定されること。
4. **R2 検証**: `--verify-cert` の `0/1/2` 終了コード・破損 JSON / 非存在ファイルでの `exit=1`・STDOUT JSON 妥当性、および `--export-cert` の上書き拒否（`--force` なし `exit=2`）と `--force` 原子保存を実バイナリで独立確認すること。
5. **R3 検証**: `probe_c03_ghi_and_verify` で `verify_proof=false` 単独時の `"unverified_search_only"`、証明書生成併用時の fail-closed、TT 汚染時の `VERIFICATION_FAILED` 降格、証明期限超過・`NO_MATE` 時の非認証扱い、および履歴対プローブを確認すること。
6. **R4 / R5 検証**: `D27`（手数・証明検証含む）/`D35`/`D43` の `MATE`＋検証通過、`D59` の `UNKNOWN (reason=node_limit)` 正常終了、および `CDX-01`〜`CDX-04` 負試験の失敗化・35 変異の異常終了非混同を確認すること。
7. 上記全項目通過および P0/P1/P2 未解決 0 件の確認をもって Stage C 正式承認可否を判定する（承認前は Stage D / `main` マージ禁止）。

---

## 残存数学的証明義務一覧（Post-Stage D / 次期フェーズ追跡対象）

| ID | 対象領域 | 残存証明・検証義務 | 分離理由 |
|---|---|---|---|
| **PO-01** | `AGY-12` (`Lean ⇔ C++`) | `ExactBoardKey`・盤面配列・`verifier.cpp` 合法手生成（`generate_legal_checks`, `generate_legal_evasions`）が `ShogiRulesetBridge` / `ShogiHandDominates` の仮定を満たす機械検証済み refinement 証明 | `IndependentVerifier` + 独立オラクル + 35 変異で実行時 TCB 防御は成立済みのため後続理論課題へ分離 |
| **PO-02** | `AGY-12` (DAG `Dep(v)`) | 有向非巡回 DAG（`Indegree >= 1`）上の `Dep(v)` 伝播アルゴリズムと `KageroPhase2.lean` の木帰納法定理との同値性機械証明 | `RULING-05` 23ケース + `MC01..10` + `ADV-05*` により仕様・実装整合確認済み |
| **PO-03** | `C-03` (`TT` 再利用) | `DfPnSolver::mid` / `mid_worker` 探索中の `ST_PROVEN` 再利用に対する $\mathrm{Rec}(\rho') \cap \mathrm{Reach}(\Pi_p) = \emptyset$（`THM-03(1)`）の探索器側直接保証、または TT 再設計 | 空初期履歴入口下では後段 `verify_from_tt` + `IndependentVerifier`（TCB）が完全遮断するため分離 |
| **PO-04** | `AGY-11` (探索履歴・BTT) | USI 初期履歴の探索引渡しと有界 TT (`BTT`) 再入世代管理の整理 | 公開入口での誤判定なし、`btt_ && bdom_` による保守的打切り確認済み |
| **PO-05** | `AGY-04` (無駄合) | 移動合の代数的ショートカット許容条件と全合法戦略での棋理上無駄合認定の一般証明 | `RULING-07` により v1 では代数的ショートカット全面不許可で安全側運用 |
| **PO-06** | `R4` (`D59` 性能) | 詰将棋探索における超長手数・大合駒空間（`D59` 等）のノード削減・探索性能改善 | 探索性能課題であり証明健全性欠陥ではないため Phase 3 以降へ分離 |
