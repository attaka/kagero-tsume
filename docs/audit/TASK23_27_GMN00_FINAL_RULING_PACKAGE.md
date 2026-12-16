# TASK-23〜27：独立再監査統合・M13 最終分類設計・Lean/正本/実装整合・Stage 2C/2D 統合境界監査・GMN-00 最終裁定パッケージ

- **作成日**: 2026-12-16（JST）
- **作成担当**: GMN-03（代理主任・相互運用／適合性検証責任者）
- **引継先**: 主任 GMN-00（最終裁定用）
- **独立再監査対象固定コミット**: `5e590b683ff50397d46227723490590c643604e2`（実装・仕様本体修正 `9dd7799b1cf8a0746395f59a14901b4bdd5bd6bd` を含む）
- **現在ステータス**: **Stage 2A／2B 正式受入は `HOLD` 維持（GMN-02・GMN-04 の `5e590b6` 正式再監査報告および `M13` 独立実測が未提出のため一部 `未検証`・自己承認禁止）**

---

## TASK-23：独立再監査結果の統合（`5e590b6` 基準・旧コミット承認流用禁止）

旧コミット（仕様凍結 `b4d88dc`、Stage 2A `d93fdc5`、Stage 2B `9a94a0a`／`a53d178`、後続 Stage 2C `ca969db`）に対する承認・実測結果を **`5e590b6` への承認として一切流用せず**、各監査担当の `5e590b6` に対する提出状態・判定・指摘・証拠を厳格に分離集計した。

### 1.1 独立監査団（GMN-01／GMN-02／GMN-04）統合マトリクス

| 監査担当 | 参照リポジトリ／最新コミット | `5e590b6` 正式再監査提出状態 | Stage 2A 判定 | Stage 2B 判定 | 指摘（P0/P1/P2/P3） | 証拠・備考 |
|---|---|---|---|---|---|---|
| **GMN-01**（独立数学・Lean 4） | `kagero-tsume-theory`<br>**`592a0f89fbe3e2e26d75612548378a41fe3449d5`** | **正式提出済**（5文書：`AUDIT_5E590B6_TASK51..55.md`） | **APPROVE** | **APPROVE** | 2A: `0/0/0/0`<br>2B: `0/0/1/0` | Lean 4.36.0（47定理・0 `sorry`・0カスタム公理）、`5e590b6` 分離 worktree での ASan/UBSan 実測（`test_phase2a` ALL PASS、`test_phase2a_independent_audit` 33/33、`test_phase2b` 47/47+10/10+5/5+10/10、`audit_probe_5e590b6` 19/19）、`tsume_oracle --self-test` 15/15。<br>**P2指摘 `P2-5E590B6-01`**: `docs/phase2_adversarial_dataset/manifest.json` が `.gitignore`（`*manifest*.json`）除外のため、クリーン worktree で `test_phase2b` がファイルオープン失敗でアボートする（再現性所見・非阻害）。 |
| **GMN-02**（独立オラクル差分） | `kagero-tsume-oracle`<br>HEAD `2bdd1b198c4abb99d09b8b09b050150a6eb52cac`（＋未コミット `stage2b_conformance.py`） | **未提出 → `未検証`** | **未検証** | **未検証** | 未確定 | 未コミット `oracle/results/stage2b_conformance.json`（TASK-19, 2026-12-16 06:56）が存在するが、対象は **`kt_commit = ca969db`（Stage 2C コミット）** であり `5e590b6` の正式再監査ではないため流用不可。<br>（参考記録：`ca969db` に対して `native_direct` 10/10・`three_way_semantic` 10/10・`nat_be_01_02_isolation_lifted: true` 一致の一方、`m12_pstart_attacker_probe` が `kt: INVALID vs indep: VALID`、`mutants` が `KILLED: 8 / SURVIVED: 1 / INCOMPARABLE: 26` となっており、GMN-02 側での `5e590b6` 直接再実行および調査が必須。） |
| **GMN-04**（敵対的テスト・変異テスト） | `kagero-tsume-adv`<br>HEAD `44484215d048c4b3c43cea012493ac43d04004f9`（＋未コミット `docs/audit_logs/task36_5e590b6/*`・`run_stage2b_mutations.py` 等） | **正式判定書・35変異体ログ未提出 → `未検証`** | **未検証**（作業中ログ: 33/33 PASS） | **未検証**（作業中ログあり・変異体未完了） | 未確定（作業中ログに仕様差 2 件） | 未コミット中間ログ（`docs/audit_logs/task36_5e590b6/`, 2026-12-16 07:00）のみ存在：<br>・`gate_g_2a.log`: **`PASS=33 FAIL=0`**（ASan/UBSan）<br>・`gate_g_2b_nat.log`: **11/11 全件一致**（`NAT-01..09`, `NAT-BE-01/02`）<br>・`gate_g_2b_adv.log`: 60/61 一致（唯一の差は `ADV-08D`: `got=INVALID/MALFORMED_HEADER_OR_SFEN` vs `exp=INVALID/BOUND_VIOLATION` — GMN-04 側 JSON が `bound_plies=UINT32_MAX` のため Step 3 ヘッダ拒否となる仕様整合）<br>・`gate_g_2b_json.log`: 69件中 **verdict 68/69・reason 67/69**（① `SJ-MISS-NODE-path_dependent`：`mate` 省略で `VALID/NONE` 返却、GMN-04 側期待値が `2B-01` 案A 裁定前の `INVALID` のまま；② `SJ-BND-LB-ZERO`：`got=INVALID/FORBIDDEN_NODE_KIND` vs `exp=INVALID/MALFORMED_HEADER_OR_SFEN`、評価順・期待値の突合要）<br>・**35 変異体ログ**: 未出力のため **未検証**。 |

### 1.2 現時点の統合判定
- **GMN-01**: Stage 2A `APPROVE` / Stage 2B `APPROVE`（P2 再現性所見 1 件）。
- **GMN-02**: **未検証**（`5e590b6` 直接監査報告の提出待ち）。
- **GMN-04**: **未検証**（`task36_5e590b6` 最終判定書・`SJ-MISS-NODE-path_dependent`/`SJ-BND-LB-ZERO` 突合・35 変異体＋`M13A..D` 独立実測の提出待ち）。
- よって 3 者揃い条件未達のため、**Stage 2A／2B 正式受入は `HOLD` 継続が必須**である。

---

## TASK-24：`M13` 最終分類のための決定的識別試験設計

### 2.1 変異箇所の分離発見と別 ID 管理
GMN-04 の `tests/adversarial/run_stage2b_mutations.py:258` における `M13_ALLOW_MALFORMED_DAG_OR_JSON` は `src/proof/verifier.cpp` の `edge child NodeId out of range` 検査無効化であり、GMN-03 が前回注入した `src/proof/cert_json.cpp:277`（JSON 構文エラー返却バイパス）とは**異なる変異箇所**であることが判明した。
したがって別変異箇所を単一 ID に混在させず、以下 4 つの独立 ID（`M13A`〜`M13D`）として厳格に分離管理し、全契約対象入力での観測同値性が不成立であることを決定的識別試験で固定する。

### 2.2 `M13A`〜`M13D` 決定的識別試験マトリクス

| 変異 ID | 変異箇所（ファイル・行・置換） | 公開 API | 入力 | 初期状態 | 停止条件（決定的再現方式） | 原本期待値 | 変異体期待値 | 現分類 |
|---|---|---|---|---|---|---|---|---|
| **`M13A_ALLOW_EDGE_CHILD_OOR`** | `src/proof/verifier.cpp:427`<br>`edge.child >= n_nodes` の `NODE_ID_OUT_OF_RANGE` 返却を `continue;` へ置換 | `verify_certificate_json` / `IndependentVerifier::verify` | `ADV-11D`（`edge.child` が `n_nodes` 以上） | 新規 `ProofCertificate` | なし（既定 `VerifyBudget`） | `INVALID / NODE_ID_OUT_OF_RANGE` | ASan 範囲外読取クラッシュまたは非 `NODE_ID_OUT_OF_RANGE`（非同値） | **未検証（GMN-04 独立実測待ち）** |
| **`M13B_BYPASS_JSON_SYNTAX_ERROR`** | `src/proof/cert_json.cpp:277`<br>`return malformed("JSON syntax error: " + parse_err);` → `return VerificationResult::make_valid();` | **試験 1**: `parse_certificate_json`<br>**試験 2**: `parse_certificate_json` → `IndependentVerifier::verify`<br>**試験 3**: 2段階決定停止ハーネス | `NAT-08`（切り詰め不正 JSON） | **試験 1**: 空 `ProofCertificate out_cert{}`<br>**試験 2**: 有効 `BASE-01` 格納済み `out_cert`<br>**試験 3**: 空 `ProofCertificate out_cert{}` | **試験 1/2**: なし<br>**試験 3（非同期レース排除）**: `parse_certificate_json(json, cert, scope, b1)` 実行直後に単一スレッド上で `stop_flag.store(true)`（または `b2.force_deadline_expired = true`）を設定し、返り値が `VALID` の場合のみ `IndependentVerifier::verify(cert, b2, scope)` を呼ぶ決定的 2 段階手順 | **試験 1**: `INVALID / MALFORMED_HEADER_OR_SFEN`<br>**試験 2**: `INVALID / MALFORMED_HEADER_OR_SFEN`<br>**試験 3**: `INVALID / MALFORMED_HEADER_OR_SFEN`（`verify` 未到達） | **試験 1**: `VALID / NONE`<br>**試験 2**: `VALID / NONE`（誤受理）<br>**試験 3**: `UNKNOWN / VERIFY_EXTERNAL_STOP`（または `VERIFY_TIME_LIMIT`） | **未検証（`EQUIVALENT` 撤回済・GMN-04 独立実測待ち）** |
| **`M13C_ALLOW_TRAILING_GARBAGE_JSON`** | `src/proof/cert_json.cpp:62`<br>`if (pos_ != s_.size())` 末尾ゴミ拒否を無効化 | `verify_certificate_json` | 有効 `BASE-01` JSON + 末尾 `" GARBAGE"` | 新規 `ProofCertificate` | なし（既定 `VerifyBudget`） | `INVALID / MALFORMED_HEADER_OR_SFEN` | `VALID / NONE`（誤受理） | **未検証（GMN-04 独立実測待ち）** |
| **`M13D_ALLOW_DUPLICATE_JSON_KEY`** | `src/proof/cert_json.cpp:232`<br>`parse_object` 内の重複キー検出ループを無効化 | `verify_certificate_json` | 有効 `BASE-01` JSON の `format_version` キーを重複記述した JSON（`duplicate_key`） | 新規 `ProofCertificate` | なし（既定 `VerifyBudget`） | `INVALID / MALFORMED_HEADER_OR_SFEN` | `VALID / NONE`（誤受理） | **未検証（GMN-04 独立実測待ち）** |

- **注記（非同期停止の決定的再現性）**: `verify_certificate_json` は内部にコールバックを持たないため、マルチスレッドのタイミング競合に依存したフレーキーな試験を禁止し、上記 **試験 3（単一スレッド 2 段階 `stop_flag`／`force_deadline_expired` 切替）** によって 100% 決定的に観測差を再現する仕様とした。
- **分類確定ルール**: 自己承認・自己実測による確定を禁止し、GMN-04 が `5e590b6` 上で `M13A`〜`M13D` を独立実測した報告をもって最終分類（`KILLED` / `SURVIVED` 等）を確定する。

---

## TASK-25：Lean・正本・実装・独立オラクルの完全整合監査（`5e590b6` vs `23feef4`／`592a0f8`）

### 3.1 `formal/KageroPhase2.lean` 差分監査結果
1. **`23feef4` 対 `592a0f8`（`kagero-tsume-theory`）**: `formal/KageroPhase2.lean` の差分は **0 行（1,475 行完全同一）**。
2. **`5e590b6` 同梱（1,098 行）対 `23feef4`／`592a0f8`（1,475 行）**:
   - **1〜1,097 行はバイト単位で完全一致**（`5e590b6` の 1,098 行目 `end KageroPhase2` が 1,475 行目へ移動したのみ）。
   - Stage 2A／2B に関連する既存の定義・定理・仮定（`WPos`, `WHistB`, `root_equiv_empty`, `thm_08_nomate_soundness`, `thm_17_unchecked_bound_exhausted_unsound`, `thm_17_guarded_lb_hist_soundness`, `thm_17_guarded_lb_root_soundness`, `thm_40_bridge_*`）への変更は **0 件**。
   - 純増 **+377 行** はすべて後続フェーズ向けの 3 セクションである：
     - `section Task46MudaaiRefinement`（無駄合縮約の極大安全集合・順序独立性：`thm_46_*`）
     - `section Task48SakuiSoundness`（作意束の健全性：`thm_48_*`）
     - `section Task49BridgeBisim`（双模倣抽象構造と `WPos`/`WHistB` 保存：`thm_49_bridge_bisim_*`）

### 3.2 4 系統意味論一致と隔離仮定の確認
- **意味論的一致**: 正本仕様（`5e590b6` `docs/PROOF_MODEL.md` §4.2・`docs/CERTIFICATE_FORMAT.md` §3.1/§3.2・`docs/PHASE2_FREEZE_READINESS.md` §2/§3）、Lean 4（`5e590b6` および `23feef4`/`592a0f8` とも Stage 2A/2B 範囲完全同一）、C++ 実装（`5e590b6` `src/proof/*`）、独立オラクル（`tsume_oracle`）の 4 系統は **SatBound 案 1・`2B-01` 案 A・`ATTACK_ALL` 非空・飽和算術非昇格・`ContractB` 空履歴根同値性** において完全に整合している（GMN-01 `592a0f8` で独立確認済）。
- **未証明仮定の隔離**: C++ 9×9 盤面合法手生成と `ShogiRulesetBridge` 間の完全双模倣（`ASM-BRIDGE-01..04`）、単一共通起点 9×9 GHI 反例、RT `explicit` 持駒包絡変換は引き続き未証明・対象外として厳格に隔離されている。

---

## TASK-26：Stage 2C／2D 統合境界監査（`ca969db` 読み取り専用監査）

`/Users/ataka/kagero-tsume` の別トラック `5e590b6..ca969db`（`feat/phase2c-mate-extractor` / `feat/phase2d-lower-bound-extractor`、コミット `5335868`・`ca969db` および作業ツリー上の未コミット Stage 2D 差分）について、一切改変を加えず読み取り専用で依存関係・仕様逆流・証明形式整合性を監査した。

### 4.1 変更範囲と仕様逆流の有無
- `5e590b6..ca969db` の変更ファイルは `Makefile`, `src/kagero_tsume.cpp`, `src/proof/extractor_mate.{hpp,cpp}`, `tests/test_phase2c.cpp` の 5 ファイルのみ。
- **仕様の逆流（Spec Backflow）**: **`docs/`・`formal/`・Stage 2A/2B 本体（`board_key.hpp`, `sat_bound.hpp`, `types.hpp`, `verifier.{hpp,cpp}`, `cert_json.cpp`）への改変は 0 件（逆流なし）**。

### 4.2 未承認 Stage 2A／2B 契約への依存と証明形式リスク

| 検出 ID | 重大度 | 対象箇所 | 監査所見 |
|---|---|---|---|
| **`DEP-2CD-01`** | **P1（プロセス依存）** | `ca969db` 全般（親 `5e590b6`）＋未コミット `src/proof/extractor_lb.{hpp,cpp}` | Stage 2A／2B が `HOLD`（GMN-02/04 未検証・GMN-00 未追認）の状態で、`types.hpp`（`validate_header_metadata`, `parse_sfen_checked` 分離 API）・`verifier.hpp`（`ProofCertificate`, `rules::*`）に直接依存。さらに未コミット Stage 2D（`extractor_lb`）は未追認の **SatBound 案 1** および **`2B-01` 案 A** に依存しているため、Stage 2A/2B に修正が入った場合は rebase が必須となる。 |
| **`FMT-2C-01`** | **P2（証明形式不整合リスク）** | `ca969db:src/proof/extractor_mate.cpp:678-682`（`ProofStore::certificate_to_json`） | `ruleset` 出力において `defender_hand_mode` を `"remaining"`、`mudaai_mode` を `"none_base_model"`、`uchifuzume` を `"forbidden"` へハードコードし、`king_mode`（`DUAL_KING` 以外を `"single_king"`）および `history_contract`（`CONTRACT_A` 以外を `"contract_b"`）へサイレントフォールバックしている。`UNKNOWN` や将来の `EXPLICIT` 列挙値が渡された場合に Fail-Closed せず別ルールセットとして誤出力する潜在欠陥がある。 |
| **`FMT-2C-02`** | **適合（良好）** | `ca969db:src/proof/extractor_mate.cpp:706` | `mate` / `value_upper_bound` でも `"path_dependent": false` を常時明示出力しており、`2B-01` 案 A・案 B のいずれにも整合する安全側出力。 |

### 4.3 安全な統合順序（推奨）
1. **Gate 1（Stage 2A／2B 独立再監査完了）**: GMN-02・GMN-04 から `5e590b6` に対する正式再監査報告（`M13A..D` 最終分類および `SJ-*` 突合結果を含む）を受領する。
2. **Gate 2（Stage 2A／2B 最終裁定・軽微是正・凍結確定）**: GMN-00 が代理裁定 2 件を追認し、必要に応じ `P2-5E590B6-01`（`manifest.json` `.gitignore` 除外解除）および `M13B..D` 回帰テスト補強を適用した上で Stage 2A／2B を正式承認・基準コミット確定する。
3. **Gate 3（Stage 2C の rebase・`FMT-2C-01` 是正・独立監査）**: `5335868`..`ca969db` を確定済み Stage 2A／2B 上へ rebase し、`ProofStore::certificate_to_json` の `ruleset` ハードコード／サイレントフォールバック（`FMT-2C-01`）を是正した上で、Stage 2C の独立監査（GMN-01/02/04）を実施・承認する。
4. **Gate 4（Stage 2D の rebase・独立監査）**: 未コミットの Stage 2D（`extractor_lb.{hpp,cpp}`）を承認済み Stage 2C 上へ rebase し、追認済みの SatBound 案 1・`2B-01` 案 A 契約の下で Stage 2D 独立監査へ進行する。

---

## TASK-27：GMN-00 最終裁定パッケージ（一元管理サマリ）

GMN-00 復帰時に即座に正式受入可否を判断できるよう、全判断材料を以下に一元化する。

### 5.1 現時点の正式受入可否判定（GMN-03 勧告）
- **現時点の可否**: **正式受入不可（`HOLD` 維持）**
- **解除に必要な残条件（2 件のみ）**:
  1. **GMN-02** による `5e590b6` 直接の独立再監査報告提出（`ca969db` 流用不可、`m12_pstart_attacker_probe` 差異の解消確認含む）。
  2. **GMN-04** による `5e590b6` 正式再監査判定書および拡張 35 変異体＋`M13A..D` 独立実測報告の提出（`SJ-MISS-NODE-path_dependent` の `2B-01` 案 A 整合確認、`SJ-BND-LB-ZERO` の理由突合含む）。

### 5.2 GMN-00 裁定チェックリスト（全 7 項目一元表）

| # | 裁定・管理対象 | 現状 | GMN-00 への判断選択肢・推奨 |
|---:|---|---|---|
| **1** | **代理裁定 1：SatBound 案 1** | 正本・Lean・C++・Oracle 4 系統整合済。GMN-01（`592a0f8`）が数学的健全性 `[証明済み]` として **追認推奨**。 | GMN-02 の `5e590b6` 追認を待って **正式追認（推奨）**。 |
| **2** | **代理裁定 2：`2B-01` 案 A（`path_dependent`）** | 正本・C++ 反映済。GMN-01（`592a0f8`）が Fail-Closed 性 `[証明済み]` を独立証明。 | GMN-04 `SJ-MISS-NODE-path_dependent` 期待値更新確認後、**正式追認（推奨）**。 |
| **3** | **`M13`（`M13A`〜`M13D`）最終分類** | `EQUIVALENT` 撤回済。4 別 ID＋決定的識別試験（TASK-24）を固定。 | GMN-04 の `5e590b6` 独立実測をもって分類確定。`M13B..D` の回帰テスト追加・`out_cert = {}` 初期化は正式承認時または直後パッチで実施。 |
| **4** | **独立再監査結果（`5e590b6`）** | GMN-01: **2A/2B とも APPROVE**（`592a0f8`, P2 1件）。GMN-02: **未検証**。GMN-04: **未検証**（中間ログのみ）。 | 3 者すべての `5e590b6` 正式 `APPROVE` が揃うまで **HOLD 維持**。 |
| **5** | **`P2-5E590B6-01`・`ADV-05F`** | `P2-5E590B6-01`（`manifest.json` の `.gitignore` 除外）は非阻害 P2。`ADV-05F`（`open=1`）は非公式ゲート隔離済。 | `manifest.json` 追跡除外解除を次パッチへ登録。`ADV-05F` は隔離維持。 |
| **6** | **RT 引渡し（`RT-T1`〜`RT-T5`）** | `docs/audit/TASK22_RT_HANDOFF_REINFORCEMENT.md` にて引渡し仕様固定済。RT 本体（`c3ead9d`）完全非改変。 | Stage 2A／2B 承認とは独立トラックとして RT 側へ引渡し継続。 |
| **7** | **後続 Stage 2C／2D 統合順序** | `ca969db`（2C）は Stage 2A/2B 非改変（逆流ゼロ）だが未承認 `5e590b6` に依存、`FMT-2C-01`（`ruleset` ハードコード）を検出。 | TASK-26 §4.3 の 4 ゲート順（2A/2B 承認 → 2C rebase & `FMT-2C-01` 是正 & 監査 → 2D rebase & 監査）を厳守。 |

### 5.3 コミット依存関係スナップショット

| 系統 | リポジトリ / ブランチ | コミット SHA | 役割・状態 |
|---|---|---|---|
| **保護基準線** | `kagero-tsume` (`main`) | `f986517c68f9a5089cdf40c1bc4143fe39a44e6e` | 未マージ |
| **仕様凍結** | `kagero-tsume` (`[SPEC-GATE]`) | `b4d88dc8be74c35c0d031b3e0f5e3eceb0409e25`（記録 `5faf988`） | Round 2 4/4 APPROVE |
| **Stage 2A/2B 修正本体** | `kagero-tsume` (`feat/phase2b-independent-verifier`) | `9dd7799b1cf8a0746395f59a14901b4bdd5bd6bd` | SatBound 案 1・Stage 2A/2B 修正 |
| **独立再監査固定対象** | `kagero-tsume` (`[IUT-GATE]`) | **`5e590b683ff50397d46227723490590c643604e2`** | **HOLD 維持・実装変更停止中** |
| **GMN-01 再監査成果** | `kagero-tsume-theory` (`audit/phase2-theory`) | **`592a0f89fbe3e2e26d75612548378a41fe3449d5`**（前版 `23feef4`） | **`5e590b6` 正式提出済（2A/2B APPROVE）** |
| **GMN-02 参照線** | `kagero-tsume-oracle` (`feat/independent-oracle`) | `2bdd1b198c4abb99d09b8b09b050150a6eb52cac`（基準 `9ad2e9f`） | **`5e590b6` 正式報告未提出（未検証）** |
| **GMN-04 参照線** | `kagero-tsume-adv` (`feat/phase2-adversarial-v2`) | `44484215d048c4b3c43cea012493ac43d04004f9`（基準 `be82218`） | **`5e590b6` 正式報告・変異体未提出（未検証）** |
| **後続 2C/2D トラック** | `kagero-tsume` (`feat/phase2d-lower-bound-extractor`) | `ca969db8434124b1c09e3b1df63750e10d486504`（＋未コミット 2D） | 読み取り専用監査済（逆流ゼロ・`FMT-2C-01` 検出） |
| **RT 参照線** | `rust-tsume` (`fix/issue164-analyze-line-decider`) | `c3ead9db8dbfbaad260372dae2ccf8c79a2583d2` | 完全非改変 |
