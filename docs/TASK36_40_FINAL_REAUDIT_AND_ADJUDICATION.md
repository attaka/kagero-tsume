# Kagero-Tsume Phase 2 独立最終再監査および主任裁定パッケージ（TASK-36〜TASK-40）

- **監査担当**: GMN-04（Phase 2 実装独立受入監査責任者）
- **監査基準（ランナー固定コミット）**: `4448421`（TASK-37自己監査で検出した2件のランナー欠陥を修正した厳格版ランナーを使用。既存テストの期待値は一切変更せず）
- **被監査対象（修正固定コミット）**: `5e590b683ff50397d46227723490590c643604e2`（`/Users/ataka/kagero-tsume`）
- **比較ベースライン（修正前固定コミット）**: `9a94a0a`
- **突合参照**: GMN-01 最終数学監査 `23feef4`（`TASK51`〜`TASK53`）、GMN-02 独立オラクル `2bdd1b1`
- **隔離方式**: `git -C /Users/ataka/kagero-tsume archive <SHA> src/proof` による完全隔離ビルド（ASan/UBSan有効、作業ツリー非依存）
- **最終裁定権限**: 主任 **GMN-00**（GMN-04は自己承認・mainマージ・git pushを行わない）

---

## 0. エグゼクティブ・サマリー（GMN-00 裁定勧告）

| 対象ステージ | 機械ゲート結果 | GMN-04 実質勧告 | 根拠（実測済み） |
|---|---|---|---|
| **Stage 2A** | **PASS**（`33/33`、ASan/UBSan 異常0件） | **APPROVE** | P2-01/02・P3-01/02 全4欠陥の解消を単一欠陥回帰＋16組合せ＋SatBound境界試験で実証済み。 |
| **Stage 2B** | **REJECT**（`exit_code=1`、`G-2B-JSON` のみ `68/69` 判定・`67/69` 理由） | **条件付き APPROVE**（または `2B-01` Option B 裁定時は 1箇所修正待ち **REJECT**） | 実装側の未解決 P0/P1/P2 欠陥は **0件**。`G-2B-NAT` `11/11`、`G-2B-MUT` `35/35 KILLED`、`G-2B-ADV` `61/61` 判定一致。`G-2B-JSON` 残2件の差異は、(1) **`2B-01` Option A vs Option B の仕様裁定差**（`SJ-MISS-NODE-path_dependent`）、(2) **テスト側マスキング＋期待値誤り**（`SJ-BND-LB-ZERO`）に完全に切り分け済み。 |
| **Stage 2C〜2G 着手可否** | — | **条件付き GO** | GMN-00 が `2B-01` Option A および `VALUE_LOWER_BOUND` での `bound_plies=0` 許容を正式追認した時点で、Stage 2B 凍結・Stage 2C 着手を推奨。Option B 裁定時は `cert_json.cpp:594-608` の修正＋再実測後に GO。 |

---

## 1. TASK-36：5受入ゲート 修正前後比較（`9a94a0a` vs `5e590b6`）

同一の厳格監査ランナー（`run_acceptance_gates.py`、`git archive` 隔離ビルド、既存期待値無変更）で、`9a94a0a` と `5e590b683ff50397d46227723490590c643604e2` をそれぞれ実測した比較結果（生ログ: `docs/audit_logs/task36_5e590b6/` および `docs/audit_logs/task37_neg_9a94a0a/`）。

| ゲート | 受入条件 | 修正前 (`9a94a0a`) 実測 | 修正後 (`5e590b6`) 実測 | 状態区分 |
|---|---|---|---|---|
| **G-2A** | `33/33 PASS` / ASan・UBSan 0件 | **FAIL**（`18/33 PASS`, `15 FAIL`, ASan/UBSan CLEAN） | **PASS**（`33/33 PASS`, `0 FAIL`, ASan/UBSan CLEAN） | **実測済み** |
| **G-2B-NAT** | `11/11` 判定・理由一致 | **FAIL**（`10/11` 判定・`10/11` 理由：`NAT-03` 失敗） | **PASS**（`11/11` 判定・`11/11` 理由一致） | **実測済み** |
| **G-2B-JSON** | `69/69` 判定・理由一致 | **FAIL**（`68/69` 判定・`67/69` 理由） | **FAIL**（`68/69` 判定・`67/69` 理由：下記2件に完全切分け） | **実測済み** |
| **G-2B-ADV** | `61/61` 判定一致・理由差異全件説明 | **PASS**（`61/61` 判定・`60/61` 理由：差異1件 `ADV-08D`） | **PASS**（`61/61` 判定・`60/61` 理由：差異1件 `ADV-08D`） | **実測済み** |
| **G-2B-MUT** | 35変異体全件識別（未検出・既存欠陥0） | **FAIL**（`33/35 KILLED`, `2 PREEXISTING`：`M12/M13`） | **PASS**（`35/35 KILLED`, `0 SURVIVED`, `0 PREEXISTING`, `0 UNVERIFIABLE`） | **実測済み** |
| **ASan / UBSan** | 異常0件 | CLEAN（0件） | CLEAN（0件） | **実測済み** |

### 1.1 `G-2B-ADV` 理由差異の全件説明（1件のみ）
- **`ADV-08D`**（判定一致: `INVALID` vs `INVALID` / 理由差異: 実測 `MALFORMED_HEADER_OR_SFEN` vs 期待 `BOUND_VIOLATION`）:
  - 評価順序 Step 3（ヘッダ整合検査 `validate_header_metadata`）で不正 `bound_plies` が DAG 評価より先に拒否される仕様適合挙動であり、不健全性・欠陥隠蔽はない。

### 1.2 `G-2B-JSON` 残存2件の差異の完全切分け
1. **`SJ-MISS-NODE-path_dependent`**（`got=VALID/NONE` vs `exp=INVALID/MALFORMED_HEADER_OR_SFEN`）:
   - `5e590b6` の `src/proof/cert_json.cpp:594-608` は **`2B-01` Option A**（`VALUE_LOWER_BOUND` では `path_dependent` 必須、`MATE`/`VALUE_UPPER_BOUND`/`NO_MATE` では省略可・既定値 `false`、存在時は bool 型厳格検査）を実装している。
   - `run_strict_json_audit.py` の `VALID_BASE` は `certificate_kind: "mate"` であるため、`5e590b6` は Option A 通り `VALID/NONE` を返した。
   - **独立検証（TASK-37 `MASK-02-VLB`）**: `VALUE_LOWER_BOUND` 証明書（`NAT-BE-02` ベース）から `path_dependent` を欠落させた場合、`5e590b6` は厳格に **`INVALID/MALFORMED_HEADER_OR_SFEN`** で拒否することを実測済み。したがって Option A の実装自体は仕様通りである。
2. **`SJ-BND-LB-ZERO`**（`got=INVALID/FORBIDDEN_NODE_KIND` vs `exp=INVALID/MALFORMED_HEADER_OR_SFEN`）:
   - `5e590b6` の `src/proof/types.hpp:364`（`validate_header_metadata`）は `VALUE_LOWER_BOUND` の `bound_plies` 領域を **`0 <= d <= UINT32_MAX - 1`**（`SatBound::MAX_FINITE`）と定義しており、`bound_plies = 0` は合法である。
   - `run_strict_json_audit.py` の `SJ-BND-LB-ZERO` は `VALID_BASE`（`attack_or`/`mated` ノード）の `certificate_kind` だけを `value_lower_bound` に書き換えたため、禁止ノード種別検査（`FORBIDDEN_NODE_KIND`）が先行発火し、テスト側の期待値誤りとマスキングが重複していた（TASK-37 `MASK-05-UNMASKED` で実測証明済み）。

---

## 2. 全指摘事項の解消状況（P0〜P3・2B-P2-01）

| 指摘ID | 重大度 | 対象箇所 (`5e590b6`) | 解消状況 | 実測根拠 |
|---|---|---|---|---|
| **P2-01** | P2 | `src/proof/types.hpp:314` | **解消済み（実測済み）** | `REG-P2-01a/b` PASS、`MASK-03-CORE` (`UNKNOWN/UNSUPPORTED_PROFILE`)、`M12_SKIP_CORE_V1_EMPTY_HIST` KILLED。 |
| **P2-02** | P2 | `src/proof/types.hpp:571` | **解消済み（実測済み）** | `REG-P2-02a/b` PASS、`MAT-01..16` 全16組合せ PASS、`MASK-03-INT` (`VALID/NONE`)、`M12_CONFLATE_PSTART_ATTACKER` KILLED。 |
| **P3-01** | P3 | `src/proof/sat_bound.hpp` | **解消済み（実測済み）** | `SatBound` を `class` 化し `kind_`/`value_` を `private` 隠蔽。`REG-P3-01` (`value_writable=false, kind_writable=false`) および `SAT-01..10` 全件 PASS。 |
| **P3-02** | P3 | `src/proof/types.hpp:567` | **解消済み（実測済み）** | 大文字 `"B"`/`"W"` 受理を削除。`REG-P3-02a/b` PASS、`MASK-04` (`INVALID/MALFORMED_HEADER_OR_SFEN`)。 |
| **2B-P2-01** | P2 | `src/proof/cert_json.cpp:467` | **解消済み（実測済み）** | `defender_hand_mode` を必須化。`NAT-03` PASS、`SJ-MISS-RS-defender_hand_mode` PASS、`MASK-01` (`INVALID/MALFORMED_HEADER_OR_SFEN`)、`M13_ALLOW_MISSING_HEADER_FIELDS` KILLED。 |
| **JSON Budget** | 予防強化 | `src/proof/cert_json.cpp:47-105,395-415` | **実装確認済み** | JSON パース中の `external_stop` / `force_deadline_expired` / `max_verify_bytes` / `max_time_ms` 検査を確認。 |

- **未解決 P0 = 0件 / P1 = 0件 / P2 = 0件 / P3 = 0件**（`2B-01` Option A/B 裁定事項のみ GMN-00 確認待ち）。

---

## 3. 全35変異体の実測結果（`5e590b6` 隔離ビルド・再注入実証）

生ログ: `docs/audit_logs/task36_5e590b6/gate_g_2b_mut.log`。全35変異体について、まずベースライン `5e590b6` で正常系・識別ケースが期待通り成立することを確認した上で変異を注入し、**35/35 KILLED（生存0・等価0・既存欠陥0・検証不能0）**を実測した。

| # | 変異体ID | 識別ケース | 変異時実測 vs 期待 | 結果 |
|---|---|---|---|---|
| 1 | `M01_SKIP_UCHIFUZUME` | `ADV-02A` | `VALID/NONE` vs `INVALID/ILLEGAL_MOVE` | **KILLED** |
| 2 | `M01_SKIP_SELF_CHECK` | `ADV-07D` | `INVALID/INVALID_TERMINAL` vs `INVALID/ILLEGAL_MOVE` | **KILLED** |
| 3 | `M01_SKIP_CHECK_OBLIGATION` | `ADV-02F` | `INVALID/INVALID_TERMINAL` vs `INVALID/ILLEGAL_MOVE` | **KILLED** |
| 4 | `M02_SKIP_MISSING_EVASION` | `ADV-01A` | `VALID/NONE` vs `INVALID/MISSING_BRANCH` | **KILLED** |
| 5 | `M02_SKIP_MISSING_CHECK` | `ADV-01C` | `VALID/NONE` vs `INVALID/MISSING_BRANCH` | **KILLED** |
| 6 | `M02_ALLOW_DUP_BRANCH` | `ADV-01D` | `VALID/NONE` vs `INVALID/EXTRA_OR_DUPLICATE_BRANCH` | **KILLED** |
| 7 | `M02_ALLOW_EMPTY_ATTACK_ALL` | `ADV-01F` | `INVALID/INVALID_TERMINAL` vs `INVALID/MISSING_BRANCH` | **KILLED** |
| 8 | `M03_SKIP_PIECE_CONSERVATION` | `ADV-11J` | `VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN` | **KILLED** |
| 9 | `M04_SKIP_MATE_REVISIT` | `ADV-05A` | `VALID/NONE` vs `INVALID/HISTORY_REVISIT` | **KILLED** |
| 10 | `M04_IGNORE_PREFIX_HIST` | `ADV-05D` | `INVALID/ILLEGAL_MOVE` vs `INVALID/HISTORY_REVISIT` | **KILLED** |
| 11 | `M04_SKIP_PATH_DEP_CHECK` | `ADV-05B` | `VALID/NONE` vs `INVALID/PATH_DEPENDENT_SHARING` | **KILLED** |
| 12 | `M05_SKIP_CYCLE_MATE` | `ADV-09A` | `VALID/NONE` vs `INVALID/CYCLE_DETECTED` | **KILLED** |
| 13 | `M05_SKIP_CYCLE_LB` | `ADV-09B` | `VALID/NONE` vs `INVALID/CYCLE_DETECTED` | **KILLED** |
| 14 | `M05_SKIP_UNREACHABLE` | `ADV-09C` | `VALID/NONE` vs `INVALID/UNREACHABLE_NODE` | **KILLED** |
| 15 | `M06_BOARD_ONLY_KEY` | `ADV-04A` | `VALID/NONE` vs `INVALID/STATE_MISMATCH` | **KILLED** |
| 16 | `M06_SKIP_STATE_MISMATCH` | `ADV-04A` | `VALID/NONE` vs `INVALID/STATE_MISMATCH` | **KILLED** |
| 17 | `M06_INFERIOR_HAND_AS_REP` | `ADV-06C` | `VALID/NONE` vs `INVALID/INVALID_TERMINAL` | **KILLED** |
| 18 | `M07_ALLOW_OVERFLOW_U32` | `ADV-11H` | `VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN` | **KILLED** |
| 19 | `M07_ALLOW_NEGATIVE_BOUND` | `ADV-11K` | `VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN` | **KILLED** |
| 20 | `M08_SKIP_UB_CHECK` | `ADV-04C` | `VALID/NONE` vs `INVALID/BOUND_VIOLATION` | **KILLED** |
| 21 | `M08_SKIP_LB_CHECK` | `ADV-08C` | `VALID/NONE` vs `INVALID/BOUND_VIOLATION` | **KILLED** |
| 22 | `M09_IGNORE_VERSION` | `NAT-07` | `INVALID/MALFORMED_HEADER_OR_SFEN` vs `UNKNOWN/UNSUPPORTED_FORMAT_VERSION` | **KILLED** |
| 23 | `M09_IGNORE_CLAIM` | `ADV-11B` | `VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN` | **KILLED** |
| 24 | `M09_IGNORE_KING_MODE` | `ADV-11C` | `VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN` | **KILLED** |
| 25 | `M09_ALLOW_FORBIDDEN_KIND` | `ADV-03A` | `VALID/NONE` vs `INVALID/FORBIDDEN_NODE_KIND` | **KILLED** |
| 26 | `M09_IGNORE_DUP_NODE_ID` | `ADV-11G` | `INVALID/INVALID_TERMINAL` vs `INVALID/MALFORMED_HEADER_OR_SFEN` | **KILLED** |
| 27 | `M09_IGNORE_BUDGET` | `ADV-10A` | `VALID/NONE` vs `UNKNOWN/VERIFY_NODE_LIMIT` | **KILLED** |
| 28 | `M10_SKIP_BE_NOT_MATED` | `NAT-BE-01` | `VALID/NONE` vs `INVALID/INVALID_TERMINAL` | **KILLED** |
| 29 | `M10_SKIP_BE_TERM_ORDER` | `NAT-BE-01` | `VALID/NONE` vs `INVALID/INVALID_TERMINAL` | **KILLED** |
| 30 | `M11_SKIP_EVAL_ORDER_VER_FIRST` | `NAT-07` | `INVALID/MALFORMED_HEADER_OR_SFEN` vs `UNKNOWN/UNSUPPORTED_FORMAT_VERSION` | **KILLED** |
| 31 | `M11_SKIP_UNKNOWN_FIELD_REJECT` | `NAT-04` | `VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN` | **KILLED** |
| 32 | `M12_SKIP_CORE_V1_EMPTY_HIST` *(再注入)* | `NAT-09-COREV1` | `VALID/NONE` vs `UNKNOWN/UNSUPPORTED_PROFILE` | **KILLED** |
| 33 | `M12_CONFLATE_PSTART_ATTACKER` | `NAT-09` | `INVALID/MALFORMED_HEADER_OR_SFEN` vs `VALID/NONE` | **KILLED** |
| 34 | `M13_ALLOW_MISSING_HEADER_FIELDS` *(再注入)* | `NAT-03` | `VALID/NONE` vs `INVALID/MALFORMED_HEADER_OR_SFEN` | **KILLED** |
| 35 | `M13_ALLOW_MALFORMED_DAG_OR_JSON` | `ADV-11D` | `VALID/NONE` vs `INVALID/NODE_ID_OUT_OF_RANGE` | **KILLED** |

---

## 4. TASK-37：欠陥隠蔽の完全排除（`MASK-01`〜`MASK-05` 再実測＋監査ランナー自己敵対試験）

### 4.1 `MASK-01`〜`MASK-05` 単一欠陥再実測（先行拒否除去）
生ログ: `docs/audit_logs/task36_5e590b6/task37_mask_audit.log`（`tests/adversarial/run_task37_mask_and_self_audit.py`）。

| ケースID | スコープ | 単一欠陥の内容 | 修正前 (`9a94a0a`) | 修正後 (`5e590b6`) | 監査判定 |
|---|---|---|---|---|---|
| `MASK-01` | `internal` | `defender_hand_mode` 単独欠落（正常 MATE） | `VALID/NONE` | `INVALID/MALFORMED_HEADER_OR_SFEN` | 欠陥隠蔽なし・修正実証 |
| `MASK-02-BASE` | `internal` | 正常 `VALUE_LOWER_BOUND` 基準（`NAT-BE-02`） | `VALID/NONE` | `VALID/NONE` | 正常系成立 |
| `MASK-02-VLB` | `internal` | `VALUE_LOWER_BOUND` での `path_dependent` 単独欠落 | `INVALID/MALFORMED_HEADER_OR_SFEN` | `INVALID/MALFORMED_HEADER_OR_SFEN` | Option A 必須制約を厳格遵守 |
| `MASK-02-MATE` | `internal` | `MATE` での `path_dependent` 単独欠落 | `INVALID/MALFORMED_HEADER_OR_SFEN` | `VALID/NONE` | Option A 省略可（既定 `false`）を実証 |
| `MASK-03-INT` | `internal` | 奇数長初期履歴 `P_start`（`NAT-09`） | `VALID/NONE` | `VALID/NONE` | 正常系成立（P2-02解消） |
| `MASK-03-CORE` | `core_v1` | `CORE_V1` + 非空初期履歴（`NAT-09-COREV1`） | `VALID/NONE` | `UNKNOWN/UNSUPPORTED_PROFILE` | 欠陥隠蔽なし・P2-01修正実証 |
| `MASK-04` | `internal` | SFEN 大文字手番 `'B'` 単独投入 | `VALID/NONE` | `INVALID/MALFORMED_HEADER_OR_SFEN` | 欠陥隠蔽なし・P3-02修正実証 |
| `MASK-05-MASKED` | `internal` | VLB `bound_plies=0` + 禁止 MATE ノード（旧テスト構造） | `INVALID/FORBIDDEN_NODE_KIND` | `INVALID/FORBIDDEN_NODE_KIND` | 禁止ノード種別による先行マスキング |
| `MASK-05-UNMASKED` | `internal` | VLB `bound_plies=0` + 正常 VLB ノード（`NAT-BE-02` 改変） | `VALID/NONE` | `VALID/NONE` | `0 <= d <= UINT32_MAX-1` 合法挙動を実証 |

### 4.2 監査ランナー自身の敵対的自己監査（偽PASSシナリオの発見と排除）
TASK-37 自己監査により、基準コミット `4448421` の監査ランナー自体に存在した **2件の偽PASS/誤参照リスク** を検出・修正し、さらに `9a94a0a` への負試験で偽PASSが起きないことを実証した。

1. **発見・修正1（固定コミット引数のハードコード漏れ）**: `4448421` の `run_strict_json_audit.py` と `run_stage2b_mutations.py` が内部で `"9a94a0a"` をハードコードしており、`run_acceptance_gates.py --commit <SHA>` を指定しても `G-2B-JSON`/`G-2B-MUT` が旧コミットを検証する欠陥があった。全サブスクリプトに `--repo`/`--commit` 引数を追加し、`git archive <SHA> src/proof` で完全隔離するよう修正した。
2. **発見・修正2（`G-2B-JSON` の理由一致チェック欠落）**: `run_acceptance_gates.py` の `G-2B-JSON` 合格判定が `verdict_match == tot` のみで `reason_match == tot` を確認していなかったため、理由差異（例: `SJ-BND-LB-ZERO`）を偽PASSさせる可能性があった。`verdict_match == tot and reason_match == tot` に厳格化した。
3. **負試験の実証**: 厳格化後のランナーを `9a94a0a` に適用した結果（`docs/audit_logs/task37_neg_9a94a0a/acceptance_report.json`）、`G-2A (18/33 FAIL)`、`G-2B-NAT (10/11 FAIL)`、`G-2B-JSON (68/69 FAIL)`、`G-2B-MUT (33/35, 2 PREEXISTING FAIL)`、`OVERALL = REJECT (exit_code=1)` となり、偽PASSが発生しないことを確認した。

---

## 5. TASK-38：無駄合縮約アルゴリズムの独立監査（GMN-01 `23feef4` 突合）

生ログ: `docs/audit_logs/task36_5e590b6/task38_39_audit.json`（`tests/adversarial/run_task38_39_mudaai_and_stage2c_2g.py`）。

### 5.1 GMN-01 `23feef4`（`TASK51`〜`TASK52`）との独立突合
- **健全性・停止性**: 逐次再評価 `SequentialFutilityReduce` は各ステップで安全性を再検証してから 1 辺ずつ縮約するため、有限DAG上で高々 $|E|$ 回の評価で必ず停止し、一括縮約（batch）で生じる相互排他辺の同時崩壊（`MF-13`）を完全に回避する（**証明済み＋試作実測済み**）。
- **単一辺追加不能性と包含極大性（`IsMaximalSafeOn`）のギャップ分析**:
  - 一般の安全述語 $\text{Safe}(R)$ に対して、「単一辺追加不能（$\forall e \notin R,\ \neg\text{Safe}(R \cup \{e\})$）」は「包含極大（$\forall R' \supsetneq R,\ \neg\text{Safe}(R')$）」を**含意しない**。
  - **構成的反例（実測済み）**: 候補集合 $U = \{e_1, e_2\}$、安全集合族 $\{\emptyset, \{e_1, e_2\}\}$（下方閉包性が不成立の相乗モデル）では、逐次縮約の結果 $R = \emptyset$ は単一辺追加不能（$\{e_1\}, \{e_2\}$ とも不安全）だが、$R' = \{e_1, e_2\} \supsetneq \emptyset$ が安全であるため `IsMaximalSafeOn` を満たさない（`gap_demonstrated: true`）。
  - **必要仮定の明示**: 単一辺追加不能性 $\iff$ `IsMaximalSafeOn` が成立するための必要十分条件（十分条件）は、安全述語の**下方閉包性（遺伝性 / 辺コスト縮約の反単調性）**: $A \subseteq B \land \text{Safe}(B) \implies \text{Safe}(A)$ である。GMN-01 `TASK52` の無駄合モデルでは、辺縮約が攻方コストを単調非増加に保つ（反単調性により不安全辺が他辺縮約で安全化しない）ため下方閉包性が成立し、1パス走査で `IsMaximalSafeOn` に到達する。
- **順序依存性と極大≠最大要素数**:
  - 下方閉包性を満たす非合流モデル $U = \{e_1, e_2, e_3\}$（安全集合族: $\{e_1, e_3\}$ の全部分集合と $\{e_2\}$）の全6順列を網羅実行した結果、全6順列が `IsMaximalSafeOn` に到達する一方、走査順により要素数 2（$\{e_1, e_3\}$）と要素数 1（$\{e_2\}$）に分岐した。したがって **包含極大性は最大要素数最適性を保証しない** こと、および GMN-01 `TASK52` が規定する決定論的正準走査順（ボトムアップ逆トポロジカル順 → `ExactBoardKey` 昇順 → USI ASCII 昇順）が再現性のため必須であることを独立確認した。

### 5.2 実将棋 9×9 上の真の無駄合非合流性探索の状況
- **探索範囲**: 移動合・中合・連続合・持駒枯渇・打ち歩詰め境界を含む小規模9×9有界探索（`run_mudaai_algo_audit.py` および TASK-32〜38 継続探索）。
- **現時点の分類**: 抽象DAGモデル上の相互排他・順序依存反例は **実測済み**。一方、実将棋9×9の合法詰将棋局面における「真の無駄合候補同士の相互排他による非合流例」は有界探索範囲内では **未発見**（**不存在証明としては扱わない**）。

---

## 6. TASK-39：Stage 2C〜2G 独立受入ゲート準備（GMN-01 `TASK53` / GMN-02 `2bdd1b1` 突合）

生ログ: `docs/audit_logs/task36_5e590b6/task38_39_audit.json`、`docs/audit_logs/task36_5e590b6/task39_sakui_f3_mf10.log`。
**厳格分離**: 下表の `F3-01..10`・`MF-01..14` の結果はすべて **試作参照検証器（`REF-PASS` / `REF-KILLED`）** であり、KT 本体実装（`IUT-PASS`）の合格ではない（KT Stage 2C〜2G は **未実装・未検証**）。

| ステージ | 対象機能（GMN-01 `TASK53` 整合） | 独立受入ゲート・識別ケース | 層混同・健全性変異体（試作実測） | KT本体状態 |
|---|---|---|---|---|
| **Stage 2C** | `ProofBuilder` / 証明抽出 / 最小性・無駄合分離 | `ADV-04..06C`、`TEST-B03`、`F3-01..10` | `MF-01..10`（`10/10 REF-KILLED`）、`MF-11`（`hand_ge`→`REPETITION`混同）、`MF-12`（上界→最小性混同）、`MF-13`（一括 vs 逐次無駄合） | **未検証（未実装）** |
| **Stage 2D** | `ValueLowerBound` / `SatBound` 境界 | `BOUNDARY-SB-01/02`、`ADV-07..09`、`NAT-BE-01/02` | `M08`、`M10`、`MF-12`（上界のみを厳密最小手数と誤認） | **未検証（未実装）** |
| **Stage 2E** | `NoMateCertificate` / 禁止ノード | `ADV-03A/B`、`FORBIDDEN_NODE_KIND`、`ADV-06C` | `M06_INFERIOR_HAND_AS_REP`、`MF-11`（持駒優越の反証誤伝播） | **未検証（未実装）** |
| **Stage 2F** | TT 健全性・相互運用 (`kagero.cert.v1` ↔ `oracle.cert.v1`) | TT `M1..M8` / `N1..N6` / `L1..L6`、`INTEROP-01` | 履歴依存状態のTT再利用・優越推移適用・`core.v1` 逸脱変異体 | **未検証（未実装）** |
| **Stage 2G** | 並列決定性（1T/2T/4T/8T）・作意集合分離 | `ADV-01..12` 全件・1T/2T/4T/8T 一致性 | `MF-14`（作意集合と単一代表手順の混同）、並列競合による非決定縮約 | **未検証（未実装）** |

---

## 7. KT / RT / 独立オラクル（GMN-02）三者適合性比較および残課題

| 比較軸 | 状態区分 | 詳細 |
|---|---|---|
| **KT 本体（`5e590b6`）vs 参照仕様（Stage 2A/2B）** | **実測済み** | `G-2A` 33/33、`G-2B-NAT` 11/11、`G-2B-ADV` 61/61 判定一致、`G-2B-MUT` 35/35 KILLED、`G-2B-JSON` 68/69（2件は仕様裁定差＋テスト側マスキング）。 |
| **KT（`kagero.cert.v1`）vs GMN-02 独立オラクル（`oracle.cert.v1`, `2bdd1b1`）** | **試作実測 / 一部比較不能** | `core.v1` 共通35ケース（単玉・空履歴・`contract_b`）は薄層変換ブリッジ経由で確定判定一致を確認済み。`initial_history_moves` 非空ケース・`dual_king`・`VALUE_LOWER_BOUND` 拡張は `core.v1` スコープ外のため **比較不能（INCOMPARABLE）** として合格集計から分離。 |
| **RT（`rust-tsume`）共通35ケース（`tsume-lab` 移植契約）** | **試作実測 / 本体接続待ち** | 共通適合性契約と実行アダプタ設計を固定済み。`REF-PASS` / `IUT-PASS` / `ORACLE-AGREE` の三者分離を維持し、比較不能を合格に含めない。 |

---

## 8. 再現手順（単一コマンド実行）

```bash
cd /Users/ataka/kagero-tsume-adv

# 1. 修正コミット 5e590b6 に対する5受入ゲート隔離一括実測
python3 tests/adversarial/run_acceptance_gates.py \
  --repo /Users/ataka/kagero-tsume \
  --commit 5e590b683ff50397d46227723490590c643604e2 \
  --out-dir docs/audit_logs/task36_5e590b6

# 2. ランナー自己監査（旧コミット 9a94a0a に対する負試験）
python3 tests/adversarial/run_acceptance_gates.py \
  --repo /Users/ataka/kagero-tsume \
  --commit 9a94a0a \
  --out-dir docs/audit_logs/task37_neg_9a94a0a

# 3. TASK-37 MASK-01..05 単一欠陥再実測（9a94a0a vs 5e590b6）
python3 tests/adversarial/run_task37_mask_and_self_audit.py

# 4. TASK-38 極大性ギャップ検証 & TASK-39 Stage 2C..2G 層混同変異体（REF試作）
python3 tests/adversarial/run_task38_39_mudaai_and_stage2c_2g.py
python3 tests/adversarial/run_sakui_prototype_audit.py
```
