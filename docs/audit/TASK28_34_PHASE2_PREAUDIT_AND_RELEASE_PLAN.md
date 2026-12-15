# TASK-28〜34：独立再監査最終統合・再現性是正・M13 最終分類・Stage 2C/2D 独立事前監査・Stage 2E〜2G 受入契約・Phase 2 統合リリース計画

- **作成日**: 2026-12-16（JST）
- **作成担当**: GMN-03（独立相互運用・適合性検証責任者）
- **上流工程ステータス**: **Stage 2A／2B 正式受入は `HOLD` 維持**（固定対象 `5e590b683ff50397d46227723490590c643604e2`、GMN-02 未検証・GMN-00 最終追認待ち）
- **後続工程ステータス**: Stage 2C（`ca969db`）・Stage 2D（`f7d0236`）は **独立事前監査のみ** であり、上流 Stage 2A／2B の正式承認とは厳格に分離する
- **認識論的ラベル規約**: 本文書では **`[証明済み]`**（機械検証済定理）・**`[実測済み]`**（対象 IUT での再現実測）・**`[試作実測 REF]`**（参照器・試作器のみ、IUT 合格ではない）・**`[未検証]`**（未提出・未実測）・**`[比較不能]`**（スコープ外・変換定義外）・**`[仮定依存]`**（未証明仮定に依存）を厳密に区別する

---

## TASK-28：独立再監査最終統合（`5e590b6` 基準）

| 監査担当 | 正式提出コミット | 隔離方式 | Stage 2A 判定 | Stage 2B 判定 | 未解決指摘（P0/P1/P2/P3） | 生ログ・根拠 | 区分 |
|---|---|---|---|---|---|---|---|
| **GMN-01**（独立数学・Lean 4） | `kagero-tsume-theory`<br>**`592a0f8`** | 分離 worktree | **APPROVE** | **APPROVE** | 2A: `0/0/0/0`<br>2B: `0/0/1/0` (`P2-5E590B6-01`) | `AUDIT_5E590B6_TASK51..55.md`（Lean 4.36.0 47定理 0 `sorry`、`test_phase2a_independent_audit` 33/33、`audit_probe` 19/19、`tsume_oracle` 15/15） | `[証明済み]`＋`[実測済み]` |
| **GMN-04**（敵対的テスト・変異テスト） | `kagero-tsume-adv`<br>**`dc3afcb`** | `git archive` 完全隔離 | **APPROVE**（`G-2A`: `33/33`, ASan/UBSan CLEAN） | 機械ゲート **REJECT**／実質勧告 **条件付き APPROVE** | 実装欠陥 `0/0/0/0`<br>仕様裁定・テスト差 2 件（`SJ-MISS-NODE-path_dependent`, `SJ-BND-LB-ZERO`） | `TASK36_40_FINAL_REAUDIT_AND_ADJUDICATION.md`, `docs/audit_logs/task36_5e590b6/{acceptance_report.json, gate_g_2a.log, gate_g_2b_nat.log, gate_g_2b_json.log, gate_g_2b_adv.log, gate_g_2b_mut.log, task37_mask_audit.log}`：<br>・`G-2A`: **33/33 PASS**<br>・`G-2B-NAT`: **11/11 判定・理由一致**<br>・`G-2B-ADV`: **61/61 判定一致**（理由差 1 件 `ADV-08D` は Step 3 ヘッダ優先の仕様適合）<br>・`G-2B-MUT`: **35/35 KILLED**（生存 0・等価 0・既存欠陥 0）<br>・`G-2B-JSON`: **68/69 判定・67/69 理由**（`MASK-01..05` で 2 件を `2B-01` Option A/B 裁定差＋テスト側マスキングに完全切分け済） | `[実測済み]` |
| **GMN-02**（独立オラクル差分） | `kagero-tsume-oracle`<br>HEAD `2bdd1b1`（`5e590b6` 正式報告 **未提出**） | — | **`[未検証]`** | **`[未検証]`** | 未確定 | 未コミット `stage2b_conformance.json` は `ca969db` 対象であり `5e590b6` へ流用不可。`5e590b6` 直接監査報告の提出待ち。 | **`[未検証]`** |

- **統合結論**: GMN-01・GMN-04 により `5e590b6` の実装 P0〜P3 欠陥は 0 件（再現性 P2 のみ）であることが `[実測済み]` だが、**GMN-02 が `[未検証]`** かつ **GMN-00 による代理裁定 2 件（SatBound 案 1・`2B-01` 案 A）の最終追認が未了**であるため、**Stage 2A／2B の `HOLD` を維持**する。

---

## TASK-29：再現性欠陥 `P2-5E590B6-01` の是正仕様

### 2.1 根本原因（`[実測済み]`）
`5e590b6:.gitignore` 第 9 行目の `*manifest*.json` が `docs/phase2_adversarial_dataset/manifest.json` を Git 管理から除外しているため、`git archive` / クリーン `git worktree` 環境で `tests/test_phase2b.cpp` がファイルオープン失敗でアボートする（GMN-01 `TASK-56` 指摘）。

### 2.2 最小修正案（本体コード・正本仕様非改変）
1. `.gitignore` 第 9 行直下に例外 1 行のみ追記：
   ```gitignore
   *manifest*.json
   !docs/phase2_adversarial_dataset/manifest.json
   ```
   （`bench/manifests/` 等の一時ファイル除外規則は維持する。）
2. `git add .gitignore docs/phase2_adversarial_dataset/manifest.json` により追跡登録し、専用修正コミット `<NEW_SHA>` を作成する（現時点は改変禁止のため計画のみ確定）。

### 2.3 `git archive` 完全隔離環境での受入条件
```bash
rm -rf /tmp/kt_archive_gate && mkdir -p /tmp/kt_archive_gate
git -C /Users/ataka/kagero-tsume archive --format=tar <NEW_SHA> | tar -xf - -C /tmp/kt_archive_gate
cd /tmp/kt_archive_gate
test -f docs/phase2_adversarial_dataset/manifest.json
clang++ -std=c++20 -O2 -Isrc -Wall -Wextra -Wpedantic -fsanitize=address,undefined \
  tests/test_phase2a.cpp -o /tmp/gate_t2a && /tmp/gate_t2a
clang++ -std=c++20 -O2 -Isrc -Wall -Wextra -Wpedantic -fsanitize=address,undefined \
  tests/test_phase2b.cpp src/proof/cert_json.cpp src/proof/verifier.cpp \
  -o /tmp/gate_t2b && /tmp/gate_t2b
```
- **合格条件**: (1) `manifest.json` がアーカイブ内に存在、(2) `gate_t2a`・`gate_t2b` が未追跡ファイルゼロの隔離環境で終了コード `0`・ASan/UBSan CLEAN 完走、(3) `tests/` が参照する他ファイルの追跡漏れ 0 件。

### 2.4 修正後 SHA `<NEW_SHA>` に対する差分再監査範囲
- **前提検証**: `git diff --name-only 5e590b6..<NEW_SHA>` が `.gitignore` と `docs/phase2_adversarial_dataset/manifest.json` の **2 ファイルのみ** であることを確認する。
- **差分再監査範囲**:
  - **実施必須**: 上記 `git archive` 隔離受入試験（GMN-04）＋ `P2-5E590B6-01` クローズ確認（GMN-01）。
  - **省略可（差分ゼロのため `5e590b6` 実測を引継ぎ可）**: `src/proof/*`・`docs/PROOF_MODEL.md`・`formal/KageroPhase2.lean` に 1 バイトも変更がない場合に限り、35 変異体全量再注入および Lean 4 全定理再審査は省略可。
  - **エスカレーション条件**: もし `src/proof/*` または `docs/` 正本に 1 行でも変更が混入した場合は差分再監査を無効とし、5 ゲート全量再監査へエスカレーションする。

---

## TASK-30：`M13A`〜`M13D` 最終分類監査

**厳格ルール**: `EQUIVALENT` 認定の撤回のみをもって非同値の証明・`KILLED` 確定とは扱わない。独立実測の有無により以下 5 区分（`KILLED` / `SURVIVED` / `EQUIVALENT` / `INCOMPARABLE` / `未検証`）へ厳密分類する。

| 変異 ID | 変異箇所（`5e590b6`） | 独立実測状況（GMN-04 `dc3afcb` 突合） | 最終分類 | 状態区分・根拠 |
|---|---|---|---|---|
| **`M13A_ALLOW_EDGE_CHILD_OOR`** | `src/proof/verifier.cpp:427`（`edge.child >= n_nodes` 無効化） | `gate_g_2b_mut.log:35` にて `ADV-11D` に対し `VALID/NONE` vs `INVALID/NODE_ID_OUT_OF_RANGE` を独立実測 | **`KILLED`** | **`[実測済み]`（確定）**。GMN-04 `35/35 KILLED` の第 35 変異体として完全隔離環境で実証済。 |
| **`M13B_BYPASS_JSON_SYNTAX_ERROR`** | `src/proof/cert_json.cpp:277`（構文エラー返却バイパス） | GMN-04 独立実測未実施（TASK-24 識別試験 `T-M13B-1/2/3` 未実行） | **`未検証`** | **`[未検証]`**。`EQUIVALENT` は撤回済だが、独立実測前につき非同値・`KILLED` として確定しない。 |
| **`M13C_ALLOW_TRAILING_GARBAGE_JSON`** | `src/proof/cert_json.cpp:62`（末尾ゴミチェック無効化） | GMN-04 独立実測未実施 | **`未検証`** | **`[未検証]`**。`BASE-01`＋末尾ゴミ入力による独立変異注入待ち。 |
| **`M13D_ALLOW_DUPLICATE_JSON_KEY`** | `src/proof/cert_json.cpp:232`（重複キーチェック無効化） | 正常系 `duplicate_key` 5/5 通過は `gate_g_2b_json.log` で確認済だが、変異注入による独立 Kill 実測は未実施 | **`未検証`** | **`[未検証]`**。変異注入の独立実測待ち。 |

- **集計（`M13` 4 ID）**: **`KILLED: 1` (`M13A`) / `SURVIVED: 0` / `EQUIVALENT: 0` / `INCOMPARABLE: 0` / `未検証: 3` (`M13B`, `M13C`, `M13D`)**。

---

## TASK-31：Stage 2C 独立事前監査（対象：`ca969db` — 上流 HOLD と分離）

本節は **`ca969db` に対する事前監査** であり、Stage 2A／2B の正式承認ではない。コード直接精査により以下を検出した（`[実測済み]`＝ソース静的精査・仕様突合済、動的実行は未承認上流上のため事前監査段階）。

| 指摘 ID | 重大度 | 対象箇所（`ca969db`） | 監査所見 |
|---|---|---|---|
| **`PRE-2C-P1-01`** | **P1（阻害）** | `src/proof/extractor_mate.cpp:20-120, 274`（`parse_sfen_to_exact_key`） | **SFEN `PRE-03a` 残余玉方持駒補完の完全欠落**。`parse_sfen_checked` を使わず独自パーサを実装しており、`defender_hand_mode == remaining` の残余持駒補完・`single_king`/`dual_king` 玉数検証・総駒保存・二歩・行き所のない駒・非手番王手検証をすべて欠落している。標準詰将棋 SFEN（玉方持駒省略）では玉方合駒が 0 枚として `DEFEND_AND` が生成され、**合法応手網羅性を欠いた不完全 DAG** となる。`parse_sfen_checked` への置換が必須。 |
| **`PRE-2C-P2-01`**（`FMT-2C-01`） | **P2** | `src/proof/extractor_mate.cpp:678-682`（`ProofStore::certificate_to_json`） | **`ruleset` 伝播のハードコード／サイレントフォールバック**。`defender_hand_mode`/`mudaai_mode`/`uchifuzume` が固定文字列、`king_mode`/`history_contract` も `UNKNOWN` 等の未対応値を黙って `single_king`/`contract_b` へ丸めて出力する。全列挙値の明示マッピングと未対応値時の Fail-Closed 拒否が必要。 |
| **`PRE-2C-P2-02`** | **P2** | `src/proof/extractor_mate.cpp:450, 646`（`can_share_memo` / `extract()`） | **責務分離と 64-bit ハッシュ衝突リスク**。`can_share_memo` は 64-bit `uint64_t` `reach_hashes` のみで GHI（祖先再到達）合流可否を判定しており、さらに `MateDagExtractor::extract()` 自体は `IndependentVerifier::verify` を呼ばず `status = VALID` を返す。`kagero_tsume.cpp` 側では独立検証器を後段実行する構造だが、`extract()` 単体 API の返却値 `VALID` が未検証状態と混同されやすい（`EXTRACTED_UNVERIFIED` 相当の分離または `ExactBoardKey` 厳密照合を推奨）。 |
| **良好確認** | 適合 | `extractor_mate.hpp/cpp`, `git diff 5e590b6..ca969db` | **TT 依存性分離・仕様逆流ゼロ**: ソルバ TT は `HintProvider`（指し手順序ヒント）のみに隔離され、全合法王手・全合法応手は `rules::generate_legal_checks`/`evasions` で独立再生成される。また Stage 2A/2B ファイル・正本仕様への逆流改変は 0 件。 |

---

## TASK-32：Stage 2D 独立事前監査（対象：`f7d0236` — 上流 HOLD と分離）

`f7d0236`（`src/proof/extractor_lb.{hpp,cpp}`, `src/kagero_tsume.cpp`, `tests/test_phase2d.cpp`）の静的精査により、**P0 健全性欠陥 1 件を含む以下を検出**した。

| 指摘 ID | 重大度 | 対象箇所（`f7d0236`） | 監査所見 |
|---|---|---|---|
| **`PRE-2D-P0-01`** | **P0（重大・誤認証）** | `src/proof/extractor_lb.cpp:566-578`（`ShortestProofIntegrator::integrate`） | **SatBound 案 1 のオフバイワン誤認による矛盾誤認証（False Shortest Certification）**。<br>SatBound 案 1 では `lb = Finite(k)` は **$L^*(P) \ge k + 1$**（$k$ 手以内不詰み）を意味する。したがって `ub`（奇数 $\ge 1$, $L^*(P) \le ub$）との合成では：<br>・**矛盾条件**: `!lb.is_finite() \|\| lb.value() >= ub`（例: `ub = 3` かつ `lb = Finite(3)` は $L^*(P) \le 3 \land L^*(P) \ge 4$ の**数学的矛盾**）。<br>・**最短性認証条件**: `lb.is_finite() && (lb.value() == ub - 1 \|\| (ub >= 3 && lb.value() == ub - 2))`（例: 3 手詰みでは `lb = Finite(2)` または奇数性より `lb = Finite(1)` で $L^*(P) = 3$ 確定）。<br>しかし現行 `f7d0236` は `lb.value() > ub` のみを矛盾とし、**`lb.value() == ub`（矛盾！）を `SHORTEST_CERTIFIED` と誤認証**し、逆に正当な `ub = 3, lb = Finite(1)` を `UNDETERMINED_GAP` と誤拒否する。Stage 2D 受入前に必須修正（P0 ブロッカー）。 |
| **`PRE-2D-P2-01`** | **P2（設計確認）** | `src/proof/extractor_lb.cpp:138-145, 195-225`（`LbBuilder::run` / `check_budget`） | **停止・予算枯渇時の部分証明未対応**: `external_stop` / `force_deadline_expired` / `max_time_ms` / `max_nodes` / `max_edges` / `max_depth` 超過時に `cert = std::nullopt` の `UNKNOWN` を返す（誤認証防止の点では安全側 Fail-Closed）。要求下界 $d$ 未達時に確定済み下界 $d' < d$ の部分証明を出力する要件がある場合は別仕様化が必要。 |
| **良好確認** | 適合 | `extractor_lb.cpp:74, 340-344, 437-560` | `parse_sfen_checked` を正しく使用（`PRE-2C-P1-01` の再発なし）、玉方詰み局面での `BOUND_EXHAUSTED` を厳格拒否、`ShortestProofIntegrator::integrate` が両証明書を `IndependentVerifier::verify` で独立再検証し `headers_compatible` でヘッダ・SFEN・履歴一致を照合している点は良好。 |

---

## TASK-33：Stage 2E〜2G 受入契約統合（GMN-01 / GMN-02 / GMN-04 突合）

GMN-01（`TASK60_STAGE2C_2G_MATHEMATICAL_GATES.md` 53 定理）、GMN-02（`2bdd1b1` 独立オラクル `mudaai_sakui_oracle`）、GMN-04（`dc3afcb` `TASK-38/39` `F3-01..10`, `MF-01..14`）を突合し、数学的証明義務と実装受入ゲートを定義する。**注**: 下表の `F3-01..10`・`MF-01..14` はすべて **`[試作実測 REF]`** であり、KT 本体（IUT）は **`[未検証]`** である。

| 段階 | 対象領域 | 数学的証明義務（GMN-01 53 定理） | 依存する未証明仮定（`[仮定依存]`） | 実装受入ゲート（GMN-02 / GMN-04 統合） | IUT 状態 |
|---|---|---|---|---|---|
| **Stage 2E** | `NoMateCertificate`・TT `S5` ガード | `thm_08_nomate_soundness`, `thm_05_hand_dominance_pos`, `thm_23_s5_path_monotone_subset` **`[証明済み]`**（位置不変閉戦略；履歴条件付き不詰みは不完全として隔離） | `OBL-B01a..d`, `OBL-G06a`（C++ 9×9 双模倣） | ・`MATED`/`BOUND_EXHAUSTED`/`REPETITION` 禁止（`ADV-03A/B`, `FORBIDDEN_NODE_KIND`）<br>・`M06_INFERIOR_HAND_AS_REP`, `MF-11`（持駒優越→反証誤伝播）の IUT Kill<br>・`P_now ⊆ P_proof` 保護 | **`[未検証]`** |
| **Stage 2F** | 無駄合縮約・`tsume.cert.v1` 相互運用 | `thm_27_global_value_preservation`, `thm_27_non_confluence`, `thm_33_seq_exact_preservation`, `thm_46_no_greatest_safe_set`, `thm_46_order_indep_futility_preservation` **`[証明済み]`**（価格ゲーム）。<br>単一辺追加不能性 $\iff$ 包含極大性には安全述語の**下方閉包性**が必要（GMN-04 `TASK-38` 構成的反例 `[試作実測 REF]`）。 | 9×9 無駄合候補生成と `PriceWins` の接続、実将棋 9×9 真の非合流例は探索範囲内未発見（不存在証明ではない） | ・同時一括縮約禁止（`MF-13` IUT Kill）<br>・決定論的正準走査順（逆トポロジカル順→`ExactBoardKey`昇順→USI ASCII昇順）による再現性<br>・`kagero.cert.v1` ↔ `oracle.cert.v1` `core.v1` 共通 35 ケース一致（範囲外は `[比較不能]` 隔離） | **`[未検証]`** |
| **Stage 2G** | 作意集合・完全性認証・並列決定性 | `thm_34_shortest_pos_unique`, `thm_34_cook_free_unique_move`, `thm_34_order_independent_sakui_cert`, `thm_48_mainline_only_counterexample`, `thm_48_sakui_bundle_soundness` **`[証明済み]`**（本線のみ余詰検査は不完全、全変化 `CookFreeAt`＋上下界一致が必須） | `OBL-G06a..c`, `OBL-B01a..d`（9×9 盤面接続） | ・`F3-01..10`・`MF-01..10, MF-12, MF-14`（作意集合と単一代表手順の混同禁止）の IUT Kill<br>・1T/2T/4T/8T 並列実行の決定的完全一致<br>・独立検証器全通過 | **`[未検証]`** |

---

## TASK-34：Phase 2 統合リリース計画（Stage 2A〜2G 一元化）

### 7.1 依存関係・承認順序・コミット固定計画

| Gate | 対象段階 | 前提依存 | 必須完了条件（固定 SHA 基準・未コミット作業ツリー禁止） | 差分再監査ルール |
|---|---|---|---|---|
| **Gate 0** | **Stage 2A／2B 残監査完了** | `5e590b6` | ① GMN-02 の `5e590b6` 正式再監査提出、② GMN-04 による `M13B..D` 独立実測（TASK-30）、③ GMN-00 による **SatBound 案 1・`2B-01` 案 A** 正式追認 | — |
| **Gate 1** | **Stage 2A／2B 正式承認・再現性是正** | Gate 0 | `P2-5E590B6-01` 最小修正（`.gitignore`＋`manifest.json`、必要に応じ `M13B..D` 回帰追加）を固定コミット `<SHA_2AB>` 化 → `git archive` 隔離受入 PASS → **GMN-00 正式承認（HOLD 解除）** | `.gitignore`＋`manifest.json` のみの場合は `git archive` 差分再監査のみ；`src/proof/*` 変更時は 5 ゲート全量再監査 |
| **Gate 2** | **Stage 2C 修正・独立監査・承認** | Gate 1 | `ca969db` を `<SHA_2AB>` 上へ rebase → **`PRE-2C-P1-01`**（`parse_sfen_checked` 置換）・**`PRE-2C-P2-01`**（`ruleset` ハードコード撤廃）・**`PRE-2C-P2-02`**（検証責務明確化）を修正 → 固定コミット `<SHA_2C>` に対し GMN-01/02/04 独立監査 APPROVE | 2A/2B ファイル無変更なら 2A/2B 再監査省略可 |
| **Gate 3** | **Stage 2D 修正・独立監査・承認** | Gate 2 | `f7d0236` を `<SHA_2C>` 上へ rebase → **`PRE-2D-P0-01`**（`ShortestProofIntegrator` の SatBound 案 1 オフバイワン矛盾誤認証修正）必須是正＋`PRE-2D-P2-01` 方針確定 → 固定コミット `<SHA_2D>` に対し GMN-01/02/04 独立監査 APPROVE | `ShortestProofIntegrator` の境界表（`ub=1/3/5` × `lb=0..ub+1, Infinite`）全件 ASan/UBSan 必須 |
| **Gate 4** | **Stage 2E 実装・監査・承認** | Gate 3 | `NoMateCertificate`・TT `S5` ガード実装 → `ADV-03A/B`・`M06`・`MF-11` IUT 検証 → 3 者 APPROVE | 固定 SHA 隔離ビルド |
| **Gate 5** | **Stage 2F 実装・監査・承認** | Gate 4 | 逐次無駄合縮約（決定論的正準順）・`tsume.cert.v1` 相互運用実装 → `MF-13`・`core.v1` 35 ケース一致確認 → 3 者 APPROVE | `[比較不能]` 隔離維持 |
| **Gate 6** | **Stage 2G 実装・監査・承認** | Gate 5 | 作意集合・全変化 `CookFreeAt`・1T〜8T 並列決定性実装 → `F3-01..10`・`MF-01..14` 全 IUT Kill → 3 者 APPROVE | 並列 TSan/ASan/UBSan CLEAN 必須 |
| **Gate 7** | **Phase 2 最終統合（`main` マージ）** | Gate 1〜6 全 APPROVE | GMN-00 最終承認・全ゲート `git archive` 隔離 PASS・5 必須ゲート規則（`[SPEC-GATE]`/`[REF-PASS]`/`[IUT-GATE]` 分離、`status_match`/`reason_match` 分離等）充足確認後に `main` 統合 | 統合コミット上で最終スモーク実測 |

### 7.2 RT（`rust-tsume`）移植条件（独立トラック・RT 本体非改変維持）
- **移植前提**: Stage 2A／2B 正式承認（Gate 1）後、`docs/audit/TASK22_RT_HANDOFF_REINFORCEMENT.md` の `RT-T1`〜`RT-T5`（SFEN 解析契約と合法性検証契約の分離、ヘッダ厳格化）を RT 担当へ正式引渡し。
- **相互運用合格条件**: `core.v1` 共通 35 ケース（単玉・空履歴・`contract_b`）で `KT / RT / Oracle` 三者一致（`REF-PASS` / `IUT-PASS` / `ORACLE-AGREE` を分離集計）。`explicit` 持駒包絡証明書・非空初期履歴・`dual_king` は **`[比較不能]`（`UNKNOWN` 隔離）** を維持し、合格率へ混入させない。
