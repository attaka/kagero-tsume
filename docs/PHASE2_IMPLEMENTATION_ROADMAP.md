# Kagero-Tsume Phase 2 実装ロードマップ（PHASE2_IMPLEMENTATION_ROADMAP — 最終整合版）

- **正本準拠先**: GMN-00 `b4d88dc:docs/PHASE2_IMPLEMENTATION_PLAN.md` および `5faf988:docs/PHASE2_FREEZE_RECORD.md`
- **突合最新基準**: GMN-00 (`b4d88dc`), GMN-01 (`169b25a`), GMN-02 (`9ad2e9f`), GMN-04 (`fe41c063`), RT (`c3ead9d`)
- **位置付け**: 本書は GMN-00 正本計画に GMN-01/02/04 の最終成果（Lean 4.36.0 検証・`oracle.cert.v1`・61 ケース 27 変異体 100% 検出・`PAR-01..06`）と現在の進捗（ゲート A 凍結承認済み・Stage 2A 着手 `fd690fb`）を反映した統合ロードマップである。

---

## 1. 段階依存関係とゲート構成

```
[ゲート A: Kagero Phase 2 単独仕様凍結 — b4d88dc / 5faf988 承認済み]
  └─▶ Stage 2A (ExactBoardKey / Profile / 初期履歴 / SatBound / VerifyBudget) [着手済み: fd690fb]
        └─▶ [REC-01 (SatBound d+1) / REC-02 (ID衝突) / REC-03 (ADV-05F) 確認]
              └─▶ Stage 2B (IndependentVerifier + JSON厳格パーサ + 47件/61件/27変異体100% + TCB差分)
                    ├─▶ Stage 2C (Mate / ValueUpperBound 抽出器 + hand_ge 非変換分離)
                    ├─▶ Stage 2D (ValueLowerBound 抽出器 + 最短性上下界統合)
                    ├─▶ Stage 2E (NoMate 位置不変戦略抽出器)
                    └─▶ Stage 2F (kagero.cert.v1 CLI + tsume.cert.v1 アダプタ) ◀── [ゲート B: RT改善 RT-PROP-01..03]
                          └─▶ Stage 2G (三者差分 + oracle.cert.v1 + formal-52 退行ゼロ + PAR-01..06 + サニタイザ)
```

---

## 2. Stage 2A〜2G 詳細計画（GMN-00 `b4d88dc` 正本＋最新監査基準統合）

| Stage | 対象ファイル（予定） | 受入基準（AC） | 必須テスト・回帰（最新基準統合） | 独立レビュア | 現在状態 |
| --- | --- | --- | --- | --- | --- |
| **2A** | `src/proof/types.hpp`, `src/proof/board_key.hpp`, `src/proof/sat_bound.hpp` | ・`ExactBoardKey`（盤面+持駒+手番完全一致）<br>・`SatBound`（`Infinite \| Finite(0..UINT32_MAX-1)`、`sat_add1` 飽和検知）<br>・`VerifyBudget`・`core.v1` / 内部プロファイル定義 | 単体テスト：`ExactBoardKey` 衝突ゼロ、`SatBound` 境界（`ADV-08D/08E` 基礎）、`PRE-03a` 40 枚保存則・超過拒否（`ADV-11J` 基礎） | **GMN-01 / GMN-03** | **着手済み**（`fd690fb`、別途レビュー対象） |
| **2B** | `src/proof/verifier.hpp`, `src/proof/verifier.cpp`, `src/proof/cert_json.cpp` | ・`DfPnSolver` / TT 非参照（ビルド分離）<br>・未知 JSON フィールド禁止、4 段階評価順厳守<br>・`ADV-11A` = `UNKNOWN (exit 2)`<br>・`AncUnion`/`Reach`・`Dep(v)`・履歴 5 条件・`ContractA/B`<br>・**前提**: `REC-01`（`SatBound` `d+1` オフセット）GMN-00 裁定確定 | ・GMN-00 正本 **47 件全一致** + GMN-04 `fe41c063` **`confirmed` 52 件全一致**（偽受入 0、`ADV-11F` ID 衝突分離）<br>・**変異テスト 27/27（100%）検出**（`ADV-01E`, `ADV-02F`, `ADV-11J` 必須）<br>・素朴疑似合法手差分テスト（単玉/双玉/打歩詰/二歩/ピン）<br>・`THM-DAG-01`, `ADV-06C` 拒否 | **GMN-03 / GMN-04** | **承認待ち**（`REC-01..03` 確認後） |
| **2C** | `src/proof/extractor_mate.cpp`, `src/kagero_tsume.cpp`（境界接続） | ・探索結果と証明結果の独立管理<br>・`hand_ge` カット依存時は `REPETITION` 変換禁止（厳密一致再構築または `UNKNOWN`） | `SOL-01`〜`SOL-04`, `SOL-11`, **`PAR-01`〜`06`**（1T/2T/4T/8T 証人属性・作品属性分離）, `T42` 100 回連続実行 | **GMN-01 / GMN-04** | 未着手 |
| **2D** | `src/proof/extractor_lb.cpp`, `src/kagero_tsume.cpp` | ・`initial_history_moves == []` 時のみ $n=1$ または $\text{Mate}_{\le n} \land \text{NoMate}_{\le n-2}$ で `strict_mate_exact`<br>・抽出失敗時は `strict_mate_upper_bound` へ安全降格 | `SOL-08`（`T08` 5 手詰上下界統合）, `ADV-03D`/`ADV-01E`, `ADV-05B/C/G`, `ADV-06C / CNT-01` | **GMN-01 / GMN-02** | 未着手 |
| **2E** | `src/proof/extractor_nomate.cpp` | ・閉じた位置不変戦略のみ出力（`BOUND_EXHAUSTED`/`REPETITION` 禁止）<br>・`hand_ge` / 非空履歴時は `UNKNOWN` 降格 | `BASE-04`, `ADV-03A/B/C`, `ADV-04B`, `ADV-06C`（`UNKNOWN` 降格確認） | **GMN-01 / GMN-04** | 未着手 |
| **2F** | `src/cli_cert.cpp`, `src/proof/interop_core_v1.cpp` | ・`--export-cert` / `--verify-cert` 別プロセス（TT ゼロ）検証一致<br>・終了コード `0=VALID / 1=INVALID / 2=UNKNOWN`<br>・`tsume.cert.v1` 3 層変換（未対応プロファイル・未証明変換は `UNKNOWN` 隔離） | `TV-01`〜`TV-14`, `ADV-11A`〜`11J`, 1 バイト／1 手改ざん拒否テスト<br>・**ゲート B**: RT 側 `RT-PROP-01..03` 完了後に `INTEROP-01` 62/62 再検証 | **GMN-03** | 未着手 |
| **2G** | `tests/phase2_*`, ベンチマーク・サニタイザ | ・`-Wall -Wextra -Werror` 警告 0<br>・ASan + UBSan + TSan エラー 0<br>・`formal-52`（4T 20M）で Phase 1 (`f986517`) 比退行 0<br>・`search_ms` / `cert_build_ms` / `verify_ms` 分離計測<br>・**作意**推定モード（`--sakui-mode`）は数学的詰み検証と厳格分離 | ・GMN-02 `9ad2e9f`（`tsume_oracle` + `oracle.cert.v1` + `cert_checker.py`）小規模差分検証<br>・`PAR-01`〜`06`（1T/2T/4T/8T）最終確認<br>・RT (`c3ead9d` 以降) ゲート A/B 分離確認 | **GMN-02 / 全員** | 未着手 |

---

## 3. ガバナンス原則（変更禁止事項）

- 各 Stage は独立レビュアの承認なく次 Stage へ進まない。
- **自己承認禁止**: 自身が作成した設計・コード・テストを自ら承認しない。
- **`main` マージおよび `git push`** は Stage 2G 完了後に研究責任者の明示承認をもってのみ実施する。
