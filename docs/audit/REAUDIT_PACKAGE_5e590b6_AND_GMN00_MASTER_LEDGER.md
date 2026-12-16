# 独立再監査パッケージ（固定対象 `5e590b6`）・M13 観測同値性検証・GMN-00 復帰時一元管理台帳

- **作成日**: 2026-12-16（JST）
- **作成担当**: GMN-03（代理主任・相互運用／適合性検証責任者）
- **独立再監査対象コミット（固定）**: `5e590b683ff50397d46227723490590c643604e2`（実装・仕様本体修正コミット `9dd7799b1cf8a0746395f59a14901b4bdd5bd6bd` を含む）
- **再監査用クリーンワークツリー**: `/private/tmp/kt-audit-5e590b6`（detached HEAD `5e590b683ff50397d46227723490590c643604e2`、`git status` クリーン）
- **受入ステータス**: **Stage 2A／2B 正式受入は `HOLD` 維持（独立再監査完了まで実装変更停止・自己承認禁止）**

---

## 1. 独立再監査対象の固定と変更凍結宣言

1. **監査対象固定コミット**: `5e590b683ff50397d46227723490590c643604e2`
   - 祖先関係: `a53d178`（TASK-19..22 監査固定） → `9dd7799`（SatBound 案1・Stage 2A/2B 修正・JSON 予算検証） → **`5e590b6`**（`2B-01` 案A 正本反映・旧 42 ケース JSON 正規化・回帰テスト補強・監査／引継報告書固定）。
   - `/Users/ataka/kagero-tsume` 作業ツリーは現在別トラック（`feat/phase2d-lower-bound-extractor` / `ca969db`）が稼働中のため、本パッケージの独立再監査は必ず固定コミット `5e590b683ff50397d46227723490590c643604e2`（`/private/tmp/kt-audit-5e590b6` または新規 `git worktree add --detach <dir> 5e590b683ff50397d46227723490590c643604e2`）上で実行する。
2. **実装変更停止（コードフリーズ）**:
   - GMN-01／GMN-02／GMN-04 の独立再監査結果が揃うまで、Stage 2A／2B 実装（`src/proof/*`）・テスト（`tests/test_phase2a.cpp`, `tests/test_phase2b.cpp`）・正本仕様（`docs/PROOF_MODEL.md`, `docs/CERTIFICATE_FORMAT.md`, `docs/PHASE2_FREEZE_READINESS.md`）への変更を全面停止し、監査指摘への対応のみに専念する。
3. **禁止境界の維持**:
   - 自己承認禁止、`HOLD` 維持、Stage 2C 以降への不着手、`main` 未マージ、`git push` 未実施、RT（`/Users/ataka/rust-tsume/rust-tsume`, `c3ead9db8dbfbaad260372dae2ccf8c79a2583d2`）本体非改変。

---

## 2. GMN-01／02／04 向け独立再監査パッケージ

### 2.1 GMN-01（独立数学研究・Lean 4 形式化監査）

| 項目 | 内容 |
|---|---|
| **監査対象** | `5e590b6` 上の `docs/PROOF_MODEL.md`（§3・§4.2）、`docs/CERTIFICATE_FORMAT.md`（§3.1・§3.2）、`docs/PHASE2_FREEZE_READINESS.md`（§2・§3）、`formal/KageroPhase2.lean`（および `kagero-tsume-theory` 最新 `23feef42495f05dbd1acb93a4ca73b0196f5f64a` との差分） |
| **受入条件** | 1. `docs/PROOF_MODEL.md` §4.2・`docs/CERTIFICATE_FORMAT.md` §3.2 の SatBound 案1定義が `thm_17_guarded_lb_root_soundness` および `thm_17_unchecked_bound_exhausted_unsound` と 100% 一致していること。<br>2. `docs/PHASE2_FREEZE_READINESS.md` を含む正本仕様から旧 `d+1` 閾値記述が完全に除去されていること。<br>3. `2B-01` 案A（非 `value_lower_bound` での `path_dependent` 省略時 `false` 補完）が独立 `Dep(v)` 再計算の下で数学的健全性（Fail-Closed）を損なわないことを独立追認すること。<br>4. `5e590b6` 同梱 `formal/KageroPhase2.lean` と `kagero-tsume-theory`（`23feef4`）側 Lean の差分が Stage 2A／2B の定理群に矛盾を生じないこと。 |
| **再現コマンド** | ```bash\ncd /private/tmp/kt-audit-5e590b6\ngit rev-parse HEAD\n# 旧 d+1 閾値記述の残存確認\ngrep -rn "Finite(d + 1)\|d + 1" docs/PROOF_MODEL.md docs/CERTIFICATE_FORMAT.md docs/PHASE2_FREEZE_READINESS.md\n# Lean 定理存在確認および theory 最新との差分確認\ngrep -n "thm_17_guarded_lb_root_soundness\|thm_17_unchecked_bound_exhausted_unsound" formal/KageroPhase2.lean\ndiff -u formal/KageroPhase2.lean /Users/ataka/kagero-tsume-theory/formal/KageroPhase2.lean | head -n 120\n``` |
| **期待結果** | - `HEAD` が `5e590b683ff50397d46227723490590c643604e2`。<br>- `docs/PROOF_MODEL.md`・`docs/CERTIFICATE_FORMAT.md`・`docs/PHASE2_FREEZE_READINESS.md` に旧 `d+1` 採用記述ゼロ（歴史的経緯・対照言及のみなら可、仕様本体は案1統一）。<br>- `thm_17_guarded_lb_root_soundness`・`thm_17_unchecked_bound_exhausted_unsound` が存在し、Lean 側証明と正本仕様が一致。 |

### 2.2 GMN-02（独立オラクル差分・相互運用監査）

| 項目 | 内容 |
|---|---|
| **監査対象** | `5e590b6` 上の `src/proof/verifier.cpp`・`src/proof/cert_json.cpp`・`docs/PROOF_MODEL.md` §4.2・`docs/CERTIFICATE_FORMAT.md` §3.2、および独立オラクル（基準 `9ad2e9f1bd02b73e4ba969381a3d1c1dd691a69c`／最新 `2bdd1b198c4abb99d09b8b09b050150a6eb52cac`） |
| **受入条件** | 1. `oracle.cert.v1` ↔ `kagero.cert.v1` 間の `SatBound` 変換オフセット `0`（`BOUNDED_NO_MATE(d) ⇔ Finite(d)`、`UNBOUNDED_NO_MATE ⇔ Infinite`）が独立オラクル実装と完全一致すること。<br>2. D1 識別反例（`NAT-BE-01` / `BOUNDARY-SB-01`）が `INVALID / INVALID_TERMINAL`、D2 識別反例（`NAT-BE-02` / `BOUNDARY-SB-02`）が `VALID / NONE` となり、オラクル判定と C++ 検証器判定が完全一致すること。<br>3. 合法手・王手・回避手生成の差分テスト（`oracle_differential_moves`）が 10/10 一致すること。<br>4. `2B-01` 案A（`value_lower_bound` のみ `path_dependent` 必須）がオラクル出力および相互運用変換と矛盾しないこと。 |
| **再現コマンド** | ```bash\ncd /private/tmp/kt-audit-5e590b6\ngit rev-parse HEAD\nclang++ -std=c++20 -O2 -Isrc -Wall -Wextra -Wpedantic -fsanitize=address,undefined \\\n  tests/test_phase2b.cpp src/proof/cert_json.cpp src/proof/verifier.cpp \\\n  -o /tmp/audit_gmn02_t2b && /tmp/audit_gmn02_t2b\n# 独立オラクル側ワークツリー確認\ngit -C /Users/ataka/kagero-tsume-oracle rev-parse HEAD\n``` |
| **期待結果** | - `oracle_differential_moves: 10/10 PASSED`、`native_direct_10: 10/10 PASSED`（`NAT-BE-01`=`INVALID/INVALID_TERMINAL`、`NAT-BE-02`=`VALID/NONE` を含む）、`test_phase2b: ALL PASSED`。<br>- 独立オラクルの `BOUNDARY-SB-01` / `BOUNDARY-SB-02` 判定と矛盾なし。 |

### 2.3 GMN-04（敵対的テスト・無加工生 JSON・変異テスト独立受入監査）

| 項目 | 内容 |
|---|---|
| **監査対象** | `5e590b6` 上の `src/proof/{board_key,sat_bound,types,verifier}.hpp`・`src/proof/{cert_json,verifier}.cpp`・`tests/test_phase2a.cpp`・`tests/test_phase2b.cpp`・`docs/phase2_adversarial_dataset/cases/*.json`、および GMN-04 側スイート（基準 `be82218cc0ae57559c37eb982b5277b9a9475175`／最新 `44484215d048c4b3c43cea012493ac43d04004f9`） |
| **受入条件** | 1. **Stage 2A 独立監査スイート（無改変）**: `test_phase2a_independent_audit.cpp` が ASan/UBSan 下で **`PASS=33 FAIL=0`** であること。<br>2. **Stage 2B 無加工生 JSON ゲート**: `NATIVE_10`（`NAT-01..08`, `NAT-BE-01/02`）で **`status_match=10/10` かつ `reason_match=10/10`** を達成すること。<br>3. **分離検証ゲート**: 非注入生 JSON 42 件で `status_match=42/42`・`reason_match=42/42`、`VerifyBudget` 注入 5 件（`ADV-08D`, `ADV-10A..D`）で `5/5` 一致し、`ADV-08D` の実算術オーバーフロー自体は `SAT-05` で非注入検証済みであること。<br>4. **拡張 35 変異体の C++ 実機追試**: 相対 `#include` の差し替え漏れがない環境で全 35 変異体を追試すること。特に **`M13_ALLOW_MALFORMED_DAG_OR_JSON`（本台帳 §3 で `EQUIVALENT` を撤回し `UNCONFIRMED` 扱い）** について、変異点定義と公開 API `parse_certificate_json`／末尾ゴミ入力での検出要否を独立判定すること。<br>5. **`ADV-05F`（`open=1`）**: 非公式ゲートとしての隔離状態が維持されていること。 |
| **再現コマンド** | ```bash\ncd /private/tmp/kt-audit-5e590b6\ngit rev-parse HEAD\n# 1. Stage 2A 同梱テスト (ASan/UBSan)\nclang++ -std=c++20 -O2 -Isrc -Wall -Wextra -Wpedantic -fsanitize=address,undefined \\\n  tests/test_phase2a.cpp -o /tmp/re_t2a && /tmp/re_t2a\n# 2. GMN-04 Stage 2A 独立監査スイート (ASan/UBSan)\nclang++ -std=c++20 -O2 -Isrc -Wall -Wextra -Wpedantic -fsanitize=address,undefined \\\n  /Users/ataka/kagero-tsume-adv/tests/adversarial/test_phase2a_independent_audit.cpp \\\n  -o /tmp/re_t2a_adv && /tmp/re_t2a_adv\n# 3. Stage 2B 同梱テスト (ASan/UBSan)\nclang++ -std=c++20 -O2 -Isrc -Wall -Wextra -Wpedantic -fsanitize=address,undefined \\\n  tests/test_phase2b.cpp src/proof/cert_json.cpp src/proof/verifier.cpp \\\n  -o /tmp/re_t2b && /tmp/re_t2b\n``` |
| **期待結果** | - `test_phase2a: ALL PASSED`<br>- `Summary: PASS=33 FAIL=0`<br>- `adversarial_dataset_47: 47/47 PASSED`, `native_direct_10: 10/10 PASSED`, `json_resource_limits: 5/5 PASSED`, `oracle_differential_moves: 10/10 PASSED`, `test_phase2b: ALL PASSED`<br>- 35 変異体: 既実測 34 KILLED（`M01..M12`, `M13_ALLOW_MISSING_HEADER_FIELDS`）の再現確認＋`M13_ALLOW_MALFORMED_DAG_OR_JSON`（`UNCONFIRMED`）の独立判定。 |

---

## 3. `M13_ALLOW_MALFORMED_DAG_OR_JSON` の観測同値性検証と `EQUIVALENT` 撤回

### 3.1 検証結論
- **判定**: **全契約対象入力における観測同値性は成立しない（論証不能・反例あり）。**
- **処置**: `5e590b6` 時点の `docs/audit/ACTING_LEAD_STAGE2AB_FIX_AND_MUTATION_REPORT.md` §3 における `M13_ALLOW_MALFORMED_DAG_OR_JSON` の **`EQUIVALENT` 分類を正式に撤回し、`UNCONFIRMED`（未確定）** として扱う。

### 3.2 観測同値性を否定する 3 つの反例

1. **反例 1（公開契約 API `parse_certificate_json` 直接呼出し）**:
   - `src/proof/verifier.hpp:66-70` は `parse_certificate_json(json_text, out_cert, scope, budget)` を公開契約 API として提供している。
   - `src/proof/cert_json.cpp:277` の構文エラー返却を `VerificationResult::make_valid()` へ置換する変異体に対し、切り詰め不正 JSON（`NAT-08` 等）を入力すると、原本は `INVALID / MALFORMED_HEADER_OR_SFEN` を返すが、変異体は **`VALID / NONE`** を返す（観測不一致）。
   - さらに、`parse_certificate_json` は冒頭で `out_cert` を初期化しないため、呼び出し側が前回の有効な `ProofCertificate` を `out_cert` として再利用した場合、変異体は構文エラー時に `VALID` を返したうえで前回の有効な `out_cert` をそのまま残存させ、後段 `IndependentVerifier::verify(out_cert)` でも **`VALID`（誤受理）** を引き起こす。

2. **反例 2（`verify_certificate_json` 経由でも発生する非同期停止・予算境界）**:
   - `verify_certificate_json`（`src/proof/verifier.cpp:951-961`）は新規構築した `ProofCertificate cert` を渡すため、確定的な非時間予算下では `validate_header_metadata` が `initial_sfen.empty()` を検出して `INVALID / MALFORMED_HEADER_OR_SFEN` を返す。
   - しかし、`parse_certificate_json` 終了後〜`IndependentVerifier::verify` 冒頭の `tracker.check_common()`（`src/proof/verifier.cpp:372`）実行前に `budget.external_stop` が非同期に真へ遷移した場合、原本は `INVALID / MALFORMED_HEADER_OR_SFEN` で即終了するのに対し、変異体は `UNKNOWN / VERIFY_EXTERNAL_STOP` を返し観測結果が乖離する。

3. **反例 3（`M13` カテゴリ内の他変異点：有効プレフィックス＋不正構文）**:
   - `stage2b_mutant_registry.json` における `M13_ALLOW_MALFORMED_DAG_OR_JSON` は不正 JSON／不正 DAG 全般の受入を標的としている。
   - `src/proof/cert_json.cpp:62`（ルート JSON 末尾の余剰ゴミ文字列チェック `pos_ != s_.size()`）や `src/proof/cert_json.cpp:232`（JSON オブジェクト内の重複キーチェック）を無効化する変異体では、有効な証明書 JSON の末尾に不正文字列を付与した入力や重複キー入力に対して `out_cert` が有効に構築されるため、**`verify_certificate_json` 経由でも `VALID` を返し明確に非同値**である。

### 3.3 訂正後の拡張 35 変異体集計（`5e590b6` 基準）

| 分類 | 件数 | 割合 | 該当変異体 |
|---|---:|---:|---|
| **KILLED（検出済）** | **34** | **97.1%** | `M01`×3, `M02`×4, `M03`×1, `M04`×3, `M05`×3, `M06`×3, `M07`×2, `M08`×2, `M09`×6, `M10`×2, `M11`×2, `M12`×2, `M13_ALLOW_MISSING_HEADER_FIELDS` |
| **EQUIVALENT（同値）** | **0** | **0.0%** | なし（`M13` の `EQUIVALENT` 認定を撤回） |
| **SURVIVED（未検出）** | **0** | **0.0%** | なし |
| **COMPILE_ERROR（コンパイル不能）** | **0** | **0.0%** | なし |
| **UNCONFIRMED（未確定）** | **1** | **2.9%** | `M13_ALLOW_MALFORMED_DAG_OR_JSON`（公開 API `parse_certificate_json` 直接検証・末尾ゴミ JSON・重複キーに対する回帰テスト追加および変異点再定義が必要。実装変更停止中のため独立再監査後に処置） |
| **合計** | **35** | **100.0%** | — |

---

## 4. SatBound 案 1 および `2B-01` 案 A の代理裁定権限・4 系統対応関係

### 4.1 代理裁定権限の根拠と限界
- **根拠**: GMN-00 稼働不能に伴い、研究責任者（ユーザー）より GMN-03 へ代理主任権限が付与され、SatBound 案 1 および `2B-01` 案 A の仕様裁定と正本反映が指示された。
- **限界**: 本代理裁定は「固定コミット `5e590b6` に対する独立再監査の基準仕様を確定する暫定正式裁定」であり、**Stage 2A／2B の自己承認・HOLD 解除・`main` マージ権限は含まない**。GMN-00 復帰後、GMN-01／02／04 の独立再監査結果とあわせて GMN-00 による最終追認を受ける。

### 4.2 SatBound 案 1：正本仕様・Lean・C++・独立オラクル対応表

| 系統 | 参照先・識別子 | 規定内容（`5e590b6` 基準） | 整合状態 |
|---|---|---|---|
| **代理裁定** | `ACTING_LEAD_STAGE2AB_FIX_AND_MUTATION_REPORT.md` §1.1 | `BOUND_EXHAUSTED` 葉 = `Finite(0)`、玉方手番時の `¬IsMated` 必須、ルート判定 `>= Finite(d)`、`oracle.cert.v1` オフセット `0` | 確定（GMN-00 追認待ち） |
| **正本仕様** | `docs/PROOF_MODEL.md` §3（84–85行）・§4.2（115–121行）<br>`docs/CERTIFICATE_FORMAT.md` §3.2（78行）<br>`docs/PHASE2_FREEZE_READINESS.md` §2–§3 | `Finite(k) ⇔ L*(P) >= k + 1`、`BOUND_EXHAUSTED` 玉方手番 `Legal_def(P) != ∅` 必須、`proven_lb(root) >= Finite(d)`、旧 `d+1` 記述解消済 | 整合済 |
| **Lean 4 形式化** | `formal/KageroPhase2.lean`（`5e590b6` 同梱、`846f1f9` 由来）<br>・`thm_17_unchecked_bound_exhausted_unsound`（384行）<br>・`thm_17_guarded_lb_hist_soundness`（408行）<br>・`thm_17_guarded_lb_root_soundness`（484行） | `¬IsMated` 検査付き `BOUND_EXHAUSTED` 下で `lb(root) >= Finite(d)` の健全性を証明；検査欠落時は `d+1` が必要であることも対照証明済（492行・564行） | 整合済（GMN-01 による `23feef4` 差分確認待ち） |
| **C++ 実装** | `src/proof/sat_bound.hpp`（`SatBound` private 化、`meets_lower_bound`）<br>`src/proof/verifier.cpp`（692–703行 `BOUND_EXHAUSTED` `¬IsMated` 検査、942行 `meets_lower_bound`） | `BOUND_EXHAUSTED` で `!is_in_check \|\| evasions.empty()` を `INVALID / INVALID_TERMINAL` 拒否；ルートで `proven_lb[root] >= Finite(d)` を判定；`sat_add1(MAX_FINITE)` は `UNKNOWN / VERIFY_BOUND_OVERFLOW` | 整合済（GMN-04 追試待ち） |
| **独立オラクル** | `kagero-tsume-oracle`（基準 `9ad2e9f`／最新 `2bdd1b1`）<br>識別反例 `NAT-BE-01`/`BOUNDARY-SB-01`, `NAT-BE-02`/`BOUNDARY-SB-02` | `BOUNDED_NO_MATE(d) ⇔ Finite(d)`（変換オフセット `0`）、`UNBOUNDED_NO_MATE ⇔ Infinite`；D1=`INVALID/INVALID_TERMINAL`、D2=`VALID/NONE` | 整合済（GMN-02 追認待ち） |

### 4.3 `2B-01` 案 A（`path_dependent`）：正本仕様・Lean・C++・独立オラクル対応表

| 系統 | 参照先・識別子 | 規定内容（`5e590b6` 基準） | 整合状態 |
|---|---|---|---|
| **代理裁定** | `ACTING_LEAD_STAGE2AB_FIX_AND_MUTATION_REPORT.md` §1.2 | `value_lower_bound` は `path_dependent`（bool）必須；`mate`/`value_upper_bound`/`no_mate` は省略可（既定 `false`、存在時は bool 厳格検証） | 確定（GMN-00 追認待ち） |
| **正本仕様** | `docs/CERTIFICATE_FORMAT.md` §3.1（68–71行）・§3.2（78行） | 案 A 規則と Fail-Closed 保証（独立 `Dep(v)` 再計算により偽装・省略起因の誤受理不可）を明記 | 整合済 |
| **Lean 4 形式化** | `formal/KageroPhase2.lean`（履歴依存性・位置ゲーム／履歴ゲーム定理群） | `path_dependent` は JSON シリアライズ層属性であり、数学的健全性は検証器の独立 `Dep(v)` 判定と共有禁止に依存（省略時 `false` は厳格側既定値） | 矛盾なし（GMN-01 独立追認待ち） |
| **C++ 実装** | `src/proof/cert_json.cpp`（425–434行）<br>`src/proof/verifier.cpp`（874–894行 `Dep(v)` 再計算・共有禁止） | `VALUE_LOWER_BOUND` で欠落・非 bool を `INVALID / MALFORMED_HEADER_OR_SFEN`；他 3 種は未指定時 `false`、存在時は非 bool 拒否；`verifier.cpp` で `Dep(v) != ∅` の `!path_dependent`／`in_degree > 1` を `INVALID / PATH_DEPENDENT_SHARING` 拒否 | 整合済（`NAT-01`・`ADV-05B/C` PASS） |
| **独立オラクル** | `kagero-tsume-oracle`（`9ad2e9f`／`2bdd1b1`）・GMN-04 `NAT-01` | `mate`/`upper_bound`/`no_mate` の最小ネイティブ JSON（`NAT-01` 相当）で `path_dependent` 省略を受理しつつ、`value_lower_bound` では明示要求と整合 | 整合済（GMN-02/04 追認待ち） |

---

## 5. GMN-00 復帰時 一元管理台帳（未解決事項・承認条件・コミット依存関係）

### 5.1 全未解決事項（Open Items）

| ID | 区分 | 概要 | 現状・ブロッカー | 推奨処置（実装変更再開後） |
|---|---|---|---|---|
| **OPEN-01** | 変異テスト（P1） | `M13_ALLOW_MALFORMED_DAG_OR_JSON` が **`UNCONFIRMED`（未確定）**（`EQUIVALENT` を撤回） | 実装変更停止中。`test_phase2b` が `parse_certificate_json` 直接呼出し・末尾ゴミ JSON・重複キーを未カバー | GMN-04 独立再監査で変異点定義を確定後、`parse_certificate_json` 直接検証と末尾ゴミ／重複キー回帰テストを追加し、`out_cert = {}` 初期化も検討して **35/35 KILLED** へ収束 |
| **OPEN-02** | 形式化同期（P2） | `5e590b6` 同梱 `formal/KageroPhase2.lean`（`846f1f9` 由来）と `kagero-tsume-theory` 最新（`23feef4`）に差分あり | GMN-01 の `TASK-41..55` 追加分が別ワークツリー側にある | GMN-01 独立再監査にて Stage 2A／2B 定理群に矛盾がないことを確認後、必要に応じ同期 |
| **OPEN-03** | 敵対的データ（隔離済） | `ADV-05F`（`open=1`） | 既定の合意通り非公式ゲートとして隔離中 | 隔離維持（Stage 2A／2B 受入ブロッカー外） |
| **OPEN-04** | RT 相互運用（外部） | `RT-T1`〜`RT-T5`（`docs/audit/TASK22_RT_HANDOFF_REINFORCEMENT.md`） | RT 本体（`c3ead9d`）変更禁止境界のため未適用 | Stage 2A／2B 承認とは独立に RT 担当へ引渡し継続 |
| **OPEN-05** | ブランチ統合（運用） | `/Users/ataka/kagero-tsume` で別トラック `feat/phase2d-lower-bound-extractor`（`ca969db`）が先行稼働中 | Stage 2A／2B は `5e590b6` で HOLD 中 | GMN-00 復帰後、Stage 2A／2B 正式承認・統合順序を一元整理 |

### 5.2 Stage 2A／2B HOLD 解除・正式受入の必須承認条件
1. **GMN-01 独立再監査 `APPROVE`**: SatBound 案 1・`2B-01` 案 A・`formal/KageroPhase2.lean` 整合の追認。
2. **GMN-02 独立再監査 `APPROVE`**: `oracle.cert.v1` オフセット `0`・D1/D2 反例・合法手差分 10/10 の追認。
3. **GMN-04 独立再監査 `APPROVE`**: `33/33`・無加工生 JSON `10/10`・非注入 `42/42`＋注入 `5/5` 分離検証・拡張 35 変異体追試および `OPEN-01`（`M13` `UNCONFIRMED`）の扱い確定。
4. **GMN-00（または研究責任者）の最終裁定**: 代理主任裁定 2 件（SatBound 案 1・`2B-01` 案 A）の追認および 5 必須ゲート規則（`[SPEC-GATE]`/`[REF-PASS]`/`[IUT-GATE]` 分離、`status_match`/`reason_match` 分離集計、生 JSON 100%、C++ 実機変異テスト、固定 SHA 基準）の充足確認。

### 5.3 コミット依存関係マップ（全リポジトリ・ワークツリー）

| 系統 / リポジトリ | ブランチ / 役割 | コミット SHA | 関係・位置づけ |
|---|---|---|---|
| **`kagero-tsume` (`main`)** | 統合基準線 | `f986517c68f9a5089cdf40c1bc4143fe39a44e6e` | 未マージ（保護対象） |
| **`kagero-tsume` (仕様凍結)** | `[SPEC-GATE]` 承認基準 | `b4d88dc8be74c35c0d031b3e0f5e3eceb0409e25`（凍結記録 `5faf988`） | Round 2 4/4 `APPROVE` 済 |
| **`kagero-tsume` (Stage 2A)** | Stage 2A 実装基準 | `d93fdc5` → `d83fe34`（TASK-11..18） | `a53d178` にて HOLD |
| **`kagero-tsume` (Stage 2B)** | Stage 2B 実装基準 | `9a94a0a` → `a53d178`（TASK-19..22 正式受入） | 代理主任修正の起点 |
| **`kagero-tsume` (`feat/phase2b-independent-verifier`)** | 代理主任実装・仕様修正 | `9dd7799b1cf8a0746395f59a14901b4bdd5bd6bd` | SatBound 案1・Stage 2A/2B 修正本体 |
| **`kagero-tsume`（固定再監査対象）** | **`[IUT-GATE]` 独立再監査対象** | **`5e590b683ff50397d46227723490590c643604e2`** | **`/private/tmp/kt-audit-5e590b6` にクリーン展開済（HOLD 維持）** |
| **`kagero-tsume`（別トラック参照）** | `feat/phase2d-lower-bound-extractor` | `ca969db8434124b1c09e3b1df63750e10d486504` | `/Users/ataka/kagero-tsume` 稼働中（本監査では非干渉） |
| **`kagero-tsume-theory` (GMN-01)** | `audit/phase2-theory` | 基準 `846f1f92c77d1bbf33659cb58a44f2a363cbad93` → 最新 `23feef42495f05dbd1acb93a4ca73b0196f5f64a` | Lean 4 形式化・数理監査 |
| **`kagero-tsume-oracle` (GMN-02)** | `feat/independent-oracle` | 基準 `9ad2e9f1bd02b73e4ba969381a3d1c1dd691a69c` → 最新 `2bdd1b198c4abb99d09b8b09b050150a6eb52cac` | 独立オラクル・差分検証 |
| **`kagero-tsume-adv` (GMN-04)** | `feat/phase2-adversarial-v2` | 基準 `be82218cc0ae57559c37eb982b5277b9a9475175` → 最新 `44484215d048c4b3c43cea012493ac43d04004f9` | 独立監査スイート・35 変異体レジストリ |
| **`rust-tsume` (RT)** | `fix/issue164-analyze-line-decider` | `c3ead9db8dbfbaad260372dae2ccf8c79a2583d2` | 完全非改変（`RT-T1..T5` 引渡し対象） |
