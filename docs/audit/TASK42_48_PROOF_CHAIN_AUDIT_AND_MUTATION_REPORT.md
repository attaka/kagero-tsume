# Phase 2 証明連鎖健全性 独立監査・変異体検証・再審査要求統合報告書（TASK-42〜48）

- **監査責任者**: GMN-03（相互運用性・仕様整合性・適合性検証 独立監査責任者）
- **監査基準コミット**: `4faff1b58b0966cfc2863a0d1cc860f4eddaa748`（TASK-35〜41 成果物）
- **監査対象固定 SHA**:
  - `kagero-tsume` Stage 2A/2B 固定対象: `5e590b683ff50397d46227723490590c643604e2`
  - `kagero-tsume` Stage 2C 固定対象: `ca969db8434124b1c09e3b1df63750e10d486504`
  - `kagero-tsume` Stage 2D 固定対象: `f7d0236`
  - `kagero-tsume` Stage 2E 固定対象: `d352ab70de424604a955ffd2f3e5a3625498800c`
  - `kagero-tsume` `main` 参考基準: `f986517c68f9a5089cdf40c1bc143fe39a44e6e`（未変更）
  - GMN-01 (`kagero-tsume-theory`): `592a0f89fbe3e2e26d75612548378a41fe3449d5`（`5e590b6` 再監査）／HEAD `ac0d129dab058e2809773a34ac8fd240c5369355`（44 定理・補題）
  - GMN-02 (`kagero-tsume-oracle`): HEAD `2bdd1b198c4abb99d09b8b09b050150a6eb52cac`（`5e590b6` 正式再監査レポート未提出 `[未検証]`）
  - GMN-04 (`kagero-tsume-adv`): `dc3afcba7cbfe5c6fb36176d8db77f1a50a95ac5`（`5e590b6` 再監査）／HEAD `f04eefc258f3971bdc6ced6600bf341a0b82187b`
  - RT (`rust-tsume`): `c3ead9db8dbfbaad260372dae2ccf8c79a2583d2`（隔離 `git archive` 上でバイナリ独立実測 `[実測済み]`）
- **権限境界宣言**: 正式裁定権および受入承認権はすべて **GMN-00** に留保される。本報告は独立監査事実・再現可能な反例・未適用パッチ案・受入契約を提出するものであり、正本仕様・KT 本体・RT 本体への修正適用、既存テスト期待値変更、`main` マージ、`git push`、自己承認は一切行っていない。

---

## 0. 統括宣言：HOLD 維持および Stage 2C／2D／2E 再審査要求（正式発行）

1. **Stage 2A／2B 正式受入ステータス**: **`HOLD` を維持する**。
   - 解除未達要因: GMN-02 による `5e590b6` 正式再監査レポート未提出 `[未検証]`、`P2-5E590B6-01`（`git archive` 隔離環境ビルド再現性欠陥）未是正、および GMN-00 による正式裁定未完了。
2. **既存承認報告に対する正式再審査要求（Re-Review Request）**:
   以下の 3 段階について、既存承認報告の前提を覆す実行可能な最小反例および TCB 健全性欠陥を `[実測済み]` として確認したため、**GMN-00 宛てに正式な再審査要求を発行する**。

| 再審査対象 | 対象 SHA | 再審査要求の直接根拠（すべて `[実測済み]`） | 重大度 |
|---|---|---|---|
| **Stage 2C 承認報告** | `ca969db` | (1) `PRE-2C-P1-01`: 独自 SFEN パーサが玉方残余持駒・`single_king` 玉数検査・総駒数上限検査を欠落し、不正局面で `MateDagExtractor` が `VALID` を返す（`S2C-ADV-01/04/07`）。(2) `FMT-2C-01`: `ProofStore::certificate_to_json` が非対応 `ruleset` をサイレント正規化し、`UNKNOWN` 証明書を `VALID` へ昇格させる。 | **P1**（2件） |
| **Stage 2D 承認報告** | `f7d0236` | `PRE-2D-P0-01`: `ShortestProofIntegrator::integrate` が SatBound 案1（`Finite(d)`＝「$d$ 手未満の詰みなし」）において `UB=1, LB=Finite(1)`／`UB=3, LB=Finite(3)` 等で誤って `SHORTEST_CERTIFIED` を返す健全性違反（`ub - 2` との混同）。さらに `MC02`／`MC04` が E2E テストのみで生存する検証死角を確認。 | **P0** |
| **Stage 2E 承認報告** | `d352ab7` | (1) `PRE-2E-P2-03`（実質 `FMT-2C-01` の波及）: `NO_MATE` 証明書でも `ProofStore::certificate_to_json` が `UNKNOWN -> VALID` 昇格を引き起こす。(2) `PRE-2E-P2-04`: `NoMateDagExtractor` が内部検証なしに `VerificationStatus::VALID` を直接返却。(3) `PRE-2E-P2-02`: `NO_MATE`（$\infty$）と有限 `UB` の合成・矛盾判定契約が `ShortestProofIntegrator` に未定義。 | **P1**（波及）／**P2**（3件） |

---

## 1. TASK-42：Stage 2D P0 修正受入契約（SatBound 案1／案2 完全真理値表）

### 1.1 詰将棋の手数偶奇制約と SatBound 二案の数学的関係 `[証明済み]`
詰将棋（攻方先手・王手連続・玉方詰み終端）において、合法な詰み手数 $u$ は必ず **正の奇数**（$u \in \{1, 3, 5, \dots, U_{\max}\}$）である。したがって、ある局面で最短詰み手数 $m^* = u$ を確定するために必要な最小の下界条件は「$u - 2$ 手以下の詰みが存在しないこと」である（ただし $u = 1$ のときは 0 手詰みは構造上存在しないため、下界条件なしで 1 手詰み＝最短確定となる）。

- **SatBound 案1（厳格未満意味論 / Option A — 現行正本・Lean `thm_17`・Oracle 基準）**:
  - $\text{Finite}(k)$ の意味: 「**$k$ 手未満**の詰みは存在しない」（すなわち、任意の詰み手数 $m$ は $m \ge k$、詰み手数が奇数なので $m \ge k_{\text{odd}}$、ここで $k_{\text{odd}} = k$（$k$ 奇数）または $k + 1$（$k$ 偶数））。
  - したがって $u$（正の奇数）の最短確定条件は **$k \ge u - 1$**（$u=1$ は $k \ge 0$ で常に成立；$u=3$ は $k=2$ で $m \ge 2 \Rightarrow m \ge 3$ となり最短確定；$u=5$ は $k=4$ で $m \ge 4 \Rightarrow m \ge 5$）。
  - **矛盾（Soundness Contradiction）条件**: $\text{LB} = \text{Infinite}$、または $\text{LB} = \text{Finite}(k)$ かつ **$k > u$**（例: $u=3, k=4$ は「$m \le 3$ かつ $m \ge 4$」で数学的に不可能）。
- **SatBound 案2（以下非存在意味論 / Option B — 参考比較対象）**:
  - $\text{Finite}(k)$ の意味: 「**$k$ 手以下**の詰みは存在しない」（すなわち、任意の詰み手数 $m$ は $m \ge k + 1$）。
  - したがって $u$（正の奇数）の最短確定条件は **$k \ge u - 2$**（$u=1$ は $k \ge 0$；$u=3$ は $k \ge 1$ で $m \ge 2 \Rightarrow m \ge 3$；$u=5$ は $k \ge 3$ で $m \ge 4 \Rightarrow m \ge 5$）。
  - **矛盾条件**: $\text{LB} = \text{Infinite}$、または $\text{LB} = \text{Finite}(k)$ かつ **$k \ge u$**（例: $u=3, k=3$ は「$m \le 3$ かつ $m \ge 4$」で不可能）。

### 1.2 上下界統合の完全真理値表（健全性違反 vs 完全性欠陥の分離） `[証明済み]`
以下、$u \in \{1, 3, 5, U_{\max}\}$（$U_{\max} = 2^{31}-1$ または仕様上限の最大奇数）を検証済み `MATE_UPPER_BOUND`、`lb` を検証済み `VALUE_LOWER_BOUND`（または `NO_MATE`）とする。

| 入力条件（UB / LB / 状態） | SatBound 案1 期待分類 | SatBound 案2 期待分類 | 現行 `f7d0236` の挙動 `[実測済み]` | 欠陥種別 |
|---|---|---|---|---|
| `UB` 無効／`UNKNOWN`（予算枯渇含む） | `UNVERIFIED` / `UNKNOWN` | `UNVERIFIED` / `UNKNOWN` | `UNKNOWN`（ただし `LB` 単独時も未整理） | 正常（境界注意） |
| `UB` 偶数（例: `u=0, 2, 4`） | `INVALID_CONTRACT`（偶奇違反） | `INVALID_CONTRACT`（偶奇違反） | 検証器側で拒否、統合器単体では未検査 | 契約強化必須 |
| `u = 1`, `LB = Finite(0)` | **`SHORTEST_CERTIFIED`** | **`SHORTEST_CERTIFIED`** | `SHORTEST_CERTIFIED` | 正常 |
| `u = 1`, `LB = Finite(1)` | **`SHORTEST_CERTIFIED`**（$m \ge 1, m \le 1$） | **`CONTRADICTION`**（$m \ge 2, m \le 1$） | `SHORTEST_CERTIFIED` | 案2採用時は **P0 健全性違反** |
| `u = 1`, `LB = Finite(2)` | **`CONTRADICTION`** | **`CONTRADICTION`** | `CONTRADICTION` | 正常 |
| `u = 3`, `LB = Finite(0)` | `UPPER_BOUND_ONLY`（未確定） | `UPPER_BOUND_ONLY` | `UPPER_BOUND_ONLY` | 正常 |
| `u = 3`, `LB = Finite(1)` | **`UPPER_BOUND_ONLY`**（$m=1$ 未排除！） | **`SHORTEST_CERTIFIED`**（$m \ge 2 \Rightarrow 3$） | **`SHORTEST_CERTIFIED`（誤認証！）** | **案1における P0 健全性違反（`PRE-2D-P0-01`）** |
| `u = 3`, `LB = Finite(2)` | **`SHORTEST_CERTIFIED`**（$m \ge 2 \Rightarrow 3$） | **`SHORTEST_CERTIFIED`** | `SHORTEST_CERTIFIED` | 正常（偶奇補正） |
| `u = 3`, `LB = Finite(3)` | **`SHORTEST_CERTIFIED`**（$m \ge 3$） | **`CONTRADICTION`**（$m \ge 4$） | `SHORTEST_CERTIFIED` | 案2採用時は P0 健全性違反 |
| `u = 3`, `LB = Finite(4)` | **`CONTRADICTION`** | **`CONTRADICTION`** | `CONTRADICTION` | 正常 |
| `u = 5`, `LB = Finite(3)` | **`UPPER_BOUND_ONLY`**（$m=3$ 未排除！） | **`SHORTEST_CERTIFIED`** | **`SHORTEST_CERTIFIED`（誤認証！）** | **案1における P0 健全性違反（`PRE-2D-P0-01`）** |
| `u = 5`, `LB = Finite(4)` | **`SHORTEST_CERTIFIED`** | **`SHORTEST_CERTIFIED`** | `SHORTEST_CERTIFIED` | 正常 |
| `u = 5`, `LB = Finite(5)` | **`SHORTEST_CERTIFIED`** | **`CONTRADICTION`** | `SHORTEST_CERTIFIED` | 案2時 P0 健全性違反 |
| `u = U_max`, `LB = Finite(U_max - 2)` | **`UPPER_BOUND_ONLY`** | **`SHORTEST_CERTIFIED`** | **`SHORTEST_CERTIFIED`（誤認証！）** | **案1における P0 健全性違反** |
| `u = U_max`, `LB = Finite(U_max - 1)` | **`SHORTEST_CERTIFIED`** | **`SHORTEST_CERTIFIED`** | `SHORTEST_CERTIFIED` | 正常（オーバーフロー禁止: `ub - 1` 計算で減算使用） |
| `u = U_max`, `LB = Finite(U_max)` | **`SHORTEST_CERTIFIED`** | **`CONTRADICTION`** | `SHORTEST_CERTIFIED` | オーバーフロー禁止（`ub + 1` を計算してはならない） |
| 任意 `u`, `LB = Infinite`（または `NO_MATE`） | **`CONTRADICTION`** | **`CONTRADICTION`** | `LB=Infinite` は `CONTRADICTION`、`NO_MATE` は拒否 | `NO_MATE` 合成契約未整備（`PRE-2E-P2-02`） |
| 任意 `u`, `LB` 側予算枯渇 (`UNKNOWN`) | `UPPER_BOUND_ONLY`（`UB` 有効なら） | `UPPER_BOUND_ONLY` | `UNKNOWN` / `UPPER_BOUND_ONLY` | 完全性境界（健全性維持） |

> **健全性違反 vs 完全性欠陥の厳密分離**:
> - **健全性違反（Soundness Violation, P0）**: 未確定（`UPPER_BOUND_ONLY`）または矛盾（`CONTRADICTION`）を `SHORTEST_CERTIFIED` として返すこと。`f7d0236` が案1下で `(u=3, lb=Finite(1))` や `(u=5, lb=Finite(3))` を `SHORTEST_CERTIFIED` と誤認証する現象は**純粋な健全性違反**である。
> - **完全性欠陥（Completeness Defect, P2）**: 数学的に最短確定である `(u=3, lb=Finite(2))` を偶奇補正なしに `UPPER_BOUND_ONLY` としてしまうこと（例: `MC03`）。健全性は保たれるが証明能力が低下する。

### 1.3 23 ケース独立回帰ゲートおよび修正前後識別テスト
- **23 ケース独立回帰ゲート固定**: TASK-35 で固定した 23 ケース（`u ∈ {1, 3, 5, MAX_UB}` × `lb ∈ {0, u-2, u-1, u, u+1, Infinite}` の直積から負値除外）を Stage 2D 受入必須ゲートとして固定する。
- **修正前失敗・修正後成功の最小識別テスト（案1正式裁定時）**:
  - `DISC-2D-01`: `classify_shortest_bounds(ub=3, lb=Finite(1))` → 修正前（`f7d0236`）は `SHORTEST_CERTIFIED` で **FAIL**、修正後は `UPPER_BOUND_ONLY` で **PASS**。
  - `DISC-2D-02`: `classify_shortest_bounds(ub=5, lb=Finite(3))` → 修正前 **FAIL**、修正後 `UPPER_BOUND_ONLY` で **PASS**。
  - `DISC-2D-03`: `classify_shortest_bounds(ub=3, lb=Finite(2))` → 偶奇補正により修正前後とも `SHORTEST_CERTIFIED` で **PASS**（完全性回帰防止）。
  - `DISC-2D-04`: `classify_shortest_bounds(ub=3, lb=Finite(4))` および `classify_shortest_bounds(ub=3, lb=Infinite)` → 独立単体テストとして **PASS**（TASK-47 `MC02`/`MC04` の殺傷要件）。

---

## 2. TASK-43：TCB 全経路監査（未検証データからの検証済み状態構築経路）

`d352ab7`（Stage 2E 時点の最新統合ツリー）に対し、証明書生成から公開 API（`SolveResult`）までの全信頼境界を実コード監査し、独立ハーネス（`docs/audit/logs_task42_48/task43_tcb_audit.log`）で **5 本の未検証→検証済み偽造・昇格経路** を `[実測済み]` として実証した。

| 経路 ID | 信頼境界・該当コード | 未検証→検証済み偽造・昇格メカニズム | 実測結果（`task43_tcb_audit.log`） | 重大度 |
|---|---|---|---|---|
| **TCB-PATH-1** | `VerificationResult::make_valid()` (`types.hpp`) | 公開 `static` ファクトリが `IndependentVerifier` 以外の任意の呼び出し元から無制限に呼べ、検証未実施のまま `status=VALID, ub=1, lb=Infinite` を生成可能。 | `forged_valid_status=VALID ub=1 lb=Infinite` `[実測済み]` | **P1** |
| **TCB-PATH-2** | `ShortestProofResult` 構造体 (`shortest_integrator.hpp`) | 全メンバが `public` 可変であり、統合器・検証器を経由せずに `status=SHORTEST_CERTIFIED, certified_plies=1` を直接構築可能。 | `forged_shortest_status=SHORTEST_CERTIFIED plies=1` `[実測済み]` | **P1** |
| **TCB-PATH-3** | `ShortestProofIntegrator::integrate` → `SolveResult` | `PRE-2D-P0-01` により、`UB=3, LB=Finite(1)`（または `UB=1, LB=Finite(1)` の案2下）が検証器を通過後に誤って `SHORTEST_CERTIFIED` へ昇格し、公開 API へ伝播する。 | `integrate(UB=1,LB=1) -> SHORTEST_CERTIFIED` `[実測済み]` | **P0** |
| **TCB-PATH-4** | `ProofStore::certificate_to_json` (`extractor_mate.cpp`) | `king_mode=UNKNOWN`, `defender_hand_mode=EXPLICIT` 等の非対応規則を `"single_king"`, `"remaining"` へ無警告書き換えし、再読込時に `UNKNOWN` 証明書が `VALID` へ昇格（`FMT-2C-01`）。 | `BEFORE=UNKNOWN -> AFTER=VALID` `[実測済み]` | **P1** |
| **TCB-PATH-5** | `MateDagExtractor` / `LowerBoundDagExtractor` / `NoMateDagExtractor` | 全 3 抽出器が内部で `IndependentVerifier::verify` を実行していないにもかかわらず、`VerificationStatus::VALID` を直接返却（型レベルで未検証候補と検証済み結果が未分離）。 | 全 3 抽出器が `VerificationStatus::VALID` を直接返却 `[実測済み]` | **P1** |

- **TT / GHI 履歴依存共有経路の監査**: `IndependentVerifier` は `path_dependent=true` ノードに対して履歴ハッシュ一致を検査するが、抽出器側の `failed_nodes_` および TT 共有境界で `strict_hint_only` や `NO_MATE` の履歴依存フラグが欠落した場合、検証器が Fail-Closed で弾く設計依存になっている（抽出器自体は TCB 外に完全隔離すべきであり、TCB-PATH-5 の型分離が必須）。

---

## 3. TASK-44：Stage 2C 意味論保存監査および RT `c3ead9d` 独立バイナリ実測

### 3.1 RT `c3ead9d` 隔離バイナリ実測（KT・Oracle・RT 3系統完全一致） `[実測済み]`
`/Users/ataka/rust-tsume/rust-tsume` を一切変更せず、隔離 `git archive c3ead9d` 上で `cargo run --offline` により実測した（生ログ: `docs/audit/logs_task42_48/task44_rt_c3ead9d_binary.log`）。

- **対象局面（Stage 2C P1 最小反例）**: `7lk/9/7G1/8R/9/9/9/9/9 w - 1`（攻方 1四飛・2三金、玉方 1一玉・2一香）
  1. **RT `Board::from_sfen` 生読込（残余持駒補完なし）**: `hand_white=[0,0,0,0,0,0,0]`, `evasion_moves: real=0, inter=0, total=0`, `legal_moves=0`。
  2. **RT 残余持駒明示展開（`7lk/9/7G1/8R/9/9/9/9/9 w 18p3l4n4s3g2br 1`）**: `hand_white=[18,3,4,4,3,2,1]`, `evasion_moves: real=0, inter=14, total=14`, `legal_moves=14`（`B*1b, B*1c, G*1b, G*1c, L*1b, L*1c, N*1b, N*1c, P*1b, P*1c, R*1b, R*1c, S*1b, S*1c`）。
- **3 系統突合結果**: KT Stage 2A（`parse_sfen_checked`）・GMN-02 独立オラクル (`2bdd1b1`)・RT (`c3ead9d` 残余持駒展開後) の合法応手集合は **14 手／14 手で完全一致** `[実測済み]`。同時に、RT の `Board::from_sfen` 自体は `explicit` 意味論であるため、KT/RT 相互運用では必ず `defender_hand_mode` に応じた明示変換レイヤを噛ませる契約が不可欠であることが証明された。

### 3.2 KT `ca969db` 敵対的意味論保存スイート（`S2C-ADV-01..07`） `[実測済み]`
生ログ: `docs/audit/logs_task42_48/task44_stage2c_semantics.log`

| ケース ID | テスト条件（SFEN / 規則 / 攻方） | `parse_sfen_checked` | `MateDagExtractor` (`ca969db`) | `IndependentVerifier` | 監査判定 |
|---|---|---|---|---|---|
| `S2C-ADV-01` | `7lk/9/7G1/7R1/9/9/9/9/9 b - 1` (`remaining`) | `VALID` | **`VALID`（不完全DAG生成）** | `INVALID (not MATED)` | **FAIL**（独自パーサ残余持駒欠落 `PRE-2C-P1-01`） |
| `S2C-ADV-02` | `defender_hand_mode=EXPLICIT` | `UNKNOWN` | `UNKNOWN` | — | PASS（Fail-Closed） |
| `S2C-ADV-03` | `7lk/9/7PP/9/9/9/9/9/4K4 b G 1` (`dual_king`) | `VALID` | `VALID` | `VALID` | PASS |
| **`S2C-ADV-04`** | `7lk/9/7PP/9/9/9/9/9/4K4 b G 1` (`single_king`＋攻方玉あり) | **`INVALID`** | **`VALID`（証明書生成！）** | `INVALID` | **FAIL（新発見: 独自パーサが `single_king` 検査欠落）** |
| **`S2C-ADV-05`** | 手番 `w`＋攻方 `BLACK` | `VALID` | `UNKNOWN (parse fail)` | — | **FAIL（独自パーサが `w` 手番非対応・意味論不一致）** |
| `S2C-ADV-06` | 手番 `w`＋攻方 `WHITE` | `VALID` | `UNKNOWN (reconstruct fail)` | — | FAIL（攻方 `WHITE` 経路未整備） |
| **`S2C-ADV-07`** | `7lk/9/7PP/9/9/9/9/9/9 b 5G 1`（金5枚＝総駒数超過） | **`INVALID`** | **`VALID`（証明書生成！）** | `INVALID` | **FAIL（新発見: 独自パーサが総駒数保存検査欠落）** |

- **単一入口 `parse_sfen_checked` 受入契約**: `MateDagExtractor`／`LowerBoundDagExtractor`／`NoMateDagExtractor` 内の独自 SFEN パーサを全廃し、全経路が `parse_sfen_checked(sfen, ruleset, attacker)` の単一正規化結果 `BoardKey` のみを受け取ることを Stage 2C 再審査通過の必須条件とする。

---

## 4. TASK-45：証明書形式・状態型分離監査および未適用最小パッチ

### 4.1 サイレント変換禁止および往復意味論保存契約
1. **非対応値サイレント変換禁止契約**: `ruleset`（`king_mode`, `defender_hand_mode`, `history_contract`, `mudaai_mode`, `uchifuzume`）、`format_version`、`certificate_kind`、`attacker` のいずれかが `UNKNOWN` または未対応列挙値である場合、シリアライザ（`ProofStore::certificate_to_json`）およびデシリアライザはデフォルト値への書き換えを禁止し、`std::nullopt` または `VerificationStatus::UNKNOWN` を返却しなければならない（Fail-Closed）。
2. **往復意味論保存契約**: 任意の正当な証明書 $C$ について $\text{verify}(\text{from\_json}(\text{to\_json}(C))) = \text{verify}(C)$ を満たし、かつ任意の `UNKNOWN`／`INVALID` 証明書 $C'$ について $\text{verify}(\text{from\_json}(\text{to\_json}(C'))) \neq \text{VALID}$ を保証しなければならない。
3. **`UNKNOWN -> VALID` 昇格経路の全数調査結果**:
   - 経路 A: `ProofStore::certificate_to_json` の三項演算子／固定文字列フォールバック（`FMT-2C-01` / `PRE-2E-P2-03`） `[実測済み]`。
   - 経路 B: 抽出器が `VerificationStatus` 型を流用して未検証候補を `VALID` 返却（`TCB-PATH-5` / `PRE-2E-P2-04`） `[実測済み]`。
   - 経路 C: `VerificationResult::make_valid()` の無制限公開（`TCB-PATH-1`） `[実測済み]`。

### 4.2 最小未適用パッチ（`git apply --check` 検証済み） `[実測済み]`
- **格納先**: `docs/audit/patches_task42_48/task45_extraction_status_separation.patch`（5,158 bytes）
- **適用対象検証**: 隔離 `d352ab7` ツリーに対して `git apply --check` が終了コード 0 で無警告通過することを確認済み（本体リポジトリには未適用）。
- **変更内容**:
  1. `src/proof/types.hpp`: `enum class ExtractionStatus : uint8_t { EXTRACTED, FAILED, BUDGET_EXHAUSTED }` を新設し、`VerificationStatus` と型レベルで分離。
  2. `src/proof/extractor_{mate,lb,nomate}.hpp`: 抽出結果構造体の `status` 型を `ExtractionStatus` へ変更。
  3. `src/proof/extractor_mate.hpp` / `extractor_mate.cpp`: `ProofStore::certificate_to_json` の戻り値型を `std::optional<std::string>` へ変更し、全 `ruleset` 列挙値を `switch` で明示検証して `UNKNOWN`／非対応値に対して `std::nullopt` を返す Fail-Closed 実装へ修正。

---

## 5. TASK-46：Stage 2E（`d352ab7`）独立敵対監査

独立ハーネス（生ログ: `docs/audit/logs_task42_48/task46_stage2e_adversarial.log`、ASan/UBSan 有効）による 7 項目実測結果を以下に示す `[実測済み]`。

| 項目 | 対象・検証内容 | 実測結果 | 判定・指摘 ID |
|---|---|---|---|
| **[1] 基準不詰証明** | `4k4/9/9/9/9/9/9/9/9 b P 1` (`strict_hint_only=false`) | `extract=VALID (nodes=3)`, `IndependentVerifier::verify=VALID (proven_lb=Infinite)` | PASS（基準動作正常） |
| **[2] `strict_hint_only` 差分** | 同局面で `strict_hint_only=true`（ヒント空） | `extract=UNKNOWN (fk=5, "no legal evasion available under strict_hint_only")` | **確認 (`PRE-2E-P2-01`)**: ヒント欠落時のフォールバック契約明文化が必要 |
| **[3a/3b] `NO_MATE` 合成・矛盾** | `ShortestProofIntegrator::integrate(UB, NO_MATE)` / `(nullopt, NO_MATE)` | 両方とも `lb_msg="lb_cert must be VALUE_LOWER_BOUND"` で拒否 | **確認 (`PRE-2E-P2-02`)**: `NO_MATE` ($\infty$) と有限 `UB` の矛盾検出・単独確定契約が未実装 |
| **[4] `NO_MATE` JSON 往復昇格** | `NO_MATE` 証明書に `king_mode=UNKNOWN, defender_hand_mode=EXPLICIT` を設定し `certificate_to_json` 往復 | `BEFORE=UNKNOWN` → `AFTER=VALID` | **FAIL (`PRE-2E-P2-03` / `FMT-2C-01`)**: Stage 2E でも P1 昇格バグが完全再現 |
| **[5] 抽出器 `VALID` 直接返却** | `NoMateDagExtractor::extract` の戻り値型・呼び出し経路 | 内部で `IndependentVerifier::verify` を呼ばず `VerificationStatus::VALID` を返却 | **確認 (`PRE-2E-P2-04` / `TCB-PATH-5`)** |
| **[6] 予算枯渇後再探索汚染** | `max_nodes=1` で予算枯渇（`UNKNOWN, fk=17`）直後に通常予算で同一インスタンス再探索 | 再探索は `VALID (nodes=3)`、クロスコール汚染なし | PASS（`failed_nodes_` の呼び出し間汚染は非再現） |
| **[7] 連続王手・千日手候補局面** | `4k4/9/9/9/9/9/9/9/9 b G 1` | `extract=VALID, verify=VALID (nodes=11, rep_leaves=0, path_dep_nodes=0)` | PASS（ただし実戦的 GHI 千日手ループを含む敵対ケースの追加が必要） |

---

## 6. TASK-47：Phase 2 証明連鎖統合変異体テスト（10 変異体実測）

対象固定 SHA `d352ab7` 上で、ASan/UBSan 付き統合証明連鎖スイート（`docs/audit/scripts_task42_48/chain_suite.cpp` ＋ `run_task47_chain_mutations.py`）により必須 10 変異体（`MC01..MC10`）を独立実測した（生ログ: `docs/audit/logs_task42_48/task47_chain_mutations.log`） `[実測済み]`。

| 変異体 ID | 変異内容・対象ファイル | 検出結果 | 検出したテスト／生存理由 |
|---|---|---|---|
| `MC01_INVERT_UB_LB_CMP` | 上下界比較演算子反転（`lb > ub -> lb < ub`） | **`KILLED`** | `FAIL [C1-PARITY-SHORTEST]` (`UB=3, LB=Finite(2)`) |
| **`MC02_DELETE_CONTRADICTION_CHECK`** | **上下界矛盾検査の削除** | **`SURVIVED`** | 健全な検証器を通る実局面では同時に有効な `UB` と `LB > UB` が生成不能なため、E2E `integrate()` のみでは到達不能。**純粋分類関数の単体テスト分離が必須**。 |
| `MC03_DELETE_PARITY_ADJUSTMENT` | 偶奇補正の削除 | **`KILLED`** | `FAIL [C1-PARITY-SHORTEST]` (`UB=3, LB=Finite(2)`) |
| **`MC04_MISCONVERT_INFINITE`** | **`Infinite` の誤変換（`!lb.is_finite()` 無視）** | **`SURVIVED`** | `MC02` と同一構造。実局面で有効な `UB` と有効な `LB=Infinite` を同時生成できないため、E2E のみでは殺傷不能。**純粋分類関数の単体テスト分離が必須**。 |
| `MC05_DELETE_REMAINING_HAND` | SFEN 残余持駒補完の削除 (`types.hpp:625`) | **`KILLED`** | `FAIL [C5-REMAINING-HAND]`（14 手期待に対し 0 手） |
| `MC06_FORCE_NORMALIZE_UNSUPPORTED` | 非対応形式 `EXPLICIT` の強制正規化 | **`KILLED`** | `FAIL [C6-UNSUPPORTED-PROFILE]` |
| `MC07_PROMOTE_UNKNOWN_TO_VALID` | `VERIFY_NODE_LIMIT` で `UNKNOWN -> VALID` 昇格 | **`KILLED`** | `FAIL [C7-VERIFY-BUDGET-UNKNOWN]` (`max_verify_nodes=1`) |
| `MC08_DIRECT_FORGE_VALID` | `IndependentVerifier` バイパスによる直接 `VALID` 生成 | **`KILLED`** | `FAIL [C3-VERIFY-BYPASS]` |
| `MC09_CROSS_SFEN_COMPOSITION` | 異なる局面 `initial_sfen` の証明書合成 | **`KILLED`** | `FAIL [C4-HEADER-MISMATCH]` |
| `MC10_BUDGET_EXHAUSTED_AS_VALID` | `NoMateDagExtractor` 予算枯渇の `VALID` 扱い | **`KILLED`** | `FAIL [C8-NOMATE-BUDGET-UNKNOWN]` (`max_nodes=1`) |

- **集計結果**: Total **10** ／ **`KILLED`: 8** ／ **`SURVIVED`: 2** (`MC02`, `MC04`) ／ **`EQUIVALENT`: 0** ／ **`UNVERIFIED`: 0**。
- **重要な監査知見**: `MC02` と `MC04` の生存はテスト不足ではなく**アーキテクチャ上の検証死角**である。`ShortestProofIntegrator` の上下界分類ロジックを純粋関数 `classify_shortest_bounds(uint32_t ub, SatBound lb)` として切り出し、23 ケース真理値表を直接単体テスト化することで初めて 10/10 `KILLED` が達成可能となる。

---

## 7. TASK-48：GMN-00 最終裁定マスター台帳（Stage 2A〜2G 依存関係・Lean 対応・RT 移植条件）

### 7.1 Stage 2A〜2G 受入依存関係と既存承認報告 vs 後発反例マップ

| Stage | 対象固定 SHA | 既存報告ステータス | 後発反例・未解決事項 | GMN-03 監査勧告（裁定権は GMN-00） |
|---|---|---|---|---|
| **Stage 2A** | `5e590b6` | HOLD | GMN-02 再監査未提出 `[未検証]`、`P2-5E590B6-01`（隔離ビルド） | **`HOLD` 維持** |
| **Stage 2B** | `5e590b6` | HOLD | GMN-02 再監査未提出 `[未検証]`、`P2-5E590B6-01`、GMN-00 SatBound 案1・2B-01 案A 正式裁定待ち | **`HOLD` 維持** |
| **Stage 2C** | `ca969db` | 既存承認報告あり | `PRE-2C-P1-01`（独自パーサ残余持駒・玉数・総駒数欠落）、`FMT-2C-01`（JSON サイレント昇格） `[実測済み]` | **再審査要求発行（修正後再監査必須）** |
| **Stage 2D** | `f7d0236` | 既存承認報告あり | `PRE-2D-P0-01`（SatBound 案1 誤認証 P0）、`MC02`/`MC04` 生存、`TCB-PATH-1/2` `[実測済み]` | **再審査要求発行（P0 修正・23ケース＋10変異体通過必須）** |
| **Stage 2E** | `d352ab7` | 既存承認報告あり | `PRE-2E-P2-03`（JSON 昇格 P1 波及）、`PRE-2E-P2-01/02/04` `[実測済み]` | **再審査要求発行（TASK-45 パッチ適用＋合成契約整備必須）** |
| **Stage 2F/2G** | 未着手／統合予定 | 未着手 | Stage 2A〜2E の全 P0/P1 解消および TCB 境界封鎖が前提条件 | **着手前ゲート維持** |

### 7.2 未解決指摘・必須修正・独立再監査条件一覧（P0〜P3）

| 重大度 | 指摘 ID | 該当領域 | 必須修正内容 | 独立再監査通過条件 |
|---|---|---|---|---|
| **P0** | `PRE-2D-P0-01` | Stage 2D `ShortestProofIntegrator` | SatBound 案1 正式裁定に基づき `lb >= Finite(ub - 1)` へ修正＋純粋分類関数切り出し | 23 ケース真理値表 23/23 PASS、`DISC-2D-01..04` PASS、`MC01..MC10` 10/10 `KILLED` |
| **P1** | `PRE-2C-P1-01` | Stage 2C 抽出器 SFEN 解析 | 独自 SFEN パーサ全廃、`parse_sfen_checked` 単一入口へ統一 | `S2C-ADV-01..07` 全件で `parse_sfen_checked`・抽出器・検証器が意味論一致 |
| **P1** | `FMT-2C-01` / `PRE-2E-P2-03` | `ProofStore::certificate_to_json` | `task45_extraction_status_separation.patch` 相当の Fail-Closed 化（`std::optional<std::string>`） | `UNKNOWN` 規則証明書の JSON 往復で `VALID` 昇格 0 件 |
| **P1** | `TCB-PATH-1/2/5` / `PRE-2E-P2-04` | `types.hpp` / 抽出器 / 統合器 | `ExtractionStatus` と `VerificationStatus` の型分離、Passkey 等で `make_valid`・`SHORTEST_CERTIFIED` の外部偽造封鎖 | 検証器外からの `VALID` / `SHORTEST_CERTIFIED` 構築がコンパイルエラー |
| **P2** | `P2-5E590B6-01` | Stage 2A/2B ビルド再現性 | `git archive` 隔離環境での単独ビルド・テスト成功化 | `git archive <fix_sha>` 上での全テスト PASS |
| **P2** | `PRE-2E-P2-01/02` | Stage 2E `NoMate` / 統合器 | `strict_hint_only` 契約明文化、`NO_MATE` ($\infty$) と `UB` の合成・矛盾契約実装 | 敵対テスト `[2][3a][3b]` の契約通り PASS |

### 7.3 GMN-01 Lean 定理（`ac0d129`）と実装・監査項目の対応表

| GMN-01 Lean 定理（`ac0d129:formal/KageroPhase2.lean`） | 数学的保証内容 | 対応する KT 実装・監査項目 | 整合状態 |
|---|---|---|---|
| `thm_08_nomate_soundness` / `thm_08_nomate_hist_soundness` | `NO_MATE` 証明書（履歴依存含む）の健全性 | Stage 2E `IndependentVerifier` (`NO_MATE`) | 検証器整合／抽出器・JSON 往復に欠陥 (`PRE-2E-P2-03/04`) |
| `thm_17_unchecked_bound_exhausted_unsound` | 未検査 `BOUND_EXHAUSTED` の不健全性 | Stage 2B `IndependentVerifier`（案1） | Stage 2B 整合済み（GMN-00 正式裁定待ち） |
| `thm_17_guarded_lb_hist_soundness` / `thm_17_unguarded_lb_root_requires_d_plus_1` | 厳格未満下界（案1）および履歴依存下界の健全性 | Stage 2B 検証器・**Stage 2D 統合器** | **Stage 2D が違反（`PRE-2D-P0-01` P0）** |
| `thm_23_*` / `thm_27_*` / `thm_33_*` / `thm_34_*` | 証明木構成・飽和算術・最短性・手数偶奇整合 | Stage 2B/2C/2D/2E 証明連鎖全体 | 2C パーサ乖離・2D 境界誤認証の是正後に完全整合 |

### 7.4 RT（`rust-tsume`）移植解禁条件
RT（`c3ead9d` 以降）への Phase 2 証明検証器・証明書フォーマット移植は、以下 4 条件のすべてを満たした時点で解禁する：
1. GMN-00 による **SatBound 案1** および **2B-01 案A** の正式裁定完了。
2. KT 側で `PRE-2D-P0-01`、`PRE-2C-P1-01`、`FMT-2C-01`、`TCB-PATH-1/2/5` が修正され、修正後固定 SHA で独立再監査（23 ケース＋`S2C-ADV-01..07`＋10/10 変異体 `KILLED`）に合格すること。
3. RT の `Board::from_sfen`（`explicit` 意味論）と証明書 `defender_hand_mode`（`remaining` / `explicit`）の明示変換境界が仕様化され、3 系統（KT・Oracle・RT）の合法応手・証明書検証が 100% 一致すること（本監査で 14/14 応手一致を確認済み `[実測済み]`）。
4. 作意判定・最短証明統合の公開 API が `ExtractionStatus` と `VerificationStatus` を厳密分離した Fail-Closed 契約に従うこと。

---

## 8. 証拠ファイル一覧（専用監査ブランチ格納済み）

- 生ログ:
  - `docs/audit/logs_task42_48/task43_tcb_audit.log`
  - `docs/audit/logs_task42_48/task44_rt_c3ead9d_binary.log`
  - `docs/audit/logs_task42_48/task44_stage2c_semantics.log`
  - `docs/audit/logs_task42_48/task46_stage2e_adversarial.log`
  - `docs/audit/logs_task42_48/task47_chain_mutations.log`
- 再現スクリプト（TASK-47 10 変異体キャンペーン）:
  - `docs/audit/scripts_task42_48/run_task47_chain_mutations.py`
  - `docs/audit/scripts_task42_48/chain_suite.cpp`
- 未適用最小パッチ（TASK-45、`d352ab7` に対し `git apply --check` 通過済み）:
  - `docs/audit/patches_task42_48/task45_extraction_status_separation.patch`
