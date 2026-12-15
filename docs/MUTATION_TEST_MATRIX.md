# MUTATION_TEST_MATRIX — 独立検証器 変異テスト設計・実測結果報告書

- **作成担当**: GMN-04（独立反例探索・敵対的テスト設計）
- **監査フェーズ**: Phase 2-ADV-v3（TASK-03）
- **目的**: 意図的に単一欠陥を導入した検証器（変異体: Mutant）計 **27 種**（要求 9 欠陥カテゴリ網羅）に対し、既存 58 ケースの検出能力（Mutation Kill Rate）を実測し、**検出不能（SURVIVED）だった欠陥に限り**最小限の追加敵対的ケースを作成して 100% 検出を達成する。

---

## 1. 実測サマリ（追加前 58 ケース → 追加後 61 ケース）

| 指標 | 追加前（v2・58 ケース） | 追加後（v3・61 ケース） |
|---|---|---|
| 評価変異体総数 | 27 種（9 カテゴリ） | 27 種（9 カテゴリ） |
| 検出成功（**KILLED**） | **24 / 27 (88.9%)** | **27 / 27 (100.0%)** |
| 検出不能（**SURVIVED**） | **3 / 27 (11.1%)** | **0 / 27 (0.0%)** |
| 生存変異体の補填追加ケース | — | **3 件のみ追加**（`ADV-01E`, `ADV-02F`, `ADV-11J`） |

---

## 2. 変異体テスト完全マトリクス（全 27 変異体 × 9 欠陥カテゴリ）

| 欠陥カテゴリ | 変異体 ID | 導入した検証器欠陥 | v2 (58件) 結果 | 検出ケース（Killers） | v3 (61件) 結果 |
|---|---|---|---|---|---|
| **1. 合法手欠落** | `M01_SKIP_UCHIFUZUME` | 打ち歩詰め判定を無効化（`check_uchifuzume=False`） | **KILLED** | `ADV-02A`, `ADV-07C` (2件) | **KILLED** |
| | `M01_SKIP_SELF_CHECK` | 自玉王手放置・逆王手チェックを無効化 | **KILLED** | `ADV-02A`, `ADV-07C`, `ADV-07D` (3件) | **KILLED** |
| | **`M01_SKIP_CHECK_OBLIGATION`** | `ATTACK_OR` で本将棋合法手（非王手）を許容 | **SURVIVED** | *(v2 検出 0 件)* → **v3: `ADV-02F`** | **KILLED** |
| **2. AND 分岐欠落** | `M02_SKIP_MISSING_EVASION` | `DEFEND_AND` の玉方応手網羅チェックを省略 | **KILLED** | `ADV-01A`, `ADV-01B` (2件) | **KILLED** |
| | `M02_SKIP_MISSING_CHECK` | `ATTACK_ALL` の攻方王手網羅チェックを省略 | **KILLED** | `ADV-01C` (1件) | **KILLED** |
| | `M02_ALLOW_DUP_BRANCH` | `DEFEND_AND` 内の同一応手重複を許容 | **KILLED** | `ADV-01D` (1件) | **KILLED** |
| | **`M02_ALLOW_EMPTY_ATTACK_ALL`** | 合法王手 0 手で `edges=[]` の `ATTACK_ALL`（空虚真・`AD-08`）を許容 | **SURVIVED** | *(v2 検出 0 件)* → **v3: `ADV-01E`** | **KILLED** |
| **3. 持駒偽装** | **`M03_SKIP_PIECE_CONSERVATION`** | 初期 SFEN の駒種別上限（40 枚保存則・`BLK-03`）検査を省略 | **SURVIVED** | *(v2 検出 0 件)* → **v3: `ADV-11J`** | **KILLED** |
| | *(関連・持駒不一致共有)* | `M06_BOARD_ONLY_KEY`（盤面 81 マスのみ一致で持駒差を無視） | **KILLED** | `ADV-04A`, `ADV-05D`, `ADV-06C`, `ADV-06D` (4件) | **KILLED** |
| **4. 履歴偽装** | `M04_SKIP_MATE_REVISIT` | `Mate` / `UpperBound` の経路再到達検査を無効化 | **KILLED** | `ADV-05A`, `ADV-05D`, `ADV-05E` (3件) | **KILLED** |
| | `M04_IGNORE_PREFIX_HIST` | `initial_history_moves` の接頭辞履歴を無視（空扱い） | **KILLED** | `ADV-05D`, `ADV-05E` (2件) | **KILLED** |
| | `M04_SKIP_PATH_DEP_CHECK` | `path_dependent` 伝播および `in_degree <= 1` 検査を省略 | **KILLED** | `ADV-05B`, `ADV-05C`, `ADV-05G` (3件) | **KILLED** |
| **5. 循環 DAG** | `M05_SKIP_CYCLE_MATE` | `Mate` / `UpperBound` の閉路検出を無効化 | **KILLED** | `ADV-09A` (1件) | **KILLED** |
| | `M05_SKIP_CYCLE_LB` | `ValueLowerBound` の閉路検出を無効化 | **KILLED** | `ADV-09B` (1件) | **KILLED** |
| | `M05_SKIP_UNREACHABLE` | 非到達ノード（孤島サイクル）検査を省略 | **KILLED** | `ADV-09C` (1件) | **KILLED** |
| **6. 不正 TT 再利用** | `M06_BOARD_ONLY_KEY` | 持駒を無視した盤面＋手番キーによる DAG 共有を許容 | **KILLED** | `ADV-04A`, `ADV-05D`, `ADV-06C`, `ADV-06D` (4件) | **KILLED** |
| | `M06_SKIP_STATE_MISMATCH` | 共有ノードへの遷移後 `ExactBoardKey` 一致検証を省略 | **KILLED** | `ADV-04A`, `ADV-04B`, `ADV-04D`, `ADV-06D`, `ADV-06E` (5件) | **KILLED** |
| | `M06_INFERIOR_HAND_AS_REP` | 劣勢持駒ループ（盤面一致＋攻方持駒減少）を `REPETITION` 葉として受理 | **KILLED** | `ADV-06C` (1件) | **KILLED** |
| **7. 整数オーバーフロー** | `M07_ALLOW_OVERFLOW_U32` | `bound_plies >= 2^32` を 32-bit 下位切り捨て（ラップアラウンド）で受理 | **KILLED** | `ADV-11H` (1件) | **KILLED** |
| | `M07_ALLOW_NEGATIVE_BOUND` | 負数 `bound_plies < 0` を拒否しない | **KILLED** | `ADV-11I` (1件) | **KILLED** |
| **8. 最短性・上下界偽装** | `M08_SKIP_UB_CHECK` | `ValueUpperBound` の `h(root) <= bound_plies` 検査を省略 | **KILLED** | `ADV-04C`, `ADV-08A` (2件) | **KILLED** |
| | `M08_SKIP_LB_CHECK` | `ValueLowerBound` の `proven_lb(root) >= bound_plies` 検査を省略 | **KILLED** | `ADV-08C`, `ADV-08D` (2件) | **KILLED** |
| **9. 証明書の不正受理** | `M09_IGNORE_VERSION` | 未知の `format_version` を無視 | **KILLED** | `ADV-11A` (1件) | **KILLED** |
| | `M09_IGNORE_CLAIM` | `certificate_kind` と `claim` の不整合を無視 | **KILLED** | `ADV-11B` (1件) | **KILLED** |
| | `M09_IGNORE_KING_MODE` | `king_mode` と SFEN 内攻方玉有無の矛盾を無視 | **KILLED** | `ADV-11C` (1件) | **KILLED** |
| | `M09_ALLOW_FORBIDDEN_KIND` | 証明書種別ごとの禁止ノード種別（`BOUND_EXHAUSTED`, `REPETITION`, `NO_CHECKS`）を許容 | **KILLED** | `ADV-03A`, `ADV-03B`, `ADV-10E`, `ADV-11E` (4件) | **KILLED** |
| | `M09_IGNORE_DUP_NODE_ID` | ノード ID の連番（`id == idx`）・重複検査を省略 | **KILLED** | `ADV-11G` (1件) | **KILLED** |
| | `M09_IGNORE_BUDGET` | ノード・メモリ・期限・外部停止の予算制限（`UNKNOWN`）を無視 | **KILLED** | `ADV-10A`, `ADV-10B`, `ADV-10C`, `ADV-10D` (4件) | **KILLED** |

---

## 3. 生存変異体 3 件に対する追加ケース詳細（v3 新規追加）

TASK-03 の原則「検出不能な欠陥に限り追加ケースを作成せよ」に従い、実測で生存した **3 件のみ** を補填した（全件 `spec_maturity = "confirmed"`, `portability_class = "common_semantics"`）。

1. **`ADV-01E`（`ADV-01E_empty_attack_all_vacuous.json`）→ `M02_ALLOW_EMPTY_ATTACK_ALL` を撃破**
   - **局面**: `8k/9/9/9/9/9/9/9/9 b - 1`（合法王手 0 手）。
   - **攻撃**: `no_mate` 証明書の根に `no_checks` ではなく `kind: "attack_all", edges: []` を配置（空集合に対する全称量化の空虚真を悪用、`AD-08` / `BLK-05`）。
   - **実測**: 正常参照検証器は `INVALID / INVALID_TERMINAL`、変異体は `VALID` を誤返却 → **KILLED**。
2. **`ADV-02F`（`ADV-02F_non_check_attack_or.json`）→ `M01_SKIP_CHECK_OBLIGATION` を撃破**
   - **局面**: `7kl/9/7P1/9/9/9/9/9/9 b G 1`（`BASE-01`）。
   - **攻撃**: `ATTACK_OR` で本将棋では合法だが王手ではない着手 `G*5e` を提出。
   - **実測**: 正常参照検証器は `INVALID / ILLEGAL_MOVE`、変異体は `G*5e` を通過させて子ノード `MATED` で `INVALID_TERMINAL` となる → **KILLED**。
3. **`ADV-11J`（`ADV-11J_piece_conservation_exceeded.json`）→ `M03_SKIP_PIECE_CONSERVATION` を撃破**
   - **局面**: `7kl/9/7P1/9/9/9/9/9/9 b 5G 1`（攻方持駒に金 5 枚、上限 4 枚超過、`BLK-03`）。
   - **攻撃**: 駒総数保存則を破る初期 SFEN で 1 手詰 `G*2b` を提出。
   - **実測**: 正常参照検証器は `INVALID / MALFORMED_HEADER_OR_SFEN`、変異体は `VALID` を誤返却 → **KILLED**。

---

## 4. 実装受入時（Phase 2C/2G）の変異テスト運用ガイド

- 本マトリクスの 27 変異体は、将来の C++ `IndependentVerifier` 実装に対する単体テスト品質監査（カバレッジでは見抜けない「検証条件の抜け」の検出）へそのまま転用できる。
- なお、`strict_mate_exact` バンドル（`UB(n)` + `LB(n-2)` の組および非空 `initial_history_moves` の昇格禁止）は単体証明書検証器のさらに上位層（`ShortestMateBundle` / ソルバー契約層）の責務であり、`SOL-08` および `ADV-08A`/`08C` と組み合わせてバンドル層変異テストとして適用する。
