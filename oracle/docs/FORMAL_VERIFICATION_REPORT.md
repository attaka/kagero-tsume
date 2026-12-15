# TASK-25：独立検査器の形式検証拡張および TCB 縮小報告書（Lean 4）

- **形式検証ソース**：`oracle/formal/OracleVerifierSoundness.lean`
- **ツールチェイン**：`leanprover/lean4:v4.36.0`（純粋 Lean 4 コア、外部ライブラリ依存なし）
- **コンパイル検証コマンド**：`ELAN_HOME=/Users/ataka/.elan /Users/ataka/.elan/bin/lean oracle/formal/OracleVerifierSoundness.lean`
- **監査結果**：**26 定理（`theorem` 宣言 26 件）全件機械検証通過（exit 0）、`sorry = 0`、`admit = 0`、独自公理（`axiom`）= 0**。

## 1. TASK-25 で拡張した形式定理一覧（全 8 セクション・26 定理）

| Section | 対象機能（Python 検証器） | 主要定理 | 証明内容 |
|---|---|---|---|
| **Sec 1** | 最短手数双対証明（`cert_checker.py`） | `winWithin_implies_parity_bound`, `thm_shortest_dual_h_minus_1`, `thm_shortest_dual_or_h_minus_2`, `thm_shortest_dual_and_h_minus_2`, `thm_or_1_auto_shortest` | OR 奇数・AND 偶数の偶奇不変量と `h-2` / `h-1` 双対最短証明の健全性 |
| **Sec 2** | 非詰み正規化（`cert_normalizer.py`） | `thm_positional_nomate_sound`, `thm_collapse_tree_to_positional` | 位置不変非詰み証明の無界健全性および履歴付き非詰み証明木の位置不変縮約（Collapse Lemma） |
| **Sec 3** | 非循環 DAG 詰み検証（`kagero_dag_verifier.py`） | `thm_dag_mate_sound` | ランク狭義減少 DAG 詰み証明書の健全性（循環正当化の排除） |
| **Sec 4** | `inferior_hand` 抽象健全性（TASK-15/24） | `thm_hand_monotone_win`, `thm_inferior_hand_empty_root_sound` | 抽象 `HandMonotone` 公理下での空履歴ルート枝刈り健全性 |
| **Sec 5** | Stage 2D 有限下界 DAG・SatBound Option 1（`stage2d_lb_verifier.py`） | `thm_dag_lb_sound`, `thm_satbound_option1_rejects_mated` | 全攻方王手被覆＋受方反証手＋`rem=0` の `¬IsMated` 要求（Option 1）による有限下界健全性 |
| **Sec 6** | Stage 2D 上下界合成・契約一致（`stage2d_lb_verifier.py`） | `thm_stage2d_composition_or_sound`, `thm_stage2d_ub_lb_contradiction_impossible` | 同一契約 `(G, t, s)` 上での UB+LB 合成による最短手数証明と `ub ≤ lb` 矛盾の論的不可能性 |
| **Sec 7** | 無駄合逐次安全縮約・非合流性（`mudaai_sakui_oracle.py`） | `thm_seq_safe_reduction_preserves_win`, `thm_mudaai_non_confluent_and_no_greatest` | 逐次安全縮約による詰み手数保存と、2 応手具体反例 `ceMudaaiGame` による非合流性・最大安全縮約非存在の形式証明 |
| **Sec 8** | 作意認証 Grade A / Grade B 分離（`mudaai_sakui_oracle.py`） | `thm_gradeB_implies_gradeA`, `thm_gradeA_not_implies_gradeB` | 変化余詰なし（Grade B）⇒ 主手順余詰なし（Grade A）、および 5 状態反例 `ceVarCookGame` による逆の不成立証明 |

## 2. GMN-02 定理群と GMN-01 47 核心定理（`5e477e7`）の対応表

GMN-01 コミット `5e477e7` の 47 核心定理（全 58 定理・補題宣言）との構造的対応は以下の通りである。

| 数学領域 | GMN-01（`5e477e7`）核心群 | GMN-02（`OracleVerifierSoundness.lean`）対応定理 | 役割分担 |
|---|---|---|---|
| 基本ゲーム・単調性・偶奇 | 有限手数詰み基本性質・偶奇定理群 | `winWithin_mono`, `winWithin_implies_parity_bound`, `or_win_even_reduces`, `and_win_odd_reduces` | 同一意味論への独立再定式化 |
| 最短手数・双対下界・SatBound Option 1 | 下界・SatBound 裁定・上下界合成定理群 | `thm_shortest_dual_*`, `thm_dag_lb_sound`, `thm_satbound_option1_rejects_mated`, `thm_stage2d_composition_or_sound`, `thm_stage2d_ub_lb_contradiction_impossible` | 独立検証器（`cert_checker.py`, `stage2d_lb_verifier.py`）の健全性裏付け |
| 非詰み縮約・DAG 健全性 | 位置不変非詰み・非循環 DAG 定理群 | `thm_positional_nomate_sound`, `thm_collapse_tree_to_positional`, `thm_dag_mate_sound` | `cert_normalizer.py`・`kagero_dag_verifier.py` の健全性裏付け |
| `inferior_hand` 優越単調性 | 優越関係・反復境界定理群 | `thm_hand_monotone_win`, `thm_inferior_hand_empty_root_sound` | 抽象条件の明確化と実将棋ギャップの隔離（TASK-24） |
| 無駄合逐次安全縮約・非合流性（TASK-46〜48） | 逐次安全縮約・極大≠最大・非合流反例群 | `thm_seq_safe_reduction_preserves_win`, `thm_mudaai_non_confluent_and_no_greatest` | `mudaai_sakui_oracle.py` の非合流出力仕様の形式保証 |
| 作意集合・Grade A/B 分離（TASK-49〜50） | 作意ゲーム・`varCookGame`・Grade A/B 分離群 | `thm_gradeB_implies_gradeA`, `thm_gradeA_not_implies_gradeB` | `sakui.cert.v1` の Grade A/B 厳格分離の形式保証 |

## 3. TCB（信頼計算基盤）境界と実装対応の明示

抽象定理の機械証明と実装全体の形式検証を混同しないため、TCB の内外を以下に厳格区分する。

| 層 | 対象コンポーネント | 状態 | 根拠 |
|---|---|---|---|
| **TCB 外（形式証明済み）** | 最短双対検証・非詰み縮約・DAG 上界/下界・SatBound Option 1・上下界合成・逐次安全縮約・Grade A/B 分離の**抽象論理** | **`PROVEN`** | `OracleVerifierSoundness.lean`（Lean 4 v4.36.0、26 定理、0 `sorry`/0 公理） |
| **TCB 内（実装層・経験的検証）** | `independent_shogi.py`（9×9 将棋合法手生成・SFEN パーサ）、JSON パーサ、Python 検証器コードと抽象モデルの写像、C++ `tsume_oracle` 探索器 | **`EMPIRICALLY_VERIFIED`** | 三者差分テスト（KT/RT/Oracle）、ASan/UBSan、変異体テスト（`SURVIVED=0`）、敵対的証明書テスト、性質ベーステスト |
| **未証明領域** | Python/C++ ソースコード自体の Lean 4 抽出・等価性証明、および 9×9 実将棋規則全体の完全形式化 | **`UNPROVEN`** | 今後の TCB さらなる縮小課題として隔離 |
