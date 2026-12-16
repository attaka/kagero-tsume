# Stage C 独立最終監査 先行修正報告書（方針 B）

> **総合ステータス**: **Stage C HOLD 維持 / Stage D NO-GO 維持**
> 本書に記載された実行結果は **AGY 側による修正および自己検証結果**であり、Codex（独立品質検証）の正式再監査および GMN-00 の `C-01`・`C-02`・`C-03` 正式裁定に代わるものではない。

---

## 1. 基準コミット・作業境界・変更履歴

| 項目 | 識別子・値 |
|---|---|
| 基準 RC (`integrate/phase2-rc-candidate`) | `9c5b6bf6d669b761684af6de2a9eb8b6aee5f8b1`（未変更） |
| Stage C 独立監査基準 (`audit/stage-c-independent`) | `fe3c4cab02776cfa9f91ca4d368b688d4f8da548`（未変更） |
| Oracle 固定 SHA | `22f8c05751878d9e8d7901675fa65cbfeb981ff2` |
| 61件データセット固定 SHA | `409d58efa74bbc1add999fde2584ae417834ca6a` |
| 並列ストレス参照 SHA | `f09efea93c1b7c9ca6bc5163390de06df76253c9` |
| 修正ブランチ | `fix/stage-c-audit-remediation`（隔離ワークツリー上で作成） |
| 検証対象コード SHA（全30項目スイート実行点） | `adc186edf29117d9ad35ce00e47a3f2ffb81e468` |
| 不変対象 | `main` (`f986517...`), `src/proof/*`, `formal/*`, 凍結仕様書群, 既存テスト期待値（0 行変更） |

### アトミックコミット一覧

| 順 | SHA | 内容 | 対応課題 |
|---|---|---|---|
| 1 | `94489d8eabb14258ec47af786107b4dce911b806` | CLI 異常入力 fail-closed 化 (`main()` のみ) + `tests/test_cli_args.py` | `C-02`（異常系） |
| 2 | `dd9c2c7ab68ee0305a6dab5ff4c7d8483dab740d` | `NDEBUG` 不感化 (`test_assert.hpp` + Phase 2A〜2F) & ホスト絶対パス除去 | `C-04` (`NDEBUG`), `C-05` |
| 3 | `0647ece3e04141c03e81ff0832f70eddbbd82aad` | `M01` 意味論修復 & 隔離 35 変異テストハーネス | `C-04`（変異テスト） |
| 4 | `0463da548c92d36601751ae0f3f45e86b7a51e4c` | 非循環再現ロック・63 ケース和集合差分台帳 | `C-05`（再現ロック）, `C-01`（台帳） |
| 5 | `eb090c0b62e0ddab86a4ee41e94ab32035525fa0` | 項目 ID 単位独立追試スイート & 期待判定自動照合並列ストレス | `C-06` |
| 6 | `3dc8107eb44de1dcf27a4e4ee78a9624489a5316` | C-03 アルゴリズム深掘り調査報告書・プローブ・未適用安全ガードパッチ | `C-03` |
| 7 | `adc186edf29117d9ad35ce00e47a3f2ffb81e468` | `AGY-12` Lean ブロックコメント `sorry` 誤検出修正 | `C-06` |
| 8 | *(本コミット)* | 本報告書・GMN-00 裁定台帳・全生ログ（コード無変更） | `C-01..C-06` 文書化 |

---

## 2. 修正前後の比較（実測）

### 2.1 CLI 異常系 (`C-02`)

| コマンド / 条件 | 修正前 (`9c5b6bf`) | 修正後 (`adc186e`) |
|---|---|---|
| `--verify-cert nonexistent.json` | Usage 表示して `exit=0` | 未実装明示エラー + `exit=2` |
| `--export-cert out.json` / `--unknown-flag` | Usage 表示して `exit=0` | エラー表示 + `exit=2` |
| `--nodes abc` / `--nodes -5` / `--nodes 0` / `--time-ms nan` | `stoull`/`stod` 例外または無言無視 | 明示エラー + `exit=2` |
| `--unique --eval` / `--unique --sakui-mode` | `--eval`/`--sakui-mode` 無言スキップで `exit=0` | 矛盾指定エラー + `exit=2` |
| `--help` / `-h` / 引数なし | Usage 表示 + `exit=0` | 正常ヘルプ表示 + `exit=0`（余剰引数時は `exit=2`） |
| `tests/test_cli_args.py` 全 55 件 (`self-test` 含む) | 異常系失敗 | **55/55 PASSED**（スイート内 `--skip-self-test` 時 **54/54 PASSED**） |

### 2.2 `NDEBUG` 下の Phase 2A〜2F テスト健全性 (`C-04` / `C-05`)

| スイート | 修正前 `-DNDEBUG` (`9c5b6bf`) | 修正後 Plain (`-O2`) | 修正後 `-DNDEBUG` (`-O2 -DNDEBUG`) | 誤結果注入時 (Plain / NDEBUG) |
|---|---|---|---|---|
| `test_phase2a` | `-Werror` でコンパイル失敗 / 無し時は 0 検査で `ALL PASSED` | `assertions_checked=179` PASS | `assertions_checked=179` PASS | 両方 `exit=1` |
| `test_phase2b` | `assert()` 検査消失のまま `exit=0` | `assertions_checked=153` PASS | `assertions_checked=153` PASS | 環境変数欠落時 `exit=1` |
| `test_phase2c` | `-Werror` 失敗 / 無し時 **`PASS=15 FAIL=11`** | `assertions_checked=44 pass=26 fail=0` | `assertions_checked=44 pass=26 fail=0` | KAGERO_TEST_REQUIRE 統一 |
| `test_phase2d` | `-Werror` 失敗 / 無し時 **`PASS=39 FAIL=8`** | `assertions_checked=81 pass=48 fail=0` | `assertions_checked=81 pass=48 fail=0` | 両方 `exit=1` |
| `test_phase2e` | `-Werror` 失敗 / 無し時 **`PASS=16 FAIL=6`** | `assertions_checked=36 pass=22 fail=0` | `assertions_checked=36 pass=22 fail=0` | KAGERO_TEST_REQUIRE 統一 |
| `test_phase2f` | Oracle 欠落時に無言 `return` で `PASS=49 FAIL=0` (`popen` 使用) | `assertions_checked=51 pass=51 fail=0` (`pipe/execv`) | `assertions_checked=51 pass=51 fail=0` (`pipe/execv`) | 両方 `exit=1` / 環境欠落時 `exit=1` |

- 空白・記号を含む Oracle 実行パス（`.../spaced dir/tsume oracle;a$b!`）での回帰は `test_phase2b` (`exit=0`)・`test_phase2f` (`PASS=51 FAIL=0`, `exit=0`) ともに通過（[spaced_oracle.log](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/logs/spaced_oracle.log)）。
- 既存の意図的期待値への変更・緩和は 0 件（`test_phase2f` が +2 件 `PASS=51` になったのは従来無言スキップしていた Oracle 比較 2 局面の `pipe`/`fork` 検査を `check()` 計上に含めた結果であり既存期待値は不変）。

---

## 3. 全 35 変異テスト修復と実測結果 (`C-04`)

### 3.1 `M01` 旧経路 ⇔ 現行経路（AGY-13）の意味論的対応

`9c5b6bf`（AGY-13 統合後）では [src/proof/verifier.cpp](file:///Users/ataka/kagero-tsume-stage-c-fix/src/proof/verifier.cpp) の合法手生成が全疑似合法手走査から 3 系統（一般合法手 `generate_shogi_legal_moves_impl`、王手回避 `process_evasions_impl`、王手生成 `generate_legal_checks`）の特化生成へ刷新されたため、旧 単一行置換 2 件が注入不一致となっていた。

1. **`M01_SKIP_SELF_CHECK`**（旧 `if (is_in_check(nk, k.turn)) continue;` の再現）:
   - 旧実装では `generate_legal_checks` / `generate_legal_evasions` / `generate_shogi_legal_moves` の共通フィルタが自玉放置を一律除外していた。
   - [run_35_mutations.py](file:///Users/ataka/kagero-tsume-stage-c-fix/tools/stage_c/run_35_mutations.py) では、現行 `src/proof/verifier.cpp` 内の **全 3 系統・計 8 箇所すべての自玉王手放置ガード**（`:341`, `:396`, `:474`, `:515`, `:525`, `:742`, `:783`, `:791`）がすべて一意に一致した場合のみ同時に無効化（`mode="all"`、1 箇所でも欠ければ即 `INVALID`）。元の意味論と 100% 同等に自玉王手放置を全経路で許容する。
2. **`M01_SKIP_CHECK_OBLIGATION`**（旧 `if (!is_in_check(nk, def)) continue;` の再現）:
   - 旧実装で王手義務を外すと「自玉放置なし・二歩なし・行き所なし・打ち歩詰め禁止のすべての合法手」を生成するのと同値であった。
   - [run_35_mutations.py](file:///Users/ataka/kagero-tsume-stage-c-fix/tools/stage_c/run_35_mutations.py) では `generate_legal_checks` 先頭で `enemy_ksq < 0` 判定後に `generate_shogi_legal_moves_impl(k, r, 4)` を直接返すように置換し、自玉王手・打ち歩詰め等の規則を保持したまま王手義務のみを除去した。

### 3.2 全 35 変異実測結果（`adc186e`, `409d58ef` 隔離アーカイブ実行）

- 集計: **Total=35 / `KILLED=35` / `SURVIVED=0` / `INVALID=0` / `NOT_RUN=0`**（修正前 `9c5b6bf` は `33 KILLED / 2 UNVERIFIABLE`）。生ログ: [mutations_35.log](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/logs/suite_adc186e/mutations_35.log)。

| # | Mutant ID | Result | 検出キラー (変異後出力 vs 期待出力) |
|---|---|---|---|
| 1 | `M01_SKIP_UCHIFUZUME` | **KILLED** | `ADV-02A` (`VALID/NONE` vs `INVALID/ILLEGAL_MOVE`) |
| 2 | `M01_SKIP_SELF_CHECK` | **KILLED** | `ADV-07D` (`INVALID/MISSING_BRANCH` vs `INVALID/ILLEGAL_MOVE`, 8 sites) |
| 3 | `M01_SKIP_CHECK_OBLIGATION` | **KILLED** | `ADV-02F` (`INVALID/INVALID_TERMINAL` vs `INVALID/ILLEGAL_MOVE`) |
| 4 | `M02_SKIP_MISSING_EVASION` | **KILLED** | `ADV-01A` (`VALID/NONE` vs `INVALID/MISSING_BRANCH`) |
| 5 | `M02_SKIP_MISSING_CHECK` | **KILLED** | `ADV-01C` (`VALID/NONE` vs `INVALID/MISSING_BRANCH`) |
| 6 | `M02_ALLOW_DUP_BRANCH` | **KILLED** | `ADV-01D` (`VALID/NONE` vs `INVALID/EXTRA_OR_DUPLICATE_BRANCH`) |
| 7 | `M02_ALLOW_EMPTY_ATTACK_ALL` | **KILLED** | `ADV-01F` (`INVALID/INVALID_TERMINAL` vs `INVALID/MISSING_BRANCH`) |
| 8 | `M03_SKIP_PIECE_CONSERVATION` | **KILLED** | `ADV-11J` (`VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN`) |
| 9 | `M04_SKIP_MATE_REVISIT` | **KILLED** | `ADV-05A` (`VALID/NONE` vs `INVALID/HISTORY_REVISIT`) |
| 10 | `M04_IGNORE_PREFIX_HIST` | **KILLED** | `ADV-05D` (`INVALID/ILLEGAL_MOVE` vs `INVALID/HISTORY_REVISIT`) |
| 11 | `M04_SKIP_PATH_DEP_CHECK` | **KILLED** | `ADV-05B` (`VALID/NONE` vs `INVALID/PATH_DEPENDENT_SHARING`) |
| 12 | `M05_SKIP_CYCLE_MATE` | **KILLED** | `ADV-09A` (`VALID/NONE` vs `INVALID/CYCLE_DETECTED`) |
| 13 | `M05_SKIP_CYCLE_LB` | **KILLED** | `ADV-09B` (`VALID/NONE` vs `INVALID/CYCLE_DETECTED`) |
| 14 | `M05_SKIP_UNREACHABLE` | **KILLED** | `ADV-09C` (`VALID/NONE` vs `INVALID/UNREACHABLE_NODE`) |
| 15 | `M06_BOARD_ONLY_KEY` | **KILLED** | `ADV-04A` (`VALID/NONE` vs `INVALID/STATE_MISMATCH`) |
| 16 | `M06_SKIP_STATE_MISMATCH` | **KILLED** | `ADV-04A` (`VALID/NONE` vs `INVALID/STATE_MISMATCH`) |
| 17 | `M06_INFERIOR_HAND_AS_REP` | **KILLED** | `ADV-06C` (`VALID/NONE` vs `INVALID/INVALID_TERMINAL`) |
| 18 | `M07_ALLOW_OVERFLOW_U32` | **KILLED** | `ADV-11H` (`VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN`) |
| 19 | `M07_ALLOW_NEGATIVE_BOUND` | **KILLED** | `ADV-11K` (`VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN`) |
| 20 | `M08_SKIP_UB_CHECK` | **KILLED** | `ADV-04C` (`VALID/NONE` vs `INVALID/BOUND_VIOLATION`) |
| 21 | `M08_SKIP_LB_CHECK` | **KILLED** | `ADV-08C` (`VALID/NONE` vs `INVALID/BOUND_VIOLATION`) |
| 22 | `M09_IGNORE_VERSION` | **KILLED** | `NAT-07` (`INVALID/MALFORMED_HEADER_OR_SFEN` vs `UNKNOWN/UNSUPPORTED_FORMAT_VERSION`) |
| 23 | `M09_IGNORE_CLAIM` | **KILLED** | `ADV-11B` (`VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN`) |
| 24 | `M09_IGNORE_KING_MODE` | **KILLED** | `ADV-11C` (`VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN`) |
| 25 | `M09_ALLOW_FORBIDDEN_KIND` | **KILLED** | `ADV-03A` (`VALID/NONE` vs `INVALID/FORBIDDEN_NODE_KIND`) |
| 26 | `M09_IGNORE_DUP_NODE_ID` | **KILLED** | `ADV-11G` (`INVALID/INVALID_TERMINAL` vs `INVALID/MALFORMED_HEADER_OR_SFEN`) |
| 27 | `M09_IGNORE_BUDGET` | **KILLED** | `ADV-10A` (`VALID/NONE` vs `UNKNOWN/VERIFY_NODE_LIMIT`) |
| 28 | `M10_SKIP_BE_NOT_MATED` | **KILLED** | `NAT-BE-01` (`VALID/NONE` vs `INVALID/INVALID_TERMINAL`) |
| 29 | `M10_SKIP_BE_TERM_ORDER` | **KILLED** | `NAT-BE-01` (`VALID/NONE` vs `INVALID/INVALID_TERMINAL`) |
| 30 | `M11_SKIP_EVAL_ORDER_VER_FIRST` | **KILLED** | `NAT-07` (`INVALID/MALFORMED_HEADER_OR_SFEN` vs `UNKNOWN/UNSUPPORTED_FORMAT_VERSION`) |
| 31 | `M11_SKIP_UNKNOWN_FIELD_REJECT` | **KILLED** | `NAT-04` (`VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN`) |
| 32 | `M12_SKIP_CORE_V1_EMPTY_HIST` | **KILLED** | `NAT-09-COREV1` (`VALID/NONE` vs `UNKNOWN/UNSUPPORTED_PROFILE`) |
| 33 | `M12_CONFLATE_PSTART_ATTACKER` | **KILLED** | `NAT-09` (`INVALID/MALFORMED_HEADER_OR_SFEN` vs `VALID/NONE`) |
| 34 | `M13_ALLOW_MISSING_HEADER_FIELDS` | **KILLED** | `NAT-03` (`VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN`) |
| 35 | `M13_ALLOW_MALFORMED_DAG_OR_JSON` | **KILLED** | `ADV-11D` (`VALID/NONE` vs `INVALID/NODE_ID_OUT_OF_RANGE`) |

---

## 4. 独立追試スイート結果（`adc186e` `git archive`、項目別）

集計: **`PASS=29`, `FAIL=0`, `UNKNOWN=1` (`D59`), `TIMEOUT=0`, `SKIP=0`, `NOT_RUN=0`**（[summary.json](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/logs/suite_adc186e/summary.json)）。`UNKNOWN`・`TIMEOUT`・`SKIP`・未実行を `PASS` に含めない方針どおり、`D59` は `UNKNOWN` として分離記録している。

| 項目 ID | 状態 | 実測内容（AGY 自己実行結果） |
|---|---|---|
| `REPRO_LOCK` | **PASS** | `verify_repro_lock`: 5 コンポーネント 171 ファイル SHA-256 一致・不整合 0 |
| `CLI_ARGS` | **PASS** | `test_cli_args.py --skip-self-test`: 54/54 PASSED（正常系 0、異常系 2/1） |
| `BUILD_PLAIN` | **PASS** | `--self-test` 52/52 + Phase 2A..2F (`assertions=[179,153,44,81,36,51]`) |
| `BUILD_PGO` | **PASS** | `make pgo` + `--self-test` 52/52 |
| `BUILD_NDEBUG` | **PASS** | `-DNDEBUG --self-test` 52/52 + Phase 2A..2F（Plain と全検査件数一致）+ 誤結果注入 (`exit=1`) |
| `SAN_ASAN_UBSAN` | **PASS** | Phase 2A〜2F ASan+UBSan 全通過 |
| `SAN_TSAN` | **PASS** | Phase 2A〜2F TSan 全通過 |
| `STRESS_4T_8T` | **PASS** | `tsan_stress_verified`（1T/4T/8T × 6 局面 × 2 ラウンド = 36 実行、Plain / ASan+UBSan / TSan 全通過、`MATE`/手数/最短性/独立検証 `VALID`、`NO_MATE` 検証 `VALID` を自動照合） |
| `CERT_REPRO` | **PASS** | `cert_repro_updated` Plain + ASan+UBSan 全通過（`assertions_checked=66`） |
| `MUTATIONS_35` | **PASS** | 全 35 変異 **35/35 KILLED** |
| `AGY-03`, `04`, `06`, `10`, `11` | **PASS** | `probe_agy_rulings` 各 ID 個別通過（`AGY-11` の BTT/USI 再設計は継続分離課題として明記） |
| `AGY-12` | **PASS** | `lean formal/KageroPhase2.lean` exit=0, `sorry`/独自公理 0（C++ refinement は GMN-00 裁定により分離継続） |
| `RULING-01` .. `RULING-10` | **PASS** | `probe_agy_rulings` 全 10 ID 個別通過 |
| `D27` | **PASS** | `solve`: MATE plies=27 nodes=6,000 / `shortest`: MATE plies=27 nodes=272,002 |
| `D35` | **PASS** | `solve`: MATE plies=33 nodes=265,686 / `shortest`: MATE plies=31 nodes=3,000,000 |
| `D43` | **PASS** | `solve`: MATE plies=55 nodes=96,714 / `shortest`: MATE plies=49 nodes=1,036,491 |
| **`D59`** | **`UNKNOWN`** | `solve`: `UNKNOWN` nodes=3,000,000 (2677.8ms) / `shortest`: `UNKNOWN` nodes=3,000,000 (2679.7ms)（上限到達、PASS 扱い禁止・正常 fail-closed） |

---

## 5. C-03 調査要旨・再現ロック・データセット差分台帳

- **C-03 調査報告書**: [C03_ALGORITHM_DEEP_INVESTIGATION.md](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/C03_ALGORITHM_DEEP_INVESTIGATION.md)（および未適用パッチ [c03_minimal_safe_guard.patch](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/patches/c03_minimal_safe_guard.patch)）。CLI / USI / `--self-test` は `verify_proof = true` 固定。C++ API の `verify_proof = false` では `strict_claim="unknown"`・`verified_max_plies=0` のまま `Verdict::MATE` を返し、`generate_shortest_proof=true` 併用時に `MALFORMED_HEADER_OR_SFEN` / `LB_ONLY` を返す実測を確認した。また TT の $\mathrm{Reach}(\Pi_p)$ 非交差未検査は空初期履歴下の反例未発見のみでは健全性証明とならず、TCB 境界（`verify_from_tt` + `IndependentVerifier`）前提で扱う必要がある。
- **再現ロック (`C-05`)**: [STAGE_C_REPRODUCIBILITY_LOCK.json](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/STAGE_C_REPRODUCIBILITY_LOCK.json)（非循環、`verify_repro_lock.py` で 171 ファイル一致検証済み、依存欠落時 exit=2）。
- **63 ケース差分台帳 (`C-01`/`C-05`)**: [DATASET_47_VS_61_DIFF_LEDGER.md](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/DATASET_47_VS_61_DIFF_LEDGER.md)（共通 45・47 のみ 2・61 のみ 16・`ADV-08D` 期待値差異および実測値・`ADV-11F` 内容更新を記録、期待値無改変）。

---

## 6. 状態別整理（修正済み／裁定待ち／未検証／独立再監査待ち）

1. **修正済み（AGY 側適用・AGY 自己検証済み）**:
   - `C-02` CLI 異常入力の非 0 終了 (`94489d8`)
   - `C-04` Phase 2A〜2F の `NDEBUG` 不感化・検査件数一致・誤結果注入失敗 (`dd9c2c7`)
   - `C-04` 全 35 変異の意味論的修復 (`M01_SKIP_SELF_CHECK`, `M01_SKIP_CHECK_OBLIGATION`) と 35/35 検出 (`0647ece`)
   - `C-05` 非循環再現ロック・テスト内ホスト絶対パス完全除去・欠落時明示失敗・空白/記号 Oracle パス 2B/2F 両通過 (`dd9c2c7`, `0463da5`)
   - `C-06` 項目別独立追試環境・期待判定照合付き 1T/4T/8T 並列ストレス (`eb090c0`, `adc186e`)
2. **裁定待ち（GMN-00 `PENDING_RULING`）**:
   - **`C-01`**, **`C-02`（`--verify-cert`/`--export-cert` 本実装要否）**, **`C-03`** → 詳細は [STAGE_C_RULING_LEDGER.md](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/STAGE_C_RULING_LEDGER.md)。
3. **未検証・継続分離**:
   - Apple Silicon macOS 環境のため **LeakSanitizer (LSan)** 単体検証は未実施（既存 GMN-00 裁定により ASan+UBSan+TSan で代替運用中、Linux CI 等での LSan 補完は未検証）。
   - `61` 件版データセット全件（特に `409d58ef` 側 `ADV-08D` 期待値と非共通 16 件の `test_phase2b` 統合）は `C-01` 裁定待ちのため未実施。
   - `AGY-04` 移動合ショートカット禁止・`AGY-11` BTT/USI 履歴引き渡し・`AGY-12` Lean⇔C++ refinement は既存 GMN-00 裁定どおり post-`main` 課題として分離継続。
4. **独立再監査待ち**:
   - Codex による `fix/stage-c-audit-remediation` 固定 SHA 上の全項目独立再実行・独立受入判定。

---

## 7. Codex（CDX）向け独立再監査手順

すべてのコマンドは固定 SHA の `git archive` から隔離実行でき、ホスト固有パスに依存しない。変数に固定リポジトリパス・確定コミット SHA を指定して実行すること。

```bash
# 例: <KT_REPO>, <ORACLE_REPO>, <ADV_REPO> に手元のチェックアウト／ミラーを指定
KT_REPO="<KT_REPO>"
KT_SHA=$(git -C "$KT_REPO" rev-parse fix/stage-c-audit-remediation)
ORACLE_REPO="<ORACLE_REPO>"
ADV_REPO="<ADV_REPO>"
OUT=/tmp/cdx_stage_c_reaudit

# 1. 再現ロック検証（171 外部固定ファイル一致確認）
python3 "$KT_REPO/tools/stage_c/verify_repro_lock.py" \
  --lock "$KT_REPO/docs/stage_c_remediation/STAGE_C_REPRODUCIBILITY_LOCK.json" \
  --kt-repo "$KT_REPO" --oracle-repo "$ORACLE_REPO" --adv-repo "$ADV_REPO"

# 2. 全 30 項目隔離スイート一括独立再実行（git archive のみ使用）
python3 "$KT_REPO/tools/stage_c/run_stage_c_suite.py" \
  --kt-repo "$KT_REPO" --kt-commit "$KT_SHA" \
  --oracle-repo "$ORACLE_REPO" \
  --adv-repo "$ADV_REPO" \
  --items all --out-dir "$OUT"

# 個別項目のみ再実行する場合の例:
# --items CLI_ARGS,BUILD_NDEBUG,MUTATIONS_35,STRESS_4T_8T,D27,D35,D43,D59
```
