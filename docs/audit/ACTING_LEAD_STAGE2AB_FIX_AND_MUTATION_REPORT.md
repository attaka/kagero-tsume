# 代理主任裁定・Stage 2A/2B 修正・拡張 35 変異体 C++ 実測・APPROVE/HOLD 不整合分析報告書

- **作成日**: 2026-12-16（JST）
- **作成担当**: GMN-03（代理主任・相互運用／適合性検証責任者）
- **引継先**: 主任 GMN-00（復帰時引継）および独立監査団（GMN-01 / GMN-02 / GMN-04）
- **基準コミット**: `a53d178`（TASK-19〜22 監査固定）→ 本修正コミット（`feat/phase2b-independent-verifier` 上に固定）
- **受入ステータス**: **Stage 2A / 2B ともに `HOLD`（独立再監査待ち・自己承認禁止）**

---

## 1. 代理主任による正式仕様裁定（項目 1・2）

### 1.1 `SatBound` 案 1 正式裁定と 4 系統完全整合（項目 1）
- **裁定内容**: `ValueLowerBoundCertificate` に対し **案 1（Option 1）** を正式採用した。
  - `BOUND_EXHAUSTED` 葉値 = `SatBound::zero()`（`Finite(0)`）
  - 玉方手番の `BOUND_EXHAUSTED` 葉に `¬IsMated`（`is_in_check(P, def) && Legal_def(P) != ∅`）検査を必須化（違反は `INVALID / INVALID_TERMINAL`）
  - ルート下界判定は包含境界 **`proven_lb(root) >= Finite(d)`**（`Finite(k) ⇔ L*(P) >= k + 1`、`oracle.cert.v1` 変換オフセット `0`）
- **正本仕様反映**:
  - `docs/PROOF_MODEL.md` §4.2：案 1 の意味論・包含境界・D1/D2 識別反例・`oracle.cert.v1` オフセット `0` を追記確定。
  - `docs/CERTIFICATE_FORMAT.md` §3.2：`ValueLowerBoundCertificate` に案 1 とオフセット `0` を明記。
  - `docs/PHASE2_FREEZE_READINESS.md` §2・§3：旧記述（`>= Finite(d + 1)` オフセット補遺）を全面解消。
- **4 系統整合状態**: **4 / 4（正本仕様・Lean `846f1f9`・独立オラクル `9ad2e9f`・C++ 実装）完全整合確立**。

### 1.2 `2B-01`（`path_dependent`）案 A 正式裁定と Fail-Closed 確認（項目 2）
- **裁定内容**: **`2B-01` 案 A** を正式採用し、`docs/CERTIFICATE_FORMAT.md` §3.1 および `src/proof/cert_json.cpp` へ反映した。
  - `value_lower_bound`: `path_dependent`（bool）を **必須**（欠落・非 bool は `INVALID / MALFORMED_HEADER_OR_SFEN`）。
  - `mate` / `value_upper_bound` / `no_mate`: `path_dependent` は **省略可（省略時は既定値 `false`、記載時は bool 厳格検証）**。
- **Fail-Closed 確認**: `verifier.cpp:874-894` が常に実依存集合 $\mathrm{Dep}(v)$ をボトムアップで独立再計算し、$\mathrm{Dep}(v) \neq \emptyset$ かつ `!path_dependent` または入次数 $> 1$ を `INVALID / PATH_DEPENDENT_SHARING` で拒否する。省略時 `false` は厳格側既定値であり、誤受理（False Accept）は構造上不可能である。
- **付随スキーマ是正**: `src/proof/cert_json.cpp` に残存していた `defender_hand_mode` 省略時の暗黙 `"remaining"` 補完を撤廃し、`docs/CERTIFICATE_FORMAT.md` §2 通り **必須フィールド**とした（併せて同梱 47 件データセットのうち旧形式のまま欠落していた 42 件へ `"defender_hand_mode": "remaining"` を明示付与）。

---

## 2. Stage 2A / 2B 実装修正と全テスト実測結果（項目 3・4）

### 2.1 Stage 2A 修正内容と 33 / 33 PASS 達成（項目 3）
| 欠陥 ID | 修正ファイル | 修正内容 |
|---|---|---|
| **`P2-01`** | `src/proof/types.hpp` | `validate_header_metadata` で `ProfileScope::CORE_V1` 下の非空 `initial_history_moves` を `UNKNOWN / UNSUPPORTED_PROFILE` で拒否 |
| **`P2-02` (`2A-01`)** | `src/proof/types.hpp` | `parse_sfen_checked` で `expected_attacker` と `expected_turn_override` を分離（`expected_turn_override` 指定時のみ手番一致を強制し、奇数長初期履歴の $P_{\text{start}}$ 誤拒否を解消） |
| **`P3-01`** | `src/proof/sat_bound.hpp` | `SatBound` を `class` 化し `kind_` / `value_` を `private` カプセル化（外部からの不変条件破壊をコンパイル時禁止） |
| **`P3-02`** | `src/proof/types.hpp` | SFEN 手番を小文字 `"b"` / `"w"` のみに厳格化（大文字 `"B"` / `"W"` を `INVALID` 拒否） |

- **回帰テスト追加**: `tests/test_phase2a.cpp` に `P2-02`（奇数長履歴・明示手番不一致）・`P3-02`（大文字手番）を追加。
- **GMN-04 独立監査スイート無改変実測（ASan/UBSan）**: `test_phase2a_independent_audit.cpp` → **`PASS=33 / FAIL=0`（33 / 33 完全合格）**。

### 2.2 Stage 2B 実測結果：生 JSON 10/10・`ADV-08D` 解消・`VerifyBudget` 分離検証（項目 4）
| スイート | 入力・実行条件 | 総件数 | 判定一致 | 失敗理由一致 | 備考 |
|---|---|---:|---:|---:|---|
| **`tests/test_phase2a.cpp`** | C++ API (ASan/UBSan) | — | ALL PASS | ALL PASS | クリーン |
| **`tests/test_phase2b.cpp`** | C++ ハーネス (ASan/UBSan) | 47+10+5+10 | **全件 PASS** | **全件 PASS** | `ADV-11I`, `ADV-11G`, `2B-01` 案 A 回帰追加済 |
| **GMN-04 `test_phase2a_independent_audit.cpp`** | C++ API 無改変 (ASan/UBSan) | 33 | **33 / 33** | — | `REG` 7/7, `MAT` 16/16, `SAT` 10/10 |
| **GMN-04 ネイティブ直接 10 件（`NAT-01..08`, `NAT-BE-01/02`）** | **無加工生 JSON（アダプタなし）** | 10 | **10 / 10** | **10 / 10** | `NAT-01`（`2B-01`）・`NAT-03`（`defender_hand_mode`）・D1/D2 全件完全一致 |
| **同梱 47 件（非注入 42 件）** | **無加工生 JSON（既定 `VerifyBudget`）** | 42 | **42 / 42** | **42 / 42** | 既定予算で全件完全一致 |
| **同梱 47 件（`VerifyBudget` 注入 5 件：`ADV-08D`, `ADV-10A..D`）** | `manifest.json` 予算注入（`test_phase2b`） | 5 | **5 / 5** | **5 / 5** | `ADV-08D` は `simulate_sat_bound_overflow: true` 注入により `UNKNOWN / VERIFY_BOUND_OVERFLOW` 一致（物理的に $2^{32}-1$ 節点 JSON が構築不能なため注入設計；非注入生 JSON では高さ 2 の DAG として `INVALID / BOUND_VIOLATION` となる挙動を明示分離。実際の `sat_add1(MAX_FINITE)` オーバーフローは `SAT-05` で無模擬検証済） |

---

## 3. C++ 検証器に対する拡張 35 変異体の実測結果（項目 5）

`stage2b_mutant_registry.json`（GMN-04 `be82218`）の **全 35 変異体**を、一時複製した C++ ソース（`src/proof/{board_key,sat_bound,types}.hpp`, `cert_json.cpp`, `verifier.cpp`）へ 1 件ずつ注入し、相対 `#include` を複製先へ向けた上で `clang++ -std=c++20` にてビルド・実行した。

### 3.1 集計サマリ（未検出・同値・コンパイル不能・未実測の厳格区別）

| 分類 | 件数 | 割合 | 該当変異体 |
|---|---:|---:|---|
| **KILLED（検出済）** | **34** | **97.1%**（有効変異体比 **34/34 = 100%**） | `M01`×3, `M02`×4, `M03`×1, `M04`×3, `M05`×3, `M06`×3, `M07`×2, `M08`×2, `M09`×6, `M10`×2, `M11`×2, `M12`×2, `M13_ALLOW_MISSING_HEADER_FIELDS` |
| **EQUIVALENT（同値変異体）** | **1** | **2.9%** | `M13_ALLOW_MALFORMED_DAG_OR_JSON`（`cert_json.cpp` 構文エラー返却をバイパスしても空の `ProofCertificate` が直後の `verify_certificate()` により同一の `INVALID / MALFORMED_HEADER_OR_SFEN` で拒否される二重防御による同値変異体） |
| **SURVIVED（未検出）** | **0** | **0.0%** | なし |
| **COMPILE_ERROR（コンパイル不能）** | **0** | **0.0%** | なし |
| **UNMEASURED（未実測）** | **0** | **0.0%** | なし |
| **合計** | **35** | **100.0%** | 全 35 件実測完了 |

### 3.2 拡張 35 変異体 個別実測一覧

| # | 変異体 ID | 注入先 | 結果 | 検出スイート / 根拠 |
|---:|---|---|---|---|
| 1 | `M01_SKIP_UCHIFUZUME` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-02A`) |
| 2 | `M01_SKIP_SELF_CHECK` | `verifier.cpp` | KILLED | `test_phase2b` (oracle differential / `ADV-02D`) |
| 3 | `M01_SKIP_CHECK_OBLIGATION` | `verifier.cpp` | KILLED | `test_phase2b` (47-case) |
| 4 | `M02_SKIP_MISSING_EVASION` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-01A/B`) |
| 5 | `M02_SKIP_MISSING_CHECK` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-01C`) |
| 6 | `M02_ALLOW_DUP_BRANCH` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-01D`) |
| 7 | `M02_ALLOW_EMPTY_ATTACK_ALL` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-01E`) |
| 8 | `M03_SKIP_PIECE_CONSERVATION` | `types.hpp` | KILLED | `test_phase2a` (`PRE-03a`) |
| 9 | `M04_SKIP_MATE_REVISIT` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-05A`) |
| 10 | `M04_IGNORE_PREFIX_HIST` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-05D/E`) |
| 11 | `M04_SKIP_PATH_DEP_CHECK` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-05B/C`) |
| 12 | `M05_SKIP_CYCLE_MATE` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-09A`) |
| 13 | `M05_SKIP_CYCLE_LB` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-09B`) |
| 14 | `M05_SKIP_UNREACHABLE` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-09C`) |
| 15 | `M06_BOARD_ONLY_KEY` | `board_key.hpp` | KILLED | `test_phase2b` (`ADV-04A`) |
| 16 | `M06_SKIP_STATE_MISMATCH` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-04A/B`) |
| 17 | `M06_INFERIOR_HAND_AS_REP` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-06C`) |
| 18 | `M07_ALLOW_OVERFLOW_U32` | `types.hpp` | KILLED | `test_phase2b` (47-case) |
| 19 | `M07_ALLOW_NEGATIVE_BOUND` | `cert_json.cpp` | KILLED | `test_phase2b` (`ADV-11I` 回帰) |
| 20 | `M08_SKIP_UB_CHECK` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-08A`) |
| 21 | `M08_SKIP_LB_CHECK` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-08C`) |
| 22 | `M09_IGNORE_VERSION` | `cert_json.cpp` | KILLED | `test_phase2b` (`NAT-07` / `ADV-11A`) |
| 23 | `M09_IGNORE_CLAIM` | `types.hpp` | KILLED | `test_phase2b` (`ADV-11B`) |
| 24 | `M09_IGNORE_KING_MODE` | `types.hpp` | KILLED | `test_phase2b` (`ADV-11C`) |
| 25 | `M09_ALLOW_FORBIDDEN_KIND` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-03A/B`) |
| 26 | `M09_IGNORE_DUP_NODE_ID` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-11G` 回帰) |
| 27 | `M09_IGNORE_BUDGET` | `verifier.cpp` | KILLED | `test_phase2b` (`ADV-10A`) |
| 28 | `M10_SKIP_BE_NOT_MATED` | `verifier.cpp` | KILLED | `test_phase2b` / `NATIVE_10` (`NAT-BE-01`) |
| 29 | `M10_SKIP_BE_TERM_ORDER` | `verifier.cpp` | KILLED | `test_phase2b` / `NATIVE_10` (`NAT-BE-01`) |
| 30 | `M11_SKIP_EVAL_ORDER_VER_FIRST` | `cert_json.cpp` | KILLED | `test_phase2b` / `NATIVE_10` (`NAT-07`) |
| 31 | `M11_SKIP_UNKNOWN_FIELD_REJECT` | `cert_json.cpp` | KILLED | `test_phase2b` / `NATIVE_10` (`NAT-04`) |
| 32 | `M12_SKIP_CORE_V1_EMPTY_HIST` | `types.hpp` | KILLED | `test_phase2a_independent_audit` (`REG-P2-01a`) |
| 33 | `M12_CONFLATE_PSTART_ATTACKER` | `types.hpp` | KILLED | `test_phase2a_independent_audit` (`REG-P2-02a`) |
| 34 | `M13_ALLOW_MISSING_HEADER_FIELDS` | `cert_json.cpp` | KILLED | `test_phase2b` / `NATIVE_10` (`NAT-03`) |
| 35 | `M13_ALLOW_MALFORMED_DAG_OR_JSON` | `cert_json.cpp` | **EQUIVALENT** | 二重防御（`cert_json` バイパス後も空 `ProofCertificate` を `verify_certificate` が `MALFORMED_HEADER_OR_SFEN` で拒否） |

---

## 4. 以前の APPROVE と今回の HOLD の不整合：原因分析と再発防止策（項目 6）

### 4.1 原因分析（5 つの構造的要因）
1. **仕様凍結承認（ゲート A：`b4d88dc` / `5faf988`）と実装受入承認（Stage 2A/2B：`d93fdc5` / `9a94a0a`）の層混同**:
   - Round 2 の 4/4 `APPROVE` は仕様文書群の凍結ゲートに対するものであり、C++ 実装に対する受入ではなかった。にもかかわらず「仕様承認済＋同梱テスト PASS」をもって実装完了に近い印象が形成された。
2. **参照検証器（Python `REF-PASS` 27/27）と実機実装（C++ IUT 0/35）の混同**:
   - GMN-04 の Python 参照検証器での 27/27 Kill と C++ 本体への変異テスト未実測（0/35）が同一文脈で参照され、IUT 品質保証の空白が見えにくくなっていた。
3. **判定一致（`status_match`）のみの集計による失敗理由不一致の隠蔽**:
   - 旧スキーマ 61 件を生 JSON で流した際、`status_match` は 51/61（83.6%）に見えたが、実態は 52 件がヘッダ欠落で早期終了しており `reason_match` は 9/61（14.8%）であった。
4. **実装側の暗黙フォールバックとテスト側の未分離注入**:
   - `cert_json.cpp` が `defender_hand_mode` 欠落を `"remaining"` へ暗黙補完していたため、旧 42 件データセットは通過した一方で `NAT-03` / `M13` 契約と矛盾していた。また、`ADV-08D`（`simulate_sat_bound_overflow` 注入）が通常の生 JSON ケースと同一表に混在していた。
5. **未コミット作業ツリー差分と固定コミット SHA の乖離**:
   - 修正が未コミットのまま作業ツリーに残置されたことで、監査側が `HEAD` 固定コミット上で古い挙動（`P2-01`/`P3-01`/`P3-02` 未解消）を検出し、認識齟齬が発生した。

### 4.2 再発防止策（今後の必須ゲート規則）
1. **ゲート種別の明示分離**: すべての報告で `[SPEC-GATE]` / `[REF-PASS]` / `[IUT-GATE]` を明示タグ付けし、参照実装の結果を IUT 合格根拠に流用することを禁止する。
2. **判定一致と失敗理由一致の常時分離集計**: すべての適合性報告で `status_match` と `reason_match` を必ず別列集計し、一方のみの達成を合格とみなさない。
3. **無加工生 JSON ゲート + `VerifyBudget` 注入ケースの分離表**: ネイティブ仕様テスト（`NAT-*`）は変換アダプタ禁止で 100% 一致を必須とし、予算/オーバーフロー注入ケース（`ADV-08D`, `ADV-10A..D`）は別区分として集計する。
4. **C++ IUT に対する変異テスト実測の必須化**: 変異テストは必ず C++ 実機に対して実行し、`KILLED / EQUIVALENT / SURVIVED / COMPILE_ERROR / UNMEASURED` の 5 区分で報告する（相対 `#include` の差し替え漏れ防止チェックを含む）。
5. **固定コミット SHA 基準でのみ監査依頼を発行**: 未コミット作業ツリーを対象とした監査依頼・承認判定を禁止し、必ず `git status` クリーンな固定コミット SHA を監査基準とする。
