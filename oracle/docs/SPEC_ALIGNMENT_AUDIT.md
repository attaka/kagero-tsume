# 独立参照オラクル 仕様整合性監査書（SPEC_ALIGNMENT_AUDIT）

* **対象ブランチ / 作業ツリー**: `/Users/ataka/kagero-tsume-oracle` (`feat/independent-oracle`)
* **参照仕様凍結候補（GMN-00）**: `b4d88dc8be74c35c0d031b3e0f5e3eceb0409e25`（状態: `SPEC_REVISED_PENDING_FREEZE`、未凍結）
* **参照最終数学成果（GMN-01）**: `169b25a9ebefaafbb44e9b428c623df25b88f617`（Lean 4.36.0 形式化 `formal/KageroPhase2.lean` ほか）
* **注記**: 本監査書は正式仕様の凍結を独断で行うものではない。正式仕様の凍結完了後、同一のコマンド・設定プロファイルで適合性を即座に再検証できる状態（Post-Freeze Compliance Readiness）を確立することを目的とする。

---

## 1. GMN-00 仕様凍結候補（`b4d88dc`）との項目別突合

| 仕様項目 | GMN-00（`b4d88dc`）の定義 | GMN-02 独立オラクルの実装・対応状況 | 適合状態 | 根拠分類 |
|---|---|---|---|---|
| **基本プロファイル（`core.v1`）** | `single_king + remaining + contract_b + none_base_model + uchifuzume:forbidden` | デフォルト設定（`--white-hand remaining --history-contract b --rep-threshold 2 --rep-key exact --def-uchifuzume forbid --terminal-order rep_first`）が完全一致 | **完全整合** | `PROVEN`（設定対応） / `EMPIRICALLY_VERIFIED`（全テスト通過） |
| **双玉（`dual_king`）と駒数保存（PRE-03a）** | `dual_king` は駒数保存（PRE-03a）を満たし、優越関係（hand dominance）は無効化 | 独立オラクルは TT・優越関係を一切使用しない全幅木探索。`parse_sfen` で標準駒数上限を厳格検証し、単玉・双玉の双方で `O12`・`O13`・`deep_ply_suite`・`inferior_hand_audit` を検証済み | **完全整合** | `PROVEN`（非依存構造） / `EMPIRICALLY_VERIFIED` |
| **初期履歴の妥当性条件（5条件）** | 初期 SFEN 合法性・王手整合性・履歴遷移合法性・終端重複の扱い | `--prefix-moves` 指定時に全手合法性検査（`apply_usi_move_checked`）を実行し、初期非手番玉王手・二歩・行き所のない駒・駒数超過・不正手数を拒否（`O14`、除外8局面監査） | **整合**（正式仕様凍結後に5条件の細部エラーコード対応を再確認） | `EMPIRICALLY_VERIFIED` |
| **反復レジーム（4レジーム）と `hand_ge -> REPETITION` 禁止** | 履歴契約 B/A・閾値 2/4 を明確に分離。`ADV-06C`: `inferior_hand`（`hand_ge`）を `REPETITION` 葉として証明書に混入させることを禁止 | オラクル本体は `--history-contract b|a`、`--rep-threshold 2|4`、`--rep-key exact|inferior_hand` をすべて明示パラメータ化。`cert_checker.py` は証明書記載の `policy` に厳密照合し、`core.v1`（`rep_key=exact`）での `inferior_hand` 葉は即座に拒否 | **完全整合** | `PROVEN`（検査規則） / `EMPIRICALLY_VERIFIED` |
| **証明書スキーマ（`kagero.cert.v1` / `tsume.cert.v1`）** | `MATE` / `UPPER_BOUND` / `LOWER_BOUND` / `NO_MATE` の4種、DAG 表現、位置的不詰み証明書（`positional` scope） | 独立オラクルは `oracle.cert.v1`（木形式: `MATE_PROOF`, `UNBOUNDED_NO_MATE_PROOF`, `BOUNDED_NO_MATE_PROOF` + `shorter_refutation`）および `positional.nomate.v1`（正規化変換器 `cert_normalizer.py`）を実装。`kagero.cert.v1` との語彙対応は次表のとおり | **構造対応済み**（JSON キー名の1対1アダプタ変換は凍結後に追加可能） | `EMPIRICALLY_VERIFIED` |
| **敵対的テスト（`ADV-01A`..`ADV-11F`）** | 44件の敵対的証明書ケース + 4件のベースケース | オラクル側では `cert_checker.py`（`T01`..`T15`、虚偽 `shortest_guaranteed` 拒否 `T12`..`T15` 含む）および `cert_normalizer.py`（`N01`..`N07`）で同種攻撃を独立検証済み | **対応済み**（凍結後に `ADV-01A`..`ADV-11F` への変換ハーネスを接続可能） | `EMPIRICALLY_VERIFIED` |
| **Gate A / Gate B 分離** | Gate A（仕様・証明検査器健全性）と Gate B（探索器実装・性能）を分離 | 独立オラクルは探索器から完全独立な参照実装・独立検査器として Gate A の基準点を提供 | **完全整合** | `PROVEN`（設計分離） |

### 証明書種別の対応表（`oracle.cert.v1` / `positional.nomate.v1` ↔ `kagero.cert.v1`）

| `kagero.cert.v1`（`b4d88dc`） | GMN-02 独立オラクル側表現 | 変換・検査器 |
|---|---|---|
| `MATE`（最短確定） | `oracle.cert.v1` (`MATE_PROOF` + `claimed_shortest_guaranteed=true` + 随伴 `shorter_refutation`) | `cert_checker.py`（TASK-07 でゼロトラスト検査確立） |
| `UPPER_BOUND`（任意詰み） | `oracle.cert.v1` (`MATE_PROOF` + `claimed_shortest_guaranteed=false`, `--any-mate`) | `cert_checker.py` (`T15`) |
| `LOWER_BOUND`（有界不詰み） | `oracle.cert.v1` (`BOUNDED_NO_MATE_PROOF`, `max_plies = k`) | `cert_checker.py` |
| `NO_MATE`（無界不詰み・位置戦略） | `positional.nomate.v1`（`oracle.cert.v1` の `UNBOUNDED_NO_MATE_PROOF` から正規化） | `cert_normalizer.py`（TASK-08 で実装・G5 152件全件検証） |

---

## 2. GMN-01 最終数学成果（`169b25a`）との突合

| GMN-01 定理・結果（`formal/KageroPhase2.lean`） | GMN-02 独立オラクルの対応・独立検証結果 | 分類 |
|---|---|---|
| `wpos_mono`, `histB_implies_pos`, `pos_implies_histB_empty`, `root_equiv_empty` | 空履歴ルートでの履歴契約 B による木不詰みと位置的不詰み（positional defender strategy）の等価性を、`cert_normalizer.py` の Collapse Lemma 変換器として実装し、G5 152件（複数選択 AND 節点 23件を含む）で 152/152 ゼロトラスト検証を通過 | `PROVEN`（抽象ゲーム定理: GMN-01） / `EMPIRICALLY_VERIFIED`（9×9 具体局面変換: GMN-02） |
| `thm_08_nomate_soundness` | `verify_positional_nomate` が全 OR 王手被覆・単一合法 AND 応手・遷移閉性・`ExactKey` 一意性を独立再実行検査し、改竄 7 種（`N01`..`N07`）を全拒否 | `PROVEN`（検査条件の健全性） / `EMPIRICALLY_VERIFIED` |
| `thm_05_hand_dominance_pos` | 攻方持駒優越単調性（`P4` および `inferior_hand_audit.py` の `move_set_hand_monotonicity` 200/200 違反 0、`uchifuzume_hand_independence` 200/200 違反 0）を実盤面で確認 | `PROVEN`（抽象位置モデル: GMN-01） / `EMPIRICALLY_VERIFIED`（9×9 実装: GMN-02） |
| `thm_dag_01_counterexample`, `thm_01_path1_wins/_path2_loses` | GHI 同一局面・異履歴での判定反転（`G1`, `G2`, `G4`）を 9×9 実盤面で再現済み。さらに非空履歴での `inferior_hand` 判定反転も `inferior_hand_audit.py` で分離確認 | `PROVEN`（反例存在） |
| `OPEN-01`（単一ルート空履歴 9×9 GHI 反例）および `ContractA == PerpetualCheck(4)` | GMN-01 と同じく **未証明（`UNPROVEN`）** として厳格隔離。GMN-02 の探索範囲内で反例未発見であっても健全性証明とは扱わない | `UNPROVEN` |
| 打ち歩詰め再帰の停止性（TASK-06） | 数値深度上限（旧 `depth < 18`）を撤去し、盤上非捕獲歩打ちによる `total_hand_pawns(pos)` の厳密減少（$\mathbb{N}$ 上の整礎順序）で停止性を証明・`assert` 検証 | `PROVEN` |

---

## 3. 正式仕様凍結後の適合性再検証手順（Post-Freeze Compliance Checklist）

正式仕様が凍結された時点で、以下の手順によりオラクルの適合性を機械的に再検証できる：

1. **既定プロファイルのロック確認**: 凍結仕様の `core.v1` パラメータ（`white_hand`, `history_contract`, `rep_threshold`, `rep_key`, `def_uchifuzume`, `terminal_order`）が `tsume_oracle.cpp` のデフォルト値および `SemanticsPolicy` と一致することを確認する。
2. **全独立検証スイートの再実行**: `bash oracle/scripts/run_all.sh` を実行し、以下 10 工程がすべて終了コード 0 で通過することを確認する：
   - Release / ASan+UBSan ビルドおよび内蔵自己テスト（`O01`..`O15`）
   - ゼロトラスト証明書検査器の敵対的テスト（`T01`..`T15`、TASK-07 最短保証偽造検査含む）
   - `oracle.cert.v1 -> positional.nomate.v1` 正規化変換器の敵対的テスト（`N01`..`N07`）および G5 152件回帰テスト（23件の複数選択 AND 事例含む）
   - 厳選・網羅・Kagero 差分スイート（`run_oracle_suite.py`）
   - GHI・反復意味論研究スイート（`ghi_research.py`）
   - 性質ベース検証スイート（`property_tests.py`）
   - `inferior_hand` 空履歴健全性監査（`inferior_hand_audit.py`）
   - 除外8局面監査および 9〜15手深手数検証（`deep_ply_suite.py`）
   - KT・RT・独立オラクル三者差分検証ハーネス（`three_way_harness.py`）
3. **`kagero.cert.v1` 敵対的ケース（`ADV-01A`..`ADV-11F`）の接続**: 正式仕様凍結後、スキーマ名・フィールド名が確定した段階で `oracle/interop/` に `kagero.cert.v1` アダプタを追加し、44件の敵対的ケース全件拒否・4件のベースケース全件受理を確認する（凍結前の独断固定は行わない）。

---

## 4. 残存する未証明・凍結待ち事項（`UNPROVEN` / Pending Freeze）

* **`UNPROVEN`**: 9×9 実盤面における単一ルート空履歴からの GHI 反例（`OPEN-01`）の存否。
* **`UNPROVEN`**: `inferior_hand` の空履歴ルート健全性の、双玉・打ち歩詰め・行き所のない駒・二歩を含む 9×9 全合法局面に対する機械検証済み一般証明（詳細は `GHI_COUNTEREXAMPLES.md` 第7節で隔離）。
* **`UNPROVEN`**: 履歴契約 A と連続王手の千日手（4回）の完全等価性。
* **凍結待ち（Pending Freeze）**: `b4d88dc` の `kagero.cert.v1` 正式凍結および `tsume.cert.v1` との共通化確定。
