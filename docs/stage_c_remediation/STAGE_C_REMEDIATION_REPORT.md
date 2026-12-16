# Stage C 独立最終監査 修正・追試報告書（R1〜R6・CDX P2-01/P2-02 対応）

> **総合ステータス**: **Stage C HOLD 維持 / Stage D NO-GO 維持**（Codex 独立再監査上の文書整合確認完了まで）
> 本書は **AGY 側による GMN-00 裁定（R1〜R6）および Codex P2-01/P2-02・状態独立化修正の実装・自己検証記録**である。正式裁定の正本は GMN-00 による [STAGE_C_FINAL_RULINGS.md](STAGE_C_FINAL_RULINGS.md)（`R1`〜`R6`）および [STAGE_C_RULING_LEDGER.md](STAGE_C_RULING_LEDGER.md)（全件 `RULED`）であり、`D35` 最短性 `UNKNOWN` 扱いについても `R6`（`d525b4d`）にて GMN-00 正式裁定済みである。なお、Stage C 最終承認・Stage D 移行可否は Codex（独立品質検証）の承認完了を待つ。

---

## 1. 基準コミット・作業境界・変更履歴

| 項目 | 識別子・値 |
|---|---|
| 基準 RC (`integrate/phase2-rc-candidate`) | `9c5b6bf6d669b761684af6de2a9eb8b6aee5f8b1`（未変更） |
| Stage C 独立監査基準 (`audit/stage-c-independent`) | `fe3c4cab02776cfa9f91ca4d368b688d4f8da548`（未変更） |
| Oracle 固定 SHA | `22f8c05751878d9e8d7901675fa65cbfeb981ff2` |
| 61件データセット固定 SHA | `409d58efa74bbc1add999fde2584ae417834ca6a` |
| 並列ストレス参照 SHA | `f09efea93c1b7c9ca6bc5163390de06df76253c9` |
| Rulings 固定 SHA（ロックピン対象） | `033d1079c970313d7ca9efb491941a7ea3cbb9ab`（`R1`〜`R6` 正本・台帳相対リンク化反映点） |
| 修正ブランチ | `fix/stage-c-audit-remediation`（隔離ワークツリー上で作成） |
| 検証対象コード確定 SHA（全 33 項目スイート実行点） | `ef486a45519843b8754c59c3f961a8a40dd08132`（コード内容 `cb6230d` と同一、ロック `rulings=033d1079` 更新点） |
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
| 20 | `bd4bb0e54f30e3a83179ba30bdc8b3ecc2402600` | R1〜R5 報告書・追試生ログ群 (`logs/suite_r1_r5`) | `R1..R5` 文書化 |
| 21 | `37fbf1949a5056cfe1ab3fdb0c330191acdc645d` | `DfPnSolver::solve()` 全 5 戻り経路での `unverified_search_only` / `unknown` 強制 + `NO_MATE`/`UNKNOWN` プローブ | `P2-01` (`R3`) |
| 22 | `127826f4f0c9f664021a1b5708f345cc2c733a4c` | `D27`/`D35` 証明書局面・上界結合、MATE/最短性分離、`BUILD_PGO` 2A〜2F・`ORACLE_SPECIAL_PATH`、負試験 5 件 | `P2-02`・`D35`・検証網羅 |
| 23 | `76aa0352360d2b747ac3b804a9067e3fd2aea34c` | `BUILD_PGO` Phase 2A〜2F テスト別 PGO プロファイル生成化（`-Werror` 維持） | `BUILD_PGO` 2A〜2F |
| 24 | `4e2c90d19be70079804b1ce4dc74d67814d11f08` | `D27`/`D35` `remaining` 持駒モードの正規 `ExactBoardKey` 同値比較修正 | `P2-02` |
| 25 | `7eed0706b413e97e8c716c80f20fa08139288a22` | `P2-01`/`P2-02` 修正後報告書・全 33 項目追試生ログ群（`logs/suite_p2_fix`） | `P2-01`・`P2-02` 文書化 |
| 26 | `d525b4d4b1f44d6b4e6a94fccc911830468f6708` | GMN-00 正式裁定 `R6`（`D35` `shortest_status=UNKNOWN` 条件付き受入）登録 | `R6` |
| 27 | `cb6230d5d1696a7d4a7f9169e95e3def507f6dbe` | `run_stage_c_suite.py` `solve`/`shortest` 状態・終了コード・証明書検証完全分離 + `test_cdx_negative_cases.py` 4×4 状態行列・手数整合性違反（52 検証項目） | `CDX P2` 状態独立化 |
| 28 | `51968944a236a7bc0365f0d9dacaaff42388b484` | 状態独立化後報告書・全 33 項目追試生ログ群（`logs/suite_p2_sep`、前後比較・旧実装再注入ログ含む） | `CDX P2` 文書化・証跡固定 |
| 29 | `033d1079c970313d7ca9efb491941a7ea3cbb9ab` | 報告書 `R6 (RULED)` 整合・`STAGE_C_RULING_LEDGER.md` 相対リンク化・ホストパス検査範囲明記 | `R6` 文書整合 |
| 30 | `ef486a45519843b8754c59c3f961a8a40dd08132` | 履歴表追記・`D43` 探索検証のみ注記・`REPRO_LOCK` `rulings` ピン `033d107` 更新 | `R6` ロック固定・文書整合 |
| 31 | *(本コミット)* | `ef486a4` 全 33 項目 AGY 自己再検証生ログ・サマリ（`logs/suite_ef486a4`）および報告書更新（コード・ツール・ロック・正本無変更） | `STAGE_C_FINAL_RULINGS` 自己再検証証跡 |

---

## 2. R1〜R6・P2-01/P2-02・状態独立化 実装概要と検証結果（`ef486a45519843b8754c59c3f961a8a40dd08132`）

### 2.1 `R1`（`C-01` 75 ケース統合）

- [docs/phase2_adversarial_dataset/](../phase2_adversarial_dataset/) を 47 件版 + 61 件版の和集合 63 ケース（うち `ADV-08D` [`4294967294` + `simulate_sat_bound_overflow: true` → `UNKNOWN/VERIFY_BOUND_OVERFLOW`] と `ADV-08D_UINT32_MAX` [`4294967295` → `INVALID/MALFORMED_HEADER_OR_SFEN`]、および `ADV-11F` と `ADV-11F_POS_HIST` を非破壊分離して 65 件）＋ `native_direct/` 10 件（`native_manifest.json` 含む）＝ **75 ケース**へ統合した。
- `tests/test_phase2b.cpp` はレガシー補完注入を行わず 65 件 + `native_direct` 10 件 + JSON 資源上限 5 件 + Oracle 差分 10 件（`assertions_checked=237`）を検証し、`git archive` 隔離ビルド下（`KAGERO_ADV_DIR` 未設定、`KAGERO_ORACLE_BIN` のみ使用）で Plain / PGO / `-DNDEBUG` / ASan+UBSan / TSan 全構成が `FAIL=0` で通過した。
- スイート内項目 `ORACLE_SPECIAL_PATH` として空白・記号を含む Oracle 実行パス（`tsume oracle;a$b!`）での `test_phase2b`（`assertions_checked=237`）・`test_phase2f`（`PASS=51 FAIL=0`）回帰試験を組み込み、通過を確認した（[oracle_special_path.log](logs/suite_ef486a4/oracle_special_path.log)）。

### 2.2 `R2`（`C-02` CLI `--verify-cert` / `--export-cert` 本実装）

- [src/kagero_tsume.cpp](../../src/kagero_tsume.cpp) `main()` に `--verify-cert <path> [--scope internal|core_v1] [--max-verify-nodes N] [--max-verify-bytes N]`（`DfPnSolver`/TT 非初期化、`0=VALID / 1=INVALID・破損JSON・読込失敗 / 2=UNKNOWN・引数不正`、STDOUT JSON 1 行出力）および `--export-cert <path> [--cert-kind mate|ub|lb|nomate] [--cert-bound N] [--force|--overwrite]`（`--sfen` 必須、`--unique` 併用禁止、`IndependentVerifier::verify(...) == VALID` 時のみ保存、既定上書き拒否 exit `2`、`--force` 時 `save_json_atomic`）を実装し、[docs/PHASE2_CONTRACTS.md](../PHASE2_CONTRACTS.md) §5 と整合させた。
- `tests/test_cli_args.py` は全正常・異常ケースを検証し、スイート内 `--skip-self-test` 実行で **78/78 PASSED**（[cli_args.log](logs/suite_ef486a4/cli_args.log)）、`--self-test`（52/52）は `BUILD_PLAIN`・`BUILD_PGO`・`BUILD_NDEBUG` で確認済みである。

### 2.3 `R3` & `P2-01`（`C-03` 安全ガード・純粋探索 `strict_claim` 統一・証明期限・`NO_MATE`・履歴対プローブ）

- [src/kagero_tsume.cpp](../../src/kagero_tsume.cpp) に `c03_minimal_safe_guard.patch` の 3 点および `!cfg.verify_proof && (cfg.generate_proof_cert || cfg.generate_shortest_proof)` の入口 fail-closed ガードを実装した。さらに Codex `P2-01` 指摘を受け、`DfPnSolver::solve()` の全 5 `return` 経路を単一 `finalize()` へ統合し、`!cfg.verify_proof && !cfg.generate_proof_cert && !cfg.generate_shortest_proof`（純粋探索）では `MATE` **および `NO_MATE`** の双方で `res.verified = false`, `res.strict_claim = "unverified_search_only"`、探索打切り・無効局面の `UNKNOWN` では `res.strict_claim = "unknown"` となることを全戻り経路で保証した。
- [tools/stage_c/probe_c03_ghi_and_verify.cpp](../../tools/stage_c/probe_c03_ghi_and_verify.cpp)（Section 1〜7、`assertions_checked=164`、Plain / ASan+UBSan 全通過：[c03_probe.log](logs/suite_ef486a4/c03_probe.log)）にて、上記に加えて純粋探索 `NO_MATE` 2 局面での `"unverified_search_only"` 返却、純粋探索中断 5 経路（手番 `w` / `external_stop` / `force_deadline_expired` / `max_nodes=1` / `max_depth=1`）での `"unknown"` 維持、証明期限超過時の外部非認証、`NO_MATE` 証明経路、および正当な異なる履歴対の検証一致・履歴依存性を確認した。

### 2.4 `R4` & `R5`（`CDX-01`〜`CDX-05`）・`P2-02`（証明書結合・`solve`/`shortest` 状態完全分離）

| 指摘 ID | 実装内容 | 検証結果（[cdx_neg_tests.log](logs/suite_ef486a4/cdx_neg_tests.log), [repro_lock.log](logs/suite_ef486a4/repro_lock.log)） |
|---|---|---|
| `CDX-01` | [verify_repro_lock.py](../../tools/stage_c/verify_repro_lock.py) でロック外に `EXPECTED_COMPONENTS_MANIFEST_SHA256`（`f00b861c601ea8441ab46914be27df221937726620831983a23438d94979c3ea`）と各構成件数を固定し、ファイル／コンポーネント欠落時に `exit=2` | 負試験 2 件（ファイル削除・構成削除）ともに `exit=2`、正規ロックは 6 構成・173 ファイル不整合 0 |
| `CDX-02` | [run_stage_c_suite.py](../../tools/stage_c/run_stage_c_suite.py) で空 `--items`・空トークン（`","`, `"D27,"`）・未知項目・結果欠落を `exit=2` で拒否 | 負試験 5 件（`""`, `"   "`, `",,, "`, `"D27,"`, `"NO_SUCH_ITEM"`）すべて `exit=2` |
| `CDX-03` | `run_stage_c_suite.py` で `[TEST_SUMMARY]`・`assertions_checked >= MIN`・`Summary: 52/52 passed`・`test_cli_args: N/N PASSED` 等を厳格検査 | 負試験（空出力・`Summary:` 欠落モック）すべて非 0 失敗 |
| `CDX-04` | [run_35_mutations.py](../../tools/stage_c/run_35_mutations.py) の `run_bin()` でランナー終了コード対 `status` 一致（`VALID=0 / INVALID=1 / UNKNOWN=2`）と厳格 JSON 形式・タイムアウトを検査し、異常終了を `CRASH`/`TIMEOUT` として `KILLED` から分離 | 負試験 3 件（`exit 42`, `timeout=1`, `VALID`+`exit 1` 不一致）を `CRASH`/`TIMEOUT` 判定。実 35 変異は **35/35 KILLED (`CRASH=0, TIMEOUT=0, INVALID=0, SURVIVED=0`)**（[mutations_35.log](logs/suite_ef486a4/mutations_35.log)） |
| `CDX-05` & **`P2-02`** | `D27`・`D35` の `solve`/`shortest` 両方で `--export-cert` + `--verify-cert` を実行し、`verify_exported_cert_binding()` により JSON の `defender_hand_mode=="remaining"`, `attacker=="black"`, `ExactBoardKey` 正規一致（攻方手駒順・補完受方持駒正規化）, `initial_history_moves==[]`, `certificate_kind`（`mate` / `value_upper_bound`）, `claim`, `bound_plies`, `--verify-cert` `VALID/NONE` ＆ `proven_upper_bound==探索手数` を照合 | `D27`: `mate_status=PASS`, `shortest_status=PASS`, `plies=27`, `cert_binding=OK`（[deep_D27.log](logs/suite_ef486a4/deep_D27.log)）。`P2-02` 負試験 5 件（別局面 UB=3・手数不一致・shortest 別局面・非空初期履歴・`D35` 未証明最短性 `UNKNOWN`）全通過 |
| **`CDX P2 状態独立化`** | `run_stage_c_suite.py` から共有フラグ（`any_timeout`, `mate_ok` 等）を排除し、`solve` (`mate_status` + `modes.solve`) と `shortest` (`shortest_status` + `modes.shortest`) の状態・終了コード・証明書検証結果を完全分離。手数整合性違反（`shortest_plies > solve_plies`）時は **`mate_status` を上書きせず** `shortest_status=FAIL`＋`consistency_error` を記録し、`aggregate_deep_statuses()` で `FAIL > TIMEOUT > UNKNOWN > PASS` 集約（`UNKNOWN` 終了コード・契約不変） | 4×4 集約行列 16 通り＋非対称モック全 17 件（`solve=PASS/shortest=TIMEOUT` 等の片側失敗・片側タイムアウト含む）＋手数矛盾（`31 vs 33` で `mate_status=PASS`, `shortest_status=FAIL`）＝計 **52 項目全通過**。旧実装 `7eed070` へ新規負試験を再注入した比較では `OLD_IMPL_REINJECTION_RC=1` で意図どおり失敗し（[old_impl_reinjection.log](logs/suite_p2_sep/old_impl_reinjection.log)）、修正前後 5 シナリオの独立性改善を実測確認（[before_after_sep.log](logs/suite_p2_sep/before_after_sep.log)） |
| **`D35`** / `R4` (`D59`) | `D35`: `solve` は `MATE (plies=33, claim=strict_mate_upper_bound)` かつ `mate` 証明書 `VALID (proven_upper_bound=33)`、`shortest` は `MATE (plies=31, shortest=NO, claim=strict_mate_upper_bound)` かつ `value_upper_bound` 証明書 `VALID (proven_upper_bound=31)`。`D59`: `UNKNOWN (reason=node_limit, exit=0)` | `D35`: **`mate_status=PASS`, `shortest_status=UNKNOWN`**（全体 **`UNKNOWN`**、[deep_D35.log](logs/suite_ef486a4/deep_D35.log)）。`D59`: `UNKNOWN (node_limit)`（[deep_D59.log](logs/suite_ef486a4/deep_D59.log)） |

---

## 3. 独立追試スイート結果（`ef486a45519843b8754c59c3f961a8a40dd08132` `git archive`、全 33 項目）

集計: **`PASS=31`, `FAIL=0`, `UNKNOWN=2` (`D35`, `D59`), `TIMEOUT=0`, `SKIP=0`, `NOT_RUN=0`**（[summary.json](logs/suite_ef486a4/summary.json)）。`UNKNOWN`・`TIMEOUT`・`SKIP`・未実行を `PASS` に含めない方針どおり、`D35`（最短性未証明）および `D59`（ノード上限未達）は `UNKNOWN` として分離記録している。

| 項目 ID | 状態 | 実測内容（AGY 自己実行結果） |
|---|---|---|
| `REPRO_LOCK` | **PASS** | `verify_repro_lock`: 6 コンポーネント 173 ファイル SHA-256 一致・不整合 0（`rulings=033d1079` 固定点での全 33 項目再実行） |
| `CLI_ARGS` | **PASS** | `test_cli_args.py --skip-self-test`: **78/78 PASSED**（R2 `--verify-cert` / `--export-cert` + R5 契約網羅） |
| `BUILD_PLAIN` | **PASS** | `--self-test` 52/52 + Phase 2A..2F（`assertions={'2a': 179, '2b': 237, '2c': 44, '2d': 81, '2e': 36, '2f': 51}`） |
| `BUILD_PGO` | **PASS** | `make pgo` + `--self-test` 52/52 + テスト別 PGO プロファイル Phase 2A..2F（`assertions={'2a': 179, '2b': 237, '2c': 44, '2d': 81, '2e': 36, '2f': 51}`、[build_pgo.log](logs/suite_ef486a4/build_pgo.log)） |
| `BUILD_NDEBUG` | **PASS** | `-DNDEBUG --self-test` 52/52 + Phase 2A..2F 全検査件数一致（`2a:179, 2b:237, 2c:44, 2d:81, 2e:36, 2f:51`）+ 誤結果注入 (`exit=1`) |
| `ORACLE_SPECIAL_PATH` | **PASS** | `KAGERO_ORACLE_BIN=".../spaced dir/tsume oracle;a$b!"` で Phase 2B (`237`)・Phase 2F (`51`) 全通過（[oracle_special_path.log](logs/suite_ef486a4/oracle_special_path.log)） |
| `SAN_ASAN_UBSAN` | **PASS** | Phase 2A〜2F ASan+UBSan 全通過 |
| `SAN_TSAN` | **PASS** | Phase 2A〜2F TSan 全通過 |
| `STRESS_4T_8T` | **PASS** | `tsan_stress_verified`（1T/4T/8T × 6 局面 × 2 ラウンド = 36 実行、Plain / ASan+UBSan / TSan 全通過） |
| `CERT_REPRO` | **PASS** | `cert_repro_updated` Plain + ASan+UBSan 全通過（`assertions_checked=66`） |
| `C03_PROBE` | **PASS** | `probe_c03_ghi_and_verify` Plain + ASan+UBSan 全通過（`assertions_checked=164`、P2-01 `NO_MATE`/`UNKNOWN` 全戻り経路含む） |
| `MUTATIONS_35` | **PASS** | 全 35 変異 **35/35 KILLED**（`SURVIVED=0, INVALID=0, CRASH=0, TIMEOUT=0, NOT_RUN=0`） |
| `CDX_NEG_TESTS` | **PASS** | `test_cdx_negative_cases`: **52/52 ALL PASSED**（`CDX-01..05` 13 件 + `P2-02` 5 件 + 状態分離/手数整合性/4×4 優先順位行列 34 検証） |
| `AGY-03`, `04`, `06`, `10`, `11` | **PASS** | `probe_agy_rulings` 各 ID 個別通過（`AGY-04`/`11` は制約明示のうえ分離課題継続） |
| `AGY-12` | **PASS** | `lean KageroPhase2.lean` exit=0, `sorry`/独自公理 0（C++ refinement は `PO-01`/`PO-02` として分離継続） |
| `RULING-01` .. `RULING-10` | **PASS** | `probe_agy_rulings` 全 10 ID 個別通過 |
| `D27` | **PASS** | `mate_status=PASS`, `shortest_status=PASS`, `solve`: MATE plies=27 `cert_status=VALID` (`cert_binding=OK`, `460.5ms`) / `shortest`: MATE plies=27 `shortest=YES` `claim=strict_mate_exact` `cert_status=VALID` (`cert_binding=OK`, `345.3ms`) |
| **`D35`** | **`UNKNOWN`** | **`mate_status=PASS`, `shortest_status=UNKNOWN`**: `solve` MATE plies=33 `cert_status=VALID` (`cert_binding=OK`, `4576.6ms`) / `shortest` MATE plies=31 **`shortest=NO` `claim=strict_mate_upper_bound`** `cert_status=VALID` (`cert_binding=OK`, `nodes=3,000,000`, `4153.0ms`) |
| `D43` | **PASS** | `mate_status=PASS`, `shortest_status=PASS`: `solve` MATE plies=55 (`96,714` nodes, `2848.9ms`) / `shortest` MATE plies=49 `shortest=YES` `claim=strict_mate_exact` (`1,036,491` nodes, `1050.1ms`)（注：`D43` は現行スイート仕様上、探索検証のみで証明書生成・検証対象外、`cert_status=null`） |
| **`D59`** | **`UNKNOWN`** | `mate_status=UNKNOWN`, `shortest_status=UNKNOWN`: `solve` (`2669.1ms`) / `shortest` (`2670.5ms`) とも `UNKNOWN (reason=node_limit)` `nodes=3,000,000`, `exit=0` |

---

## 4. 残存証明義務・裁定確定状況・状態区分

1. **実装・AGY 自己検証および Codex 技術再監査済み（`R1`〜`R6`、`P2-01`、`P2-02`、`CDX P2` 状態独立化）**:
   - `git archive ef486a45519843b8754c59c3f961a8a40dd08132` 隔離環境にて AGY 側の全 33 項目自己再検証を完了し（[logs/suite_ef486a4/summary.json](logs/suite_ef486a4/summary.json)：**PASS 31 / UNKNOWN 2 (`D35`, `D59`) / FAIL 0 / exit 0**、再現性ロック `173/173`、負試験 `52/52`、CLI `78/78`、変異 `35/35 KILLED`）、Codex 独立再監査（`ef486a45519843b8754c59c3f961a8a40dd08132`）の結果とも全項目一致している。なお、本報告書・生ログアーカイブコミットはコード・テスト・ツール・ロック・裁定正本に対する差分を持たない。
   - **ホスト固有パス 0 件の対象範囲**: ソース・テスト・検証ツール・ロック定義・裁定正本（`src/`, `tests/`, `tools/stage_c/`, `STAGE_C_REPRODUCIBILITY_LOCK.json`, `STAGE_C_FINAL_RULINGS.md`, `STAGE_C_RULING_LEDGER.md`, 本書）にはホスト固有パスを含まない（`docs/stage_c_remediation/logs/` 配下の生ログのみ実行時コマンド・ツール経路を記録）。
2. **GMN-00 裁定確定済み（`D35` 最短性 `shortest_status=UNKNOWN` の扱い：`R6`）**:
   - **`D35` 裁定状態**: **`RULED`**（[STAGE_C_FINAL_RULINGS.md](STAGE_C_FINAL_RULINGS.md) `R6`、[STAGE_C_RULING_LEDGER.md](STAGE_C_RULING_LEDGER.md)、コミット `d525b4d4b1f44d6b4e6a94fccc911830468f6708`）。
   - `D35` は `solve`（`plies=33`）・`shortest`（`plies=31`）ともに `MATE` および独立検証済み証明書（`mate` / `value_upper_bound`）が `VALID`・`cert_binding=OK` を満たしており（`mate_status=PASS`）、31 手未満の下界のみが 300 万ノード上限で未証明（`shortest=NO`, `claim=strict_mate_upper_bound`, `shortest_status=UNKNOWN`）であるため、`D59`（`R4`）と同様に探索性能課題（`PO-06`）へ分離し、非誤昇格 fail-closed・`summary.json` 上 `UNKNOWN` 維持を受入条件として正式承認済みである。
3. **継続分離事項（Post-Stage D 追跡義務：[STAGE_C_FINAL_RULINGS.md](STAGE_C_FINAL_RULINGS.md) 記載）**:
   - `PO-01` / `PO-02` (`AGY-12`), `PO-03` (`C-03`), `PO-04` (`AGY-11`), `PO-05` (`AGY-04`), `PO-06` (`R4` / `R6`: `D59`・`D35` 性能)。
4. **環境制約により未実施**:
   - Apple Silicon macOS 環境のため **LeakSanitizer (LSan)** 単体検証は未実施（ASan+UBSan+TSan の 3 ビルド全通過で代替）。
5. **最終承認待ち**:
   - 上記文書整合および GMN-00 `R6` 正式裁定の正本確認をもって、Codex（CDX）による Stage C 最終判定（`APPROVE`）を待つ（承認まで Stage C HOLD / Stage D NO-GO を維持）。

---

## 5. Codex（CDX）向け独立再監査手順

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

# 2. 全 33 項目隔離スイート一括独立再実行（BUILD_PGO 2A-2F / ORACLE_SPECIAL_PATH / CDX_NEG_TESTS 52項目・4×4状態行列・手数整合性違反 / D27・D35 証明書照合含む）
python3 "$KT_REPO/tools/stage_c/run_stage_c_suite.py" \
  --kt-repo "$KT_REPO" --kt-commit "$KT_SHA" \
  --oracle-repo "$ORACLE_REPO" \
  --adv-repo "$ADV_REPO" \
  --items all --out-dir "$OUT"
```
