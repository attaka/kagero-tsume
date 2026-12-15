# TASK-21：Stage 2D 先行独立検証基盤報告書（VALUE_LOWER_BOUND・上下界合成）

- **実装ファイル**：`oracle/verifier/stage2d_lb_verifier.py`
- **機械出力**：`oracle/results/stage2d_lb_verifier.json`
- **目的**：Stage 2D（`VALUE_LOWER_BOUND` 証明書および上下界合成による最短手数証明）の KT 実装完了後、即座に独立適合性検証を実行できる検証基盤を KT 実装から完全独立に完成させること。

## 1. 実装した検証規則（ゼロトラスト設計）

`oracle/verifier/stage2d_lb_verifier.py` は `independent_shogi.py` および `kagero_dag_verifier.py` のみを用い、以下の 7 項目を独立検査する。

1. **下界の健全性（`VALUE_LOWER_BOUND` DAG）**：
   - OR 節点（`rem > 0`）は全合法王手を 1 手も欠落なく被覆し、各子節点は `rem - 1` 以上の下界を持つことを要求。
   - AND 節点（`rem > 0`）は少なくとも 1 手の合法応手（`defend_choice`）を提示し、子節点が `rem - 1` 以上の下界を持つことを要求。
2. **`BOUND_EXHAUSTED` 境界（SatBound Option 1 準拠）**：
   - `rem == 0` の OR 節点は合法終端。
   - `rem == 0` の AND 節点は `¬IsMated`（少なくとも 1 手の合法応手が存在すること）を独立検証し、詰み済み局面の `bound_exhausted` を `INVALID_TERMINAL` で拒否。
3. **攻方合法手の欠落検出**：OR 節点で 1 手でも合法王手が欠落していれば `MISSING_BRANCH` で拒否。
4. **受方反証手の妥当性**：AND 節点の `defend_choice` が非合法手（放置王手・二歩・行き所のない駒・受方打ち歩詰め等）であれば `ILLEGAL_MOVE` で拒否。
5. **非循環性**：LB DAG 内の循環参照を `DAG_CYCLE` で拒否。
6. **契約一致と上下界矛盾の拒否**：
   - 上界証明書（`MATE` または `VALUE_UPPER_BOUND`）と下界証明書（`VALUE_LOWER_BOUND`）の合成時、`initial_sfen`、`initial_history_moves`、`ruleset`、`defender_hand_mode`、`claim_scope` の完全一致を強制し、不一致は `CONTRACT_MISMATCH` で拒否。
   - 偶奇整合（OR ルート奇数 `ub ≥ 3` では `lb ≥ ub - 2`、一般では `lb ≥ ub - 1`）を満たさない場合は `INSUFFICIENT_LOWER_BOUND`、1手詰みに対する不要 LB は `UNNECESSARY_LB_CERT`、3手以上での LB 欠落は `MISSING_LB_CERT`、矛盾する偽造 LB は `LB_CERT_INVALID` で拒否。
7. **最短性認証と作意認証の厳格分離**：
   - 上下界合成が承認する認証等級は明示的に `SHORTEST_MATE_ONLY_NOT_SAKUI` とし、最短手数証明が作意（余詰なし・駒余りなし・無駄合分離）の証明を含意しないことをデータ構造上分離。

## 2. 独立テストスイート実測結果（16/16 PASS）

| 区分 | 検証内容 | 結果 |
|---|---|---|
| 正常系（4件） | `d=1` 有効 LB、3手・5手 UB+LB 最短合成、3手 `mate`+LB 最短合成、最短≠作意タグ確認（`SHORTEST_MATE_ONLY_NOT_SAKUI`） | **4/4 PASS** |
| LB 異常系（4件） | 詰み済み `bound_exhausted`（`INVALID_TERMINAL`）、攻方王手欠落（`MISSING_BRANCH`）、非合法 `defend_choice`（`ILLEGAL_MOVE`）、循環 LB DAG（`DAG_CYCLE`） | **4/4 PASS** |
| 合成・契約異常系（8件） | 異 SFEN / 異履歴 / 異ルールセットの合成（`CONTRACT_MISMATCH`）、下界不足（`INSUFFICIENT_LOWER_BOUND`）、偽造矛盾 LB（`LB_CERT_INVALID`）、3手以上 LB 欠落（`MISSING_LB_CERT`）、1手不要 LB（`UNNECESSARY_LB_CERT`）等 | **8/8 PASS** |
| **合計** | **`python3 oracle/verifier/stage2d_lb_verifier.py`** | **16/16 PASS（exit 0）** |

## 3. 認識論的分類

- **PROVEN**：`DagLowerBoundCert` 健全性（`thm_dag_lb_sound`）、SatBound Option 1（`thm_satbound_option1_rejects_mated`）、UB+LB 合成健全性（`thm_stage2d_composition_or_sound`）、および上下界矛盾の論的不可能性（`thm_stage2d_ub_lb_contradiction_impossible`）を Lean 4 で機械証明済み（TASK-25）。
- **EMPIRICALLY_VERIFIED**：Python 独立検証基盤 16/16 テスト通過。
- **CONDITIONAL**：KT Stage 2D 実装本体との実データ接続試験は Stage 2D 実装完了後に即時実行可能な状態で待機。
