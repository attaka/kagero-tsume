# Stage C 独立最終監査 修正・追試報告書（R1〜R5 対応）

> **総合ステータス**: **Stage C HOLD 維持 / Stage D NO-GO 維持**
> 本書に記載された実行結果は **AGY 側による GMN-00 裁定（R1〜R5）の実装および自己検証結果**であり、Codex（独立品質検証）の正式再監査および承認に代わるものではない。

---

## 1. 基準コミット・作業境界・変更履歴

| 項目 | 識別子・値 |
|---|---|
| 基準 RC (`integrate/phase2-rc-candidate`) | `9c5b6bf6d669b761684af6de2a9eb8b6aee5f8b1`（未変更） |
| Stage C 独立監査基準 (`audit/stage-c-independent`) | `fe3c4cab02776cfa9f91ca4d368b688d4f8da548`（未変更） |
| Oracle 固定 SHA | `22f8c05751878d9e8d7901675fa65cbfeb981ff2` |
| 61件データセット固定 SHA | `409d58efa74bbc1add999fde2584ae417834ca6a` |
| 並列ストレス参照 SHA | `f09efea93c1b7c9ca6bc5163390de06df76253c9` |
| Rulings 固定 SHA（ロックピン対象） | `18665b8dcce3366cde290e82d236f9019184f4e2` |
| 修正ブランチ | `fix/stage-c-audit-remediation`（隔離ワークツリー上で作成） |
| 検証対象コード確定 SHA（全 32 項目スイート実行点） | `d2b91d25b1b2e153db2a6464e6c822685987db61` |
| 不変対象 | `main` (`f986517c68f9a5089cdf40c1bc4143fe39a44e6e`), `src/proof/*`, `formal/*`, 凍結仕様書群, 既存テスト期待値 |

### コミット履歴一覧

| 順 | SHA | 内容 | 対応課題 |
|---|---|---|---|
| 1 | `94489d8eabb14258ec47af786107b4dce911b806` | CLI 異常入力 fail-closed 化 (`main()` のみ) + `tests/test_cli_args.py` | `C-02`（異常系） |
| 2 | `dd9c2c7ab68ee0305a6dab5ff4c7d8483dab740d` | `NDEBUG` 不感化 (`test_assert.hpp` + Phase 2A〜2F) & ホスト絶対パス除去 | `C-04` (`NDEBUG`), `C-05` |
| 3 | `0647ece3e04141c03e81ff0832f70eddbbd82aad` | `M01` 意味論修復 & 隔離 35 変異テストハーネス | `C-04`（変異テスト） |
| 4 | `0463da548c92d36601751ae0f3f45e86b7a51e4c` | 非循環再現ロック・63 ケース和集合差分台帳 | `C-05`（再現ロック）, `C-01`（台帳） |
| 5 | `eb090c0b62e0ddab86a4ee41e94ab32035525fa0` | 項目 ID 単位独立追試スイート & 期待判定自動照合並列ストレス | `C-06` |
| 6 | `3dc8107eb44de1dcf27a4e4ee78a9624489a5316` | C-03 アルゴリズム深掘り調査報告書・プローブ・未適用安全ガードパッチ | `C-03` |
| 7 | `adc186edf29117d9ad35ce00e47a3f2ffb81e468` | `AGY-12` Lean ブロックコメント `sorry` 誤検出修正 | `C-06` |
| 8 | `85f158c0a1f5d593ca344a463c9c4ed47a330366` | 先行修正報告書・GMN-00 裁定台帳・生ログ（コード無変更） | `C-01..C-06` 文書化 |
| 9 | `4ccf90de19a17227f8d14e824e4c4d1a8bd25b13` | GMN-00 正式裁定書 R1〜R4 登録 | `R1..R4` |
| 10 | `8cab78b6cc4889e9bdad685c2752bdb095e56ec2` | 75 ケース敵対的データセット統合（和集合 63 + 非破壊分離 2 + `native_direct` 10） & `test_phase2b.cpp` 更新 | `R1` (`C-01`) |
| 11 | `8335fa7a4e339974cd1b0939ea4a03b4a2e1a011` | `--verify-cert` / `--export-cert` 本実装（`src/kagero_tsume.cpp` `main()`）+ `PHASE2_CONTRACTS.md` §5 + `test_cli_args.py` | `R2` (`C-02`) |
| 12 | `11b5912cfd864750e09475ba2f8bef5b60c0afa1` | `c03_minimal_safe_guard` 拡張適用（`verify_proof=false` + 証明書生成併用の入口 fail-closed 等） | `R3` (`C-03`) |
| 13 | `69259f5b69e508c20747e535fb6bb09233188a0f` | 再現ロック・`run_stage_c_suite.py` R1〜R4 対応更新 | `R1..R4` |
| 14 | `8ca55dc8f5334a1d60ea0025090fc59e0ba9a40a` | GMN-00 裁定台帳へ R5 (`CDX-01..05` + `C-03` 補足) 追加 | `R5` |
| 15 | `18665b8dcce3366cde290e82d236f9019184f4e2` | `STAGE_C_FINAL_RULINGS.md` へ R5 (`CDX-01..05` + `C-03` 補足) 追加 | `R5` |
| 16 | `3dc6aa954c36e2fbd6b2bb6fb029502a173b03cd` | `.gitignore` 例外追加＆`docs/phase2_adversarial_dataset/native_direct/native_manifest.json` 追跡化 | `R1` (`git archive` 単独ビルド) |
| 17 | `4bb237b4ad8581f3ba86b7d8856049b7dea95778` | `probe_c03_ghi_and_verify.cpp` へ証明期限超過・`NO_MATE`・正当な履歴対プローブ追加 | `R5` (`C-03` 補足) |
| 18 | `f300b0263dbc1856d4de3e3113e32dc52f003fed` | ロック完全性ピン・スイート厳格化・`D27` 手数＆証明検証・負試験 `test_cdx_negative_cases.py` | `R5` (`CDX-01..05`) |
| 19 | `d2b91d25b1b2e153db2a6464e6c822685987db61` | `run_35_mutations.py` におけるランナー終了コード対 `VerificationStatus`（`0/1/2`）厳格一致検証 | `R5` (`CDX-04`) |
| 20 | *(本コミット)* | 本報告書・R1〜R5 全 32 項目追試生ログ群のアーカイブ（コード無変更） | `R1..R5` 文書化 |

---

## 2. R1〜R5 実装概要と検証結果（`d2b91d25b1b2e153db2a6464e6c822685987db61`）

### 2.1 `R1`（`C-01` 75 ケース統合）

- [docs/phase2_adversarial_dataset/](../phase2_adversarial_dataset/) を 47 件版 + 61 件版の和集合 63 ケース（うち `ADV-08D` [`4294967294` + `simulate_sat_bound_overflow: true` → `UNKNOWN/VERIFY_BOUND_OVERFLOW`] と `ADV-08D_UINT32_MAX` [`4294967295` → `INVALID/MALFORMED_HEADER_OR_SFEN`]、および `ADV-11F` と `ADV-11F_POS_HIST` を非破壊分離して 65 件）＋ `native_direct/` 10 件（`native_manifest.json` 含む）＝ **75 ケース**へ統合した。
- `tests/test_phase2b.cpp` はレガシー補完注入を行わず 65 件 + `native_direct` 10 件 + JSON 資源上限 5 件 + Oracle 差分 10 件（`assertions_checked=237`）を検証し、`git archive` 隔離ビルド下（`KAGERO_ADV_DIR` 未設定、`KAGERO_ORACLE_BIN` のみ使用）で Plain / `-DNDEBUG` / ASan+UBSan / TSan 全構成が `FAIL=0` で通過した。
- 空白・記号を含む Oracle 実行パス（`tsume oracle;a$b!`）での回帰試験でも `test_phase2b`（`assertions_checked=237`、`65/65 + 10/10 + 5/5 + 10/10`）・`test_phase2f`（`PASS=51 FAIL=0`）ともに通過した（[spaced_oracle_r1_r5.log](logs/suite_r1_r5/spaced_oracle_r1_r5.log)）。

### 2.2 `R2`（`C-02` CLI `--verify-cert` / `--export-cert` 本実装）

- [src/kagero_tsume.cpp](../../src/kagero_tsume.cpp) `main()` に `--verify-cert <path> [--scope internal|core_v1] [--max-verify-nodes N] [--max-verify-bytes N]`（`DfPnSolver`/TT 非初期化、`0=VALID / 1=INVALID・破損JSON・読込失敗 / 2=UNKNOWN・引数不正`、STDOUT JSON 1 行出力）および `--export-cert <path> [--cert-kind mate|ub|lb|nomate] [--cert-bound N] [--force|--overwrite]`（`--sfen` 必須、`--unique` 併用禁止、`IndependentVerifier::verify(...) == VALID` 時のみ保存、既定上書き拒否 exit `2`、`--force` 時 `save_json_atomic`）を実装し、[docs/PHASE2_CONTRACTS.md](../PHASE2_CONTRACTS.md) §5 と整合させた。
- `tests/test_cli_args.py` は全正常・異常ケースを検証し、スイート内 `--skip-self-test` 実行で **78/78 PASSED**（[cli_args.log](logs/suite_r1_r5/cli_args.log)）、`--self-test`（52/52）は `BUILD_PLAIN` 等で確認済みである。

### 2.3 `R3` & `R5` 補足（`C-03` 安全ガード・証明期限・`NO_MATE`・履歴対プローブ）

- [src/kagero_tsume.cpp](../../src/kagero_tsume.cpp) に `c03_minimal_safe_guard.patch` の 3 点に加え、`!cfg.verify_proof && (cfg.generate_proof_cert || cfg.generate_shortest_proof)` を `DfPnSolver::solve()` 入口で即座に `Verdict::UNKNOWN / AbortReason::VERIFICATION_FAILED / VerificationStatus::UNKNOWN` へ fail-closed させるガードを実装した。
- [tools/stage_c/probe_c03_ghi_and_verify.cpp](../../tools/stage_c/probe_c03_ghi_and_verify.cpp)（Section 1〜7、`assertions_checked=140`、Plain / ASan+UBSan 全通過：[c03_probe.log](logs/suite_r1_r5/c03_probe.log)）にて以下を確認した：
  - `verify_proof=false` 単独時は `strict_claim="unverified_search_only"`、証明書生成併用時は即時 fail-closed。
  - 1手詰・3手詰の証明期限強制超過（`force_deadline_expired=true`）時、内部結果 `verdict=MATE, verified=true` であっても外部証明は `proof_status=UNKNOWN/VERIFY_TIME_LIMIT`, `has_cert=0`, `shortest!=SHORTEST_CERTIFIED`, `saved=0`。
  - `NO_MATE` 経路：正常時は `proof_status=VALID` + `IndependentVerifier::verify == VALID`、証明期限超過時は `UNKNOWN/VERIFY_TIME_LIMIT`・`has_cert=0`・`saved=0`。
  - 正当な履歴対比較：2 通りの合法先行手（`6lk1/... w` + `2a1a`、および `6l2/7k1/... w` + `2b1a`）から同一局面 `P1`（`6l1k/9/8P/... b G 1`）へ到達し、`s_fresh`/`s_reused` 探索および両 `conditional_on_initial_history` `MATE` 証明書が `VALID` で一致すること、さらに同一局面 `Q1`（`8k/.../7R1 b - 1`）と同一 DAG に対して履歴 A（`Q0_A + 2a1a`）では `Q0_A` への `REPETITION` が `VALID` となり、履歴 B（`Q0_B + 1b1a`）では `INVALID/INVALID_TERMINAL` となる履歴依存性を確認した。

### 2.4 `R4` & `R5`（`CDX-01`〜`CDX-05`・`D27`〜`D59`）

| 指摘 ID | 実装内容 | 検証結果（[cdx_neg_tests.log](logs/suite_r1_r5/cdx_neg_tests.log), [repro_lock.log](logs/suite_r1_r5/repro_lock.log)） |
|---|---|---|
| `CDX-01` | [verify_repro_lock.py](../../tools/stage_c/verify_repro_lock.py) でロック外に `EXPECTED_COMPONENTS_MANIFEST_SHA256`（`eeff227741b4b09afaa862625e9fb884c46da8619a09054e1a29516419741a30`）と各構成件数を固定し、ファイル／コンポーネント欠落時に `exit=2` | 負試験 2 件（ファイル削除・構成削除）ともに `exit=2`、正規ロックは 6 構成・173 ファイル不整合 0 |
| `CDX-02` | [run_stage_c_suite.py](../../tools/stage_c/run_stage_c_suite.py) で空 `--items`・空トークン（`","`, `"D27,"`）・未知項目・結果欠落を `exit=2` で拒否 | 負試験 5 件（`""`, `"   "`, `",,, "`, `"D27,"`, `"NO_SUCH_ITEM"`）すべて `exit=2` |
| `CDX-03` | `run_stage_c_suite.py` で `[TEST_SUMMARY]`・`assertions_checked >= MIN`・`Summary: 52/52 passed`・`test_cli_args: N/N PASSED` 等を厳格検査 | 負試験（空出力・`Summary:` 欠落モック）すべて非 0 失敗 |
| `CDX-04` | [run_35_mutations.py](../../tools/stage_c/run_35_mutations.py) の `run_bin()` でランナー終了コード対 `status` 一致（`VALID=0 / INVALID=1 / UNKNOWN=2`）と厳格 JSON 形式・タイムアウトを検査し、異常終了を `CRASH`/`TIMEOUT` として `KILLED` から分離 | 負試験 3 件（`exit 42`, `timeout=1`, `VALID`+`exit 1` 不一致）を `CRASH`/`TIMEOUT` 判定。実 35 変異は **35/35 KILLED (`CRASH=0, TIMEOUT=0, INVALID=0, SURVIVED=0`)**（[mutations_35.log](logs/suite_r1_r5/mutations_35.log)） |
| `CDX-05` & `R4` | `D27` は `--export-cert` + `--verify-cert` による独立証明 `VALID`（`mate` および `value_upper_bound` `proven_upper_bound=27`）と `plies=27` を必須検査、誤手数・無証明モック負試験で失敗化。`D59` は `UNKNOWN (reason=node_limit)` かつ `exit=0` を必須としつつ集計上は `UNKNOWN` を維持（`PASS` 昇格禁止） | `D27` solve/shortest ともに `plies=27, cert_status=VALID`（[deep_D27.log](logs/suite_r1_r5/deep_D27.log)）、負試験失敗化確認、`D59` `UNKNOWN (node_limit)`（[deep_D59.log](logs/suite_r1_r5/deep_D59.log)） |

---

## 3. 独立追試スイート結果（`d2b91d25b1b2e153db2a6464e6c822685987db61` `git archive`、全 32 項目）

集計: **`PASS=31`, `FAIL=0`, `UNKNOWN=1` (`D59`), `TIMEOUT=0`, `SKIP=0`, `NOT_RUN=0`**（[summary.json](logs/suite_r1_r5/summary.json)）。`UNKNOWN`・`TIMEOUT`・`SKIP`・未実行を `PASS` に含めない方針どおり、`D59` は `UNKNOWN` として分離記録している。

| 項目 ID | 状態 | 実測内容（AGY 自己実行結果） |
|---|---|---|
| `REPRO_LOCK` | **PASS** | `verify_repro_lock`: 6 コンポーネント 173 ファイル SHA-256 一致・不整合 0（`rulings=18665b8d` 含む） |
| `CLI_ARGS` | **PASS** | `test_cli_args.py --skip-self-test`: **78/78 PASSED**（R2 `--verify-cert` / `--export-cert` + R5 契約網羅） |
| `BUILD_PLAIN` | **PASS** | `--self-test` 52/52 + Phase 2A..2F（`assertions={'2a': 179, '2b': 237, '2c': 44, '2d': 81, '2e': 36, '2f': 51}`） |
| `BUILD_PGO` | **PASS** | `make pgo` + `--self-test` 52/52 |
| `BUILD_NDEBUG` | **PASS** | `-DNDEBUG --self-test` 52/52 + Phase 2A..2F 全検査件数一致（`2a:179, 2b:237, 2c:44, 2d:81, 2e:36, 2f:51`）+ 誤結果注入 (`exit=1`) |
| `SAN_ASAN_UBSAN` | **PASS** | Phase 2A〜2F ASan+UBSan 全通過 |
| `SAN_TSAN` | **PASS** | Phase 2A〜2F TSan 全通過 |
| `STRESS_4T_8T` | **PASS** | `tsan_stress_verified`（1T/4T/8T × 6 局面 × 2 ラウンド = 36 実行、Plain / ASan+UBSan / TSan 全通過） |
| `CERT_REPRO` | **PASS** | `cert_repro_updated` Plain + ASan+UBSan 全通過（`assertions_checked=66`） |
| `C03_PROBE` | **PASS** | `probe_c03_ghi_and_verify` Plain + ASan+UBSan 全通過（`assertions_checked=140`） |
| `MUTATIONS_35` | **PASS** | 全 35 変異 **35/35 KILLED**（`SURVIVED=0, INVALID=0, CRASH=0, TIMEOUT=0, NOT_RUN=0`） |
| `CDX_NEG_TESTS` | **PASS** | `test_cdx_negative_cases`: **13/13 ALL PASSED**（`CDX-01..05` 全負試験失敗化確認） |
| `AGY-03`, `04`, `06`, `10`, `11` | **PASS** | `probe_agy_rulings` 各 ID 個別通過（`AGY-04`/`11` は制約明示のうえ分離課題継続） |
| `AGY-12` | **PASS** | `lean KageroPhase2.lean` exit=0, `sorry`/独自公理 0（C++ refinement は `PO-01`/`PO-02` として分離継続） |
| `RULING-01` .. `RULING-10` | **PASS** | `probe_agy_rulings` 全 10 ID 個別通過 |
| `D27` | **PASS** | `solve`: MATE plies=27 nodes=1 `cert_status=VALID` (`471.1ms`) / `shortest`: MATE plies=27 nodes=266,003 `cert_status=VALID` (`355.4ms`) |
| `D35` | **PASS** | `solve`: MATE plies=33 nodes=265,686 / `shortest`: MATE plies=31 nodes=3,000,000 |
| `D43` | **PASS** | `solve`: MATE plies=55 nodes=96,714 / `shortest`: MATE plies=49 nodes=1,036,491 |
| **`D59`** | **`UNKNOWN`** | `solve`: `UNKNOWN (reason=node_limit)` nodes=3,000,000 (`2681.4ms`) / `shortest`: `UNKNOWN (reason=node_limit)` nodes=3,000,000 (`2690.1ms`), `exit=0` |

---

## 4. 残存証明義務・未検証事項・状態区分

1. **実装・AGY 自己検証済み（`R1`〜`R5`、`C-01`〜`C-06`）**:
   - 上記セクション 1〜3 のとおり、GMN-00 裁定 `R1..R5` の全実装と `git archive d2b91d25b1b2e153db2a6464e6c822685987db61` 隔離再検証（32 項目 + 空白/記号 Oracle パス）を完了した。
2. **継続分離事項（Post-Stage D 追跡義務：`STAGE_C_FINAL_RULINGS.md` 記載）**:
   - `PO-01` / `PO-02` (`AGY-12`): `Lean ⇔ C++` の `ExactBoardKey`・合法手生成・DAG `Dep(v)` 伝播の機械検証済み refinement 証明。
   - `PO-03` (`C-03`): 探索 `TT` (`DfPnSolver::mid`) 内 `ST_PROVEN` 再利用時の $\mathrm{Rec}(\rho') \cap \mathrm{Reach}(\Pi_p) = \emptyset$ の探索器側直接保証（空初期履歴入口では `IndependentVerifier` TCB により防御）。
   - `PO-04` (`AGY-11`): USI 初期履歴の探索引渡しと有界 TT (`BTT`) 再入世代管理の再設計。
   - `PO-05` (`AGY-04`): 移動合の代数的ショートカット許容条件の一般証明（v1 は全面不許可で安全側運用）。
   - `PO-06` (`R4` / `D59`): 300 万ノード超過となる超長手数・大合駒空間の探索性能改善。
3. **環境制約により未実施**:
   - Apple Silicon macOS 環境のため **LeakSanitizer (LSan)** 単体検証は未実施（ASan+UBSan+TSan の 3 ビルド全通過で代替）。
4. **独立再監査待ち**:
   - Codex による `fix/stage-c-audit-remediation` 確定 SHA の `git archive` 上での全 32 項目独立再監査および Stage C 承認可否判定（承認前まで `Stage C HOLD` / `Stage D NO-GO` を維持する）。

---

## 5. Codex（CDX）向け独立再監査手順

すべてのコマンドは確定 SHA の `git archive` から隔離実行でき、ホスト固有パスに依存しない。

```bash
KT_REPO="<KT_REPO>"
KT_SHA=$(git -C "$KT_REPO" rev-parse fix/stage-c-audit-remediation)
ORACLE_REPO="<ORACLE_REPO>"
ADV_REPO="<ADV_REPO>"
OUT=/tmp/cdx_stage_c_reaudit

# 1. ロック完全性 + 6 構成 173 ファイル SHA-256 一致確認
python3 "$KT_REPO/tools/stage_c/verify_repro_lock.py" \
  --lock "$KT_REPO/docs/stage_c_remediation/STAGE_C_REPRODUCIBILITY_LOCK.json" \
  --kt-repo "$KT_REPO" --oracle-repo "$ORACLE_REPO" --adv-repo "$ADV_REPO"

# 2. 全 32 項目隔離スイート一括独立再実行（CDX_NEG_TESTS / C03_PROBE / MUTATIONS_35 / D27 証明検証含む）
python3 "$KT_REPO/tools/stage_c/run_stage_c_suite.py" \
  --kt-repo "$KT_REPO" --kt-commit "$KT_SHA" \
  --oracle-repo "$ORACLE_REPO" \
  --adv-repo "$ADV_REPO" \
  --items all --out-dir "$OUT"

# 3. 単独 CLI 全 79 件確認（--self-test 52/52 + R2 --verify-cert / --export-cert 含む）
# python3 "$KT_REPO/tests/test_cli_args.py" --bin "<built_kagero_tsume>" --dataset-dir "$KT_REPO/docs/phase2_adversarial_dataset"
```
