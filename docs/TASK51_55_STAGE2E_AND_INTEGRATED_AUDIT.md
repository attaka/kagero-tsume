# TASK-51〜TASK-55 独立監査報告書（Stage 2E ライブ実装監査・2C-P2-01 正式修正要求・証明書間整合性・深層無駄合探索・統合オーケストレータ v3）

- **監査主体**: GMN-04（Phase 2 独立受入監査責任者）
- **監査対象固定コミット**:
  - Stage 2C: `ca969db`
  - Stage 2D: `f7d0236`
  - Stage 2E: `d352ab70de424604a955ffd2f3e5a3625498800c`（`5e590b6 -> 5335868 -> ca969db -> f7d0236 -> d352ab7` の線形継承を `git log` / `git diff` にて実測確認）
- **監査ハーネス worktree**: `/Users/ataka/kagero-tsume-adv`（ブランチ `feat/phase2-adversarial-v2`）
- **正式裁定権**: GMN-00 に全面留保（自己承認・`merge`・`push`・KT `src/` 編集・既存 2A/2B テスト期待値変更はいずれも未実施）

---

## 0. エグゼクティブ・サマリー（全ステージ独立監査判定表）

| ステージ / 監査領域 | 対象コミット | 分類（厳密分離） | 技術所見（GMN-04 勧告） | 備考・未解決事項 |
| :--- | :--- | :--- | :--- | :--- |
| **Stage 2A** | `5e590b6`（`d352ab7` 変更0行） | `IUT-PASS` | 技術的 APPROVE 維持 | `33/33 PASS`, ASan/UBSan CLEAN（正式受入は GMN-00 留保） |
| **Stage 2B** | `5e590b6`（`d352ab7` 変更0行） | `IUT-FAIL`（機械ゲート） | 条件付き APPROVE 維持 | `G-2B-JSON 68/69`（GMN-00 Option A/B・`bound_plies=0` 裁定待ち） |
| **Stage 2C** | `ca969db`（`d352ab7` 変更0行） | **`IUT-FAIL`** | **REJECT 維持** | **`2C-P2-01`**（`single_king`/`dual_king` 双方向で生成器契約違反）。修正パッチ準備済み |
| **Stage 2D** | `f7d0236`（`d352ab7` 変更0行） | **`IUT-PASS`** | **技術的 APPROVE 勧告** | `10/10 PASS`, ライブ変異体 `6/6 KILLED`, ASan/UBSan CLEAN（P3-01 非ブロッキング） |
| **Stage 2E** | **`d352ab7`** | **`IUT-PASS`** | **技術的 APPROVE 勧告** | **`G2E-01..08` 全8/8 PASS**（閉循環含む）, **Python独立参照検証器 4/4 VALID**, **非等価ライブ変異体 6/6 KILLED + 証明済み等価 1/1**, ASan/UBSan CLEAN |
| **クロスステージ入力境界 (XIN)** | `d352ab7` | **`IUT-FAIL`** | Stage 2C 要修正 / 2D・2E 合格 | `XIN-01`/`XIN-02` のみ Stage 2C が `VALID(CONTRACT_VIOL)`。Stage 2D・2E は `8/8` 全拒否 |
| **証明書間整合性 (XCON)** | `d352ab7` | **`IUT-PASS`** | 合格 | `3/3 PASS`（MATE/NO_MATE排他、UB/LB非矛盾、異履歴合成拒否） |
| **Stage 2F / 2G** | 未実装 | **`UNVERIFIED`** | 実装受領待ち | 参照プロトタイプ変異体 `6/6 REF-KILLED` のみ（KT本体は `UNVERIFIED`） |
| **外部オラクル拡張領域** | — | **`NOT_COMPARABLE`** | 比較対象外 | `core.v1` 外（非空履歴・双玉・LB・NO_MATE）を合格扱いしない |
| **リポジトリ衛生 (`P2-5E590B6-01`)** | `d352ab7` | **OPEN** | 要修正（`kagero-tsume`側） | `.gitignore` の `*manifest*.json` により `manifest.json` 未追跡継続 |

---

## 1. TASK-51：Stage 2E ライブ独立実装監査（`d352ab70de424604a955ffd2f3e5a3625498800c`）

### 1.1 隔離ビルドおよび変更範囲検証
- `git diff --stat f7d0236..d352ab7` により、Stage 2A〜2D の既存ファイル変更が **0行** であり、追加ファイルは `src/proof/extractor_nomate.hpp`（43行）、`src/proof/extractor_nomate.cpp`（342行）、`tests/test_phase2e.cpp`（367行）のみであることを確認した。
- `tests/adversarial/run_stage2e_live_audit.py` により `git archive d352ab7 src/proof` から隔離展開し、`clang++ -std=c++20 -fsanitize=address,undefined` でビルド・実行した（生ログ: `docs/audit_logs/task51_55/stage2e_d352ab7_live.json`）。
- **ASan / UBSan**: **CLEAN（異常0件）**。

### 1.2 Stage 2E 独立ケース実測結果（`G2E-01..08`: 8/8 IUT-PASS）

| ケースID | 検証対象 | 実測結果 | 独立Python参照検証器クロスチェック |
| :--- | :--- | :--- | :--- |
| `G2E-01` | 真の不詰（`NO_CHECKS` 葉のみ） | **IUT-PASS** | **`VALID` / `NONE`（完全一致）** |
| `G2E-02` | 真の不詰（`ATTACK_ALL` + `DEFEND_CHOICE` + `NO_CHECKS`, 3ノード） | **IUT-PASS** | **`VALID` / `NONE`（完全一致）** |
| `G2E-03` | 1手詰み局面からの偽 `NO_MATE` 生成防止 | **IUT-PASS** (`UNKNOWN/INVALID_TERMINAL`) | N/A（証明書非生成） |
| `G2E-04` | 3手詰み局面からの偽 `NO_MATE` 生成防止 | **IUT-PASS** (`UNKNOWN/INVALID_TERMINAL`) | N/A（証明書非生成） |
| `G2E-05` | 予算枯渇・外部停止・深さ制限の `UNKNOWN` 分離（fail-closed） | **IUT-PASS** (`VERIFY_TIME_LIMIT` / `VERIFY_EXTERNAL_STOP` / `VERIFY_NODE_LIMIT`) | N/A |
| `G2E-06` | 双玉（`dual_king`）での真の不詰生成・検証 | **IUT-PASS** | **`VALID` / `NONE`（完全一致）** |
| `G2E-07` | `strict_hint_only` + 違法ヒント時の fail-closed | **IUT-PASS** (`UNKNOWN`) | N/A |
| `G2E-08` | **真の閉循環閉グラフ `NO_MATE`**（`8k/9/7P1/9/9/9/9/9/9 b R 1`、`has_cycle=true`） | **IUT-PASS** | **`VALID` / `NONE`（完全一致）** |

- **C++ `IndependentVerifier` と独立 Python 参照検証器（`adversarial_harness.verify_cert`）のクロスチェック**: 生成された全4証明書（閉循環グラフ `G2E-08` および双玉 `G2E-06` を含む）で **4/4 完全一致（`VALID/NONE`）**。
- **外部オラクル適用区分**: `NO_MATE` および双玉は外部オラクルの `core.v1` 対象外であるため、`NOT_COMPARABLE` として厳密分離した。

### 1.3 Stage 2E ライブ変異体注入実測結果（`M2E-01..07`）

`extractor_nomate.cpp` に対するライブソース変異注入（7変異体）の実測結果は以下の通り：

| 変異体ID | 注入内容 | 分類 | 殺傷ケース / 証明根拠 |
| :--- | :--- | :--- | :--- |
| `M2E-01_ALLOW_MATED_AS_NOMATE` | 詰み終端（応手0）を不詰成功として返却 | **`IUT-KILLED`** | `G2E-03`, `G2E-04` |
| `M2E-02_SKIP_SFEN_CHECKED` | `parse_sfen_checked` 失敗判定を無効化 | **`IUT-KILLED`** | `XIN-03`, `XIN-06` |
| `M2E-03_SKIP_DEADLINE_BUDGET` | `force_deadline_expired` チェックを無効化 | **`IUT-KILLED`** | `G2E-05` |
| `M2E-04_SKIP_EXTERNAL_STOP` | `external_stop` チェックを無効化 | **`IUT-KILLED`** | `G2E-05` |
| `M2E-05_SKIP_ATTACK_ALL_COMPLETENESS` | 攻方全合法王手の列挙ループをスキップ | **`IUT-KILLED`** | `G2E-03`, `G2E-04` |
| `M2E-07_DISABLE_CYCLE_BACK_EDGE` | `visiting_` バックエッジ検出を無効化 | **`IUT-KILLED`** | `G2E-08` |
| `M2E-06_SKIP_HEADER_VALIDATE` | `validate_header_metadata` 判定を無効化 | **`PROVEN_EQUIVALENT`** | **等価性証明**: `NoMateBuilder::run()` は `hdr` の固定フィールド（`format_version`, `certificate_kind`, `bound_plies`, `claim_scope`, `initial_history_moves`）を正当値に固定構成し、外部入力 `req_.ruleset` は直後の `extractor_nomate.cpp:54` `parse_sfen_checked()` → `types.hpp:443` `check_ruleset_support(ruleset, scope)` により完全被覆されるため、観測可能挙動が恒等である。 |

- **集計**: 非等価変異体 **6/6（100%）`IUT-KILLED`**、等価変異体 **1/1 証明済み**、未検証・生存 **0件**。

---

## 2. TASK-52：`2C-P2-01` 正式修正要求書およびクロスステージ入力境界監査

### 2.1 `2C-P2-01` 正式修正要求書（GMN-00 宛）
- **欠陥ID**: `2C-P2-01`（深刻度: **P2 — 生成器成功契約違反**）
- **健全性欠陥との区別**: `IndependentVerifier::verify()` は当該不正証明書を `MALFORMED_HEADER_OR_SFEN` で確実に拒否するため、**検証器の健全性欠陥（偽証明の誤受理）ではない**。しかし、**生成器成功契約（「`extract()` が `VALID` を返した全証明書は `IndependentVerifier` を通過しなければならない」）に対する明確な違反**である。
- **根本原因**: `src/proof/extractor_mate.cpp:277` が `parse_sfen_to_exact_key(hdr.initial_sfen, start_turn)` を呼び出しており、Stage 2D（`extractor_lb.cpp:72`）および Stage 2E（`extractor_nomate.cpp:54`）が採用している `parse_sfen_checked(...)` による王枚数・ルール整合チェック（`single_king` での攻方玉混入禁止、`dual_king` での攻方玉必須）をバイパスしている。
- **最小再現ケース（双方向実証）**:
  1. `XIN-01`: `ruleset.king_mode = SINGLE_KING`, `sfen = "7lk/9/8P/9/9/9/9/9/4K4 b G 1"` → `MateDagExtractor::extract()` が `VALID` を返却するが、`IndependentVerifier::verify()` は `MALFORMED_HEADER_OR_SFEN` で拒否。
  2. `XIN-02`: `ruleset.king_mode = DUAL_KING`, `sfen = "7lk/9/8P/9/9/9/9/9/9 b G 1"` → `MateDagExtractor::extract()` が `VALID` を返却するが、`IndependentVerifier::verify()` は `MALFORMED_HEADER_OR_SFEN` で拒否。
- **未適用最小修正パッチ**: `docs/patches/fix_2c_p2_01_extractor_mate_sfen_checked.patch`
  - 変更内容: `src/proof/extractor_mate.cpp:277` の `parse_sfen_to_exact_key` を `parse_sfen_checked(hdr.initial_sfen, hdr.ruleset, hdr.attacker, ProfileScope::KAGERO_INTERNAL, start_turn)` に置換（変更1箇所・正味+1行）。
  - 適用検証: `git -C /Users/ataka/kagero-tsume apply --check /Users/ataka/kagero-tsume-adv/docs/patches/fix_2c_p2_01_extractor_mate_sfen_checked.patch` → **`PATCH_APPLY_CHECK_OK`**（KT本体は無変更）。
- **修正後の合格条件**: `G2C-06`、`XIN-01`、`XIN-02` がすべて `2C=UNKNOWN`（契約違反0件）となり、既存 Stage 2C 全ケース・全6変異体・ASan/UBSan が完全通過すること。

### 2.2 クロスステージ入力境界マトリクス実測結果（`XIN-01..08`）

| ケースID | 敵対的入力 | Stage 2C | Stage 2D | Stage 2E | 判定 |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `XIN-01` | `single_king` + 双玉SFEN | **`VALID (CONTRACT_VIOL)`** | `UNKNOWN` | `UNKNOWN` | **IUT-FAIL (`2C-P2-01`)** |
| `XIN-02` | `dual_king` + 単玉SFEN | **`VALID (CONTRACT_VIOL)`** | `UNKNOWN` | `UNKNOWN` | **IUT-FAIL (`2C-P2-01`)** |
| `XIN-03` | 玉方玉欠落 | `UNKNOWN` | `UNKNOWN` | `UNKNOWN` | IUT-PASS |
| `XIN-04` | 玉方玉重複 | `UNKNOWN` | `UNKNOWN` | `UNKNOWN` | IUT-PASS |
| `XIN-05` | 過剰持駒（歩19枚） | `UNKNOWN` | `UNKNOWN` | `UNKNOWN` | IUT-PASS |
| `XIN-06` | 手番大文字 `'B'` | `UNKNOWN` | `UNKNOWN` | `UNKNOWN` | IUT-PASS |
| `XIN-07` | 未対応 `defender_hand_mode=explicit` | `UNKNOWN` | `UNKNOWN` | `UNKNOWN` | IUT-PASS |
| `XIN-08` | 未対応 `mudaai_mode=99` | `UNKNOWN` | `UNKNOWN` | `UNKNOWN` | IUT-PASS |

---

## 3. TASK-53：Stage 2A〜2E 統合敵対的監査（証明書間整合性）

`XCON-01..03` の実測結果（生ログ: `docs/audit_logs/task51_55/stage2e_d352ab7_live.json`）：
- **`XCON-01` (`IUT-PASS`)**: 4局面（不詰2・詰み2）に対し `MateDagExtractor` と `NoMateDagExtractor` が同一局面で同時に `VALID` を返す矛盾は **0件**。
- **`XCON-02` (`IUT-PASS`)**: 3手詰み局面（$V^*=3$）に対し `VALUE_UPPER_BOUND(3)` は `VALID`、`VALUE_LOWER_BOUND(3)` は拒否（`UB/LB` 矛盾 **0件**）。
- **`XCON-03` (`IUT-PASS`)**: 非空履歴付き `MATE` 証明書と空履歴 `LB` 証明書の `ShortestProofIntegrator::integrate()` 合成は `UNDETERMINED_VERIFICATION_FAILED`（`shortest_certified=false`）で確実に fail-closed 拒否。

---

## 4. TASK-54：実将棋 9×9 深層真の無駄合非合流性探索（ビットマスク状態空間 DP）

- **実行スクリプト**: `tests/adversarial/run_task54_deep_mudaai_search.py`
- **生ログ**: `docs/audit_logs/task51_55/task54_deep_mudaai_search.json`
- **探索規模と手法**:
  - TASK-48（60局面・深さ3・最大4辺・$k!$ 総当たり）から拡張し、**6戦術クラス・90候補（89合法9×9局面）・最大深さ5手・最大6辺ビットマスク状態空間 DP（TTメモ化付き）** を実装・実測（所要55.3秒）。
  - 合駒フィルタは「非玉の空きマスへの合駒打ちまたは移動合」に厳格限定。
  - **複数合駒ノード**: 11ノード（**全11ノードが合駒5手以上 `ge5_interpose_nodes = 11`**）、**691 個の安全部分集合状態**を厳密評価。
- **発見事項の厳密二層分類**:
  1. **境界型非合流（Boundary / Empty-Evasion-Guard Non-Confluence）— 2件実測確認**:
     - 再現局面: `uchifu_9_PR` (`7lk/R8/9/9/9/9/9/9/9 b PR 1`, 王手 `R*1c`) および `uchifu_6l2_PR` (`7lk/R8/6l2/9/9/9/9/9/9 b PR 1`, 王手 `R*1c`)。
     - 構造: 当該局面には別初手（`9b1b+` 等）による $V^*=1$ の最短詰みが存在し、非最適王手 `R*1c` に対する玉方合法応手は `1b` への6種の合駒のみ（非合駒の逃げ手＝0）。すべての合駒を同時に削除すると玉方応手集合が空になり `R*1c` が偽1手詰みに昇格してしまうため、空集合化禁止ガード（`|S| < |evs|`）の下で $C(6,5)=6$ 通りの極大安全部分集合が発生する（各極大集合での作意初手集合は不変、`sakui_changed = false`）。
  2. **本質型相互作用非合流（Intrinsic Interaction Non-Confluence）— 本有界探索範囲内では未発見（0件）**:
     - 非合駒応手が残存する最適枝上で、複数合駒の持駒変化・打ち歩詰め・移動合の利き変化により縮約順序依存または作意集合変化が生じる反例は、深さ5手・最大6辺の範囲では未発見。
     - **認識論的原則**: 未発見を不存在証明として扱わない。深さ7手以上（7/9/11手級の持駒枯渇連鎖）、複数AND節点に跨る同時合駒結合、7辺以上の相互排他合駒は **`UNVERIFIED`** である。
- **GMN-01 数学成果との対応**: 抽象グラフでの非合流性（TASK-44: P1+P3+P4 成立下で P2 破綻）に対し、実将棋 9×9 でも「全応手が合駒のみの節点における空集合化禁止制約」が P2（最大安全集合の一意性）を破る具体構造を実測した。

---

## 5. TASK-55：全ステージ統合オーケストレータ v3

- **実装**: `tests/adversarial/run_all_stages_audit.py`（v3, `schema_version: kagero.phase2_all_stages_audit.v3`）
- **生ログ**: `docs/audit_logs/task51_55/all_stages_audit_report_v3.json`
- **v3 強化点**:
  - 二重コミット固定（`audit_harness_commit` + `target_commit`）
  - Stage 2A〜2E の全 LIVE ゲート（2A/2B, 2C/2D, 2E + XIN + XCON）＋ Stage 2F/2G 参照プロトタイプ統合
  - `P2-5E590B6-01`（対象リポの `manifest.json` 追跡有無）の自動検知
  - `gmn00_pending_rulings`（RULING-01〜04）の自動出力
  - `IUT-PASS / IUT-FAIL / REF-KILLED / UNVERIFIED / NOT_COMPARABLE` の厳密分離

---

## 6. GMN-00 への正式裁定要請事項（留保維持）

1. **Stage 2E (`d352ab7`)**: 技術的 `APPROVE` を勧告（正式受入権限は GMN-00 に留保）。
2. **Stage 2D (`f7d0236`)**: 技術的 `APPROVE` 勧告を維持（正式受入権限は GMN-00 に留保）。
3. **Stage 2C (`ca969db`)**: `2C-P2-01` により `REJECT` 維持。`docs/patches/fix_2c_p2_01_extractor_mate_sfen_checked.patch` の適用・再監査を要請。
4. **Stage 2A / 2B (`5e590b6`)**: 2B-01（Option A/B）および `bound_plies=0` の正式裁定を待ち、`HOLD` 維持。
5. **リポジトリ衛生 (`P2-5E590B6-01`)**: `kagero-tsume` 本体での `docs/phase2_adversarial_dataset/manifest.json` 追跡修正を要請。
