# 独立再監査パッケージおよび GMN-00 復帰時引継書（Stage 2A / 2B）

- **作成日**: 2026-12-16（JST）
- **作成担当**: GMN-03（代理主任）
- **対象ブランチ**: `feat/phase2b-independent-verifier`（`main` 未マージ、`git push` 未実施）
- **現在ステータス**: **実装修正・正本反映・35 変異体実測完了 ／ 独立再監査待ち（Stage 2A/2B 正式受入は `HOLD` 維持・自己承認禁止）**

---

## 1. GMN-00 復帰時引継サマリ（判断経緯と非改変境界）

### 1.1 代理主任として実施した裁定・修正
1. **SatBound 案 1 の正式裁定と 4 系統整合**:
   - `docs/PROOF_MODEL.md` §4.2、`docs/CERTIFICATE_FORMAT.md` §3.2、`docs/PHASE2_FREEZE_READINESS.md` §2・§3 を案 1（`BOUND_EXHAUSTED` 葉 `¬IsMated` 必須＋ルート `>= Finite(d)`＋`oracle.cert.v1` オフセット `0`）で統一し、旧 `d+1` 記述を解消。
2. **`2B-01`（`path_dependent`）案 A の正式裁定**:
   - `value_lower_bound` は bool 必須、`mate` / `value_upper_bound` / `no_mate` は省略可（既定 `false`、記載時は bool 厳格検証）。`verifier.cpp` の独立 `Dep(v)` 再計算により Fail-Closed 性を確認済。
   - 併せて `cert_json.cpp` の `defender_hand_mode` を仕様通り必須化し、同梱 47 件データセットの旧形式 42 件へ `"defender_hand_mode": "remaining"` を付与。
3. **Stage 2A 残存欠陥の完全修正**:
   - `P2-01`（`CORE_V1` 非空履歴拒否）、`P2-02`（`parse_sfen_checked` の `expected_attacker` と `expected_turn_override` 分離）、`P3-01`（`SatBound` private カプセル化）、`P3-02`（SFEN 手番小文字 `"b"`/`"w"` 厳格化）を修正し、GMN-04 独立監査スイート **33/33 PASS** を達成。
4. **Stage 2B 回帰補強および拡張 35 変異体 C++ 実測**:
   - `tests/test_phase2b.cpp` に `ADV-11I`（負の `bound_plies`）・`ADV-11G`（重複ノード ID）・`2B-01` 案 A 回帰を追加。
   - C++ 実機で拡張 35 変異体を実測：**34 KILLED / 1 EQUIVALENT（`M13_ALLOW_MALFORMED_DAG_OR_JSON`） / 0 SURVIVED / 0 COMPILE_ERROR / 0 UNMEASURED**。
5. **APPROVE / HOLD 不整合の原因分析と再発防止策**:
   - `docs/audit/ACTING_LEAD_STAGE2AB_FIX_AND_MUTATION_REPORT.md` §4 に 5 要因と 5 必須ゲート規則を記録。

### 1.2 遵守した禁止境界
- **自己承認なし**: Stage 2A / 2B の正式受入は `HOLD` のまま維持し、GMN-01 / GMN-02 / GMN-04 の独立再監査および GMN-00（または研究責任者）の最終承認へ委譲する。
- **Stage 2C 以降未着手**: ソルバ本体への証明書生成組込み等には一切着手していない。
- **`main` マージ・`git push` 未実施**: ローカル `feat/phase2b-independent-verifier` ブランチのみ。
- **RT 本体非改変**: `/Users/ataka/rust-tsume` は完全未変更。
- **用語統一**: 全文書で「作意」を使用（禁止語ゼロ確認済）。

---

## 2. 独立監査団（GMN-01 / GMN-02 / GMN-04）向け再監査パッケージ

### 2.1 GMN-01（独立数学研究・形式化監査）チェックリスト
- [ ] `docs/PROOF_MODEL.md` §4.2 および `docs/CERTIFICATE_FORMAT.md` §3.2 が `formal/KageroPhase2.lean`（`846f1f9`, `thm_17_guarded_lb_root_soundness`）と 100% 整合していることの確認。
- [ ] `docs/PHASE2_FREEZE_READINESS.md` から旧 `d+1` 記述が完全に除去されていることの確認。
- [ ] `2B-01` 案 A（非 `value_lower_bound` での `path_dependent` 省略時 `false` 補完）が数学的健全性を低下させないことの独立追認。

### 2.2 GMN-02（独立オラクル差分監査）チェックリスト
- [ ] `oracle.cert.v1`（`9ad2e9f`）と `kagero.cert.v1` の `SatBound` 変換オフセット `0` の整合確認。
- [ ] `BOUNDARY-SB-01` / `BOUNDARY-SB-02`（および `NAT-BE-01` / `NAT-BE-02`）について、独立オラクル判定と本修正コミットの C++ 検証器判定に矛盾がないことの再確認。

### 2.3 GMN-04（敵対的テスト・変異テスト独立受入監査）チェックリスト
以下のコマンドを固定コミット上で実行し、独立に再現・判定すること：

```bash
cd /Users/ataka/kagero-tsume

# 1. Stage 2A 同梱テスト (ASan/UBSan)
clang++ -std=c++20 -O2 -Isrc -Wall -Wextra -Wpedantic -fsanitize=address,undefined \
  tests/test_phase2a.cpp -o /tmp/re_t2a && /tmp/re_t2a

# 2. GMN-04 Stage 2A 独立監査スイート (期待: PASS=33 FAIL=0)
clang++ -std=c++20 -O2 -Isrc -Wall -Wextra -Wpedantic -fsanitize=address,undefined \
  /Users/ataka/kagero-tsume-adv/tests/adversarial/test_phase2a_independent_audit.cpp \
  -o /tmp/re_t2a_adv && /tmp/re_t2a_adv

# 3. Stage 2B 同梱テスト (47件 + native_direct 10件 + resource_limits 5件 + oracle 10件, ASan/UBSan)
clang++ -std=c++20 -O2 -Isrc -Wall -Wextra -Wpedantic -fsanitize=address,undefined \
  tests/test_phase2b.cpp src/proof/cert_json.cpp src/proof/verifier.cpp \
  -o /tmp/re_t2b && /tmp/re_t2b
```

- [ ] `test_phase2a_independent_audit.cpp` が無改変で **33 / 33 PASS** であること。
- [ ] `NAT-01..08`, `NAT-BE-01`, `NAT-BE-02`（無加工生 JSON 10 件）が **判定一致 10/10・失敗理由一致 10/10** であること。
- [ ] `ADV-08D`（`VerifyBudget` 注入）と非注入 42 件の分離検証に矛盾がないこと。
- [ ] 拡張 35 変異体（`stage2b_mutant_registry.json`）の C++ 実測結果（34 KILLED / 1 EQUIVALENT / 0 SURVIVED）の独立追試。
- [ ] `ADV-05F`（`open=1`）の非公式ゲート隔離が維持されていること。

---

## 3. GMN-00 復帰後の次アクション（推奨）
1. GMN-01 / GMN-02 / GMN-04 の独立再監査結果（各 `APPROVE`）を受領する。
2. 3 者すべての独立再監査が `APPROVE` となった時点で、GMN-00（または研究責任者）の権限にて Stage 2A / 2B の正式受入を承認し、Stage 2C（ソルバ本体への証明書出力接続）の着手許可を発出する。
3. 並行して `docs/audit/TASK22_RT_HANDOFF_REINFORCEMENT.md` に基づき `RT-T1`〜`RT-T5` の RT 側引渡しを進める。
