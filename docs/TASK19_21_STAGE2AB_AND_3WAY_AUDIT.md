# TASK-19〜21 独立受入監査・敵対的検証・三者適合性報告書

- **作成日**: 2026-12-15
- **担当**: GMN-04（Phase 2 実装 独立受入監査責任者）
- **監査対象固定コミット**:
  - **KT (`kagero-tsume`)**: `9a94a0a1f67290c8f9051804ecf70bd788f19854`（`feat/phase2b-independent-verifier`）
  - **凍結仕様**: `b4d88dc` / 凍結記録 `5faf988`
  - **GMN-03 監査比較対象**: `d83fe3441d71dfddd955672e1b87c2d05838ae60`（`docs/audit/TASK16_STAGE2A_FINAL_AUDIT.md`）
  - **GMN-02 独立オラクル**: `9ad2e9f`
  - **RT (`rust-tsume`)**: `c3ead9d`（`verify_proof_dag_strict`）および `tsume-lab`（`PathAudit::check_paths`）
- **ガバナンス宣言**: 本体 `src/`・正式仕様・RT の変更は一切行っていない。最終裁定・正式承認は主任 GMN-00 に委ね、本報告では **実測 / 証明済み / 未検証 / 比較不能** および **REF-PASS / IUT-PASS / ORACLE-AGREE** を厳密に分離して記録する。

---

## 0. エグゼクティブ・サマリー（実測判定）

| 監査対象 | 基準固定コミット | 独立監査判定（GMN-04） | 実測サマリー | 残存ブロッカー |
| --- | --- | --- | --- | --- |
| **TASK-19: Stage 2A 最終受入監査** | `9a94a0a` | **REJECT 維持** | 独立33ケース（期待値無変更・ASan/UBSan）：**PASS 18 / FAIL 15** | `P2-01`（3件）, `P3-01`（6件）, `P3-02`（6件）未解消（`P2-02` のみ解消） |
| **TASK-20: Stage 2B 本体敵対的検証** | `9a94a0a` | **REJECT** | 生 JSON NAT 10件：**判定一致 9/10・理由一致 9/10**；61ケース：**Confirmed 判定一致 60/60・理由一致 59/60, Open 1/1**；35変異体：**KILLED 30 / SURVIVED 3 / PREEXISTING 2 / UNVERIFIABLE 0** | **新規 `2B-P2-01`（P2）**：`NAT-03`（`defender_hand_mode` 欠落）を `VALID` 誤受理＋基盤 Stage 2A 欠陥 |
| **TASK-21: 三者適合性検証** | KT `9a94a0a` / RT `c3ead9d` / Oracle `9ad2e9f` | **監査完了（比較不能を合格計上しない）** | `common_semantics` 35件：KT **35/35**、Oracle **28/29 同意（1件表現差 `BASE-03`、6件比較不能）**、RT 単体 **17/19 合格（2件責務境界 `ADV-05A`/`ADV-09C`、16件比較不能）** | `tsume-lab` `PathAudit` との契約差（4回千日手 vs 2回再訪、到達不能島無視）を明示化 |

---

## 1. TASK-19：Stage 2A 最終受入監査（固定コミット `9a94a0a`）

### 1.1 独立33ケース再実測結果（期待値無変更・ASan/UBSan 有効）

`tests/adversarial/test_phase2a_independent_audit.cpp` を期待値一切変更なしで `9a94a0a` のヘッダ（`src/proof/types.hpp` 等）に対してコンパイル・実行した実測結果：

| 区分 | ケース数 | 実測 PASS | 実測 FAIL | 状態 |
| --- | ---: | ---: | ---: | --- |
| `P2-01` 回帰（`core.v1` 非空 `initial_history_moves` 拒否） | 3 | 0 | **3** | **未解消** |
| `P2-02` 回帰（奇数長履歴での `P_start.turn != attacker` 許容） | 3 | **3** | 0 | **解消済み**（`expected_turn_override` 追加） |
| `P3-01` 回帰（`validate_header` 不正列挙値拒否） | 6 | 0 | **6** | **未解消** |
| `P3-02` 回帰（`ExactBoardKey` / `SatBound` 境界・不変条件） | 6 | 0 | **6** | **未解消** |
| 16組合せマトリクス（先後×単双玉×偶奇履歴）＋基礎正常系 | 15 | **15** | 0 | **全通過** |
| **合計** | **33** | **18** | **15** | **ASan/UBSan 異常 0 件・Stage 2A REJECT 維持** |

### 1.2 GMN-03（`d83fe34`）報告との差異分析

GMN-03 `d83fe34`（`docs/audit/TASK16_STAGE2A_FINAL_AUDIT.md`）と GMN-04 監査結果の差異は、以下の3要因により完全に説明され、事実認識の矛盾は存在しない。

1. **基準コミットと作業ツリーの差**:
   - GMN-03 `d83fe34` は、固定コミット `d93fdc5` に対して**作業ツリー上の未コミット修正**（`2A-01` = `P2-02` の `expected_turn_override` 追加）を含んだ状態で監査を実行した。
   - その未コミット修正は後続コミット `9a94a0a` に取り込まれたため、固定コミット `9a94a0a` 上で `P2-02` が解消している点では両者の実測は一致する。
   - なお現在 `/Users/ataka/kagero-tsume` 作業ツリー上には `9a94a0a` 以降の未コミット変更が存在するが、GMN-04 は再現性保証のため固定コミット `9a94a0a` のみを対象とした（`git archive 9a94a0a` により作業ツリー変更から隔離）。
2. **検証条件・テスト集合の差**:
   - GMN-03 の `HIST-REG-01..08` は主に `P2-02` 修正および履歴整合性の確認に焦点を当て、残存する `P2-01` / `P3-01` / `P3-02` を「未解消」として明記した上で **`HOLD`** と判定した。
   - GMN-04 の独立33ケースは `P2-01` / `P3-01` / `P3-02` の回帰テストを独立受入ゲートとして固定しており、15件の FAIL が残存するため **`REJECT` 維持**と判定した。
3. **結論**:
   - GMN-03（`HOLD`）と GMN-04（`REJECT`）の差は「`P2-02` 解消・`P2-01`/`P3-01`/`P3-02` 未解消」という同一の事実に対するゲート姿勢および未コミット作業ツリーの扱い差であり、Stage 2A が未完了である点で完全に整合している。

---

## 2. TASK-20：Stage 2B 本体敵対的検証（固定コミット `9a94a0a`）

### 2.1 生 JSON ネイティブ直接入力 10 ケース（`NAT-01`〜`08`, `NAT-BE-01`, `NAT-BE-02`）

互換アダプタ・前処理・修復を一切介さず、`parse_certificate_json()` + `verify_certificate()` に生 JSON を直接投入した実測結果（ASan/UBSan 異常 0 件）：

| Case ID | 検証対象（欠陥・境界） | 期待 Status / FailureKind | 実測 (`9a94a0a`) Status / FailureKind | 判定一致 | 理由一致 |
| --- | --- | --- | --- | :---: | :---: |
| `NAT-01` | `b4d88dc` 完全準拠ネイティブ `mate` 証明書（直接入力） | `VALID` / `NONE` | `VALID` / `NONE` | PASS | PASS |
| `NAT-02` | `claim_scope` 欠落の生入力（互換アダプタ非経由） | `INVALID` / `MALFORMED_HEADER_OR_SFEN` | `INVALID` / `MALFORMED_HEADER_OR_SFEN` | PASS | PASS |
| **`NAT-03`** | **`ruleset.defender_hand_mode` 欠落の生入力** | **`INVALID` / `MALFORMED_HEADER_OR_SFEN`** | **`VALID` / `NONE`（誤受理）** | **FAIL** | **FAIL** |
| `NAT-04` | 未知ルートフィールド混入（`additionalProperties: false`） | `INVALID` / `MALFORMED_HEADER_OR_SFEN` | `INVALID` / `MALFORMED_HEADER_OR_SFEN` | PASS | PASS |
| `NAT-05` | 非空履歴 + `positional_and_history` 矛盾（`ADV-11F` 系） | `INVALID` / `MALFORMED_HEADER_OR_SFEN` | `INVALID` / `MALFORMED_HEADER_OR_SFEN` | PASS | PASS |
| `NAT-06` | `defender_hand_mode=explicit` の Fail-Closed `UNKNOWN` | `UNKNOWN` / `UNSUPPORTED_PROFILE` | `UNKNOWN` / `UNSUPPORTED_PROFILE` | PASS | PASS |
| `NAT-07` | 複数違反同時投入時の Step 1（`format_version`）最優先評価 | `UNKNOWN` / `UNSUPPORTED_FORMAT_VERSION` | `UNKNOWN` / `UNSUPPORTED_FORMAT_VERSION` | PASS | PASS |
| `NAT-08` | 切断 JSON 生入力に対するパーサ耐性直接確認 | `INVALID` / `MALFORMED_HEADER_OR_SFEN` | `INVALID` / `MALFORMED_HEADER_OR_SFEN` | PASS | PASS |
| `NAT-BE-01` | 1手詰み局面（`G*2b`）の詰み葉を `BOUND_EXHAUSTED` 偽装 | `INVALID` / `INVALID_TERMINAL` | `INVALID` / `INVALID_TERMINAL` | PASS | PASS |
| `NAT-BE-02` | 非詰み1手先 `BOUND_EXHAUSTED`（`lb=Finite(1), d=1`、閾値 `d` vs `d+1` 識別） | `VALID` / `NONE` | `VALID` / `NONE` | PASS | PASS |

- **生 JSON 10件 集計**: **判定一致 `9/10 (90.0%)` / 失敗理由一致 `9/10 (90.0%)`**。
- **新規発見欠陥 `2B-P2-01`（重要度 P2）**:
  - **再現データ**: `docs/phase2_adversarial_dataset/native_direct/NAT-03_missing_defender_hand_mode.json`
  - **現象**: `ruleset.defender_hand_mode` が欠落した証明書 JSON を `9a94a0a` が **`VALID`** として受理する。
  - **原因箇所**: `9a94a0a:src/proof/cert_json.cpp:404-414` において、`defender_hand_mode` が存在しない場合にエラーを返さず暗黙で `DefenderHandMode::REMAINING` を補完している。
  - **仕様違反**: 凍結仕様 `b4d88dc` §2 はネイティブ形式における必須フィールドの暗黙補完を禁止している。

### 2.2 既存 61 ケース（`manifest.json`）実測結果（判定一致・失敗理由一致の分離集計）

旧スキーマからの最小ヘッダ互換（`defender_hand_mode`/`claim_scope` のみ、欠陥修復ゼロ）で `9a94a0a` を実測した結果：

| 分類 | 件数 | 判定一致 (`IUT-PASS`) | 失敗理由一致 | 備考 |
| --- | ---: | ---: | ---: | --- |
| **Confirmed** | 60 | **60 / 60 (100.0%)** | **59 / 60 (98.3%)** | 唯一の理由差は `ADV-08D`（期待 `BOUND_VIOLATION` に対し、`9a94a0a` はヘッダ Step 3 で `MALFORMED_HEADER_OR_SFEN` を先行返却。`b4d88dc` §2 の評価順に従う妥当な差） |
| **Provisional** | 0 | — | — | `ADV-06F` は確定済み |
| **Open (`ADV-06E`)** | 1 | **1 / 1** | **1 / 1** | 正式合格率の分母には混入させない |

### 2.3 重点監査項目の検証結果

1. **`path_dependent` の省略・偽装・履歴不整合**:
   - **省略**: `NAT-01`〜`07` の初回直接入力時に `dag.nodes` 要素の `path_dependent` 省略が `9a94a0a`（`cert_json.cpp`）により `INVALID / MALFORMED_HEADER_OR_SFEN` で厳格拒否されることを実測確認した（その後、各 `NAT-01`〜`07` の個別欠陥を独立検証するため `path_dependent: false` を明示付与）。
   - **偽装（`path_dependent=false` かつ `Dep(v) ≠ ∅`）**: `ADV-05B`, `ADV-05C`, `ADV-05G` で `INVALID / PATH_DEPENDENT_SHARING` を実測検出。変異体 `M04_SKIP_PATH_DEP_CHECK` も `ADV-05B` で KILLED。
   - **履歴不整合（再訪・プレフィックス無視）**: `ADV-05A`, `ADV-05D`, `ADV-05E` で `INVALID / HISTORY_REVISIT` を実測検出。変異体 `M04_SKIP_MATE_REVISIT`, `M04_IGNORE_PREFIX_HIST` もともに KILLED。
2. **`SatBound` 終端検査欠落および閾値変更**:
   - **終端検査欠落**: `NAT-BE-01`（MATED 局面への `BOUND_EXHAUSTED`）を `INVALID / INVALID_TERMINAL` で実測拒否。変異体 `M10_SKIP_BE_NOT_MATED` および `M10_SKIP_BE_TERM_ORDER` はともに `NAT-BE-01` で KILLED。
   - **閾値変更（下界 `>= d` 検証）**: `NAT-BE-02`（`lb=Finite(1), d=1` で `VALID`、仮に `d+1` 裁定なら `INVALID/BOUND_VIOLATION`）、`ADV-06F`、`ADV-08C`（下界不足 `INVALID/BOUND_VIOLATION`）を実測確認。変異体 `M08_SKIP_LB_CHECK` は `ADV-08C` で KILLED。

### 2.4 35 変異体（`M01`〜`M13`）ライブ実測キャンペーン（ハーメティック実行）

`tests/adversarial/run_stage2b_mutations.py` により `git archive 9a94a0a src/proof` から毎回隔離展開して単一欠陥を注入・コンパイル・実測した全35変異体の結果：

| 区分 | 件数 | 比率 | 該当変異体 |
| --- | ---: | ---: | --- |
| **KILLED（検出成功）** | **30** | 85.7%（対35）/ **90.9%（対注入可能33）** | 下記一覧参照 |
| **SURVIVED（未検出）** | **3** | 8.6% | `M02_ALLOW_EMPTY_ATTACK_ALL`, `M07_ALLOW_NEGATIVE_BOUND`, `M12_CONFLATE_PSTART_ATTACKER` |
| **EQUIVALENT（等価）** | **0** | 0.0% | ※ `M02_ALLOW_EMPTY_ATTACK_ALL` は後述の通り `ADV-01E` 上で構造的等価（`NO_CHECKS` 局面のみ理由差） |
| **PREEXISTING_DEFECT_IN_IUT（既存欠陥）** | **2** | 5.7% | `M12_SKIP_CORE_V1_EMPTY_HIST`（Stage 2A `P2-01`）, `M13_ALLOW_MISSING_HEADER_FIELDS`（Stage 2B `2B-P2-01` / `NAT-03`） |
| **UNVERIFIABLE（検証不能）** | **0** | 0.0% | なし |

#### 残存 3 変異体（SURVIVED）の原因診断
1. **`M02_ALLOW_EMPTY_ATTACK_ALL`**: `9a94a0a:src/proof/verifier.cpp:685` の `if (u.edges.empty())` を無効化しても、合法王手が存在する局面（`ADV-01E`）では直後の `seen.size() != legal.size()`（712行）が同一の `INVALID / MISSING_BRANCH` を返すため、`ADV-01E` 上では**実質等価変異体**となる。`legal.empty()`（王手ゼロ局面）に対する空 `ATTACK_ALL` のみ失敗理由が `MISSING_BRANCH` → `INVALID_TERMINAL` へ変化する（`INVALID` 判定自体は不変）。
2. **`M07_ALLOW_NEGATIVE_BOUND`**: `cert_json.cpp` の `as_u64()` で負数を `uint32_t` ラップするよう変異させたが、`ADV-11I` は `bound_plies: -1` の変換後も JSON パース層またはヘッダ境界で依然 `INVALID / MALFORMED_HEADER_OR_SFEN` となった（`parse_number()` が `uint64_t`/`int64_t` 分岐後に別経路で拒否）。
3. **`M12_CONFLATE_PSTART_ATTACKER`**: **テスト集合の正当なギャップを検出**。Stage 2A C++ テスト（`REG-P2-02`）では奇数長履歴により KILLED されるが、Stage 2B JSON データセットの `ADV-05E` は偶数長履歴（2手）のため `P_start.turn == attacker` となり、JSON 層単体では未検出となった。Stage 2B 向けに奇数長 `initial_history_moves` を持つ生 JSON ケース（`NAT-09` 候補）の追加を推奨する。

#### 全 35 変異体 実測結果一覧

| Mutant ID | 対象ファイル | 実測分類 | 検出ケース / 備考 |
| --- | --- | --- | --- |
| `M01_SKIP_UCHIFUZUME` | `verifier.cpp` | **KILLED** | `ADV-02A` (`VALID/NONE` vs `INVALID/ILLEGAL_MOVE`) |
| `M01_SKIP_SELF_CHECK` | `verifier.cpp` | **KILLED** | `ADV-07D` (`INVALID/INVALID_TERMINAL` vs `INVALID/ILLEGAL_MOVE`) |
| `M01_SKIP_CHECK_OBLIGATION` | `verifier.cpp` | **KILLED** | `ADV-02F` (`INVALID/INVALID_TERMINAL` vs `INVALID/ILLEGAL_MOVE`) |
| `M02_SKIP_MISSING_EVASION` | `verifier.cpp` | **KILLED** | `ADV-01A` (`VALID/NONE` vs `INVALID/MISSING_BRANCH`) |
| `M02_SKIP_MISSING_CHECK` | `verifier.cpp` | **KILLED** | `ADV-01C` (`VALID/NONE` vs `INVALID/MISSING_BRANCH`) |
| `M02_ALLOW_DUP_BRANCH` | `verifier.cpp` | **KILLED** | `ADV-01D` (`VALID/NONE` vs `INVALID/EXTRA_OR_DUPLICATE_BRANCH`) |
| `M02_ALLOW_EMPTY_ATTACK_ALL` | `verifier.cpp` | **SURVIVED** | `ADV-01E` 上で 712行と構造的等価（`MISSING_BRANCH` 維持） |
| `M03_SKIP_PIECE_CONSERVATION` | `types.hpp` | **KILLED** | `ADV-11J` (`VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN`) |
| `M04_SKIP_MATE_REVISIT` | `verifier.cpp` | **KILLED** | `ADV-05A` (`VALID/NONE` vs `INVALID/HISTORY_REVISIT`) |
| `M04_IGNORE_PREFIX_HIST` | `verifier.cpp` | **KILLED** | `ADV-05D` (`INVALID/ILLEGAL_MOVE` vs `INVALID/HISTORY_REVISIT`) |
| `M04_SKIP_PATH_DEP_CHECK` | `verifier.cpp` | **KILLED** | `ADV-05B` (`VALID/NONE` vs `INVALID/PATH_DEPENDENT_SHARING`) |
| `M05_SKIP_CYCLE_MATE` | `verifier.cpp` | **KILLED** | `ADV-09A` (`VALID/NONE` vs `INVALID/CYCLE_DETECTED`) |
| `M05_SKIP_CYCLE_LB` | `verifier.cpp` | **KILLED** | `ADV-09B` (`VALID/NONE` vs `INVALID/CYCLE_DETECTED`) |
| `M05_SKIP_UNREACHABLE` | `verifier.cpp` | **KILLED** | `ADV-09C` (`VALID/NONE` vs `INVALID/UNREACHABLE_NODE`) |
| `M06_BOARD_ONLY_KEY` | `verifier.cpp` | **KILLED** | `ADV-04A` (`VALID/NONE` vs `INVALID/STATE_MISMATCH`) |
| `M06_SKIP_STATE_MISMATCH` | `verifier.cpp` | **KILLED** | `ADV-04A` (`VALID/NONE` vs `INVALID/STATE_MISMATCH`) |
| `M06_INFERIOR_HAND_AS_REP` | `verifier.cpp` | **KILLED** | `ADV-06C` (`VALID/NONE` vs `INVALID/INVALID_TERMINAL`) |
| `M07_ALLOW_OVERFLOW_U32` | `cert_json.cpp` | **KILLED** | `ADV-11H` (`VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN`) |
| `M07_ALLOW_NEGATIVE_BOUND` | `cert_json.cpp` | **SURVIVED** | `ADV-11I` は他経路で拒否維持（変異点到達前に拒否） |
| `M08_SKIP_UB_CHECK` | `verifier.cpp` | **KILLED** | `ADV-04C` (`VALID/NONE` vs `INVALID/BOUND_VIOLATION`) |
| `M08_SKIP_LB_CHECK` | `verifier.cpp` | **KILLED** | `ADV-08C` (`VALID/NONE` vs `INVALID/BOUND_VIOLATION`) |
| `M09_IGNORE_VERSION` | `cert_json.cpp` | **KILLED** | `NAT-07` (`INVALID/MALFORMED_HEADER_OR_SFEN` vs `UNKNOWN/UNSUPPORTED_FORMAT_VERSION`) |
| `M09_IGNORE_CLAIM` | `types.hpp` | **KILLED** | `ADV-11B` (`VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN`) |
| `M09_IGNORE_KING_MODE` | `types.hpp` | **KILLED** | `ADV-11C` (`VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN`) |
| `M09_ALLOW_FORBIDDEN_KIND` | `verifier.cpp` | **KILLED** | `ADV-03A` (`VALID/NONE` vs `INVALID/FORBIDDEN_NODE_KIND`) |
| `M09_IGNORE_DUP_NODE_ID` | `verifier.cpp` | **KILLED** | `ADV-11G` (`INVALID/INVALID_TERMINAL` vs `INVALID/MALFORMED_HEADER_OR_SFEN`) |
| `M09_IGNORE_BUDGET` | `verifier.cpp` | **KILLED** | `ADV-10A` (`VALID/NONE` vs `UNKNOWN/VERIFY_NODE_LIMIT`) |
| `M10_SKIP_BE_NOT_MATED` | `verifier.cpp` | **KILLED** | `NAT-BE-01` (`VALID/NONE` vs `INVALID/INVALID_TERMINAL`) |
| `M10_SKIP_BE_TERM_ORDER` | `verifier.cpp` | **KILLED** | `NAT-BE-01` (`VALID/NONE` vs `INVALID/INVALID_TERMINAL`) |
| `M11_SKIP_EVAL_ORDER_VER_FIRST` | `cert_json.cpp` | **KILLED** | `NAT-07` (`INVALID/MALFORMED_HEADER_OR_SFEN` vs `UNKNOWN/UNSUPPORTED_FORMAT_VERSION`) |
| `M11_SKIP_UNKNOWN_FIELD_REJECT` | `cert_json.cpp` | **KILLED** | `NAT-04` (`VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN`) |
| `M12_SKIP_CORE_V1_EMPTY_HIST` | `types.hpp` | **PREEXISTING_DEFECT** | 未改変 `9a94a0a` で既に `P2-01` 不合格 |
| `M12_CONFLATE_PSTART_ATTACKER` | `types.hpp` | **SURVIVED** | Stage 2B JSON 層（`ADV-05E` 偶数長履歴）で未検出；Stage 2A `REG-P2-02` では検出済み |
| `M13_ALLOW_MISSING_HEADER_FIELDS` | `cert_json.cpp` | **PREEXISTING_DEFECT** | 未改変 `9a94a0a` で既に `2B-P2-01`（`NAT-03` 誤受理） |
| `M13_ALLOW_MALFORMED_DAG_OR_JSON` | `verifier.cpp` | **KILLED** | `ADV-11D` (`VALID/NONE` vs `INVALID/NODE_ID_OUT_OF_RANGE`) |

---

## 3. TASK-21：三者適合性検証の拡張（KT / RT / 独立オラクル / `tsume-lab`）

### 3.1 共通意味論 35 ケース（`common_semantics`）三者適合性集計

比較不能（`INCOMPARABLE`）は一切合格に計上せず、`REF-PASS` / `IUT-PASS` / `ORACLE-AGREE` / `INCOMPARABLE` を分離集計する。

| 検証系 | 対象コミット | 評価可能件数 | 判定一致 | 不一致（理由別分類済み） | 比較不能（`INCOMPARABLE`） |
| --- | --- | ---: | ---: | ---: | ---: |
| **参照検証器 (`REF`)** | `be82218` | 35 | **35 / 35** (`REF-PASS`) | 0 | 0 |
| **KT 本体 (`verifier.cpp`)** | `9a94a0a` | 35 | **35 / 35** (`IUT-PASS (KT)`) | 0（理由一致も 35/35） | 0 |
| **GMN-02 独立オラクル (`oracle.cert.v1`)** | `9ad2e9f` | 29 | **28 / 29** (`ORACLE-AGREE`) | **1**（`BASE-03`：表現差） | **6**（循環DAG 3, 到達不能 2, 不正bound 1） |
| **RT 単体 (`verify_proof_dag_strict`)** | `c3ead9d` | 19 | **17 / 19** (`IUT-PASS (RT)`) | **2**（`ADV-05A`, `ADV-09C`：責務境界） | **16**（RT は `mate` 専用、下界/不詰み未対応） |

### 3.2 差異 3 ケース（`BASE-03`, `ADV-05A`, `ADV-09C`）の厳密分類

| Case ID | 観測された差 | 分類（4区分） | 根拠と詳細 |
| --- | --- | --- | --- |
| **`BASE-03`** | KT / REF = `VALID`、GMN-02 Oracle = `INVALID` | **表現差（Representation Difference）** | `BASE-03` は `bound_plies=1` に対し深さ2の `value_lower_bound` 証明書（過剰証明）。KT は $2 \ge 1$ により健全な下界として受理するが、`oracle.cert.v1` は `BOUND_EXHAUSTED` での厳密 `plies_left == 0` を要求するスキーマ表現制約のため拒否する。数学的矛盾・実装欠陥ではない。 |
| **`ADV-05A`** | KT / REF / Oracle = `INVALID (HISTORY_REVISIT)`、RT 単体 = `VALID` | **責務境界（Responsibility Boundary）** | `ADV-05A` は詰み経路内の2回同一局面再訪。KT `ContractA`/`B` は詰み証明内の再訪を禁止するが、RT 単体 `verify_proof_dag_strict` は位置ゲーム DAG の構造・合法性のみを検証し経路履歴を持たない設計責務境界にある。 |
| **`ADV-09C`** | KT / REF = `INVALID (UNREACHABLE_NODE)`、RT 単体 = `VALID`（Oracle は変換前 `INCOMPARABLE`） | **責務境界（Responsibility Boundary）** | `ADV-09C` は `root` から到達不能な孤立ノード島を含む。KT は不正データ混入防止のため全ノード到達可能性を強制するが、RT `verify_proof_dag_strict` は `root` からの到達可能部分木のみを走査する設計責務境界にある。 |

### 3.3 `tsume-lab` `PathAudit::check_paths` を含む全体契約との比較

`tsume-lab/src/native.rs:206-259` の `PathAudit::check_paths` を直接精査した結果、RT 単体検証器と `tsume-lab` 全体契約の差異は以下の通りである：

| 検査項目 | RT 単体 (`verify_proof_dag_strict`) | RT + `tsume-lab` (`PathAudit::check_paths`) | KT Stage 2B (`9a94a0a`) |
| --- | --- | --- | --- |
| 詰み DAG の合法手・AND/OR 分岐 | 検証する | 検証する | 検証する |
| 経路上の千日手・再訪検査 | **なし**（位置ゲームのみ） | **4回同一局面（`REPETITIONS = 4`、手数抜き SFEN キー、`#222 §4`）** を検出 | **2回再訪（`ContractA`/`B`、`AncUnion`）** を厳格拒否 |
| `ADV-05A`（2回再訪）の扱い | 受理（責務外） | **依然として受理**（2回 < 4回閾値のため） | 拒否（`HISTORY_REVISIT`） |
| `ADV-09C`（到達不能ノード島） | 無視（`root` 走査のみ） | **依然として無視**（`root` からの経路展開のみ） | 拒否（`UNREACHABLE_NODE`） |
| `value_lower_bound` / `no_mate` | 未対応（比較不能） | 未対応（比較不能・GMN-01 `G-05` に対応） | 対応（`9a94a0a` で実装済み） |

---

## 4. 主任 GMN-00 への是正勧告（未修正ブロッカー一覧）

固定コミット `9a94a0a` を受入可能とするための必須是正事項：
1. **Stage 2A `P2-01`（P2）**: `validate_header` で `core.v1` + 非空 `initial_history_moves` を拒否すること。
2. **Stage 2A `P3-01` / `P3-02`（P3）**: 不正列挙値および `ExactBoardKey`/`SatBound` 境界不変条件を固定回帰テスト（独立33ケース）全通過まで是正すること。
3. **Stage 2B `2B-P2-01`（P2・新規）**: `src/proof/cert_json.cpp:404-414` における `ruleset.defender_hand_mode` 省略時の暗黙 `"remaining"` 補完を削除し、`NAT-03` を `INVALID / MALFORMED_HEADER_OR_SFEN` で拒否すること。
4. **是正後の再監査**: 上記修正が**固定コミット**として提出された後、独立33ケース + 生 JSON 10ケース + 61ケース + 35変異体を同一ハーネスで再実測する。
