# ADVERSARIAL_ACCEPTANCE_CRITERIA — Phase 2 証明基盤 敵対的受入基準（v3）

- **作成担当**: GMN-04（独立反例探索・敵対的テスト設計）
- **対象**: Phase 2 正式仕様凍結後の `IndependentVerifier`（独立検証器）および `kagero_tsume`（Phase 2 証明書出力対応ソルバー・1T/2T/4T/8T）
- **改訂履歴**:
  - v2: 並列探索の証人多様性許容、3 段階成熟度ゲート導入
  - **v3（Phase 2-ADV-v3）**: 61 ケース（`manifest.json` v3、変異テスト補填 3 件追加）、参照検証と実装検証の厳格分離・3 区分集計（確定一致／確定矛盾／比較不能）、1T・2T・4T・8T 並列受入基準、証人単位属性と作品全体数学属性の分離を強化。

---

## 1. 参照検証成功と実装検証成功の分離および集計規約（TASK-02）

テストハーネス（`tests/adversarial/adversarial_harness.py`）は、以下を厳格に区別して報告しなければならない。

1. **検証対象の明示分離**:
   - **`REFERENCE_VERIFIER`（`--mode reference`）**: GMN-04 独立 Python 参照検証器によるフィクスチャ整合性確認。**被検証実装（`src/`）の合格を意味しない**。
   - **`IMPLEMENTATION_UNDER_TEST`（`--mode cli` または C++ `KAGERO_PROOF_LINKED=1`）**: 実際の Phase 2 `IndependentVerifier` / `kagero_tsume` バイナリに対する正式受入検証。
2. **正式仕様合格への非混入原則**:
   - `spec_maturity == "confirmed"`（52 件）のみを **`[FORMAL GATE]`** として正式仕様合格率に計上する。
   - `provisional`（8 件）および `open`（1 件: `ADV-05F`）は **`[NON-FORMAL]`**（参考一致数 `MATCH/DIFF`）として分離表示し、**正式仕様への合格数へ合算しない**。
   - CLI モードで実行できない予算注入ケース（`ADV-10A`〜`10D`）は `PASS` に水増しせず `incomparable` として計上する（ユニットテスト API 結合側で必ず検証する）。
3. **結果の 3 区分個別集計**:
   - **`definite_agreement`（確定一致）**: 確定期待値（`VALID`/`INVALID`）と確定出力が一致。
   - **`definite_contradiction`（確定矛盾）**: 確定期待値と確定出力が矛盾（特に `INVALID` 期待に対し `VALID` を返す偽受入は即座に **CRITICAL DEFECT**）。
   - **`incomparable`（比較不能）**: 予算枯渇・未対応プロファイルによる `UNKNOWN`、仕様未決（`open`）、または実行境界による未評価。

---

## 2. 証明書検証器（`IndependentVerifier`）の受入基準（全 61 ケース）

`docs/phase2_adversarial_dataset/manifest.json`（v3、全 61 ケース）を対象に以下を必須とする。

| ゲート区分 | 対象ケース数 | 合格条件 | 違反時の重大度 |
|---|---|---|---|
| **G-CERT-1 (`confirmed`)** | **52 件**（正常系 4 + 異常系・予算 48） | **52/52 全件一致**（`status`, `failure_kind`, CLI `exit_code`, 正常系 `derived_plies`） | **BLOCKER（マージ不可）** |
| **G-CERT-2 (`provisional`)** | 8 件 | 仕様凍結時に GMN-00 が確定した期待値に対し 8/8 一致（凍結前は非合算・差分監視） | **SPEC-FREEZE GATE** |
| **G-CERT-3 (`open`)** | 1 件（`ADV-05F`） | `OPEN-01`（`GAP-02`）裁定確定後に期待値を固定し 1/1 一致（凍結前は `incomparable`） | **SPEC-DECISION REQUIRED** |
| **G-CERT-4（偽受入ゼロ）** | `expected_status=INVALID` の全 51 件 | **1 件たりとも `VALID` を返さないこと**（健全性絶対条件） | **CRITICAL DEFECT** |
| **G-CERT-5（予算停止分離）** | `ADV-10A`〜`10D`（4 件） | 予算・期限・外部停止時に必ず `UNKNOWN`（exit code 2）を返すこと（`INVALID`/`VALID` 誤分類禁止） | **BLOCKER** |
| **G-CERT-6（破損・異常入力安全性）** | `ADV-11F`〜`11J`（5 件） | 切断 JSON・重複 ID・`2^32` 超過・負数・40 枚超過 SFEN でクラッシュ／UB なく `INVALID`（exit code 1）を返すこと | **BLOCKER** |
| **G-CERT-7（変異検出耐性）** | `MUTATION_TEST_MATRIX.md` 全 27 変異体 | 単一欠陥検証器 27 種すべてが 61 ケースによって検出（KILLED）されること | **AUDIT GATE** |

---

## 3. ソルバー単体（`kagero_tsume` 1T）の受入基準

`docs/phase2_adversarial_dataset/solver_scenarios.json`（`SOL-01`〜`SOL-10`）および `cross_oracle_results.json`（17 ユニーク SFEN）に対し、以下を必須とする。

1. **証明書裏付け必須（Certificate-Backed Verdict）**: `MATE` / `NO_MATE` を返却する場合、対応証明書を出力し `IndependentVerifier` で `VALID` となること。抽出不能・検証失敗・予算枯渇時は必ず `UNKNOWN` へ安全降格する。
2. **オラクル無矛盾**: GMN-02 `tsume_oracle` の確定判定（`MATE` vs `UNBOUNDED_NO_MATE`）と矛盾ゼロ。
3. **最短性証明の厳格性（`SOL-08`, `BLK-01`）**: `strict_mate_exact`（`shortest=YES`）は空 `initial_history_moves` 下で `U=k` かつ `d=k-2`（1 手詰は `U=1`）の双方が `VALID` のときのみ許可。
4. **証明駒・反証駒健全性（`SOL-01`〜`SOL-03`）**: 不使用持駒が玉方合駒を封じるペア（`SFEN_PH_MATE`/`NOMATE`, `T33` ペア）で `MATE`/`NO_MATE` の誤波及ゼロ。
5. **劣勢持駒カット非混入（`SOL-04`, `AD-06`）**: `hand_ge` カット依存候補を `REPETITION` 葉・後退辺へ変換せず、厳密再構築または `UNKNOWN` 降格とする。
6. **探索打ち切りと不詰みの分離（`SOL-09`, `SOL-10`）**: ノード・時間・深さ打ち切り時は `UNKNOWN`（または有界下界のみ）とし、無制限 `NO_MATE` や未検証 `MATE` を出力しない。

---

## 4. 並列探索（1T・2T・4T・8T）の受入基準強化（TASK-04）

並列探索の受入評価では、**作品全体の数学的属性（Problem-Level Mathematical Invariants）** と **個別実行が返した証人単位の属性（Witness-Level / Search-Execution Attributes）** を厳密に分離する。

### 4.1 作品全体の数学的属性 vs 証人単位の属性

| 区分 | 属性 | 数学的性質 | 1T / 2T / 4T / 8T 間の一致要件 |
|---|---|---|---|
| **作品全体の数学的属性**<br>（ルール契約・局面で一意に決まる） | 詰み存在性（`MATE` vs `NO_MATE`） | 決定論的真偽値（一意） | **矛盾絶対禁止**（いずれか 2 構成間で `MATE` vs `NO_MATE` が出れば **CRITICAL DEFECT**） |
| | 最短強制詰み手数 $L^*(P_0)$ | 最小値（一意） | **双方（または複数構成）が `shortest_proven=true` を証明した場合、最短手数は完全一致必須** |
| | 出力証明書の独立検証結果 | 論理的健全性 | **確定判定を出した全構成（1T/2T/4T/8T）の全証明書が `IndependentVerifier` で `VALID` 必須** |
| **証人単位・探索実行の属性**<br>（同値な合法解や探索順序に依存し非一意） | 詰み手順 PV（作意以外の別詰手順・余詰証人） | 複数存在し得る | **一致を要求しない**（任意合法証人を許容） |
| | 証人の駒余り（`surplus` / `surplus_r`） | 選択した証人依存（例: `T06` で 1T `surplus=YES` vs 4T `surplus=NO`） | **一致を要求しない**（※作品全体の「駒余りなし解の存在」は別命題であり Phase 4 領域） |
| | 探索順序・展開ノード数・TT ヒット率 | スレッド競合・スケジューリング依存 | **一致を要求しない** |
| | 未確定上界・未最短証明の `derived_plies` | 最短未満の任意上界（$U \ge L^*$） | **一致を要求しない**（ただし各証明書の `derived_plies >= L^*` は数学的帰結として必ず成立） |
| | 予算制約下での `UNKNOWN` vs 確定判定 | 同一ノード/時間上限下の到達範囲差 | **差異を許容**（`incomparable` として集計） |

### 4.2 スレッド構成マトリクス（1T・2T・4T・8T）必須チェック項目

同一局面・同一ルール契約下で `threads ∈ {1, 2, 4, 8}` を実行し、全ペア $(t_i, t_j)$ について以下を自動検証する。

| 条件 ID | 必須受入条件（1T / 2T / 4T / 8T 全構成） | 違反時の重大度 |
|---|---|---|
| **PAR-01** | **確定判定の矛盾ゼロ**: $\neg\exists i,j.\; (\text{verdict}(t_i)=\text{MATE} \land \text{verdict}(t_j)=\text{NO\_MATE})$ | **CRITICAL DEFECT** |
| **PAR-02** | **証明書の不正受理ゼロ**: $\forall i.\; \text{verdict}(t_i) \in \{\text{MATE}, \text{NO\_MATE}\} \implies \text{Verify}(\text{cert}(t_i)) = \text{VALID}$ | **CRITICAL DEFECT** |
| **PAR-03** | **最短性の矛盾ゼロ**: $\forall i,j.\; (\text{shortest\_proven}(t_i) \land \text{shortest\_proven}(t_j)) \implies \text{plies}(t_i) = \text{plies}(t_j)$ | **CRITICAL DEFECT** |
| **PAR-04** | **上界と最短手数の順序整合**: ある構成 $t_i$ が最短 $L^*$ を証明し、別構成 $t_j$ が未最短上界 $U$ を証明した場合、必ず $U \ge L^*$（$U < L^*$ は最短性破壊ゆえ **CRITICAL DEFECT**） | **CRITICAL DEFECT** |
| **PAR-05** | **並行 ProofStore / TT eviction 耐性**: 2T/4T/8T の並行書換・eviction 下で破損 DAG（範囲外 ID・循環・欠落分岐）を絶対に出力せず、再構築不能時は `UNKNOWN` へ安全降格する | **BLOCKER** |
| **PAR-06** | **TSan / ASan クリーン**: 1T・2T・4T・8T 全構成でデータ競合・メモリ不正アクセス 0 件 | **BLOCKER** |

---

## 5. 標準実行コマンド

```bash
# 1. 参照検証（独立オラクル確認・実装検証ではない）
python3 tests/adversarial/adversarial_harness.py \
  --manifest docs/phase2_adversarial_dataset/manifest.json \
  --mode reference --strict-all

# 2. 実装検証（Phase 2 IndependentVerifier CLI 結合後・confirmed 52件ゲート）
python3 tests/adversarial/adversarial_harness.py \
  --manifest docs/phase2_adversarial_dataset/manifest.json \
  --mode cli --binary /path/to/kagero_tsume

# 3. C++20 独立受入テストスケルトン
c++ -std=c++20 -O2 -Wall -Wextra -DKAGERO_PROOF_LINKED=0 \
  tests/adversarial/verifier_adversarial_test_skeleton.cpp -o /tmp/adv_skeleton
/tmp/adv_skeleton docs/phase2_adversarial_dataset/manifest.json
```
