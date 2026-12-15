# Kagero 詰将棋エンジン 独立参照オラクル 総合検証報告書（TASK-01〜TASK-25）

- **担当**：GMN-02（独立参照オラクル主任）
- **作業ブランチ**：`feat/independent-oracle`（基点 `2bdd1b1`、本体 `src/`・正本仕様・RT 本体・`main` は一切未変更）
- **一括再現コマンド**：`bash oracle/scripts/run_all.sh`

## 1. TASK-19〜TASK-25 総合結果サマリ

| タスク | 主題 | 実行結果 | 主要実測値 | 詳細報告書 | 認識論的区分 |
|---|---|---|---|---|---|
| **TASK-19** | SatBound Option 1（`9dd7799`）追従・35変異体・`ADV-08D` | **EXIT 0** | ネイティブ **10/10** 一致（`NAT-BE-01/02` 隔離解除）、生敵対 **61/61** 一致、三者 **10/10** 一致、変異体 `KILLED=9 / EQUIV=0 / SURVIVED=0 / INCOMPARABLE=26`、`ADV-08D` 健全性ギャップ 0 | `STAGE2B_CONFORMANCE_REPORT.md` | `EMPIRICALLY_VERIFIED` / `INCOMPARABLE`(旧スキーマ26件) |
| **TASK-20** | Stage 2C（KT `ca969db`）独立受入検証 | **EXIT 0** | 1〜25手 **12/12 PASS**、`hand_ge` 隔離 PASS、非空履歴・反復 PASS、`ProofStore` 異常系 PASS、偽造・不正上界 **7/7 PASS**（KT `ca969db` 直接抽出器 `remaining` 補完欠落 `F06` を独立検出） | `STAGE2C_INDEPENDENT_AUDIT.md` | `EMPIRICALLY_VERIFIED` / `CONDITIONAL`(`F06`修正待ち) |
| **TASK-21** | Stage 2D 先行独立検証基盤（LB・上下界合成） | **EXIT 0** | `stage2d_lb_verifier.py` **16/16 PASS**（LB 健全性・SatBound Option 1・王手欠落・反証手違法・DAG循環・契約不一致・上下界矛盾・最短≠作意分離） | `STAGE2D_VERIFICATION_FOUNDATION.md` | `PROVEN`(抽象論理) / `EMPIRICALLY_VERIFIED`(16/16) |
| **TASK-22** | 無駄合・作意オラクル強化（GMN-01 `5e477e7`） | **EXIT 0** | `mudaai=5/5`（移動合・中合・連続合駒・非合流4件）、`sakui=6/6`（余詰・非限定・駒余り・9手Grade B）、`adv=7/7`（`sakui.cert.v1` 偽造拒否） | `MUDAAI_SAKUI_ORACLE_REPORT.md` | `PROVEN`(抽象非合流・Grade A/B分離) / `EMPIRICALLY_VERIFIED`(18/18) |
| **TASK-23** | 27〜35手独立探索・43/59手部分・有限下界検証 | **EXIT 0** | 17〜25手 **7/7 PASS**（最短証明 **7/7**、25手 2.08M nodes/2.29MB 検証済）、27〜35手 **7/7 有限下界証明**（全幅完全最短 0/7）、`z206`・`okamura-2004` **2/2 有限下界証明**、枯渇時偽不詰み **0 件** | `DEEP_PLY_SCALING_REPORT.md` | `EMPIRICALLY_VERIFIED` / `UNPROVEN`(27手以上全幅完全証明は計算限界) |
| **TASK-24** | `inferior_hand` 実将棋健全性・`C01..C04` ロック・移植仕様 | **EXIT 0** | 1ステップ単調性 **806/806** 違反0、駒数保存飽和 **6/6** 違反0、空履歴 120 局面乖離0、非空履歴反例 `C01..C04` **4/4 永久回帰ロック通過**、偽装搬入拒否確認 | `INFERIOR_HAND_SOUNDNESS_STUDY.md` | `PROVEN`(抽象) / `EMPIRICALLY_VERIFIED`(実測) / `CONDITIONAL`(実将棋一般) / `UNPROVEN`(9×9形式証明) |
| **TASK-25** | Lean 4 形式検証拡張・TCB 縮小 | **EXIT 0** | `OracleVerifierSoundness.lean` **26 定理**（Lean 4 v4.36.0、0 `sorry` / 0 `admit` / 0 独自公理）、GMN-01 47 核心定理対応表・TCB 境界明文化 | `FORMAL_VERIFICATION_REPORT.md` | `PROVEN`(抽象検証論理26定理) / `UNPROVEN`(実装層形式抽出) |

## 2. 厳格 5 区分（認識論的分類）

1. **`PROVEN`（機械証明済み）**：Lean 4 v4.36.0 による 26 定理（最短双対 `h-2`/`h-1`、位置不変非詰み・Collapse Lemma、非循環 DAG 上界・下界、SatBound Option 1、UB+LB 合成と矛盾不可能性、抽象 `HandMonotone` 空履歴健全性、逐次安全縮約・非合流性反例、作意 Grade A/B 厳格分離）。
2. **`EMPIRICALLY_VERIFIED`（独立実測・回帰検証済み）**：`run_all.sh` 全工程（C++ Release/ASan-UBSan 自己テスト、Stage 2B/2C/2D 独立検証、無駄合・作意 18 試験、17〜25手 7/7 最短証明、27〜35手・43手・59手有限下界証明と枯渇安全 0 誤判定、`inferior_hand` 812 境界＋120 局面＋`C01..C04` 永久回帰ロック）。
3. **`CONDITIONAL`（条件付き成立・外部依存あり）**：KT `ca969db` の直接抽出器 `remaining` 補完欠落（`F06`）の本体側修正後再監査、Stage 2D KT 本体実装完了後の即時接続適合性検証、`inferior_hand` の空履歴探索利用限定条件。
4. **`UNPROVEN`（未証明・明示隔離）**：Python/C++ 実装層（9×9 合法手生成器・SFEN/JSON パーサ）の形式検証、9×9 実将棋全体に対する `HandMonotone` の一般形式証明、27手以上の高分岐局面における独立全幅オラクル単体での完全最短証明。
5. **`INCOMPARABLE`（比較不能・入力修復禁止）**：Stage 2B 導入前スキーマ（`claim_scope` / `defender_hand_mode` 欠落）を持つ旧敵対的変異体 26 件（入力修復を行わず厳格分離し、現行スキーマネイティブ試験で DAG 層を網羅）。

## 3. 残存課題・次工程への引き継ぎ

- **KT 本体監査指摘（`F06`）**：`src/proof/extractor_mate.cpp` の `parse_sfen_to_exact_key()` が `initial_sfen` に後手持駒記載のない `remaining` 局面で残余持駒を補完しない点について、本体修正後に `stage2c_independent_audit.py` を再実行して解消を確認すること。
- **Stage 2D 即時適合性接続**：KT Stage 2D（`VALUE_LOWER_BOUND`・上下界合成）の実装が完了次第、`oracle/verifier/stage2d_lb_verifier.py` を接続してゼロトラスト独立受入試験を実施可能。
