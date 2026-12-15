# TASK-35〜41 独立監査報告書：Stage 2C〜2E 最小反例・変異体／JSON 件数整合・Phase 2 証明連鎖健全性・GMN-00 最終裁定パッケージ更新

- **作成者**: GMN-03（相互運用性・適合性検証 独立監査責任者）
- **作成日**: 2026-12-16（JST）
- **専用監査ブランチ**: `audit/task35-41-preaudit-counterexamples-and-chain`（起点: `ba7a85e0e8b3a17d305f40a1ef497f7c76f0817c`）
- **Stage 2A／2B 正式受入ステータス**: **`HOLD` 維持**（GMN-02 独立再監査未提出、GMN-00 正式裁定待ち、`P2-5E590B6-01` 未是正、および Stage 2C〜2E 事前監査で検出された P0／P1 欠陥の未修正のため）
- **権限・作業境界**: 正本仕様・KT 本体／実装・RT は一切無変更。自己承認・最終裁定代行・`main` マージ・`git push` は一切実施していない。

---

## 0. 監査対象 SHA ロック・認識論的分類凡例・生ログ一覧

### 0.1 監査対象リポジトリ SHA 一覧（2026-12-16 JST 時点）

| リポジトリ / トラック | ブランチ / 役割 | 固定 SHA | 状態 |
| :--- | :--- | :--- | :--- |
| `kagero-tsume` | `main`（現行ベース） | `f986517c68f9a5089cdf40c1bc4143fe39a44e6e` | 無変更 `[実測済み]` |
| `kagero-tsume` | Stage 2A/2B 独立再監査固定対象 | `5e590b683ff50397d46227723490590c643604e2`（含 `9dd7799`） | **HOLD 維持** `[実測済み]` |
| `kagero-tsume` | Stage 2C 事前監査対象 | `ca969db8434124b1c09e3b1df63750e10d486504` | **P1/P2 欠陥確定** `[実測済み]` |
| `kagero-tsume` | Stage 2D 事前監査対象 | `f7d0236`（`feat/phase2d-lower-bound-extractor`） | **P0 欠陥確定** `[実測済み]` |
| `kagero-tsume` | Stage 2E 事前監査対象 | `d352ab70de424604a955ffd2f3e5a3625498800c`（`feat/phase2e-nomate-extractor`） | **P2 指摘4件確定** `[実測済み]` |
| `kagero-tsume-theory` (GMN-01) | `5e590b6` 正式再監査 / 最新 HEAD | `592a0f89fbe3e2e26d75612548378a41fe3449d5` / `ac0d129dab058e2809773a34ac8fd240c5369355` | 2A APPROVE / 2B APPROVE(`P2-5E590B6-01`) `[実測済み]` |
| `kagero-tsume-oracle` (GMN-02) | 独立オラクル最新 HEAD | `2bdd1b198c4abb99d09b8b09b050150a6eb52cac` | `5e590b6` 正式再監査 **未提出** `[未検証]` |
| `kagero-tsume-adv` (GMN-04) | `5e590b6` 正式再監査 / 最新 HEAD | `dc3afcba7cbfe5c6fb36176d8db77f1a50a95ac5` / `f04eefc258f3971bdc6ced6600bf341a0b82187b` | `G-2A` 33/33、`G-2B-MUT` 35/35(`M13A`のみ)、`G-2B-JSON` 68/69 `[実測済み]` |
| `rust-tsume` (RT) | 現行 HEAD（無変更） | `c3ead9db8dbfbaad260372dae2ccf8c79a2583d2` | ソース読取のみ・バイナリ未構築 `[未検証]` |

### 0.2 認識論的分類凡例
- **`[証明済み]`**: 定義・公理・数理帰納法または形式化により論理的に導出された主張。
- **`[仮定依存]`**: 特定の裁定案（例: SatBound 案1 vs 案2）や前提条件の下で成立する主張。
- **`[実測済み]`**: 固定 SHA を隔離環境（`git archive` + ASan/UBSan）または独立オラクルバイナリで直接実行し、生ログで裏付けた事実。
- **`[未検証]`**: 該当コンポーネントの独立実行・正式提出が完了していない事項（合格・KILLED・EQUIVALENT への計上を厳禁）。
- **`[比較不能]`**: 契約範囲・モデル差により直接比較が成立しない事項。

### 0.3 生ログ一覧（本ブランチ同梱）
1. `docs/audit/logs_task35_41/task35_stage2d_p0_counterexample.log`（TASK-35：23件境界マトリクス + 3手詰実局面ライブ統合実測）
2. `docs/audit/logs_task35_41/task36_stage2c_p1_counterexample.log`（TASK-36：残余持駒補完最小反例 + KT／独立オラクル合法応手差分 + `IndependentVerifier` 拒否実測）
3. `docs/audit/logs_task35_41/task37_stage2c_p2_audit.log`（TASK-37：`FMT-2C-01` 負例テスト + 64-bit ハッシュ衝突テスト + `MateDagExtractor::extract` 全呼出元調査）

---

## 1. TASK-35：Stage 2D P0 最小反例（`PRE-2D-P0-01`）の固定と誤認証伝播経路

### 1.1 欠陥の所在と数理構造 `[証明済み]` `[実測済み]`
対象: `f7d0236:src/proof/extractor_lb.cpp:566-578`（`ShortestProofIntegrator::integrate`）。
`f7d0236` の判定述語は以下の通り実装されている：
- **矛盾判定**: `!lb.is_finite() || lb.value() > ub` → `REJECTED_CONTRADICTION`
- **最短確定判定**: `lb.value() == ub || (ub >= 1 && ub % 2 == 1 && lb.value() == ub - 1)` → `SHORTEST_CERTIFIED`
- **それ以外**: `UNDETERMINED_GAP`

しかし、`SatBound` の二大裁定案に対する厳密な意味論は以下の通り異なる `[仮定依存]`：
- **案1（Option A / 代理裁定済み・正本候補）**: `Finite(k) ⇔ L*(P) ≥ k + 1`（奇数詰みのみ存在するため、奇数 $ub$ に対し $L^*(P) = ub \iff L^*(P) \le ub \land L^*(P) \ge ub - 1 \iff lb \in \{\text{Finite}(ub-2), \text{Finite}(ub-1)\}$）。
  - 矛盾条件: `lb == Infinite` または `lb.value() >= ub`（$L^*(P) \ge ub + 1 > ub$）。
  - 最短確定条件: 奇数 $ub \ge 3$ で `lb.value() ∈ {ub - 2, ub - 1}`、または $ub = 1$ で `lb.value() == 0`（$L^*(P) \ge 1$ かつ $L^*(P) \le 1$）。
  - 未確定条件: `lb.value() <= ub - 3`（$ub \ge 3$ のとき）。
- **案2（Option B / 比較対象）**: `Finite(k) ⇔ L*(P) ≥ k`（`Finite(0)` は自明下界 $L^*(P) \ge 0$ のみであり、奇数 $ub = 1$ でも非詰み（0手詰は存在しないが、下界0は情報量ゼロで最短確定にならない））。
  - 矛盾条件: `lb == Infinite` または `lb.value() > ub`。
  - 最短確定条件: `lb.value() == ub`、または奇数 $ub \ge 3$ で `lb.value() == ub - 1`（**注意**: $ub = 1, lb = \text{Finite}(0)$ は $L^*(P) \ge 0$ しか保証しないが、詰将棋では $L^*(P) \ge 1$ が暗黙に成立するモデルか否かで境界が割れる。厳密に `lb >= ub - 1` を `ub=1, lb=0` に適用すると `lb=0` の自明下界を無条件に最短確定扱いする設計論点が生じる）。

### 1.2 網羅境界マトリクス実測結果（23ケース・ASan/UBSan クリーン） `[実測済み]`
対象範囲: $ub \in \{1, 3, 5, \text{MAX\_UB} = 2^{32}-3 = 4294967293\}$ × $lb \in \{0, ub-2, ub-1, ub, ub+1, \text{Infinite}\}$。
（`ub=1` の `ub-2` は符号なし非合法のため除外し全23件。生ログ: `logs_task35_41/task35_stage2d_p0_counterexample.log`）

| `ub` | `lb` | `f7d0236` 実測出力 | 案1（Option A）期待値 | 案2（Option B）期待値 | 案1対比判定 |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `1` | `Finite(0)` | `SHORTEST_CERTIFIED` | `SHORTEST_CERTIFIED` | `UNDETERMINED_GAP`（※注） | 一致（案2とは不一致） |
| `1` | `Finite(1)` | **`SHORTEST_CERTIFIED`** | **`REJECTED_CONTRADICTION`** | `SHORTEST_CERTIFIED` | **P0 誤認証（矛盾を最短確定と誤認）** |
| `1` | `Finite(2)` | `REJECTED_CONTRADICTION` | `REJECTED_CONTRADICTION` | `REJECTED_CONTRADICTION` | 一致 |
| `1` | `Infinite` | `REJECTED_CONTRADICTION` | `REJECTED_CONTRADICTION` | `REJECTED_CONTRADICTION` | 一致 |
| `3` | `Finite(0)` | `UNDETERMINED_GAP` | `UNDETERMINED_GAP` | `UNDETERMINED_GAP` | 一致 |
| `3` | `Finite(1)` | **`UNDETERMINED_GAP`** | **`SHORTEST_CERTIFIED`** | `UNDETERMINED_GAP` | **完全性欠陥（最短確定の取りこぼし）** |
| `3` | `Finite(2)` | `SHORTEST_CERTIFIED` | `SHORTEST_CERTIFIED` | `SHORTEST_CERTIFIED` | 一致 |
| `3` | `Finite(3)` | **`SHORTEST_CERTIFIED`** | **`REJECTED_CONTRADICTION`** | `SHORTEST_CERTIFIED` | **P0 誤認証（矛盾を最短確定と誤認）** |
| `3` | `Finite(4)` | `REJECTED_CONTRADICTION` | `REJECTED_CONTRADICTION` | `REJECTED_CONTRADICTION` | 一致 |
| `3` | `Infinite` | `REJECTED_CONTRADICTION` | `REJECTED_CONTRADICTION` | `REJECTED_CONTRADICTION` | 一致 |
| `5` | `Finite(0)` | `UNDETERMINED_GAP` | `UNDETERMINED_GAP` | `UNDETERMINED_GAP` | 一致 |
| `5` | `Finite(3)` | **`UNDETERMINED_GAP`** | **`SHORTEST_CERTIFIED`** | `UNDETERMINED_GAP` | **完全性欠陥** |
| `5` | `Finite(4)` | `SHORTEST_CERTIFIED` | `SHORTEST_CERTIFIED` | `SHORTEST_CERTIFIED` | 一致 |
| `5` | `Finite(5)` | **`SHORTEST_CERTIFIED`** | **`REJECTED_CONTRADICTION`** | `SHORTEST_CERTIFIED` | **P0 誤認証** |
| `5` | `Finite(6)` | `REJECTED_CONTRADICTION` | `REJECTED_CONTRADICTION` | `REJECTED_CONTRADICTION` | 一致 |
| `5` | `Infinite` | `REJECTED_CONTRADICTION` | `REJECTED_CONTRADICTION` | `REJECTED_CONTRADICTION` | 一致 |
| `4294967293` | `Finite(0)` | `UNDETERMINED_GAP` | `UNDETERMINED_GAP` | `UNDETERMINED_GAP` | 一致 |
| `4294967293` | `Finite(4294967291)` | **`UNDETERMINED_GAP`** | **`SHORTEST_CERTIFIED`** | `UNDETERMINED_GAP` | **完全性欠陥** |
| `4294967293` | `Finite(4294967292)` | `SHORTEST_CERTIFIED` | `SHORTEST_CERTIFIED` | `SHORTEST_CERTIFIED` | 一致 |
| `4294967293` | `Finite(4294967293)` | **`SHORTEST_CERTIFIED`** | **`REJECTED_CONTRADICTION`** | `SHORTEST_CERTIFIED` | **P0 誤認証** |
| `4294967293` | `Finite(4294967294)` | `REJECTED_CONTRADICTION` | `REJECTED_CONTRADICTION` | `REJECTED_CONTRADICTION` | 一致 |
| `4294967293` | `Infinite` | `REJECTED_CONTRADICTION` | `REJECTED_CONTRADICTION` | `REJECTED_CONTRADICTION` | 一致 |

※注：案2でも `ub=1, lb=Finite(0)` は `lb.value() == ub - 1` により `SHORTEST_CERTIFIED` を返すため、案2を採る場合でも $ub=1$ 特例と `Finite(0)` 自明下界の扱いを仕様で明示する必要がある。一方、案1の下では **23件中7件不一致（うち4件が P0 誤認証：`lb == Finite(ub)` の上下界矛盾を `SHORTEST_CERTIFIED` として通す致命欠陥、3件が完全性欠陥：`lb == Finite(ub-2)` の最短確定を取りこぼす）** が確定した `[実測済み]`。

### 1.3 実将棋3手詰局面でのエンドツーエンド・ライブ反例 `[実測済み]`
- **固定 SFEN**: `7sk/9/7GG/9/9/9/9/9/9 b G 1`
- **独立オラクル実測**: `tsume_oracle --max-plies 5 --white-hand remaining` → `verdict="MATE", plies=3, shortest_guaranteed=true, pv=["1c1b","2a1b","G*2b"]`
- **`f7d0236` エンドツーエンド実測**:
  1. `MateDagExtractor::extract(VALUE_UPPER_BOUND, bound=3)` → `VALID`、`IndependentVerifier::verify` → `VALID (proven_upper_bound = 3)`
  2. `LowerBoundDagExtractor::extract(bound=1)` → `VALID`、`IndependentVerifier::verify` → `VALID (proven_lower_bound = Finite(1))`（案1では $L^*(P) \ge 2 \Rightarrow L^*(P) \ge 3$）
  3. `ShortestProofIntegrator::integrate(UB=3, LB=Finite(1))` → **`UNDETERMINED_GAP` (`shortest_certified=false`)**（案1期待値: `SHORTEST_CERTIFIED (3)`）

### 1.4 独立検証器から公開 API（`SolveResult`）までの誤認証伝播経路 `[実測済み]`
`f7d0236:src/kagero_tsume.cpp` の実コード追跡により、以下の無濾過伝播経路を確認した：
1. `IndependentVerifier::verify(*ub_cert)` → `VALID (proven_upper_bound = ub)`（Stage 2B 自体は案1準拠で健全）
2. `IndependentVerifier::verify(*lb_cert)` → `VALID (proven_lower_bound = Finite(ub))`（Stage 2B 自体は案1準拠：$L^*(P) \ge ub + 1$ を証明）
3. `ShortestProofIntegrator::integrate(ub_cert, lb_cert)`（`src/proof/extractor_lb.cpp:566-578`）→ `lb.value() == ub` を矛盾と判定せず `ShortestProofResult{SHORTEST_CERTIFIED, shortest_certified=true, certified_shortest_plies=ub}` を返却
4. `src/kagero_tsume.cpp:2762-2766` → `sres` の結果を無検査で公開 API 構造体 `SolveResult` に転記：
   - `res.shortest_proof_status = sres.status;`（`SHORTEST_CERTIFIED`）
   - `res.shortest_certified_plies = sres.certified_shortest_plies;`（`ub`）
   - `res.shortest_proof_message = sres.message;`
5. **結論**: Stage 2B の `IndependentVerifier` が正しく案1で検証しても、Stage 2D の統合層（`ShortestProofIntegrator`）が案2混在述語を持つため、**上下界が数学的に矛盾する証明書ペアがそのまま公開 API の「最短証明確定（`SHORTEST_CERTIFIED`）」として外部へ誤認証伝播する** `[実測済み]`。

---

## 2. TASK-36：Stage 2C P1 最小反例（`PRE-2C-P1-01`）と統一修正契約

### 2.1 残余玉方持駒補完により合法合駒集合が変化する実将棋局面 `[実測済み]`
- **初期局面 SFEN（先手番・攻方持駒なし）**: `7lk/9/7G1/7R1/9/9/9/9/9 b - 1`
  - 配置: 1一玉(`k`)、2一香(`l`)、2三金(`G`)、2四飛(`R`)。2三金は1二・2二を利かせて玉の逃げ道を封鎖し、1一玉へは王手していない合法初期局面。
- **攻方1手目**: `2d1d`（2四飛→1四飛の遠隔王手）
- **王手直後局面 SFEN**: `7lk/9/7G1/8R/9/9/9/9/9 w - 1`

### 2.2 KT・独立オラクル・RT による合法応手集合の差分 `[実測済み]` `[未検証]`

| 検証主体 | 対象 SHA | `remaining` モード合法応手数 | `explicit`（未補完）合法応手数 | 具体的な合法応手集合 / 根拠 |
| :--- | :--- | :---: | :---: | :--- |
| **KT Stage 2A 規則層** (`parse_sfen_checked` + `generate_legal_evasions`) | `ca969db` | **14手** `[実測済み]` | **0手** `[実測済み]` | `P*1b P*1c L*1b L*1c N*1b N*1c S*1b S*1c G*1b G*1c B*1b B*1c R*1b R*1c` |
| **KT Stage 2C 抽出器** (`parse_sfen_to_exact_key` 独自パーサ) | `ca969db` | **0手（誤認）** `[実測済み]` | **0手** `[実測済み]` | 残余玉方持駒補完を欠落するため、`core.v1` 指定でも玉方持駒空と解釈し1手詰と誤抽出 |
| **独立オラクル** (`tsume_oracle --list-moves`) | `2bdd1b1` | **14手** `[実測済み]` | **0手** `[実測済み]` | `B*1b B*1c G*1b G*1c L*1b L*1c N*1b N*1c P*1b P*1c R*1b R*1c S*1b S*1c`（KT Stage 2A と **14/14 完全一致**） |
| **RT (`rust-tsume`)** | `c3ead9d` | ソース読取確認（バイナリ実行は `[未検証]`） | 0手相当（`Board::from_sfen` は自動補完なし） | `src/board.rs:255-374` 読取確認：`Board::from_sfen` は SFEN 記載持駒のみ設定し `remaining` 自動補完を行わない。RT 実行バイナリは未構築・無変更方針のため実行実測は `[未検証]` |

### 2.3 不完全証明 DAG の抽出と独立検証器による拒否実測 `[実測済み]`
生ログ: `logs_task35_41/task36_stage2c_p1_counterexample.log`
1. `ca969db:MateDagExtractor::extract(VALUE_UPPER_BOUND, Ruleset::core_v1(), "7lk/9/7G1/7R1/9/9/9/9/9 b - 1", bound=1)` を実行：
   - **結果**: `extract.status = VALID`、`dag.nodes = 2`（`node 0: ATTACK_CHOICE [2d1d->1]`, `node 1: TERMINAL_MATED`）。
   - 実際には14通りの合法合駒が存在し1手詰ではないにもかかわらず、抽出器が `VALID` な1手詰証明書を誤生成した。
2. 生成された証明書を `IndependentVerifier::verify(*ext.cert)` へ投入：
   - **結果**: **`INVALID` / `INVALID_TERMINAL` (`"position is not MATED"`)**。
   - **確認事項**: `IndependentVerifier` が Stage 2A の `parse_sfen_checked` を通じて残余持駒補完を正しく行うため、抽出器の不完全 DAG を確実に遮断できることを実測で確認した。

### 2.4 独自 SFEN パーサ廃止と正規化済み局面型への統一仕様 `[仮定依存]`
1. **廃止対象**: `ca969db:src/proof/extractor_mate.cpp` 内の独自 SFEN パーサ `parse_sfen_to_exact_key` を完全削除する。
2. **単一正規化入口の強制**: Stage 2C（`MateDagExtractor`）・Stage 2D（`LowerBoundDagExtractor`）・Stage 2E（`NoMateDagExtractor`）の全抽出器は、例外なく Stage 2A の `parse_sfen_checked(sfen, ruleset, attacker)` のみを初期局面生成の正規入口とする。
3. **型安全による再発防止**: 抽出器内部の局面構築関数は生文字列 `std::string` ではなく、Stage 2A の検証・残余持駒補完・駒数上限検査を通過した正規化型 `ValidatedPosition`（または `parse_sfen_checked` の成功出力 `ExactBoardKey`）のみを受理する契約とする。
4. **回帰テスト義務**: `7lk/9/7G1/7R1/9/9/9/9/9 b - 1` を Stage 2C/2D/2E 共通の必須回帰テストに組み込み、`bound=1` での抽出失敗（または `remaining` 14合駒展開）を自動検証する。

---

## 3. TASK-37：Stage 2C P2 事項の詳細監査（`FMT-2C-01`・64-bit ハッシュ衝突・未検証 `VALID` 漏出経路）

### 3.1 `FMT-2C-01` 負例テスト実測（`ProofStore::certificate_to_json` サイレントフォールバック） `[実測済み]`
生ログ: `logs_task35_41/task37_stage2c_p2_audit.log`（Part A）
- **入力証明書**: 1手詰証明書（`7lk/9/7PP/9/9/9/9/9/9 b G 1`）に対し、`ruleset` の全5フィールドを非 `core.v1`／`UNKNOWN` に改変（`king_mode=UNKNOWN`, `defender_hand_mode=EXPLICIT`, `history_contract=UNKNOWN`, `mudaai_mode=UNKNOWN`, `uchifuzume=UNKNOWN`）。
- **JSON 化前の検証**: `IndependentVerifier::verify(cert)` → **`UNKNOWN` (`"unsupported ruleset/profile"`)**（Fail-Closed）。
- **JSON 化実行**: `ProofStore::certificate_to_json(cert)`（`ca969db:src/proof/extractor_mate.cpp:671-686`）→ 全5フィールドがサイレントに `"single_king"`, `"remaining"`, `"contract_b"`, `"none_base_model"`, `"forbidden"` へ書き換えられた。
- **JSON 化後の再検証**: `parse_certificate_json` + `IndependentVerifier::verify` → **`VALID` (`status=0`)**。
- **監査判定**: 無効・未対応 ruleset の証明書がシリアライズ工程で `core.v1` の有効証明書に偽装変換される **Fail-Closed 破壊欠陥** を実測で確定した。修正では `certificate_to_json` の戻り値を `std::optional<std::string>` または `Result` 型とし、未知・非対応 enum 値で必ずエラー返却（フォールバック全面禁止）する必要がある。

### 3.2 `can_share_memo` 64-bit ハッシュ衝突テストと健全性評価 `[実測済み]` `[証明済み]`
対象: `ca969db:src/proof/extractor_mate.cpp:450-463`、生ログ: `logs_task35_41/task37_stage2c_p2_audit.log`（Part B）。
- **強制衝突テスト実測**: 異なる2状態 $S_{\text{active}} \neq S_{\text{reach}}$ に対し同一64-bitハッシュ `0xCAFEBABE12345678` を注入したところ、`can_share_memo(cid)` は `false` を返した。
- **数理的評価**:
  - `can_share_memo` は「ハッシュ一致時に共有を拒否する（`return false`）」**保守的過大近似（Conservative Over-Approximation）** であり、かつ `memo` テーブル自体は `std::unordered_map<ExactBoardKey, ...>` で `ExactBoardKey::operator==` による完全一致比較を行うため、64-bit ハッシュ衝突単独では「千日手バイパスによる誤共有（健全性破壊）」は起きない `[証明済み]`。
  - **残存リスク（P2 維持理由）**: (1) 衝突時に共有可能な部分 DAG が拒否されノード数膨張・予算枯渇（完全性低下）を招く、(2) 将来 `reach_hashes` を肯定側判定（共有許可・等価判定）に流用すると直ちに健全性破壊へ転化する脆弱設計、(3) `reach_overflow` を含むハッシュ依存契約が仕様上未文書化。よってハッシュ集合は高速フィルタに限定し、`ExactBoardKey` 実比較または安全上限超過時の明示的非共有契約を明文化すべきである。

### 3.3 `MateDagExtractor::extract()` の未検証 `VALID` 外部漏出経路の全数調査 `[実測済み]`
生ログ: `logs_task35_41/task37_stage2c_p2_audit.log`（Part C：`git grep` on `ca969db`）。
`ca969db` リポジトリ全体における `MateDagExtractor::extract` 呼出元は以下が全てである：
1. **内部統合経路（遮断あり）**: `src/kagero_tsume.cpp:2566` → 直後の `2578` 行で `IndependentVerifier::verify(*ext.cert, ...)` を実行し、`VALID` 以外を弾いているため、ソルバ統合 API 経由では未検証 `VALID` は外部に漏出しない。
2. **直接公開 C++ API 経路（漏出リスクあり・未遮断）**: `src/proof/extractor_mate.hpp:53` の `MateDagExtractor::extract(...)` は `public static` であり、戻り値 `MateExtractionResult::status` が `VerificationStatus` 型（`VALID` を返す）を直接借用している。`tests/test_phase2c.cpp:151, 187, 200, 213` および将来の外部ツール・RT 連携コードが `MateDagExtractor::extract()` を直接呼び出して `ext.status == VerificationStatus::VALID` を「検証済み」と誤認した場合、**TASK-36 で実測した通りの不完全 DAG がそのまま `VALID` として外部へ漏出する**。
3. **必須是正契約**: 抽出器の戻り値ステータス型を `VerificationStatus` から分離し、専用 enum `ExtractionStatus { EXTRACTED, FAILED, BUDGET_EXHAUSTED }` に変更することで、「抽出成功（未検証）」と「独立検証済み（`VerificationStatus::VALID`）」を型レベルで分離する。

---

## 4. TASK-38：変異体件数・JSON 監査件数の完全整合

### 4.1 GMN-04 `G-2B-MUT`（`35/35 KILLED`）と `M13A〜D` の分母定義 `[実測済み]`
GMN-04 提出物 `dc3afcb:docs/audit_logs/task36_5e590b6/gate_g_2b_mut.log` の厳密な内訳は以下の通りである：
- **GMN-04 現行35変異体スイート（分母 = 35）**:
  - `M01〜M12` 系および `M13_ALLOW_MISSING_HEADER_FIELDS`・`M13_ALLOW_MALFORMED_DAG_OR_JSON`（うち #35 が `verifier.cpp:427` を変異する **`M13A`** 相当）の **35件すべてが `KILLED`（35/35）**。
- **TASK-24／30 で分離管理した `M13B`・`M13C`・`M13D`（分母外・独立3件）**:
  - `M13B`（予算強制停止・外部停止チェック欠落変異）、`M13C`（別分岐のヘッダ／DAG 欠落変異）、`M13D`（非同期・決定的停止境界変異）は GMN-04 の35件スイートに未統合であり、独立実測結果が存在しないため **3件とも `[未検証]`** とする。
- **厳格集計ルール**:
  - 統合母集団を **38件（現行35件 + `M13B..D` 3件）** とした場合の正確表記は **`35/38 KILLED, 0 SURVIVED, 0 EQUIVALENT, 3 UNVERIFIED ([未検証])`** とし、未検証変異体を `KILLED` にも `EQUIVALENT` にも絶対に計上しない。

### 4.2 GMN-04 `G-2B-JSON`（`68/69` 判定一致 / `67/69` 理由一致）のケース ID 別内訳 `[実測済み]`
GMN-04 生ログ `dc3afcb:docs/audit_logs/task36_5e590b6/gate_g_2b_json.log`（総数69件、ASan/UBSan クリーン）の差分2件は以下で完全に説明される：

| ケース ID | カテゴリ | `5e590b6` 実測出力 | GMN-04 期待値 | 判定一致 | 理由一致 | 根本原因と分類 |
| :--- | :--- | :--- | :--- | :---: | :---: | :--- |
| **`SJ-MISS-NODE-path_dependent`** | `missing_field` (22/23) | `VALID / NONE` | `INVALID / MALFORMED_HEADER_OR_SFEN` | **不一致** | **不一致** | `2B-01`（ノードの `path_dependent` 欠落時デフォルト `false` 補完）に関する仕様未裁定／代理裁定案A（必須化）未反映。`5e590b6` 時点の実装と案A期待値の乖離。 |
| **`SJ-BND-LB-ZERO`** | `boundary_syntax` (9/9判定, 8/9理由) | `INVALID / FORBIDDEN_NODE_KIND` | `INVALID / MALFORMED_HEADER_OR_SFEN` | **一致** | **不一致** | `bound_plies=0` または境界入力に対する検証器のエラー優先順位（ノード種別検査 vs ヘッダ／境界構文検査の評価順序差）。健全性は `INVALID` で一致するが失敗理由コードが不一致。 |

- **集計検算**:
  - 判定一致: $69 - 1 (\text{SJ-MISS-NODE-path\_dependent}) = \mathbf{68/69}$
  - 理由一致: $69 - 2 (\text{SJ-MISS-NODE-path\_dependent}, \text{SJ-BND-LB-ZERO}) = \mathbf{67/69}$

### 4.3 GMN-04 と共有する統一変異体台帳スキーマ提案 `[仮定依存]`
今後の件数齟齬を根絶するため、GMN-03／GMN-04 間で以下の JSON/YAML 台帳スキーマ（`mutant_registry.v1`）を共通正本として提案する：
```json
{
  "schema_version": "mutant_registry.v1",
  "target_sha": "<40-char git SHA>",
  "mutants": [
    {
      "mutant_id": "M13A",
      "legacy_ids": ["M13_ALLOW_MALFORMED_DAG_OR_JSON"],
      "file": "src/proof/verifier.cpp",
      "line": 427,
      "mutation_op": "<exact diff summary>",
      "public_api": "IndependentVerifier::verify",
      "killing_case_id": "ADV-11D",
      "status": "KILLED | SURVIVED | EQUIVALENT | INCOMPARABLE | UNVERIFIED",
      "equivalence_proof_ref": null,
      "raw_log_ref": "docs/audit_logs/.../gate_g_2b_mut.log"
    }
  ]
}
```
- **不変条件**: `status == "EQUIVALENT"` は `equivalence_proof_ref`（全契約入力に対する観測同値性証明）が非空のときのみ許可。未実行・未提出は必ず `UNVERIFIED` とし、集計サマリに `killed / total_registered` と `unverified_count` を併記する。

---

## 5. TASK-39：Stage 2E（`NO_MATE` 抽出器 `d352ab7`）の独立数理・実装事前監査

対象 SHA: `d352ab70de424604a955ffd2f3e5a3625498800c`（`src/proof/extractor_nomate.{hpp,cpp}` 全342行 + `src/kagero_tsume.cpp` 差分78行を精査 `[実測済み]`）。

### 5.1 健全性上良好な設計点 `[実測済み]`
1. **予算枯渇と `NO_MATE` の分離**: `extractor_nomate.cpp` の予算超過時は `{false, true, VERIFY_*}` を返却し、`proven_nodes_`／`failed_nodes_` を汚染しない。また `src/kagero_tsume.cpp:2801-2817` は `res.verdict == Verdict::NO_MATE` のみを入口とし、タイムアウトや外部停止（`UNKNOWN`）から `NO_MATE` 抽出器を起動しない。
2. **TT 由来情報の隔離**: `btt_probe(..., BTT_INF_PLIES)` 等の探索キャッシュは `DEFEND_CHOICE` の手並び替えヒント（ordering hint）にのみ使用され、証明根拠（終端判定や全合法手省略）としては一切使用していない。
3. **Stage 2A 正規化入口の使用**: `extractor_nomate.cpp` は `parse_sfen_checked` を使用しており、Stage 2C（`ca969db`）の `PRE-2C-P1-01` は継承していない。
4. **独立検証器の呼出**: `src/kagero_tsume.cpp:2847` で抽出後に `IndependentVerifier::verify` を通過させている。

### 5.2 検出された指摘事項（P2：4件） `[実測済み]` `[証明済み]`

| 指摘 ID | 重要度 | 該当箇所（`d352ab7`） | 内容とリスク | 最小修正要件 |
| :--- | :---: | :--- | :--- | :--- |
| **`PRE-2E-P2-01`** | **P2** | `extractor_nomate.cpp:216, 285-293` | `strict_hint_only == true` で `ordered.empty()` となった場合、`build()` が `aborted=false` の失敗を返すため、親の `ATTACK_ALL` が当該状態 `st` を `failed_nodes_` へ登録してしまう（ヒント未命中による恒久的な失敗キャッシュ汚染）。 | `strict_hint_only` 欠落時は `aborted=true`（または専用フラグ）として `failed_nodes_` への登録を抑止する。 |
| **`PRE-2E-P2-02`** | **P2** | `extractor_lb.cpp:506`（統合境界） | `ShortestProofIntegrator::integrate` が `lb_cert->header.certificate_kind == VALUE_LOWER_BOUND` 以外を `MALFORMED_HEADER_OR_SFEN` で拒否するため、`NO_MATE`（無限下界 $\infty$）と `MATE`/`VALUE_UPPER_BOUND`・`VALUE_LOWER_BOUND` の合成契約が未定義・未実装。 | 以下の合成契約を明文化・実装：(a) `NO_MATE`($\infty$) + `MATE`/`UB`($u$) $\Rightarrow$ **`REJECTED_CONTRADICTION`**、(b) `NO_MATE`($\infty$) + `LB`(Finite($d$)) $\Rightarrow$ **`NO_MATE`($\infty$)**。 |
| **`PRE-2E-P2-03`** | **P2** | `src/kagero_tsume.cpp:2818-2820` + `ProofStore` | `req.ruleset = Ruleset::core_v1()` と `req.attacker = BLACK` がハードコードされており、さらに JSON 出力時に Stage 2C の `FMT-2C-01`（サイレントフォールバック）をそのまま継承している。 | 実行時 ruleset／attacker の明示伝播と `FMT-2C-01` 是正（未知 enum 時の Fail-Closed エラー化）。 |
| **`PRE-2E-P2-04`** | **P2** | `extractor_nomate.hpp/.cpp` | `NoMateDagExtractor::extract()` が `IndependentVerifier::verify` を内部呼出せずに `VerificationStatus::VALID` を返す（`PRE-2C-P2-02` と同一の責務混同）。 | `ExtractionStatus` 専用 enum への分離。 |

### 5.3 GHI・千日手・履歴依存性の監査所見 `[証明済み]` `[仮定依存]`
- `NO_MATE` 証明書では、攻方の全合法王手（`ATTACK_ALL`）に対して玉方の回避手（`DEFEND_CHOICE`）が存在し、その先に「合法王手なし（`TERMINAL_NO_CHECKS`）」または「千日手到達（`TERMINAL_REPETITION`）」が成立することを DAG で示す。
- したがって、千日手終端を含む部分 DAG は **履歴依存（`path_dependent = true`）** であり、異なる履歴経路からの無条件共有は GHI（Graph History Interaction）による誤認証（ある経路では千日手だが別経路では未訪問局面であるのに共有してしまう欠陥）を引き起こす。`d352ab7` の `proven_nodes_` 共有判定および Stage 2B 検証器の `path_dependent` 検査が、**「千日手終端へ到達可能なノードは非共有または履歴集合包含条件を満たす場合のみ共有」** という不変条件を厳密に満たしていることを、GMN-01 の形式証明および GMN-04 の GHI 対抗ケースで再実測するまで Stage 2E 本体の受入は不可とする。

---

## 6. TASK-40：Phase 2 全体（Stage 2A〜2G）証明連鎖の健全性監査

Phase 2 全体の信頼境界（Trust Boundary）は **「Stage 2A（規則・状態正規化）＋ Stage 2B（独立検証器）を唯一の TCB（Trusted Computing Base）とし、Stage 2C〜2G の探索器・抽出器・統合器・無駄合／作意処理系はすべて非信頼（Untrusted Producer）として扱う」** 構造によってのみ健全性が成立する `[証明済み]`。

| Stage | 役割 | 信頼境界上の位置づけ | 上流欠陥が下流誤認証を引き起こさないための必要条件 | 現状リスク・監査所見 |
| :--- | :--- | :--- | :--- | :--- |
| **2A** | 状態正規化・全合法手列挙・SFEN 検証 | **TCB 基盤** | (1) `parse_sfen_checked` の単一入口化、(2) `remaining` 持駒補完・二歩・打歩詰・王手放置の完全性、(3) `attacker` と `expected_turn` の分離。 | `5e590b6` は GMN-01/04 で合格だが GMN-02 未提出・`HOLD` 維持。 |
| **2B** | 独立証明書検証器（`IndependentVerifier`） | **TCB 核** | (1) Fail-Closed（未知版・未知フィールド・欠落フィールド拒否）、(2) SatBound 裁定の一意固定、(3) GHI／`path_dependent` 隔離、(4) 予算枯渇時の `UNKNOWN` 厳守。 | `5e590b6` は `P2-5E590B6-01`（隔離再現性）と `2B-01` 案A 未反映（`SJ-MISS-NODE-path_dependent`）が残存。 |
| **2C** | 詰み DAG 抽出・JSON 保存（`MateDagExtractor` / `ProofStore`） | 非信頼プロデューサ | (1) 独自 SFEN パーサ廃止（`PRE-2C-P1-01` 解消）、(2) `ExtractionStatus` 分離（未検証 `VALID` 漏出禁止）、(3) `certificate_to_json` のサイレントフォールバック禁止（`FMT-2C-01` 解消）。 | **`ca969db` で P1×1・P2×3 を実測確定**。 |
| **2D** | 下界抽出・最短証明統合（`LowerBoundDagExtractor` / `ShortestProofIntegrator`） | 抽出器＝非信頼 / **統合器＝準 TCB（公開判定直結）** | (1) 統合述語の SatBound 正式裁定との厳密一致（`PRE-2D-P0-01` 解消）、(2) UB/LB 両証明書の `IndependentVerifier::verify` 強制通過とヘッダ整合検査。 | **`f7d0236` で P0 誤認証（`lb==ub`）と完全性欠陥（`lb==ub-2`）を実測確定**。 |
| **2E** | 不詰 DAG 抽出（`NoMateDagExtractor`） | 非信頼プロデューサ | (1) 予算枯渇と `NO_MATE` の厳密分離、(2) `NO_MATE`($\infty$) と UB/LB の合成契約定義（`PRE-2E-P2-02`）、(3) GHI 履歴依存共有の完全検証。 | **`d352ab7` で P2×4 を確定**。 |
| **2F** | 無駄合縮約（Mudaai Reduction） | 非信頼変換器（または拡張 TCB） | 無駄合を「基本モデル（`none_base_model`）の証明書」へ混入させず、別プロファイルまたは無駄合除去前後の意味保存（Soundness-Preserving Reduction）を独立検証器で検証可能にすること。 | 未実装・契約設計段階 `[仮定依存]`。 |
| **2G** | 作意集合・完全性認証（Sakui / Completeness） | 複合証明統合層 | 「作意手順の詰み（UB）」「作意より短い詰み不存在（LB）」「余詰・変同の排除または列挙（除外探索の `NO_MATE`/LB 証明書群）」の **全構成要素が Stage 2B 独立検証済み** であることを必要条件とし、1要素でも `UNKNOWN` なら全体も `UNKNOWN` にフォールバックすること。 | 未実装・契約設計段階 `[仮定依存]`。 |

**最重要アーキテクチャ結論 `[証明済み]`**:
Stage 2D の `ShortestProofIntegrator` は `IndependentVerifier` の**下流**に位置しながら公開 API `SolveResult::shortest_proof_status` を直接決定するため、実質的に **TCB の一部** として機能している。したがって、Stage 2D 統合器は Stage 2B と同等の形式検証（Lean 定理化）・変異体試験・独立三者検証（GMN-01/02/04）の対象に格上げしない限り、Phase 2 全体の健全性保証は成立しない。

---

## 7. TASK-41：GMN-00 最終裁定パッケージ更新

### 7.1 未裁定事項・未提出監査・未解決欠陥の一元管理表

#### A. GMN-00 正式裁定待ち項目（代理裁定の追認／最終決定）
1. **SatBound 意味論裁定**: 案1（`Finite(k) ⇔ L*(P) ≥ k + 1`、GMN-03 代理裁定案）vs 案2（`Finite(k) ⇔ L*(P) ≥ k`）の最終確定。確定次第、Stage 2D 統合述語（`PRE-2D-P0-01`）を正本と完全一致させる。
2. **`2B-01`（`path_dependent` 欠落時処理）**: 案A（ノードの `path_dependent` フィールド必須化・欠落時は `INVALID / MALFORMED_HEADER_OR_SFEN`、Fail-Closed）の正式確定。確定次第、`5e590b6` の `SJ-MISS-NODE-path_dependent` 不一致を是正。
3. **`SJ-BND-LB-ZERO` 失敗理由優先順位**: 境界構文エラー（`MALFORMED_HEADER_OR_SFEN`）と禁止ノード種別（`FORBIDDEN_NODE_KIND`）の評価順序の正本明文化。

#### B. 未提出監査・未検証事項
1. **GMN-02（独立オラクル `2bdd1b1`）**: `5e590b6` に対する正式独立再監査報告および生ログが **未提出（`[未検証]`）**。
2. **GMN-04（対抗検証）**: `M13B`・`M13C`・`M13D` の独立実測が **未提出（`[未検証]`）**。
3. **RT（`rust-tsume` `c3ead9d`）**: バイナリ実測および証明書相互運用テストが **未検証（`[未検証]`）**。

#### C. 未解決欠陥の優先度別最小修正要件と修正後再監査範囲

| 欠陥 ID | 重要度 | 対象 Stage / SHA | 最小修正要件 | 修正後 SHA に対する独立再監査範囲 |
| :--- | :---: | :--- | :--- | :--- |
| **`PRE-2D-P0-01`** | **P0** | Stage 2D (`f7d0236`) | `extractor_lb.cpp:566-578` の判定述語を GMN-00 正式裁定（案1前提なら矛盾 `lb>=ub`、最短確定 `lb∈{ub-2,ub-1}` / `ub=1,lb=0`）へ修正。 | TASK-35 23件境界マトリクス全件 + 3手詰実局面ライブ統合 + GMN-01 Lean 定理化 + GMN-04 変異体追加。 |
| **`PRE-2C-P1-01`** | **P1** | Stage 2C (`ca969db`) | `parse_sfen_to_exact_key` 廃止、`parse_sfen_checked` への完全統一。 | TASK-36 最小反例（`7lk/9/7G1/7R1/9/9/9/9/9 b - 1`）回帰 + Stage 2C 全テスト + `IndependentVerifier` 突合。 |
| **`P2-5E590B6-01`** | **P2** | Stage 2A/2B (`5e590b6`) | `git archive` 完全隔離環境でのビルド・テスト再現性欠陥の是正。 | `git archive` 隔離ディレクトリからの全ゲート（`G-2A`, `G-2B-NAT/ADV/MUT/JSON`）再実測。 |
| **`2B-01` / `SJ-BND-LB-ZERO`** | **P2** | Stage 2B (`5e590b6`) | `path_dependent` 欠落拒否（案A）実装と評価順序整合。 | `G-2B-JSON` 69/69 判定・理由完全一致確認。 |
| **`FMT-2C-01`** | **P2** | Stage 2C/2E (`ca969db`, `d352ab7`) | `ProofStore::certificate_to_json` のサイレントフォールバック廃止（未知 enum で明示エラー返却）。 | TASK-37 Part A 負例テストの Fail-Closed 確認。 |
| **`PRE-2C-P2-02` / `PRE-2E-P2-04`** | **P2** | Stage 2C/2E | 抽出器戻り値を `ExtractionStatus` へ分離（未検証 `VALID` 漏出防止）。 | API ビルド・全呼出元監査・単体テスト。 |
| **`PRE-2E-P2-01..03`** | **P2** | Stage 2E (`d352ab7`) | `strict_hint_only` 失敗キャッシュ汚染抑止、`NO_MATE`($\infty$) 統合契約実装、ruleset/attacker ハードコード解消。 | Stage 2E 単体・統合・GHI 対抗テスト。 |

### 7.2 Gate 0〜7 最新の依存関係マトリクス

| Gate | 対象 | 依存前提 | 解除条件（Exit Criteria） | 現在状態 |
| :--- | :--- | :--- | :--- | :--- |
| **Gate 0** | 正本裁定ロック | — | GMN-00 による SatBound・`2B-01`・評価順序の正式裁定コミット確定 | **BLOCKED（GMN-00 待ち）** |
| **Gate 1** | Stage 2A 正式受入 | Gate 0 | `P2-5E590B6-01` 是正 + GMN-01/02/04 全三者 APPROVE（隔離実測） | **HOLD（GMN-02 未提出）** |
| **Gate 2** | Stage 2B 正式受入 | Gate 0, 1 | `G-2B-JSON` 69/69 + `M13A〜D` 全38件確定 + GMN-01/02/04 全三者 APPROVE | **HOLD（GMN-02・`M13B..D` 未検証）** |
| **Gate 3** | Stage 2C 受入 | Gate 2 | `PRE-2C-P1-01`・`FMT-2C-01`・`ExtractionStatus` 分離の修正および独立再監査 | **BLOCKED（P1/P2 未修正）** |
| **Gate 4** | Stage 2D 受入 | Gate 2, 3 | `PRE-2D-P0-01` 修正 + 23件境界マトリクス 23/23 + 3手詰ライブ統合 PASS + 統合器 TCB 監査 | **BLOCKED（P0 未修正）** |
| **Gate 5** | Stage 2E 受入 | Gate 2, 4 | `PRE-2E-P2-01..04` 修正 + `NO_MATE`($\infty$) 統合契約 + GHI 対抗検証 PASS | **BLOCKED（P2 未修正）** |
| **Gate 6** | Stage 2F（無駄合） | Gate 2〜5 | 無駄合モデル契約確定 + Soundness-Preserving Reduction 独立検証 | **未着手** |
| **Gate 7** | Stage 2G（作意・完全性） | Gate 6 | 作意集合・除外証明の複合検証器 + Phase 2 全体 E2E 監査 | **未着手** |

### 7.3 RT（`rust-tsume`）移植の許可条件と禁止条件
- **移植許可条件（すべて必須）**:
  1. Gate 0〜2（Stage 2A/2B 正式受入）が解除済みであり、正本仕様（`kagero.cert.v1` / `tsume.cert.v1` 相互変換規約・SatBound 正式裁定）が固定されていること。
  2. RT 側で「SFEN 解析（`Board::from_sfen` の明示持駒）」と「詰将棋規則上の残余玉方持駒補完（`defender_hand_mode: "remaining"`）」の責務境界を明示分離し、TASK-36 局面（`7lk/9/7G1/8R/9/9/9/9/9 w - 1`）で KT・独立オラクルと **14/14 合法応手完全一致** を実測確認すること。
  3. RT が生成した証明書 JSON は必ず KT 独立検証器および独立オラクル双方で交差検証し、未知ルール／未対応プロファイルで Fail-Closed（`UNKNOWN`）となること。
- **移植禁止条件（1つでも該当すれば即時停止）**:
  1. Gate 0〜2 未解除（Stage 2A/2B `HOLD` 状態）のまま、未確定仕様・暫定 JSON スキーマを RT 本体へ組み込むこと。
  2. `PRE-2D-P0-01`（上下界矛盾誤認証）や `FMT-2C-01`（ruleset サイレントフォールバック）を解消せずに最短証明・証明書出力ロジックを RT へ移植すること。
  3. RT 側の `Board::from_sfen`（未補完持駒）をそのまま `core.v1`（`remaining`）抽出器へ接続すること。
