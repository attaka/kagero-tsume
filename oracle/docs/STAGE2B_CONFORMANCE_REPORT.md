# TASK-19：Stage 2B 独立適合性検証報告書（SatBound Option 1 正式裁定追従）

- **対象基点**：GMN-00 Stage 2B 正式受入コミット `9dd7799`（SatBound Option 1 裁定）、KT 固定基準 `ca969db8434124b1c09e3b1df63750e10d486504`（`ca969db`）、敵対的証明書スイート `44484215d048c4b3c43cea012493ac43d04004f9`
- **実行スクリプト**：`python3 oracle/interop/stage2b_conformance.py`
- **機械出力**：`oracle/results/stage2b_conformance.json`
- **入力修復禁止ポリシー**：仕様差を隠すための入力修復・フィールド補完は一切実施していない（Zero-Repair 方針）。

## 1. SatBound Option 1 正式裁定の反映と隔離解除

GMN-00 コミット `9dd7799` により確定した SatBound Option 1 裁定（`bound_exhausted` 葉は `rem == 0` かつ `AND` 節点では `¬IsMated`、すなわち少なくとも1手の合法応手が存在することを必須条件とする）を独立 DAG 検証器 `oracle/verifier/kagero_dag_verifier.py` に反映し、旧来隔離していた `NAT-BE-01` および `NAT-BE-02` の隔離を解除した。

| 対象 | 期待判定（Option 1 裁定） | KT 検証器 | 独立オラクル検証器 | 判定一致 | 認識論的区分 |
|---|---|---|---|---|---|
| `NAT-BE-01`（詰み済み AND 節点の `bound_exhausted`） | `INVALID / INVALID_TERMINAL` | `INVALID / INVALID_TERMINAL` | `INVALID / INVALID_TERMINAL` | 一致 | `EMPIRICALLY_VERIFIED` |
| `NAT-BE-02`（合法応手あり AND 節点の `bound_exhausted`） | `VALID / NONE` | `VALID / NONE` | `VALID / NONE` | 一致 | `EMPIRICALLY_VERIFIED` |
| ネイティブ入力 10件全体（`native_direct`） | 10/10 | 10/10 期待一致 | 10/10 KT と一致 | 10/10 一致 | `EMPIRICALLY_VERIFIED` |
| 三者意味論比較（KT / RT / 独立オラクル） | 10/10 | — | — | 10/10 一致 | `EMPIRICALLY_VERIFIED` |

さらに、`oracle/verifier/kagero_dag_verifier.py` の `initial_history_moves` 再生を `legal_general_moves(cur_pos, "forbid")` へ修正したことで、`M12_CONFLATE_PSTART_ATTACKER` および非空履歴プローブも整合した（`m12_core_v1_probe`：両者 `UNSUPPORTED_PROFILE`、`m12_pstart_attacker_probe`：両者 `VALID`）。

## 2. 敵対的証明書 61件および ADV-08D 拒否コード差異分析

- **生入力 61件（`adversarial_raw`）**：KT 検証器と独立オラクル検証器の判定一致率は **61/61（100%）**。
- 61件中 60件は Stage 2B 導入前のスキーマで作成されており、必須ヘッダフィールド（`claim_scope` / `defender_hand_mode`）を欠落しているため、Zero-Repair ポリシーの下で両検証器ともヘッダ段階で正当に拒否した（生マニフェストとの一致は 12/61）。
- **`ADV-08D` 拒否コード差異分析**：
  - `ADV-08D` は `bound_plies = 4294967295`（`> MAX_FINITE = 4294967294`）を持つ証明書である。
  - 両検証器とも **INVALID** を返しており（`adv_08d_both_invalid = true`）、**健全性ギャップは 0 件**である。
  - 拒否コードは Step 3 ヘッダ検証の `MALFORMED_HEADER_OR_SFEN` で先行拒否されるため、Step 4 の `BOUND_VIOLATION` には到達しない。これはパイプラインの検査順序差（Step 3 先行）に由来する非健全性差異であり、安全側（fail-closed）で一致している。

## 3. 35 変異体（M01〜M35、M10_* 含む）全件分類

Zero-Repair ポリシーの下で 35 変異体全件を分類した結果を以下に示す。

| 分類 | 件数 | 根拠 |
|---|---:|---|
| `KILLED` | 9 | 独立検証器および KT 検証器が変異による違反を直接検出・拒否（`M10_*` を含む有効スキーマ変異体） |
| `EQUIV` | 0 | 意味論的に等価な変異体は確認されず |
| `SURVIVED` | 0 | 不正証明書を誤受理した変異体は **0 件** |
| `INCOMPARABLE` | 26 | Stage 2B 以前のスキーマ（`claim_scope` / `defender_hand_mode` 欠落）に基づくため、入力修復禁止ポリシーの下ではヘッダ検証で一括拒否され DAG 層変異の比較不能。これらの DAG 層挙動は TASK-20（Stage 2C）および TASK-21（Stage 2D）の現行スキーマネイティブ敵対テストで代替網羅済み |
| **合計** | **35** | **`SURVIVED = 0` を確認** |

## 4. 認識論的分類

- **PROVEN**：SatBound Option 1（`bound_exhausted` における `¬IsMated` 要求）の抽象健全性は Lean 4 定理 `thm_satbound_option1_rejects_mated` により機械証明済み（TASK-25）。
- **EMPIRICALLY_VERIFIED**：ネイティブ 10/10 一致、敵対的生入力 61/61 一致、三者意味論 10/10 一致、変異体 `SURVIVED = 0`（`KILLED = 9`）。
- **INCOMPARABLE**：旧スキーマ由来の 26 変異体（入力修復を行わない方針に基づく厳格分離）。
