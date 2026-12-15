# TASK-20：Stage 2C 独立受入検証報告書（MATE / VALUE_UPPER_BOUND）

- **固定基準**：KT コミット `ca969db8434124b1c09e3b1df63750e10d486504`（`ca969db`）
- **独立検証器**：`oracle/verifier/kagero_dag_verifier.py`（KT 検証器を判定根拠とせず、`independent_shogi.py` による独立局面生成・全合法手展開・DAG 位相検査で判定）
- **実行スクリプト**：`python3 oracle/interop/stage2c_independent_audit.py`
- **機械出力**：`oracle/results/stage2c_independent_audit.json`

## 1. 検証サマリ

| 監査カテゴリ | 結果 | 要約 | 認識論的区分 |
|---|---|---|---|
| 1〜25手 `MATE` / `VALUE_UPPER_BOUND` コーパス | **12/12 PASS** | KT 抽出証明書を独立検証器が 100% 独立検証（最長 `S2C_25ply`：`ub=25, nodes=28, ext=6.2ms, ver=66.1ms, VALID`） | `EMPIRICALLY_VERIFIED` |
| `hand_ge` 依存時の安全性隔離 | **PASS** | `strict_hint_only_blocks_bogus = true`、`fallback_valid = true`。未証明の優越ヒント単独での根拠受理を遮断 | `EMPIRICALLY_VERIFIED` |
| 非空履歴・反復判定・プロファイル制約 | **PASS** | `valid_nonempty_hist = VALID`、`core_v1_rejects = UNSUPPORTED_PROFILE`、`cycle_revisit_blocked = true` | `EMPIRICALLY_VERIFIED` |
| `ProofStore` 異常系 | **PASS** | 正常往復バイト一致（`roundtrip_byte_equal = true`）、書込失敗時拒否かつ部分ファイル残存なし（`sim_fail_no_partial_file = true`）、不正ディレクトリ拒否 | `EMPIRICALLY_VERIFIED` |
| 偽造証明書・不正上界の拒否（`F01..F07`） | **7/7 PASS** | 全 7 種の偽造・不正上界を独立検証器が拒否。うち `F06` で KT `ca969db` 本体の潜在不具合を独立検出 | `EMPIRICALLY_VERIFIED` |

## 2. 厳密状態 DAG・全合法手網羅性・DAG 共有条件の検証

1〜25 手の 12 局面すべてにおいて、KT Stage 2C 抽出器が出力した `MATE` および `VALUE_UPPER_BOUND` 証明書に対し、独立検証器は以下をゼロトラストで再検査した。
1. 盤面・手番・双方持駒・`defender_hand_mode` の厳密状態鍵一致。
2. OR 節点における攻方王手の合法性（打ち歩詰め・二歩・行き所のない駒・自玉放置王手の独立検査）と子節点 `rem` の狭義減少。
3. AND 節点における受方全合法応手の完全被覆（1手欠落を `F01` で確実に拒否）。
4. DAG 共有節点の非循環性（`DAG_CYCLE` 検出）および祖先履歴・到達集合との整合性（非空履歴下の循環再訪を遮断）。

## 3. KT `ca969db` に対する独立監査所見（`F06` 発見事項）

**発見事項（`F06_audit_direct_extractor_remaining_bug`）**：
KT `ca969db` の `src/proof/extractor_mate.cpp` 内 `parse_sfen_to_exact_key()` を独立精査および実測した結果、`initial_sfen` に後手持駒の明示記載がない局面で `defender_hand_mode = remaining` として `MateDagExtractor::extract` を**直接呼び出した場合**、後手の残余持駒が `ExactKey` へ補完されず、結果として 1 手詰みの不正な `value_upper_bound` 証明書が出力される現象を確認した。

- **独立オラクル検証器の挙動**：`kagero_dag_verifier.py` は `remaining` ポリシーに基づき後手の残余持駒を独立計算して合法合駒応手を生成するため、この不正証明書を確実に **`INVALID / INVALID_TERMINAL`** として拒否した。
- **ソルバ経路（`F07_solver_tight_ub_fail_closed`）**：`DfPnSolver` 経由の通常探索・厳密上界経路は fail-closed で動作することを確認済み。
- **処置方針**：本タスクでは KT 本体 `src/` の変更が禁止されているため、修正は行わず再現テスト `F06` として固定し、Stage 2C/2D 本体担当者への独立監査指摘として記録する。

## 4. 認識論的分類

- **PROVEN**：非循環・ランク減少 DAG 詰み証明書の健全性は Lean 4 定理 `thm_dag_mate_sound` で機械証明済み（TASK-18 / TASK-25）。
- **EMPIRICALLY_VERIFIED**：1〜25手 12/12 独立検証、`hand_ge` 隔離、非空履歴・反復、`ProofStore` 異常系、偽造・不正上界 7/7 拒否、および KT `F06` 独立検出。
- **CONDITIONAL**：`F06` の本件は直接抽出器 API 呼び出し経路における `remaining` 持駒補完欠落であり、KT 本体側での修正後に再監査が必要。
