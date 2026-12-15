# Kagero-Tsume Phase 2 最終裁定別パッケージ・ランナー独立性強化・Stage 2C〜2G 受入体系（TASK-41〜TASK-45）

- **監査担当**: GMN-04（Phase 2 実装独立受入監査責任者）
- **正式監査証跡ベース**: `dc3afcb`（TASK-36〜40 承認済み）
- **被監査基準固定コミット**: `5e590b683ff50397d46227723490590c643604e2`（`/Users/ataka/kagero-tsume`）
- **最終裁定権限**: 主任 **GMN-00**（GMN-04 は既存期待値を変更せず、正式裁定・自己承認・merge・push を行わない）

---

## 1. TASK-41：最終裁定別受入パッケージ（Option A vs Option B）

`G-2B-JSON` の残存2件（`SJ-MISS-NODE-path_dependent`、`SJ-BND-LB-ZERO`）に関し、**Option A（推奨案）** と **Option B** の影響を5層で整理する。既存テストの期待値は GMN-00 裁定まで無変更のまま保持し、裁定後に即時適用可能な未適用最小パッチを `docs/patches/` に分離格納した（`git apply --check` 検証済み）。

| 影響層 | Option A（推奨案：`VLB` 必須 / `MATE` 等は省略可・既定 `false`＋`bound_plies=0` 許容） | Option B（全証明書種別で `path_dependent` 必須＋`bound_plies=0` 許容） |
|---|---|---|
| **正本仕様 (`CERTIFICATE_FORMAT.md`)** | `node.path_dependent` を `value_lower_bound` 必須・他種別は省略可（既定 `false`、存在時は bool 厳格検査）と明記。`value_lower_bound` の `0 <= bound_plies <= UINT32_MAX - 1` を明記。 | `node.path_dependent` を全証明書種別で必須 bool と明記。`bound_plies=0` は同様に許容明記。 |
| **KT 本体実装 (`5e590b6`)** | **追加修正不要（0行変更）**。`src/proof/cert_json.cpp:594-608` および `src/proof/types.hpp:364` が既に完全適合（実測済み）。 | `src/proof/cert_json.cpp:594-608` の `else if (pd_v != nullptr)` を必須チェックへ修正し、再ビルド・5ゲート再実測が必要。 |
| **独立受入テスト (`G-2B-JSON`)** | 未適用パッチ [post_ruling_option_a_minimal.patch](file:///Users/ataka/kagero-tsume-adv/docs/patches/post_ruling_option_a_minimal.patch) を裁定後に適用（`SJ-MISS-NODE-path_dependent` を `MATE` 任意＋`VLB` 必須の2件へ分離、`SJ-BND-LB-ZERO` を正常 VLB DAG 上で `VALID/NONE` に非マスク化）。 | 未適用パッチ [post_ruling_option_b_minimal.patch](file:///Users/ataka/kagero-tsume-adv/docs/patches/post_ruling_option_b_minimal.patch) を裁定後に適用（`SJ-BND-LB-ZERO` のみ非マスク化、`SJ-MISS-NODE-path_dependent` は `INVALID` 期待を維持）。 |
| **Lean 4 形式化（GMN-01 `23feef4`）** | `MATE` / `VALUE_UPPER_BOUND` / `NO_MATE` の意味論は `path_dependent` に依存せず、`false` 既定補完と数学的に同値（定理改変不要）。 | 形式意味論上の変更なし（JSON シリアライズ層の必須キー制約のみ）。 |
| **独立オラクル（GMN-02 `2bdd1b1`）** | `core.v1`（空履歴 `MATE`）で `path_dependent` 省略JSONも相互運用可能となり、薄層変換ブリッジの互換性が高い。 | `core.v1` の全ノードに明示 `"path_dependent": false` 付与が必須（既存 `NAT-01..09` とは互換だが外部生成器の厳格度増）。 |

- **GMN-04 推奨**: **Option A および `VALUE_LOWER_BOUND` での `bound_plies=0` 許容**を推奨する（KT `5e590b6` の追加変更ゼロで Stage 2B を凍結可能かつ `VALUE_LOWER_BOUND` での `path_dependent` 必須性を維持できるため）。ただし正式裁定は **GMN-00** に留保する。

---

## 2. TASK-42：受入ランナーの独立性強化と自己回帰試験

生ログ: [task42_runner_regression.json](file:///Users/ataka/kagero-tsume-adv/docs/audit_logs/task41_45/task42_runner_regression.json)（スクリプト: `tests/adversarial/run_runner_regression_suite.py`）。

### 2.1 全監査スクリプトの静的健全性監査（実測済み）
- **アクティブ受入ゲート3本**（`run_acceptance_gates.py`, `run_strict_json_audit.py`, `run_stage2b_mutations.py`）:
  - ロジック内の SHA ハードコード残存: **0件**（CLI `argparse` の既定値のみ存在。新規統合ランナー `run_all_stages_audit.py` では `--commit` を必須引数化し既定値も廃止）。
  - 隔離ビルド（`TemporaryDirectory` + `git archive`）: **3/3 準拠**（旧バイナリ参照ゼロ）。
  - 理由コード（`reason_match` / `failure_kind`）検査: **3/3 準拠**。
- **アーカイブ済み旧スクリプト**: `run_task25_survivors.py` に旧 TASK-25 用の `"9a94a0a"` 固定関数が残存しているが、アクティブゲートからは一切呼び出されないことを確認済み。

### 2.2 `git archive HEAD` 完全再現性検証（実測済み）
- `git archive HEAD docs/phase2_adversarial_dataset tests/adversarial` を一時ディレクトリへ展開し、`manifest.json` および `native_manifest.json` が参照する全 **71ケース** の存在を検証した結果、**欠落 0件（`git_archive_head_reproducible: true`）** を確認した。未追跡ファイル依存はゼロである。

### 2.3 ランナー自己回帰試験・意図的偽PASS誘発（4/4 PASS・実測済み）
| 試験ID | 注入した偽PASS/異常条件 | 結果 |
|---|---|---|
| `FP-01_REASON_MISMATCH_FALSE_PASS_GUARD` | `verdict_match=69/69`, `reason_match=68/69` の偽ログ注入 | **PASS**（ゲートは確実に `FAIL` 判定） |
| `FP-02_COMMIT_SHA_MISMATCH_GUARD` | 要求 `5e590b6` に対しログに `9a94a0a` を偽装 | **PASS**（SHA 不一致を検出） |
| `FP-03_LIVE_COMMIT_ISOLATION_9a94a0a_VS_5e590b6` | `9a94a0a` と `5e590b6` の生 JSON 実測差分 | **PASS**（`9a94a0a` は `defender_hand_mode` 失敗、`5e590b6` は `path_dependent` のみ差異） |
| `FP-04_STALE_CACHE_DETECTION_GUARD` | 出力先へ偽 `APPROVE` キャッシュ JSON を事前配置 | **PASS**（`target_commit` 不一致・`stale` 検出） |

---

## 3. TASK-43：Stage 2C／2D 独立受入準備（共通欠陥対策）

KT 本体 Stage 2C/2D は **未実装・未検証** であり、以下は実装着地後に即時接続する独立受入ゲート設計および試作参照検証（`REF-PROTOTYPE-ONLY`）の成果である（生ログ: [task43_45_stage2c_2g_prototype.json](file:///Users/ataka/kagero-tsume-adv/docs/audit_logs/task41_45/task43_45_stage2c_2g_prototype.json)）。

### 3.1 独立受入ゲート構成
1. **`G-2C`（MATE 証明書生成器ゲート）**: KT 生成器が出力した生 JSON を、(a) KT 独立検証器、(b) Python 独立参照検証器、(c) GMN-02 独立オラクル（`core.v1` 範囲内）の **三者交差検証** に投入する。KT 生成器と KT 検証器が同一欠陥を共有して `VALID` を返す偽証明を、独立参照器・独立オラクルで捕捉する。
2. **`G-2D`（VALUE_LOWER_BOUND 証明書生成器ゲート）**: `BOUND_EXHAUSTED` 非詰み検査、`path_dependent` 共有禁止、`SatBound` オーバーフロー境界（`UINT32_MAX - 1` vs `Infinite`）、`d` 閾値（`d+1` オフバイワン）を独立検証する。
3. **`G-2CD-MIN`（最短性上下界統合器ゲート）**: `VALUE_UPPER_BOUND(U)` と `VALUE_LOWER_BOUND(U)` が同一 `initial_sfen`・同一 `ruleset`・同一 `initial_history_moves`・同一 `attacker` で成立した場合にのみ $V^*(P)=U$ を認定し、片側のみの昇格やルート不一致を拒否する。

### 3.2 共通欠陥・実装適用可能変異体（`M2C-01..06`, `M2D-01..06`）
- **試作実測（`REF-PASS` のみ）**: 12変異体（打ち歩詰め共通バイパス、MATE 内履歴再訪、合駒枝欠落、持駒差異共有、到達不能ノード混入、上界→最小性混同、詰み葉の `BOUND_EXHAUSTED` 偽装、`path_dependent=false` 偽装、`d`/`d+1` ズレ、空 `ATTACK_ALL`、`SatBound` オーバーフローの `Infinite` 昇格、ルート不一致統合）に対し **12/12 REF-KILLED**。
- **KT 本体状態**: **未検証（`kt_iut_verified: 0`）**。`REF-PASS` を `IUT-PASS` と混同しない。

---

## 4. TASK-44：無駄合縮約の数学的敵対監査（GMN-01 `23feef4` 突合）

生ログ: [task44_mudaai_math_audit.json](file:///Users/ataka/kagero-tsume-adv/docs/audit_logs/task41_45/task44_mudaai_math_audit.json)（スクリプト: `tests/adversarial/run_task44_mudaai_math_audit.py`）。

### 4.1 4性質の厳密分離と下方閉包性の十分性・非必要性（証明済み＋計算実測済み）
4性質を以下の通り厳密分離した:
- **(P1) 単一辺追加不能性**: $\forall e \notin R,\ \neg\text{Safe}(R \cup \{e\})$
- **(P2) 包含極大性 (`IsMaximalSafeOn`)**: $\forall R' \supsetneq R,\ \neg\text{Safe}(R')$
- **(P3) 最大要素数最適性**: $|R| = \max\{|S| : \text{Safe}(S)\}$
- **(P4) 正準性 / 合流性**: 入力順列に依存せず一意の $R$ へ収束

| 命題 | 真偽 | 検証モデル・根拠 | 区分 |
|---|---|---|---|
| 一般に `(P1) => (P2)` か？ | **偽** | `M1`（$U=\{e_1,e_2\},\ \text{Safe}=\{\emptyset,\{e_1,e_2\}\}$）：$R=\emptyset$ は P1 だが P2 ではない。 | **証明済み＋実測済み** |
| **下方閉包性**は `(P1) => (P2)` の**十分条件**か？ | **真** | $R' \supsetneq R$ が安全なら $e \in R' \setminus R$ に対し $R \cup \{e\} \subseteq R'$ も安全となり P1 に矛盾。GMN-01 `TASK52` の辺コスト反単調性がこれを満たす。 | **証明済み＋実測済み** |
| **下方閉包性**は `(P1) => (P2)` の**必要条件**か？ | **偽** | `M2`（$U=\{e_1,e_2,e_3\},\ \text{Safe}=\{\emptyset,\{e_1\},\{e_1,e_2\},\{e_1,e_2,e_3\}\}$）：$\{e_2\}\notin\text{Safe}$ で非下方閉包だが、P1 集合は $\{e_1,e_2,e_3\}$ のみで P2 と一致。 | **証明済み＋実測済み** |
| 下方閉包性下で `(P2) => (P3)`（最大要素数）か？ | **偽** | `M3`（$\{e_1,e_3\}$ の全部分集合と $\{e_2\}$）：全6順列が P2 を満たすが要素数は 1 と 2 に分岐。 | **証明済み＋実測済み** |
| 下方閉包性下で `(P2) => (P4)`（合流性）か？ | **偽** | 同 `M3`：順列により $\{e_1,e_3\}$ と $\{e_2\}$ に分岐するため、GMN-01 `TASK52` の決定論的正準走査順が必須。 | **証明済み＋実測済み** |

### 4.2 実将棋 9×9 上の真の無駄合非合流性探索
- 移動合（6局面）・中合（5局面）・連続合（4局面）・持駒枯渇（5局面）・打ち歩詰め境界（4局面）の計 **24局面** を有界探索した範囲では、真の無駄合候補同士の相互排他による非合流反例は **未発見（0件）**。これは **不存在証明としては扱わない**。

---

## 5. TASK-45：Stage 2E〜2G 独立受入体系の拡張と単一コマンド統合

### 5.1 拡張変異体 `MF-15..20`（試作実測済み・KT本体未検証）
既存の `F3-01..10` / `MF-01..14` に加え、Stage 2E〜2G の中核欠陥を捕捉する6変異体を実装し、試作参照検証器で **6/6 REF-KILLED** を確認した（`kt_iut_verified: 0`）。
- `MF-15`: 非無駄合の合駒を無駄合と誤認する無駄合証明（手数変動）
- `MF-16`: 履歴依存状態の TT エントリを別初期履歴へ再利用
- `MF-17`: 劣勢持駒ループの推移的優越適用から `NO_MATE` へ不健全伝播
- `MF-18`: 作意集合の完全性証明で変化手順の余詰検査を欠落
- `MF-19`: 1T と 4T/8T 並列探索で正準無駄合縮約結果がドリフト
- `MF-20`: `kagero.cert.v1` ↔ `oracle.cert.v1` 相互運用ブリッジによる不正ヘッダの暗黙修復

### 5.2 KT / RT / 独立オラクル 4層適合性分離マトリクス
| 比較層 | 比較基準 | 比較可能範囲 (`core.v1`) | 比較不能範囲 (`kagero_internal` 拡張) |
|---|---|---|---|
| **1. 意味論層** | 詰み/不詰/手数 $V^*(P)$ の真偽一致 | 単玉・空履歴・`contract_b` 共通35ケース（試作一致確認済み） | 非空初期履歴、`dual_king`、無駄合拡張（**比較不能**） |
| **2. 証明書層** | `kagero.cert.v1` ↔ `oracle.cert.v1` 薄層変換（無修復） | `MATE` / `NO_MATE`（空履歴） | `VALUE_LOWER_BOUND` / `VALUE_UPPER_BOUND`（**比較不能**） |
| **3. 理由コード層** | `VerificationFailureKind` 完全一致 | 判定一致と理由一致を分離集計 | 独自失敗理由コードは判定一致のみ比較 |
| **4. 比較可能範囲層** | 合格集計からの厳格除外 | `REF-PASS` / `IUT-PASS` / `ORACLE-AGREE` を分離 | **比較不能は一切 PASS に計上しない** |

### 5.3 全 Stage 単一コマンド再監査オーケストレータ
`tests/adversarial/run_all_stages_audit.py` を新設し、単一コマンドで Stage 2A〜2G を一括監査可能にした（出力: [all_stages_audit_report.json](file:///Users/ataka/kagero-tsume-adv/docs/audit_logs/task41_45/all_stages_audit_report.json)）。Stage 2A/2B は `--commit`（必須引数）を `git archive` で隔離実測し、未実装の Stage 2C〜2G は `NOT_IMPLEMENTED_UNVERIFIED` として明示分離するため、試作 PASS による水増しは発生しない。

```bash
cd /Users/ataka/kagero-tsume-adv

# 全 Stage 単一コマンド再監査（Stage 2A/2B 隔離実測 + Stage 2C..2G 試作分離報告）
python3 tests/adversarial/run_all_stages_audit.py \
  --repo /Users/ataka/kagero-tsume \
  --commit 5e590b683ff50397d46227723490590c643604e2 \
  --out-dir docs/audit_logs/task41_45

# TASK-42 ランナー独立性監査・自己回帰試験
python3 tests/adversarial/run_runner_regression_suite.py

# TASK-44 無駄合縮約 数学的敵対監査
python3 tests/adversarial/run_task44_mudaai_math_audit.py
```
