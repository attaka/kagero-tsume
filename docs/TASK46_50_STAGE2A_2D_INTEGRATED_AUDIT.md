# Kagero-Tsume Phase 2 Stage 2A〜2D 統合独立受入監査報告（TASK-46〜TASK-50）

- **監査担当**: GMN-04（Phase 2 実装独立受入監査責任者）
- **二重固定コミット**:
  - **監査基盤（`kagero-tsume-adv`）**: `f04eefc` ベース（本報告書コミットにて確定）
  - **被監査実装（`kagero-tsume`）**: `f7d0236b1b52e48e09ed5a2e3c56dbc7cd862987`
- **被監査実装のコミット継承関係（`git log --graph` 実測確認済み）**:
  - `5e590b6`（Stage 2A/2B 修正版）→ `5335868`（Stage 2C 初版）→ `ca969db`（`feat/phase2c-mate-extractor` 硬化版）→ **`f7d0236`**（`feat/phase2d-lower-bound-extractor` Stage 2D）。なお `5e590b6..f7d0236` 間で Stage 2A/2B の `src/proof/{board_key.hpp,cert_json.cpp,sat_bound.hpp,types.hpp,verifier.cpp,verifier.hpp}` への差分は **0行** である。
- **隔離方式**: `git archive <SHA> src/proof` による完全隔離ビルド（ASan/UBSan 有効、作業ツリー非依存）
- **最終裁定権限**: 主任 **GMN-00**（GMN-04 は既存期待値を変更せず、自己承認・正式裁定・main マージ・git push を行わない）

---

## 1. Stage 2A〜2G 統合判定マトリクス（TASK-50）

生ログ: [all_stages_audit_report_v2.json](file:///Users/ataka/kagero-tsume-adv/docs/audit_logs/task46_50/all_stages_audit_report_v2.json) / [stage2cd_f7d0236_live.json](file:///Users/ataka/kagero-tsume-adv/docs/audit_logs/task46_50/stage2cd_f7d0236_live.json)

| ステージ / 対象 | 厳格判定区分 | 実測サマリー（ASan/UBSan） | GMN-00 向け実質勧告 |
|---|---|---|---|
| **Stage 2A** (`G-2A`) | **IUT-PASS** | `33/33 PASS`, CLEAN（`5e590b6`＝`f7d0236` 同一コード） | **APPROVE**（正式裁定待ち） |
| **Stage 2B** (`G-2B-*`) | **IUT-FAIL**（機械ゲート） | `NAT 11/11`, `ADV 61/61`, `MUT 35/35 KILLED`, `JSON 68/69`, CLEAN | **条件付き APPROVE**（Option A＋`bound_plies=0` 裁定待ち） |
| **Stage 2C** (`G-2C`) | **IUT-FAIL** | `7/8 PASS`, **`1 IUT-FAIL (G2C-06)`**, `M2C 6/6 IUT-KILLED`, 独立Python参照器 `6/6 VALID`, CLEAN | **REJECT**（実欠陥 `2C-P2-01` 修正・再実測必須） |
| **Stage 2D** (`G-2D` / `G-2CD-MIN`) | **IUT-PASS** | `10/10 PASS`, `M2D 6/6 IUT-KILLED`, 独立Python参照器交差一致, CLEAN | **技術的 APPROVE**（ただし Stage 2C 継承のため 2C 修正後の統合再実測を推奨） |
| **Stage 2E〜2G** | **UNVERIFIED** | 試作参照変異体 `MF-15..20` **6/6 REF-KILLED**（KT 本体未実装） | **UNVERIFIED（未着手）** |
| **外部オラクル拡張範囲** | **NOT_COMPARABLE** | 非空初期履歴・`dual_king`・`VALUE_LOWER_BOUND`（`core.v1` 外） | 合格集計から完全除外 |
| **再現性欠陥 `P2-5E590B6-01`** | **BLOCKED（要是正）** | `f7d0236` の `.gitignore`（`*manifest*.json`）により `manifest.json` 未追跡継続 | `kagero-tsume` 本体側で `.gitignore` 除外解除要 |

---

## 2. TASK-46：Stage 2C MATE 証明書生成器の独立実装監査（`f7d0236`）

- **ライブ実測結果**: `G2C-01..08` のうち **7/8 PASS・1 IUT-FAIL（`G2C-06`）**、ASan/UBSan 異常 0件。
- **発見した実欠陥 `2C-P2-01`（P2・`G2C-06` IUT-FAIL）**:
  - **箇所**: `src/proof/extractor_mate.cpp:277`（`ca969db` および `f7d0236` の双方に存在）
  - **根本原因**: `MateDagExtractor::extract()` が `parse_sfen_to_exact_key(hdr.initial_sfen, start_turn)` のみを呼び出し、`parse_sfen_checked(hdr.initial_sfen, hdr.ruleset, hdr.attacker, ProfileScope::KAGERO_INTERNAL, start_turn)`（Stage 2D `extractor_lb.cpp:77` では使用済み）を呼んでいない。また生成後の自己検証も行わない。
  - **再現**: `Ruleset::core_v1()`（`king_mode == SINGLE_KING`）に対し双玉 SFEN `7lk/9/8P/9/9/9/9/9/4K4 b G 1` を投入すると、`MateDagExtractor::extract()` が **`VerificationStatus::VALID / NONE`** で **不正な証明書** を返す（同一証明書を `IndependentVerifier::verify()` へ渡すと `INVALID/MALFORMED_HEADER_OR_SFEN` で拒否される）。
  - **修正要求**: `extractor_mate.cpp:277` を `parse_sfen_checked(...)` へ置換し、単玉/双玉・駒総数保存則・手番文字大小を抽出入口で厳格検証すること。
- **独立参照器交差検証（共通欠陥探索）**: `MateDagExtractor` / `LowerBoundDagExtractor` が生成した全6件の有効証明書 JSON を、C++ コードを一切共有しない独立 Python 参照検証器（`adversarial_harness.py`）で交差検証した結果、**6/6 VALID 一致**を確認した（共通欠陥による偽証明受入なし）。
- **Stage 2C ライブ変異体注入（`M2C-01..06`）**: **6/6 IUT-KILLED**（`M2C-01` 上界クランプ除去、`M2C-02` 期限予算、`M2C-03` 外部停止、`M2C-04` 打ち歩詰め共通バイパス、`M2C-05` 原子保存失敗シミュレーション、`M2C-06` 奇数履歴開始手番混同）。

---

## 3. TASK-47：Stage 2D 下界証明書生成器・最短性統合器の独立実装監査（`f7d0236`）

- **ライブ実測結果**: `G2D-01..04` および `G2CD-01..06` の **10/10 IUT-PASS**、ASan/UBSan 異常 0件。
- **閾値境界・オーバーフロー検証**:
  - 独立 Python エンジンで $V^*(P) = 3$（1手詰なし・厳密3手詰）と証明した局面 `6llk/6l2/6l1P/7G1/9/9/9/9/9 b 2S 1` に対し、`d=1: VALID`, `d=2 (V*-1): VALID`, `d=3 (V*): UNKNOWN`, `d=4 (V*+1): UNKNOWN` を実測確認（`G2D-03`）。
  - `bound_plies = 0`（`G2D-01`）は 1手詰可能局面でも `BOUND_EXHAUSTED` で合法 `VALID (lb=0)`、`bound_plies = 1`（`G2D-02`）は詰み葉のため `UNKNOWN/INVALID_TERMINAL` で拒否。
  - `SatBound::MAX_FINITE`（`UINT32_MAX - 1`）は `NO_CHECKS` 局面で `VALID (Infinite)`、`UINT32_MAX` オーバーフローは `UNKNOWN/MALFORMED_HEADER_OR_SFEN` で拒否（`G2D-04`）。
- **最短性証明と単なる詰み証明の厳格分離（`ShortestProofIntegrator`）**:
  - `UB(3) + LB(2) -> SHORTEST_CERTIFIED (3 plies)`（構造体・JSON 双方、`G2CD-01`）
  - `UB(3)` のみ -> `UB_ONLY`（`shortest_certified=false`, `G2CD-02`）
  - `LB(2)` のみ -> `LB_ONLY`（`shortest_certified=false`, `G2CD-03`）
  - `UB(3) + LB(0)` -> `UNDETERMINED_GAP`（`G2CD-04`）
  - 根 SFEN 不一致・ruleset 不一致・空/壊れ JSON -> `UNDETERMINED_VERIFICATION_FAILED`（fail-closed、`G2CD-05/06`）
- **Stage 2D ライブ変異体注入（`M2D-01..06`）**: **6/6 IUT-KILLED**（詰み葉の `BOUND_EXHAUSTED` 許容、`MAX_FINITE` 検査除去、`UB_ONLY`/`LB_ONLY`/`GAP` の最短性誤昇格、`headers_compatible` 除去）。
- **非阻害 P3 所見（`2D-P3-01`・完全性境界メモ）**: `src/proof/extractor_lb.cpp:269` の失敗キャッシュ `min_failed_rem_` が `ExactBoardKey` のみをキーとしており `path_rec_`（経路履歴）を区別しない。不健全な `VALID` は生じない（fail-closed）が、別履歴経路で `REPETITION` 葉により下界成立し得るケースで探索不完全性（偽 `UNKNOWN`）を生じ得る。

---

## 4. TASK-48：実将棋 9×9 無駄合非合流性の探索拡張

生ログ: [task48_shogi_mudaai_search.json](file:///Users/ataka/kagero-tsume-adv/docs/audit_logs/task46_50/task48_shogi_mudaai_search.json)（スクリプト: `tests/adversarial/run_task48_shogi_mudaai_search.py`）。

- **探索条件**: 独立 Python 9×9 厳密ルールエンジン＋厳密合駒フィルタ（玉移動・駒取りを除外し、王手線上の空きマスへの合駒のみを対象）、探索深さ $\le 3$ 手、縮約候補辺 $\le 4$ 辺の全順列（最大 $4! = 24$ 通り）を網羅比較。
- **探索結果（実測済み）**: 5複合分類（移動合 12 / 中合 12 / 連続合 12 / 持駒枯渇 12 / 打ち歩詰め複合 12）の計 **60合法9×9局面** を評価し、複数合駒候補を持つ **14節点** について全縮約順序を比較した結果、真の無駄合非合流反例は **0件（未発見）** であった。
- **未検証範囲の明示**: 5手以上の深手数詰み、深部での持駒枯渇連鎖、5辺以上の同時相互排他合駒は **UNVERIFIED** であり、本結果は **非合流性の不存在証明としては扱わない**。

---

## 5. TASK-49：監査基盤の完全再現性および独立性再監査

- **二重固定と `git archive` 完全隔離**: `run_all_stages_audit.py` v2 にて `audit_harness_commit`（`kagero-tsume-adv` HEAD）と `target_commit`（`kagero-tsume` `--commit` 必須）の双方を 40文字 SHA で固定記録し、すべて `git archive` 隔離ビルドで実行。
- **`P2-5E590B6-01` 解消状況（実測済み）**: `/Users/ataka/kagero-tsume` の `f7d0236` 時点でも `.gitignore` に `*manifest*.json` が残存し、`docs/phase2_adversarial_dataset/manifest.json` は **未追跡のまま（未解消）** である。一方、監査リポジトリ `/Users/ataka/kagero-tsume-adv` の `git archive HEAD` では全71ケース＋両マニフェストが完全再現可能であることを TASK-42 回帰試験で確認済み。
- **Option A / B 未適用パッチの整合維持**: GMN-00 正式裁定前につき既存期待値（`run_strict_json_audit.py` 等）は無変更維持。未適用パッチ `docs/patches/post_ruling_option_{a,b}_minimal.patch` は引き続きクリーン適用可能。

---

## 6. P0〜P3 欠陥台帳・GMN-00 正式裁定待ち事項・再受入条件

| ID | 重大度 | 対象 | 状態 | 内容・修正要求 / 再受入条件 |
|---|---|---|---|---|
| **2C-P2-01** | **P2** | `f7d0236:src/proof/extractor_mate.cpp:277` | **OPEN（Stage 2C REJECT 根拠）** | `parse_sfen_to_exact_key` を `parse_sfen_checked` へ置換し、`G2C-06`（単玉設定での双玉SFEN）を拒否すること。再受入条件: `G-2C` 8/8 PASS＋`M2C-01..06` 6/6 KILLED＋ASan/UBSan CLEAN。 |
| **P2-5E590B6-01** | **P2** | `f7d0236:.gitignore` | **OPEN（再現性欠陥）** | `kagero-tsume` 本体側で `docs/phase2_adversarial_dataset/manifest.json` の `.gitignore` 除外を解除し、`git archive` から `test_phase2b` が完結すること。 |
| **2D-P3-01** | **P3** | `f7d0236:src/proof/extractor_lb.cpp:269` | **OPEN（非阻害・完全性メモ）** | `min_failed_rem_` の履歴非考慮による偽 `UNKNOWN` 可能性（健全性影響なし）。必要に応じ `path_rec_` 非空時は記録スキップを検討。 |
| **GMN-00 裁定待ち** | — | `2B-01` Option A/B・`bound_plies=0` | **BLOCKED（GMN-00 裁定待ち）** | Option A＋`bound_plies=0` 許容の正式裁定後、未適用パッチ適用により `G-2B-JSON` 69/69（70/70）PASS を確認。 |

## 7. 再現コマンド

```bash
cd /Users/ataka/kagero-tsume-adv

# Stage 2C/2D ライブ隔離監査 + 独立Python参照器交差検証 + 12変異体ライブ注入
python3 tests/adversarial/run_stage2cd_live_audit.py \
  --repo /Users/ataka/kagero-tsume --commit f7d0236 \
  --out-json docs/audit_logs/task46_50/stage2cd_f7d0236_live.json

# TASK-48 実将棋 9x9 60合法局面 無駄合非合流性探索
python3 tests/adversarial/run_task48_shogi_mudaai_search.py

# TASK-50 全ステージ統合オーケストレータ（二重コミット固定）
python3 tests/adversarial/run_all_stages_audit.py \
  --repo /Users/ataka/kagero-tsume --commit f7d0236 \
  --out-dir docs/audit_logs/task46_50 \
  --reuse-2ab-report docs/audit_logs/task36_5e590b6/acceptance_report.json \
  --reuse-2cd-report docs/audit_logs/task46_50/stage2cd_f7d0236_live.json
```
