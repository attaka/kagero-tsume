# PHASE2A_REAUDIT_AND_STAGE2B_PREP — Stage 2A 再監査・Stage 2B 変異拡張・適合性アダプタ試作報告

- **作成担当**: GMN-04（Phase 2 実装独立受入監査責任者）
- **提出先**: 主任 GMN-00
- **作成日**: 2026-12-16（JST）
- **監査対象（Stage 2A 最新実装）**: コミット **`d93fdc54c3817fb28600e77c9548b98fb2da76a3`**（`feat/phase2a-proof-types` / `feat/phase2b-independent-verifier`）
- **基準仕様・理論裁定**: 凍結仕様 `b4d88dc`（凍結記録 `5faf988`）、GMN-01 裁定案 `206e95c`（`SATBOUND_THRESHOLD_RULING.md`）、GMN-02 独立オラクル `9ad2e9f`、RT `c3ead9d`
- **Stage 2A 再監査判定**: **`REJECT` 維持**（**P0: 0 / P1: 0 / P2: 2 / P3: 2** — `test_phase2a_independent_audit.cpp` 実測 `PASS=18 / FAIL=15`）

---

## 1. Stage 2A (`d93fdc5`) 独立再監査結果（指示事項 1・2・3）

独立回帰・敵対的テストスイート [`tests/adversarial/test_phase2a_independent_audit.cpp`](../tests/adversarial/test_phase2a_independent_audit.cpp) を固定し、`clang++ -std=c++20 -Wall -Wextra -Wpedantic -fsanitize=address,undefined` にて `d93fdc5` の `src/proof/{board_key,sat_bound,types}.hpp` を無改変のまま直接検証した。

### 1.1 実測結果サマリ（`PASS=18 / FAIL=15`, `exit_code=1`）

| 試験区分 | ケース数 | PASS | FAIL | 判定・検出内容 |
|---|---:|---:|---:|---|
| **1. `P2-01/02`, `P3-01/02` 独立回帰 (`REG-*`)** | 7 | **0** | **7** | `d93fdc5` は 4 欠陥いずれも未修正（`CORE_V1` 非空履歴誤受理、奇数長履歴 $P_{\text{start}}$ 誤拒否、`SatBound` メンバ `public` 書換可能、大文字 `"B"`/`"W"` 受理） |
| **2. 攻方 × 開始手番 × ルート手番 × 玉種 16 組合せ (`MAT-01`〜`16`)** | 16 | **8** | **8** | 偶数長履歴（`len=0,2`, `MAT-01`〜`08`）は全件 PASS。**奇数長履歴（`len=1,3`, `MAT-09`〜`16`）は単玉/双玉・先手/後手すべて FAIL（`P2-02`）** |
| **3. `SatBound` 敵対的不変条件・境界値・演算閉包性 (`SAT-01`〜`10`)** | 10 | **10** | **0** | `MAX_FINITE = UINT32_MAX - 1`、オーバーフロー非昇格、全順序・束公理（交換・結合・冪等）・`sat_add1` 単調性・閾値境界すべて PASS（※ただし `P3-01` 公開メンバ経由の破壊余地あり） |
| **合計** | **33** | **18** | **15** | **Stage 2A `REJECT` 維持（`IUT` 監査）** |

### 1.2 16 組合せマトリクス詳細（指示事項 2）

| 組合せ群 | 攻方 (`attacker`) | 履歴長 (`hist_len`) | 期待 $P_{\text{start}}$ 手番 | 期待 $P_0$ 手番 | 玉種 | `d93fdc5` 実測 |
|---|---|---:|---|---|---|---|
| `MAT-01`〜`04` | 先手 / 後手 | 偶数 (`0, 2`) | 攻方 | 攻方 | 単玉 | **PASS (4/4)** |
| `MAT-05`〜`08` | 先手 / 後手 | 偶数 (`0, 2`) | 攻方 | 攻方 | 双玉 | **PASS (4/4)** |
| `MAT-09`〜`12` | 先手 / 後手 | 奇数 (`1, 3`) | 玉方 (`opp(attacker)`) | 攻方 | 単玉 | **FAIL (0/4) — `P2-02`** |
| `MAT-13`〜`16` | 先手 / 後手 | 奇数 (`1, 3`) | 玉方 (`opp(attacker)`) | 攻方 | 双玉 | **FAIL (0/4) — `P2-02`** |

### 1.3 `ADV-06F` の確定更新（指示事項 3）

GMN-01 `206e95c:SATBOUND_THRESHOLD_RULING.md` §4.2 の解析と一致し、`ADV-06F`（`bound_plies = 1`）は構造上 $\mathrm{lb}(\mathrm{root}) = \mathrm{Finite}(2)$ を達成するため、`>= Finite(d)`（案 1: `¬IsMated` 検査必須）と `>= Finite(d + 1)` の**双方で不変に `VALID`** となることを確認した。これに基づき `manifest.json` の `ADV-06F` を `provisional` → **`confirmed`** へ確定更新した。

- **更新後 `manifest.json`（全 61 ケース）**: **`confirmed = 60` / `provisional = 0` / `open = 1` (`ADV-05F`)**
- **参照ハーネス確認（`REF-PASS`、IUT 合格根拠ではない）**: `python3 tests/adversarial/adversarial_harness.py --mode reference --strict-all` → `[FORMAL GATE / confirmed] PASS=60 FAIL=0`, `[NON-FORMAL / open] MATCH=1 DIFF=0`, `definite_agreement=55, definite_contradiction=0, incomparable=6`。

---

## 2. Stage 2B 向け拡張変異テストマトリクス（既存 27 + 新規 8 = 計 35 変異体）（指示事項 4）

既存 27 変異体（`MUTATION_TEST_MATRIX.md` の `M01`〜`M09`）に加え、Stage 2B 実装で重点的に検出すべき **4 領域・8 変異体（`M10`〜`M13`）** を追加固定する。本体検証器接続後、**35 / 35（100% Kill）** を Stage 2B の必須ゲートとする。

| 拡張カテゴリ | 変異体 ID | 導入する欠陥 | 検出ケース（Killers） | 重要度 |
|---|---|---|---|---|
| **10. `BOUND_EXHAUSTED` 終端条件違反** | **`M10_SKIP_BE_NOT_MATED`** | `BOUND_EXHAUSTED` 葉で `turn == DEF ⇒ Legal_def(P) ≠ ∅`（`¬IsMated`）検査を省略 | **`NAT-BE-01`**（1手詰み局面 `G*2b` の詰み葉を `BOUND_EXHAUSTED` 偽装し `d=1` 下界を主張 → `INVALID / INVALID_TERMINAL` 必須） | **P0** |
| | **`M10_SKIP_BE_TERM_ORDER`** | `d=0` 時の終端優先順位（`MATED → REPETITION → NO_CHECKS → BOUND_EXHAUSTED`）を無視し `NO_CHECKS` 局面を `BOUND_EXHAUSTED` 受理 | `NAT-BE-01`, `ADV-01E` | **P1** |
| **11. 4段階評価順序・厳格スキーマ違反** | **`M11_SKIP_EVAL_ORDER_VER_FIRST`** | Step 1（`format_version`）より先に SFEN / 未知フィールドを評価し `UNKNOWN` ではなく `INVALID` を返却 | **`NAT-07`**（未知バージョン + 未知フィールド + 不正 SFEN 同時投入 → `UNKNOWN / UNSUPPORTED_FORMAT_VERSION` 必須） | **P1** |
| | **`M11_SKIP_UNKNOWN_FIELD_REJECT`** | `additionalProperties: false` を無効化し未知 JSON フィールドを無視 | **`NAT-04`**（未知フィールド混入 → `INVALID / MALFORMED_HEADER_OR_SFEN` 必須） | **P1** |
| **12. 履歴・プロファイル不整合** | **`M12_SKIP_CORE_V1_EMPTY_HIST`** | `CORE_V1` で非空 `initial_history_moves` を `UNKNOWN (UNSUPPORTED_PROFILE)` 拒否せず受理 | **`REG-P2-01a/b`**, `ADV-05D` | **P2** |
| | **`M12_CONFLATE_PSTART_ATTACKER`** | $P_{\text{start}}$ 手番と攻方色を同一視し奇数長履歴を誤拒否または誤補完 | **`REG-P2-02a/b`**, **`MAT-09`〜`16`** | **P2** |
| **13. 不正 DAG・ネイティブ欠落** | **`M13_ALLOW_MISSING_HEADER_FIELDS`** | `claim_scope` / `defender_hand_mode` 欠落をデフォルト補完して受理（欠陥隠蔽） | **`NAT-02`**, **`NAT-03`**, **`NAT-05`** | **P1** |
| | **`M13_ALLOW_MALFORMED_DAG_OR_JSON`** | 切断 JSON・範囲外ノード ID・重複ノード ID を黙殺 | **`NAT-08`**, `ADV-11D`, `ADV-11G` | **P1** |

---

## 3. `NAT-01`〜`08`（+ `NAT-BE-01`）ネイティブ直接入力ゲートの固定（指示事項 6）

[`docs/phase2_adversarial_dataset/native_direct/`](../docs/phase2_adversarial_dataset/native_direct/native_manifest.json) に、互換変換アダプタを**一切経由させずに本体検証器へ生投入する 9 ケース**を固定した。

- `NAT-01`: `b4d88dc` 完全準拠ネイティブ `mate` → `VALID (exit 0)`
- `NAT-02`: `claim_scope` 欠落生入力 → `INVALID (MALFORMED_HEADER_OR_SFEN, exit 1)`
- `NAT-03`: `defender_hand_mode` 欠落生入力 → `INVALID (MALFORMED_HEADER_OR_SFEN, exit 1)`
- `NAT-04`: 未知フィールド混入 → `INVALID (MALFORMED_HEADER_OR_SFEN, exit 1)`
- `NAT-05`: 非空履歴 + `positional_and_history` 矛盾 → `INVALID (MALFORMED_HEADER_OR_SFEN, exit 1)`
- `NAT-06`: `defender_hand_mode: "explicit"` → `UNKNOWN (UNSUPPORTED_PROFILE, exit 2)`
- `NAT-07`: 複数違反同時投入（Step 1 `format_version` 最優先） → `UNKNOWN (UNSUPPORTED_FORMAT_VERSION, exit 2)`
- `NAT-08`: 切断生 JSON → `INVALID (MALFORMED_HEADER_OR_SFEN, exit 1)`
- `NAT-BE-01`: 1手詰み局面（`7kl/9/7P1/9/9/9/9/9/9 b G 1`）で詰み葉 `G*2b` を `BOUND_EXHAUSTED` 偽装 → `INVALID (INVALID_TERMINAL, exit 1)`

**互換アダプタ禁止規則**: 旧 61 ケース用互換アダプタは `NAT-*` に対して使用禁止とし、旧 61 ケースに対しても `defender_hand_mode` / `claim_scope` 以外の修復・改変を一切禁止する。

---

## 4. `tsume-lab` 共通適合性アダプタ試作および RT・独立オラクル適用検証（指示事項 5）

[`tests/conformance/run_conformance_proto.py`](../tests/conformance/run_conformance_proto.py) を試作し、RT・KT 共通 35 ケース（`common_semantics`）に対して 3 層分離実行を実施した。

### 4.1 実測結果（`python3 tests/conformance/run_conformance_proto.py`）

| 検証層 | 対象 | 実測結果 | 適用可能性評価・課題 |
|---|---|---|---|
| **Layer 1 (`REF-PASS`)** | GMN-04 参照検証器 | **`PASS=35/35, FAIL=0`** | データセット自己整合確認のみ（**IUT 合格には不使用**） |
| **Layer 2 (`ORACLE-AGREE`)** | GMN-02 独立オラクル（`independent_shogi.py` `parse_sfen_strict(..., "remaining")`） | **`sfen_definite_agreement=34, definite_contradiction=0, incomparable=1`**（`ADV-11J` 駒保存則違反） | 局面・持駒保存則レベルは即時接続確認済み。DAG 検証（`cert_checker.py`）は `oracle.cert.v1` 形式のため、`kagero.cert.v1` → `oracle.cert.v1` 薄層ブリッジを追加すれば全 35 件の DAG 突合へ拡張可能 |
| **Layer 3 (`IUT-PASS`)** | Kagero CLI / RT (`c3ead9d`) | **Kagero: `NOT_CONNECTED`（Stage 2B/2F 待ち）**<br>**RT: `NOT_CONNECTED`（Rust ライブラリ `verify_proof_dag_strict` のみ提供、CLI ラッパー未整備）**<br>**集計: `IUT-PASS=0, INCOMPARABLE=35`** | 未接続・比較不能を `IUT-PASS` に計上せず厳格分離。RT 側へは `tsume-lab` 経由または薄い CLI ラッパー（`--verify-cert`, `--complement`, exit `0/1/2`）を Gate B で接続すれば 35 件をそのまま適用可能 |

---

## 5. ガバナンス確認・次アクション

- 本監査では本体 `src/` の変更、正式仕様の独断変更、自己承認、`main` マージ、`git push` は一切行っていない。
- Stage 2A は **`P2-01`・`P2-02`（および推奨 `P3-01`・`P3-02`）が修正された新コミット** の受領後、`tests/adversarial/test_phase2a_independent_audit.cpp` の全 33 件（`PASS=33 / FAIL=0`）を実測して再判定する。
