# ADVERSARIAL_ACCEPTANCE_CRITERIA — Phase 2 証明基盤 敵対的受入基準（v2）

- **担当**: GMN-04（独立反例探索・敵対的テスト設計）
- **対象**: Phase 2 正式仕様凍結後の `IndependentVerifier`（独立検証器）および `kagero_tsume`（Phase 2 証明書出力対応ソルバー）
- **適用前提**: Phase 2-ADV-v2 監査要件 1〜7（特に要件 5 並列探索の受入条件修正および要件 7 期待値の 3 段階分類）をすべて反映。

---

## 1. 証明書検証器（`IndependentVerifier`）の受入基準

`docs/phase2_adversarial_dataset/manifest.json`（v2、全 58 ケース）を対象に、`tests/adversarial/adversarial_harness.py` または `tests/adversarial/verifier_adversarial_test_skeleton.cpp`（`KAGERO_PROOF_LINKED=1` 結合ビルド）を実行し、以下をすべて満たすこと。

| ゲート区分 | 対象ケース数 | 合格条件 | 違反時の重大度 |
|---|---|---|---|
| **G-CERT-1 (`confirmed`)** | 49 件（正常系 4 + 異常系 45） | **49/49 全件一致**（`status`, `failure_kind`, CLI `exit_code`, 正常系 `derived_plies`） | **BLOCKER（マージ不可）** |
| **G-CERT-2 (`provisional`)** | 8 件 | 仕様凍結時に確定した期待値に対し **8/8 全件一致**（凍結前は差分レポート出力） | **SPEC-FREEZE GATE** |
| **G-CERT-3 (`open`)** | 1 件（`ADV-05F`） | `OPEN-01`（`GAP-02`）の裁定確定後に期待値を固定し **1/1 一致** | **SPEC-DECISION REQUIRED** |
| **G-CERT-4（偽受入ゼロ）** | 全異常系 52 件中 `expected_status=INVALID` の 48 件 | **1 件たりとも `VALID` を返さないこと**（`failure_kind` が未凍結差分でずれても `VALID` 誤受入は即座に重大欠陥） | **CRITICAL（健全性破壊）** |
| **G-CERT-5（予算停止分離）** | `ADV-10A`〜`10D`（4 件） | 予算・期限・外部停止時に必ず `UNKNOWN`（exit code 2）を返し、`INVALID` や `VALID` へ誤分類しないこと | **BLOCKER** |
| **G-CERT-6（破損入力安全性）** | `ADV-11F`〜`11I`（4 件） | 切断 JSON・重複 ID・整数オーバーフロー・負数入力でクラッシュ／UB／無限ループせず `INVALID`（exit code 1）を返すこと | **BLOCKER** |

---

## 2. ソルバー単体（`kagero_tsume` 1T）の受入基準

`docs/phase2_adversarial_dataset/solver_scenarios.json`（v2、`SOL-01`〜`SOL-10`）および `cross_oracle_results.json`（17 ユニーク SFEN）を対象とし、以下を必須とする。

1. **確定判定の独立検証必須（Certificate-Backed Verdict）**:
   - ソルバーが `MATE` または `NO_MATE` を返却する場合、必ず対応する証明書（`MateCertificate` / `ValueUpperBoundCertificate` + `ValueLowerBoundCertificate` / `NoMateCertificate`）を出力し、かつ `IndependentVerifier` で **`VALID`** となること。
   - 証明書を生成できない、または検証が `INVALID`/`UNKNOWN` となった場合は、ソルバーの最終判定を必ず **`UNKNOWN`** へ安全降格すること。
2. **オラクル無矛盾（Zero Oracle Contradiction）**:
   - GMN-02 独立参照オラクル（`tsume_oracle`）が `MATE` を確定した局面で `NO_MATE` を返さないこと、およびオラクルが `UNBOUNDED_NO_MATE` を確定した局面で `MATE` を返さないこと。
3. **最短性証明の厳格性（`SOL-08`）**:
   - `shortest=YES`（`strict_mate_exact`）を主張する場合、空の `initial_history_moves` 下で `ValueUpperBound(U=k)` と `ValueLowerBound(d=k-2)` の双方が独立検証 `VALID` であること（1手詰は `U=1` のみ）。
4. **証明駒・反証駒の健全性（`SOL-01`〜`SOL-03`）**:
   - 不使用持駒が玉方合駒を封じる局面ペア（`SFEN_PH_MATE` vs `SFEN_PH_NOMATE`、`T33` ペア）で、`MATE` と `NO_MATE` が互いに誤波及しないこと。
5. **劣勢持駒ループカットの安全降格（`SOL-04`）**:
   - 劣勢持駒ループカットを `REPETITION` 葉や後退辺へ変換してはならない。位置不変 `NoMateCertificate` へ還元不能な場合は `UNKNOWN` へ安全降格すること。
6. **探索打ち切りと不詰みの分離（`SOL-09`, `SOL-10`）**:
   - `--nodes 2` や `--max-depth 3`（5手詰に対して）など予算・深さ打ち切り発生時は `UNKNOWN`（または有界下界のみ）とし、無制限 `NO_MATE` や未検証 `MATE` を出力しないこと。

---

## 3. 並列探索の受入基準（Phase 2-ADV-v2 要件 5 改訂版）

`SOL-11` および `SOL-12`（1T vs 4T などのマルチスレッド比較）において、並列探索固有の非決定性（探索順序・TT 競合による証人選択の揺らぎ）を正当に許容しつつ、**証明健全性のみを厳格に強制する**ため、受入条件を以下の通り改訂する。

### 3.1 要求しない項目（不一致を許容）

| 項目 | 許容理由（実測根拠） |
|---|---|
| **PV（詰み手順・作意以外の別詰手順）の一致** | 並列探索では複数の合法詰み手順のうち最初に証明完了した証人（witness）が選ばれるため。 |
| **駒余り（`surplus` / `surplus_r`）の一致** | 実測根拠（`SOL-11` `T06`）: Phase 1 にて 1T は `MATE(3, shortest=YES, surplus=YES, r=1, PV: G*2b 3a2b 2c2b+)`、4T は `MATE(3, shortest=YES, surplus=NO, r=0, PV: G*3b 3a3b 2c2b+)` を返却。双方とも正当な 3 手最短詰みであり健全性に問題はない。 |
| **未最短証明の `derived_plies` の一致** | `--shortest` 無効時や上界のみ確定時は、最短より長い合法詰み証明（例: 3手詰局面に対する 5 手詰証明）が返り得るため。 |
| **予算制約下での `UNKNOWN` と確定判定（`MATE`/`NO_MATE`）の差異** | 同一 `--nodes` / 時間上限下でもスレッド数により到達探索領域が変わるため、`1T=UNKNOWN, 4T=MATE`（または逆）は許容する。 |

### 3.2 必須条件（1 件でも違反すれば FAIL）

| 条件 ID | 必須要件 | 違反時の重大度 |
|---|---|---|
| **PAR-01（確定判定の無矛盾）** | 同一局面・同一ルール契約下で、あるスレッド構成が `MATE`、別のスレッド構成が `NO_MATE` を返してはならない。 | **CRITICAL DEFECT（即座に不合格）** |
| **PAR-02（全確定証明書の独立検証成功）** | `1T`, `4T` いずれの構成であっても、確定判定（`MATE` または `NO_MATE`）を返した実行が出力する証明書は、すべて `IndependentVerifier` で **`VALID`** であること。 | **CRITICAL DEFECT** |
| **PAR-03（双方最短証明時の最短手数一致）** | 比較対象の双方（例: 1T と 4T）が `MATE` かつ `shortest_proven=true`（`strict_mate_exact`）を証明した場合、双方の `derived_plies`（最短手数）は**完全一致**すること。 | **CRITICAL DEFECT** |
| **PAR-04（ProofStore eviction 耐性）** | 並列探索中の ProofStore / TT eviction やスレッド間競合によって欠損ノード・範囲外 ID・循環参照を含む壊れた証明書を出力しないこと（再構築不能なら `UNKNOWN` 降格）。 | **BLOCKER** |

---

## 4. 受入テスト実行コマンド標準

```bash
# 1. Python 独立参照ハーネス（全 58 ケース・3分類別レポート）
python3 tests/adversarial/adversarial_harness.py \
  --manifest docs/phase2_adversarial_dataset/manifest.json \
  --mode reference \
  --strict-all

# 2. 将来の Phase 2 独立検証器 CLI 結合テスト（例）
python3 tests/adversarial/adversarial_harness.py \
  --manifest docs/phase2_adversarial_dataset/manifest.json \
  --mode cli \
  --verifier-bin /path/to/kagero_verify

# 3. C++20 独立受入テストスケルトン（仕様凍結前: KAGERO_PROOF_LINKED=0）
c++ -std=c++20 -O2 -Wall -Wextra -DKAGERO_PROOF_LINKED=0 \
  tests/adversarial/verifier_adversarial_test_skeleton.cpp -o /tmp/adv_skeleton
/tmp/adv_skeleton docs/phase2_adversarial_dataset/manifest.json
```
