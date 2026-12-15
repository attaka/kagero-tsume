# TASK-08：適合性テスト体系統合仕様書

- **作成担当**: GMN-03（相互運用性・仕様整合性 独立監査責任者）
- **提出先**: 主任エージェント（GMN-00）
- **統合対象**: GMN-00 正本マニフェスト（`b4d88dc`: 47 ケース）、GMN-04 最終監査マニフェスト（`fe41c063`: 61 ケース・27 変異体・`PAR-01..06`）、TASK-07 追加変異体（1 種）
- **権限境界**: 本書はテスト体系統合の監査仕様であり、既存の `manifest.json` や正本仕様を独断変更しない。

---

## 1. `REC-02` テスト ID 衝突・期待値乖離の解消（旧 ID ↔ 新正規 ID 対応表）

GMN-00 `b4d88dc`（47 件）と GMN-04 `fe41c063`（61 件）の全ケースをプログラム突合した結果、**重複する共有 ID は 45 件、GMN-00 専用は 2 件、GMN-04 専用は 16 件（統合全 63 件、うち重複・同値エイリアス整理後の実体 62 件）** であり、以下の **3 箇所の衝突・乖離** が検出された。

### 1.1 衝突・乖離の完全解消表

| 衝突種別 | 旧 ID（GMN-00 `b4d88dc`） | 旧 ID（GMN-04 `fe41c063`） | 統合正規 ID（Canonical ID） | 期待ステータス / 理由コード | 解消ルール |
| --- | --- | --- | --- | --- | --- |
| **ID 衝突（別ファイル）** | `ADV-11F` (`ADV-11F_nonempty_history_with_positional_scope.json`) | *(未収録)* | **`CONF-11F-SCOPE`** | `INVALID` / `MALFORMED_HEADER_OR_SFEN` | 旧 `ADV-11F` を意味別サフィックスへ分離し必須実行。 |
| **ID 衝突（別ファイル）** | *(未収録)* | `ADV-11F` (`ADV-11F_truncated_json_input.json`) | **`CONF-11F-JSON`** | `INVALID` / `MALFORMED_HEADER_OR_SFEN` | Stage 1 JSON 構文エラー必須ケースとして必須実行。 |
| **期待値乖離（同ファイル）** | `ADV-08D` (`ADV-08D_lower_bound_uint32_max_overflow.json`) → **`UNKNOWN`** | `ADV-08D` (`ADV-08D_lower_bound_uint32_max_overflow.json`) → **`INVALID`** | **`CONF-08D-OVERFLOW`**（SAT 飽和）<br>**`CONF-08E-HEADER`**（ヘッダ超過） | `CONF-08D`: **`UNKNOWN` / `VERIFY_BOUND_OVERFLOW`**<br>`CONF-08E`: **`INVALID` / `MALFORMED_HEADER_OR_SFEN`** | GMN-00 `b4d88dc` 裁定に従い、`sat_add1` 飽和（`ADV-08D`）は `UNKNOWN`、ヘッダ `bound_plies == UINT32_MAX`（`ADV-08E`）は `INVALID` に分離統一。 |
| **同値重複（異 ID）** | `ADV-03D` (`ADV-03D_empty_attack_all.json`) | `ADV-01E` (`ADV-01E_empty_attack_all_vacuous.json`) | **`CONF-03D-EMPTY-ALL`** | `INVALID` / `MISSING_BRANCH`（または `INVALID_TERMINAL`） | `b4d88dc` §3 に従い `edges.size() == 0` 先検査による `MISSING_BRANCH` を正規理由コードとし、両ファイルを同値エイリアス登録。 |

### 1.2 全 63 件（実体 62 件）の旧 ID ↔ 正規 ID 体系マッピング

| カテゴリ | 旧 ID 範囲 | 統合正規 ID 群 | 件数 | ソース系統 | 成熟度 / ゲート |
| --- | --- | --- | --- | --- | --- |
| **基底正常系** | `BASE-01..04` | `CONF-BASE-01..04` | 4 | 両系統共通 | `confirmed`（Stage 2B 必須） |
| **分岐欠落・重複** | `ADV-01A..01D`, `ADV-03D`/`ADV-01E` | `CONF-01A..01D`, `CONF-03D-EMPTY-ALL` | 5 | 共通 + 統合 | `confirmed`（Stage 2B 必須） |
| **違法手・偽終端** | `ADV-02A..02E`, `ADV-02F` | `CONF-02A..02F` | 6 | 共通 + GMN-04(`02F`) | `confirmed`（Stage 2B 必須） |
| **不詰み禁止葉** | `ADV-03A..03C` | `CONF-03A..03C` | 3 | 両系統共通 | `confirmed`（Stage 2B 必須） |
| **持駒不一致・共有** | `ADV-04A..04C`, `ADV-04D` | `CONF-04A..04D` | 4 | 共通 + GMN-04(`04D`) | `04A/04B/04D`: `confirmed`、`04C`: `provisional`→§3 で確定 |
| **履歴・`Dep(v)`・`ContractA`** | `ADV-05A..05D`, `ADV-05E..05G` | `CONF-05A..05G` | 7 | 共通 + GMN-04(`05E..05G`) | `05A/05D`: `confirmed`、`05B/05C/05E/05G`: `b4d88dc` で確定、`05F`: §3 参照 |
| **千日手偽装・`hand_ge`** | `ADV-06A..06C`, `ADV-06D..06F` | `CONF-06A..06F` | 6 | 共通 + GMN-04(`06D..06F`) | `06B..06E`: `confirmed`、`06A/06F`: `b4d88dc` で確定 |
| **証明駒・打歩詰・逆王手** | `ADV-07A..07B`, `ADV-07C..07D` | `CONF-07A..07D` | 4 | 共通 + GMN-04(`07C..07D`) | `confirmed`（Stage 2B/2C 必須） |
| **上下界・`SatBound` 境界** | `ADV-08A..08D`, `ADV-08E` | `CONF-08A..08C`, `CONF-08D-OVERFLOW`, `CONF-08E-HEADER` | 5 | 共通 + GMN-00(`08E`) | `confirmed`（`08B` 含む全件 `b4d88dc` で確定） |
| **循環 DAG・孤島** | `ADV-09A..09C` | `CONF-09A..09C` | 3 | 両系統共通 | `confirmed`（Stage 2B 必須） |
| **予算超過（`UNKNOWN`）・禁止葉** | `ADV-10A..10D`, `ADV-10E` | `CONF-10A..10E` | 5 | 共通 + GMN-04(`10E`) | `confirmed`（`10A..10D`: `UNKNOWN`, `10E`: `INVALID`） |
| **ヘッダ・JSON・駒保存** | `ADV-11A..11E`, `ADV-11F`×2, `ADV-11G..11J` | `CONF-11A..11E`, `CONF-11F-SCOPE`, `CONF-11F-JSON`, `CONF-11G..11J` | 11 | 共通 + 両系統補完 | `confirmed`（`11A`: `UNKNOWN`, 他 10 件: `INVALID`） |
| **合計** | 47 件 ∪ 61 件 | **統合実体 62 ケース**（+ エイリアス 1） | **62** | 統合完了 | 偽受入 0 必須 |

---

## 2. 27 変異体（＋TASK-07 補遺 1 変異体＝計 28 変異体）の再現条件と期待判定固定

GMN-04 `fe41c063:docs/MUTATION_TEST_MATRIX.md` の全 27 変異体に加え、TASK-07 で特定した `BOUND_EXHAUSTED` 非詰み検査欠落変異体を編入し、Stage 2B 独立検証器の変異殺傷率 **100.0%（28/28 KILLED）** を固定基準とする。

| カテゴリ | 変異体 ID | 再現条件（導入欠陥） | 必須検出ケース（正規 ID） | 正常検証器期待判定 | 変異体誤判定（検出条件） |
| --- | --- | --- | --- | --- | --- |
| **1. 合法手** | `M01_SKIP_UCHIFUZUME` | 打ち歩詰め禁止判定を無効化 | `CONF-02A`, `CONF-07C` | `INVALID / ILLEGAL_MOVE` | `VALID` |
| | `M01_SKIP_SELF_CHECK` | 自玉王手放置・逆王手検査を無効化 | `CONF-02A`, `CONF-07C`, `CONF-07D` | `INVALID / ILLEGAL_MOVE` | `VALID` |
| | `M01_SKIP_CHECK_OBLIGATION` | `ATTACK_OR` で非王手合法手を許容 | `CONF-02F` | `INVALID / ILLEGAL_MOVE` | `VALID` または別エラー |
| **2. AND 分岐** | `M02_SKIP_MISSING_EVASION` | `DEFEND_AND` 応手網羅検査を省略 | `CONF-01A`, `CONF-01B` | `INVALID / MISSING_BRANCH` | `VALID` |
| | `M02_SKIP_MISSING_CHECK` | `ATTACK_ALL` 王手網羅検査を省略 | `CONF-01C` | `INVALID / MISSING_BRANCH` | `VALID` |
| | `M02_ALLOW_DUP_BRANCH` | `DEFEND_AND` 重複辺を許容 | `CONF-01D` | `INVALID / EXTRA_OR_DUPLICATE_BRANCH` | `VALID` |
| | `M02_ALLOW_EMPTY_ATTACK_ALL` | `edges=[]` の空 `ATTACK_ALL` を許容 | `CONF-03D-EMPTY-ALL` | `INVALID / MISSING_BRANCH` | `VALID` |
| | **`M02_SKIP_BOUND_EXHAUSTED_MATED`** *(TASK-07 追加)* | 玉方 `BOUND_EXHAUSTED` で `Legal_def != ∅` 検査を省略 | **`CONF-02G-BE-MATED`** *(新設推奨：1 手詰み $d=1$ 偽装)* | `INVALID / INVALID_TERMINAL` | `VALID` |
| **3. 持駒保存** | `M03_SKIP_PIECE_CONSERVATION` | 初期 SFEN 40 枚駒種上限検査を省略 | `CONF-11J` | `INVALID / MALFORMED_HEADER_OR_SFEN` | `VALID` |
| **4. 履歴** | `M04_SKIP_MATE_REVISIT` | `Mate`/`UB` 経路再到達検査を無効化 | `CONF-05A`, `CONF-05D`, `CONF-05E` | `INVALID / HISTORY_REVISIT` | `VALID` |
| | `M04_IGNORE_PREFIX_HIST` | `initial_history_moves` を無視 | `CONF-05D`, `CONF-05E` | `INVALID / HISTORY_REVISIT` | `VALID` |
| | `M04_SKIP_PATH_DEP_CHECK` | `Dep(v)` 伝播・`in_degree <= 1` を省略 | `CONF-05B`, `CONF-05C`, `CONF-05G` | `INVALID / PATH_DEPENDENT_SHARING` | `VALID` |
| **5. 循環 DAG** | `M05_SKIP_CYCLE_MATE` | `Mate`/`UB` 閉路検出を無効化 | `CONF-09A` | `INVALID / CYCLE_DETECTED` | `VALID` / 無限ループ |
| | `M05_SKIP_CYCLE_LB` | `ValueLowerBound` 閉路検出を無効化 | `CONF-09B` | `INVALID / CYCLE_DETECTED` | `VALID` / 無限ループ |
| | `M05_SKIP_UNREACHABLE` | 非到達孤島ノード検査を省略 | `CONF-09C` | `INVALID / UNREACHABLE_NODE` | `VALID` |
| **6. 状態共有** | `M06_BOARD_ONLY_KEY` | 持駒を無視した盤面キー共有を許容 | `CONF-04A`, `CONF-05D`, `CONF-06C`, `CONF-06D` | `INVALID / STATE_MISMATCH` 等 | `VALID` |
| | `M06_SKIP_STATE_MISMATCH` | 共有ノード遷移後 `ExactBoardKey` 照合省略 | `CONF-04A`, `CONF-04B`, `CONF-04D`, `CONF-06D`, `CONF-06E` | `INVALID / STATE_MISMATCH` | `VALID` |
| | `M06_INFERIOR_HAND_AS_REP` | 劣勢持駒ループを `REPETITION` 受理 | `CONF-06C` | `INVALID / INVALID_TERMINAL` | `VALID` |
| **7. 整数境界** | `M07_ALLOW_OVERFLOW_U32` | `bound_plies >= 2^32` 切り捨て受理 | `CONF-11H`, `CONF-08E-HEADER` | `INVALID / MALFORMED_HEADER_OR_SFEN` | `VALID` |
| | `M07_ALLOW_NEGATIVE_BOUND` | 負数 `bound_plies < 0` を許容 | `CONF-11I` | `INVALID / MALFORMED_HEADER_OR_SFEN` | `VALID` |
| **8. 上下界** | `M08_SKIP_UB_CHECK` | `h(root) <= bound_plies` 検査を省略 | `CONF-04C`, `CONF-08A` | `INVALID / BOUND_VIOLATION` | `VALID` |
| | `M08_SKIP_LB_CHECK` | `proven_lb(root) >= Finite(d)` 検査を省略 | `CONF-08C`, `CONF-08D-OVERFLOW` | `INVALID / BOUND_VIOLATION` または `UNKNOWN` | `VALID` |
| **9. 形式・予算** | `M09_IGNORE_VERSION` | 未知 `format_version` を無視 | `CONF-11A` | `UNKNOWN / UNSUPPORTED_FORMAT_VERSION` | `VALID` / `INVALID` |
| | `M09_IGNORE_CLAIM` | `certificate_kind` と `claim` 不整合を無視 | `CONF-11B` | `INVALID / MALFORMED_HEADER_OR_SFEN` | `VALID` |
| | `M09_IGNORE_KING_MODE` | `king_mode` と攻方玉有無矛盾を無視 | `CONF-11C` | `INVALID / MALFORMED_HEADER_OR_SFEN` | `VALID` |
| | `M09_ALLOW_FORBIDDEN_KIND` | 証明書種別ごとの禁止葉を許容 | `CONF-03A`, `CONF-03B`, `CONF-10E`, `CONF-11E` | `INVALID / FORBIDDEN_NODE_KIND` | `VALID` |
| | `M09_IGNORE_DUP_NODE_ID` | ノード ID 連番・重複検査を省略 | `CONF-11G` | `INVALID / NODE_ID_OUT_OF_RANGE` | `VALID` |
| | `M09_IGNORE_BUDGET` | ノード/メモリ/時間/外部停止予算を無視 | `CONF-10A..10D` | `UNKNOWN / VERIFY_*_LIMIT` | `VALID` |

---

## 3. `REC-03`：`ContractA` 互換性と `UNKNOWN` 隔離条件の明文化

GMN-00 `b4d88dc` および Stage 2A 実装（`src/proof/types.hpp:254-275` の `ProfileScope`）に基づき、`ContractA` の扱いを以下の 2 スコープで完全に分離明文化する。

| スコープ（`ProfileScope`） | `ContractB` | `ContractA`（index 0 除外） | `CONF-05F`（`ADV-05F`）期待判定 | `CONF-06A`（`ADV-06A`）期待判定 |
| --- | --- | --- | --- | --- |
| **`ProfileScope::CORE_V1`**（`tsume.cert.v1` / 外部相互運用・既定境界） | **受理（正規）** | **隔離：`UNKNOWN (UNSUPPORTED_PROFILE)`** | **`UNKNOWN (UNSUPPORTED_PROFILE)`**（Stage 2 評価で即隔離） | **`UNKNOWN (UNSUPPORTED_PROFILE)`** |
| **`ProfileScope::KAGERO_INTERNAL`**（Kagero 内部 RT 互換比較モード） | **受理（正規）** | **オプトイン受理**（`AncUnion` から $v_0$ を厳密除外、線形最適化禁止、`PerpetualCheck(4)` への帰着主張禁止） | **`VALID`**（`ContractA` で $v_0$ 再到達を許容する仕様通り） | **`INVALID (INVALID_TERMINAL)`**（`ContractA` では $P_{\text{start}}$ は `Rec_A` 対象外のため `REPETITION` 葉不可） |

- **隔離不変条件**:
  1. `ProfileScope::CORE_V1` では、`ContractA`・`dual_king`・`explicit` はすべて Stage 2 で **`UNKNOWN (UNSUPPORTED_PROFILE)`** を返し、決して `ContractB` へ黙示フォールバックしてはならない。
  2. `ProfileScope::KAGERO_INTERNAL` で `ContractA` を検証した場合でも、結果を `PerpetualCheck(4)` 相当の `core.v1` 証明書へ自動昇格してはならない。

---

## 4. Stage `2B`〜`2G` 受入テスト・トレーサビリティマトリクス

| Stage | 必須適合性ケース群 | 変異・並列・外部差分基準 | 合格条件（Exit Criteria） |
| --- | --- | --- | --- |
| **Stage 2B**（独立検証器・JSON パーサ） | `CONF-BASE-01..04`, `CONF-01A..11J`（全 62 件 + `CONF-02G-BE-MATED`） | **28/28（100%）変異体殺傷** + 素朴合法手差分テスト + `ProfileScope::CORE_V1` / `KAGERO_INTERNAL` 双方で `CONF-05F`/`06A` 検証 | 偽受入 0、4 段階評価順完全一致、TT/探索器非依存ビルド |
| **Stage 2C**（`Mate` / `UpperBound` 抽出器） | `CONF-BASE-01..02`, `CONF-04A..04D`, `CONF-05A..05E`, `CONF-06C`, `CONF-07A..07D` | `SOL-01..04`, `SOL-11`, **`PAR-01..06`**（1T/2T/4T/8T 証人属性・作品属性分離）, `T42` 100 回連続 | 抽出証明書全件が Stage 2B 独立検証器で `VALID`、`hand_ge` 依存時 `UNKNOWN` 降格 |
| **Stage 2D**（`ValueLowerBound`・最短性統合） | `CONF-BASE-03`, `CONF-03D-EMPTY-ALL`, `CONF-05B/C/G`, `CONF-06C`, `CONF-08A..08E` | `SOL-08`（`T08` 5 手詰上下界統合）、非空履歴での `strict_mate_exact` 禁止検証 | 空初期履歴時のみ `strict_mate_exact` 発行、失敗時 `upper_bound` 安全降格 |
| **Stage 2E**（`NoMate` 位置不変戦略抽出器） | `CONF-BASE-04`, `CONF-03A..03C`, `CONF-04B`, `CONF-06C`, `CONF-11F-SCOPE` | 閉じた位置不変戦略の非空履歴・`hand_ge` 隔離確認 | `REPETITION`/`BOUND_EXHAUSTED` 葉 0、非空履歴時 `UNKNOWN` 降格 |
| **Stage 2F**（CLI・`tsume.cert.v1` アダプタ） | `CONF-10A..10E`, `CONF-11A..11J`, `TV-01..14` | 別プロセス（TT ゼロ）検証、終了コード `0/1/2`、1 バイト／1 手改ざん拒否、**ゲート B（RT `RT-PROP-01..03` 後 `INTEROP-01` 62/62）** | `tsume.cert.v1` 3 層変換・未対応形式 `UNKNOWN` 隔離 100% |
| **Stage 2G**（統合・回帰ゼロ・オラクル差分） | 全 62 件 + `formal-52`（4T 20M） | GMN-02 `9ad2e9f`（`oracle.cert.v1` / `cert_checker.py`）小規模差分 + `PAR-01..06` + ASan/UBSan/TSan + `-Werror` | Phase 1（`f986517`）比退行 0、警告 0、サニタイザエラー 0 |
