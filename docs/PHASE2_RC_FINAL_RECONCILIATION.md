# Kagero-Tsume Phase 2 仕様最終差分整合報告書（PHASE2_RC_FINAL_RECONCILIATION）

- **作成担当**: GMN-03（代理主任・最終差分整合担当）
- **提出先**: 主任エージェント（GMN-00）および研究責任者
- **権限境界**: 本書は RC1 成果物と最新基準の差分整合および残存課題の整理を目的とする。**自己承認・正式凍結・本体 `src/` 変更・`main` マージ・`git push` は一切実施していない**。GMN-00（`b4d88dc`）の正式裁定を独断で変更せず、すべて `b4d88dc` に整合させた上で、未解決の仕様確認事項のみを明示報告する。

## 1. 突合対象とした最新基準コミット

| 系統 | リポジトリ / ブランチ | 最新基準 SHA | 位置付け |
| --- | --- | --- | --- |
| **Kagero `main`** | `/Users/ataka/kagero-tsume` (`main`) | `f986517c68f9a5089cdf40c1bc4143fe39a44e6e` | Phase 1 凍結ベースライン（変更禁止） |
| **GMN-00** | `/Users/ataka/kagero-tsume` (`docs/phase2-proof-spec`) | `b4d88dc8be74c35c0d031b3e0f5e3eceb0409e25` | Round 1/2 独立監査通過済み凍結候補（`5faf988` にてゲート A 凍結記録済み、`fd690fb` にて Stage 2A 着手） |
| **GMN-01** | `/Users/ataka/kagero-tsume` (`docs/phase2-proof-spec` 祖先) | `169b25a9ebefaafbb44e9b428c623df25b88f617` | 数学最終検証（TASK-12〜16、`formal/KageroPhase2.lean` Lean 4.36.0 0 `sorry`） |
| **GMN-02** | `/Users/ataka/kagero-tsume-oracle` (`feat/independent-oracle`) | `9ad2e9f1bd02b73e4ba969381a3d1c1dd691a69c` | 独立オラクル証明書仕様（`oracle.cert.v1`）・クロスエンジン仕様（`tsume.oracle.v1`）・純 Python 検査器 |
| **GMN-04** | `/Users/ataka/kagero-tsume-adv` (`feat/phase2-adversarial-v2`) | `fe41c063ce161d1380956f62c92b223c569cb048` | Phase 2-ADV-v3 最終監査（`OPEN-01..06` 推奨案、27 変異体 100% 検出 61 ケース、`PAR-01..06`） |
| **RT (`rust-tsume`)** | `/Users/ataka/rust-tsume/rust-tsume` | `c3ead9db8dbfbaad260372dae2ccf8c79a2583d2` | 相互運用比較基準（`INTEROP-01` 63 ケース実測対象） |

---

## 2. RC1 全 13 成果物と最新基準の突合結果（矛盾・未反映・古い裁定）

作業ツリー（`feat/phase2a-proof-types`）上では、トラック済み仕様文書（No.2〜No.9）は既に GMN-00 `b4d88dc` の正本へ到達している一方、未追跡の RC1 補助文書（No.1, 10, 11, 12, 13）および旧 RC1 設計判断に以下の差分・矛盾が存在した。正本（`b4d88dc`）を上書きせず保全しつつ、RC1 補助文書を最新基準へ整合した。

| # | RC1 成果物 | 状態区分 | 最新基準（`b4d88dc` / `169b25a` / `9ad2e9f` / `fe41c063`）との差分・矛盾・古い裁定 | 本整合での対応 |
| --- | --- | --- | --- | --- |
| 1 | `docs/RESEARCH_ARTIFACT_LOCK.json` | 未追跡（旧基準） | 旧 SHA（`291951a`, `225e241`, `32bd2f4`）のみ記録。`b4d88dc`, `5faf988`, `fd690fb`, `169b25a`, `9ad2e9f`, `fe41c063` が未反映。 | `phase2.artifact_lock.v2` へ再生成・全 SHA-256 固定完了。 |
| 2 | `docs/PROOF_MODEL.md` | 正本（`b4d88dc`） | **重大矛盾 #1**: RC1 案は飽和算術禁止・`MAX_CERT_PLIES=1,000,000`・オーバーフロー `INVALID` だったが、`b4d88dc` は **`SatBound`（`Infinite \| Finite(0..UINT32_MAX-1)`）** 採用。<br>**GMN-01 `169b25a` 未反映検出**: `proven_lb(root) >= Finite(d)` の 1 手オフセット問題（§3.2 参照）。 | `b4d88dc` 正本を保全。`SatBound` `d+1` 確認事項を GMN-00 裁定要請として §3.2・§7 に明記。 |
| 3 | `docs/CERTIFICATE_FORMAT.md` | 正本（`b4d88dc`） | **古い裁定解消**: RC1 は `ADV-11A` を裁定待ち残置としたが、`b4d88dc` で `UNKNOWN (UNSUPPORTED_FORMAT_VERSION)`・4 段階評価順・未知 JSON フィールド禁止（`INVALID`）・`claim_scope` 一意化・`bound_plies` 上限（`UINT32_MAX-2` / `UINT32_MAX-1`）を確定済み。 | `b4d88dc` 正本を正として整合。 |
| 4 | `docs/PHASE2_SPEC.md` | 正本（`b4d88dc`） | `b4d88dc` にてゲート A / ゲート B 分離および `kagero.cert.v1` 一次仕様化が完了。 | `b4d88dc` 正本を保全。 |
| 5 | `docs/PHASE2_BLOCKERS.md` | 正本（旧監査）→ `PHASE2_FINAL_BLOCKERS.md` へ後継 | RC1 は `BLK-01..06` を `DRAFT_RULING_PENDING_REVIEW` のまま記載。`b4d88dc` の `PHASE2_FINAL_BLOCKERS.md` にて P0/P1/P2 すべて 0 件・ゲート A 解除済み。 | §3 にて `b4d88dc` 最新裁定へ完全整合。 |
| 6 | `docs/PHASE2_DECISIONS.md` | 正本（`b4d88dc`） | GMN-04 `fe41c063` の `OPEN-01..06` 推奨案（特に `OPEN-01` `ContractA` 隔離と `OPEN-06` `SatBound`）との対応整理が未反映。 | §3 にて `b4d88dc` 裁定と `OPEN-01..06` の対応表を確定。 |
| 7 | `docs/PHASE2_TEST_PLAN.md` | 正本（`b4d88dc`） | **ID 衝突・件数乖離**: `b4d88dc` は 47 ケース（`ADV-03D`, `ADV-11F=nonempty_history`）、GMN-04 `fe41c063` は 61 ケース・27 変異体 100% 検出（`ADV-01E`, `ADV-11F=truncated_json`）および `PAR-01..06`。 | 正本を壊さず、§6 に ID 衝突解決表と 47 件＋61 件＋27 変異体の統合運用計画を明記。 |
| 8 | `docs/PHASE2_REQUIREMENTS_TRACEABILITY.md` | 正本（`b4d88dc`） | GMN-01 `169b25a`（Lean 4.36.0 形式証明）、GMN-02 `9ad2e9f`（`oracle.cert.v1` / 11 改ざんテスト）、GMN-04 `fe41c063`（27 変異体 100%・`PAR-01..06`）の最新トレース参照が未追加。 | §6.2 に最新要求追跡マトリクス差分を補完。 |
| 9 | `docs/interop/DIFFERENTIAL_TEST_REPORT.md` | 正本（`b4d88dc`） | `INTEROP-01` 63 ケース実測（57/57 一致・`I12` 1 件・`INT-GAP-01` 5 件）は収録済みだが、RT 側の「SFEN 解析契約 vs 合法性検証契約」分離と具体的改善提案が未整理。 | §5 に RT ソースコード（`c3ead9d`）実測根拠に基づく改善提案を策定。 |
| 10 | `docs/PHASE2_IMPLEMENTATION_ROADMAP.md` | 未追跡（旧 RC1） | GMN-00 `b4d88dc:docs/PHASE2_IMPLEMENTATION_PLAN.md` とのファイル名・AC 記述（`SatBound`, 47 件＋61 件＋27 変異体）および `5faf988` / `fd690fb`（Stage 2A 着手）が未反映。 | 本整合にて最新化完了。 |
| 11 | `docs/PHASE2_FREEZE_READINESS.md` | 未追跡（旧 RC1） | 「正式凍結不可・全 BLK 裁定待ち」と古い評価のまま。`b4d88dc` Round 2 全員 `APPROVE`・`5faf988` ゲート A 凍結承認済み・残存確認事項（`SatBound d+1`, `ADV-11F` 衝突, `ADV-05F`）へ更新が必要。 | 本整合にて最新化完了。 |
| 12 | `docs/PHASE2_RC1_CHANGELOG.md` | 未追跡（RC1 履歴） | RC1 時点の歴史記録（`SatBound` 反対記述や `ADV-11A` 保留を含む）。 | 歴史的スナップショットとして保全し、本書（`PHASE2_RC_FINAL_RECONCILIATION.md`）で最新差分を上書き記録。 |
| 13 | `docs/PHASE2_HANDOVER.md` | 未追跡（引継ぎ記録） | 引継ぎ時点（`5c2f0ce`）の基準記録。 | 引継ぎ証跡として保全。 |

---

## 3. `BLK-01..06`・`ADV-05F`・`ADV-11A` の主任最新裁定（`b4d88dc`）との整合

GMN-00（`b4d88dc`）の裁定を正として全面採用し、RC1 側の旧案を撤回・整合した。

| 項目 | GMN-00 最新裁定（`b4d88dc`） | RC1 との差分・整合処置 | 関連未決・確認事項 |
| --- | --- | --- | --- |
| **`BLK-01`**（非空初期履歴・`claim_scope`） | `claim_scope` 必須化（空=`positional_and_history`、非空=`conditional_on_initial_history`）。不整合・非空履歴 `no_mate` は `INVALID (MALFORMED_HEADER_OR_SFEN)`。非空履歴での `strict_mate_exact` 禁止。 | RC1 整合済み。GMN-01 `169b25a`（`formal/KageroPhase2.lean`）および GMN-04 `OPEN-02` 案 A と完全一致。 | なし（確定）。 |
| **`BLK-02` / `ADV-05F`**（`ContractA` / `ContractB` / `PerpetualCheck(4)`） | `ContractB` を標準既定。線形 `AncUnion` 最適化は `ContractB && initial_history_moves == []` に限定。`ContractA` では $v_0$ を `AncUnion` から除外し、`ContractA ⇔ PerpetualCheck(4)` は契約外隔離。`tsume.cert.v1` アダプタでは `contract_a` を `UNKNOWN (UNSUPPORTED_PROFILE)` で隔離。 | RC1 の曖昧表現を撤回し、`b4d88dc` 裁定へ統一。 | GMN-04 `fe41c063`（`OPEN-01`）では `ADV-05F` が依然 `open`（1 件）。`kagero.cert.v1` 内部で `ContractA` 互換を受理し続けるか、`core.v1` 同様に `UNKNOWN` 隔離とするかの最終接続を Stage 2B 着手前に GMN-00 確認。 |
| **`BLK-03`**（双玉・駒総数 40 枚・`explicit`） | `core.v1` は `single_king` + `remaining`（`PRE-03a` 40 枚保存則）。駒数超過は `INVALID (MALFORMED_HEADER_OR_SFEN)`、`explicit` や未知プロファイルは `UNKNOWN (UNSUPPORTED_PROFILE)`。 | RC1 整合済み。GMN-04 `OPEN-03` 案 A・`ADV-11J` と完全一致。 | なし（確定）。 |
| **`BLK-04`**（`hand_ge` 劣勢持駒カット） | `hand_ge` 依存分岐の `REPETITION` 転用禁止。厳密一致のみ再構築または `UNKNOWN` 降格。 | RC1 整合済み。GMN-01 `TT_REUSE_CONTRACT_MATRIX.md`・`COR-02` と完全一致。 | なし（確定）。 |
| **`BLK-05`**（空 `ATTACK_ALL`・`SatBound`） | 空 `ATTACK_ALL` は `edges.size() == 0` を先に検査し `INVALID (MISSING_BRANCH)`。下界算術は **`SatBound`（`Infinite \| Finite(0..UINT32_MAX-1)`）**、`value_upper_bound` は奇数 $1 \le U \le \text{UINT32\_MAX}-2$、`sat_add1` 飽和到達時は即座に `UNKNOWN (VERIFY_BOUND_OVERFLOW)`、ヘッダ超過は `INVALID (MALFORMED_HEADER_OR_SFEN)`。 | **RC1 の旧案（飽和禁止・`MAX_CERT_PLIES=1,000,000`・オーバーフロー `INVALID`）を撤回し、`b4d88dc` の `SatBound` 裁定へ完全整合**。 | **【最重要確認事項】GMN-01 `169b25a`（`SPEC_DIFF_FINAL_AUDIT.md` §3）が検出した 1 手オフセット問題**（次項 §3.2 詳述）。 |
| **`BLK-06` / `ADV-11A`**（未知バージョン・4 段階評価順） | `ADV-11A`（`UNSUPPORTED_FORMAT_VERSION`）は **`UNKNOWN (exit 2)`** に正式統一。未知 JSON フィールド全面禁止（`INVALID: MALFORMED_HEADER_OR_SFEN`）。4 段階評価順：(1) JSON 構文・`format_version` → (2) 未知フィールド・`profile`/`ruleset` → (3) ヘッダ・SFEN・`claim_scope`・`bound_plies` → (4) DAG 構造・規則・局面遷移。 | RC1 の「`ADV-11A` 裁定待ち」記述を撤回し、`b4d88dc` 裁定へ完全整合。 | GMN-00 47 ケースの `ADV-11F` と GMN-04 61 ケースの `ADV-11F` の ID 衝突（§6.1 参照）。 |

### 3.2 Stage 2B 実装前の最重要仕様確認事項：`SatBound` の `d` vs `d+1` オフセット（GMN-01 `169b25a` 指摘）

GMN-00 `b4d88dc` の `PROOF_MODEL.md` §4.2 および `CERTIFICATE_FORMAT.md` §3 では、`BOUND_EXHAUSTED -> Finite(0)`、1 手ごとに `+1`（`sat_add1`）とした上で、ルート検査条件を `proven_lb(root) >= Finite(d)` と記述している。

これに対し、GMN-01 `169b25a`（`SPEC_DIFF_FINAL_AUDIT.md` §3）は以下を指摘している：
- `ValueLowerBound(d)` の数学的意味が「$d$ 手以内で詰まない（排他的下界 $L^*(P_0) > d$、すなわち最短詰みは存在しても $d+1$ 手以上）」である場合、1 手詰み（$d=1$）の攻方ルート直下の玉方局面で `BOUND_EXHAUSTED`（`Finite(0)`）を許すと、ルート値が `Finite(0) + 1 = Finite(1) >= Finite(1)` を満たしてしまい、1 手で詰む局面（`MATED` と `BOUND_EXHAUSTED` の混同）に対する防御が `BOUND_EXHAUSTED` の「`Legal_def(P) != ∅` 制約」のみに依存し、より深い奇数 $d$ でも 1 手短い証明書が通過する余地が生じる。
- **必要な確認（GMN-00 裁定要請）**: 本整合では `b4d88dc` の正本を独断変更しないが、Stage 2B（`verifier.cpp`）実装着手前に GMN-00 にて以下いずれかを明文化する必要がある：
  - **修正案（GMN-01 推奨）**: `BOUND_EXHAUSTED -> Finite(0)` のまま、ルート比較を **`proven_lb(root) >= Finite(d + 1)`**（あるいは厳密不等号 **`proven_lb(root) > Finite(d)`**）へ統一し、$d$ 手以内の全王手・応手探索後に初めて `BOUND_EXHAUSTED` を許す（これにより $d = \text{UINT32\_MAX}-1$ での境界も `Infinite` のみ通過となり `SatBound` と完全に整合する）。

---

## 4. `oracle.cert.v1`（GMN-02 `9ad2e9f`）と `kagero.cert.v1`・`tsume.cert.v1` の互換性再評価

GMN-02 最新コミット `9ad2e9f` により、ゼロトラスト純 Python 検査器（`cert_checker.py` + `independent_shogi.py`、合法手 700 局面不一致 0 件、敵対改ざん 11/11 PASS）を備えた `oracle.cert.v1` および中立プロトコル `tsume.oracle.v1` が完成した。`kagero.cert.v1` / `tsume.cert.v1` との互換性を再評価した結果を以下に示す。

### 4.1 構造・意味論の対応マトリクス

| 比較軸 | `oracle.cert.v1`（GMN-02 `9ad2e9f`） | `kagero.cert.v1`（GMN-00 `b4d88dc`） | `tsume.cert.v1`（GMN-03 相互運用案） |
| --- | --- | --- | --- |
| **グラフ構造** | **木（Tree）**（ノード共有なし、各節点に `plies_left` を保持） | **DAG**（ノード共有あり、`PosInjective` / `Dep(v)` 検査） | 複数ペイロード共存（DAG / 位置戦略 / 包絡 / 木を `payload_format` で分離） |
| **ノード種別対応** | `OR_CHOICE`, `AND_ALL`, `OR_ALL`, `AND_CHOICE` | `ATTACK_OR`, `DEFEND_AND`, `ATTACK_ALL`, `DEFEND_CHOICE` | 証明規則識別子＋ペイロード種別で明示分離 |
| **終端葉種別** | `MATED`, `NO_CHECKS`, `REPETITION`, `BOUND_EXHAUSTED` | `MATED`, `NO_CHECKS`, `REPETITION`, `BOUND_EXHAUSTED` | 共通終端語彙（規則ごとに許可集合を規定） |
| **`UNBOUNDED_NO_MATE` の表現** | `UNBOUNDED_NO_MATE_PROOF`（**`REPETITION` 葉を許容する履歴反駁木**、`BOUND_EXHAUSTED` 禁止） | `NoMateCertificate`（**閉じた位置不変戦略のみ**、`REPETITION` 葉・`BOUND_EXHAUSTED` 葉ともに禁止） | `payload.positional_strategy.v1` と `payload.oracle_tree.v1` を別ペイロードとして共存可能 |
| **`BOUNDED_NO_MATE` の要件** | `BOUNDED_NO_MATE_PROOF`（少なくとも 1 つの `BOUND_EXHAUSTED` 葉を必須化） | `ValueLowerBoundCertificate`（`BOUND_EXHAUSTED` は任意、全葉 `NO_CHECKS`/`REPETITION` なら `SatBound::Infinite` で受理） | `LowerBound` と `BoundedNoMate` を命題層で区別 |
| **履歴・プロファイル表現** | `prefix_moves` + `policy`（`contract_b\|a`, `rep_threshold`, `rep_key`, `white_hand`, `def_uchifuzume`, `terminal_order`） | `initial_history_moves` + `claim_scope` + `ruleset`（`core.v1` 中心、`explicit` 等は `UNKNOWN`） | `rule_profile` + `initial_history_moves`（未知プロファイルは `UNKNOWN`） |

### 4.2 変換可能性と運用境界の再評価

1. **`MATE_PROOF` ↔ `MateCertificate` / `ValueUpperBoundCertificate`（意味保存・実用変換可能）**:
   - `oracle.cert.v1` → `kagero.cert.v1`: 木をそのまま共有なし DAG へ線形時間変換可能（`OR_CHOICE -> ATTACK_OR`, `AND_ALL -> DEFEND_AND`）。空初期履歴時は `claim_scope = "positional_and_history"` を付与。
   - `kagero.cert.v1` → `oracle.cert.v1`: DAG の共有ノードを展開して木へ変換可能だが、共有度が高い大規模 DAG では**展開後の木サイズが指数増大**する。したがって小規模局面（Stage 2G のオラクル差分テスト）に限定して運用する。
2. **`BOUNDED_NO_MATE_PROOF` ↔ `ValueLowerBoundCertificate`（条件付き変換可能・オフセット要整合）**:
   - 木→DAG 変換は構造上直接対応する（`OR_ALL -> ATTACK_ALL`, `AND_CHOICE -> DEFEND_CHOICE`）。ただし **(a) §3.2 の `d` vs `d+1` オフセット整合**、および **(b) `oracle.cert.v1` は `BOUND_EXHAUSTED` 葉 1 個以上を必須とするが `kagero.cert.v1` は `Infinite`（全葉 `NO_CHECKS`/`REPETITION`）も `ValueLowerBound` として受理する** 差分をアダプタで明示処理（`Infinite` 時は `UNBOUNDED_NO_MATE_PROOF` へルーティング）する必要がある。
3. **`UNBOUNDED_NO_MATE_PROOF` ↔ `NoMateCertificate`（構造保存直接変換は不可・共存設計を採用）**:
   - `oracle.cert.v1` の `UNBOUNDED_NO_MATE_PROOF` は `REPETITION` 葉を含む履歴反駁木であるため、`kagero.cert.v1` の `NoMateCertificate`（閉じた位置不変戦略・`REPETITION` 葉禁止）へ**構造保存のまま直接変換することはできない**。
   - 空初期履歴・`exact` 条件下では理論上閉位置戦略の存在が保証される（GMN-01 `THM-08`、GMN-02 `CROSS_ENGINE_ORACLE_SPEC.md` §4）が、自動正規化器は未実装（`UNPROVEN`）であり、非空初期履歴では位置不変戦略自体が存在しない反例（`THM-01`）がある。
   - **結論**: `tsume.cert.v1` において `oracle.cert.v1` を無理に `kagero.cert.v1` の `NoMateCertificate` へ変換せず、**`tsume.oracle.v1` は Query/Verdict 差分テスト層、`kagero.cert.v1` は本体 DAG 検証層、`tsume.cert.v1` は複数ペイロード共存層（未対応変換は `UNKNOWN: UNSUPPORTED_PAYLOAD`）** として 3 者の責務を明確に分離する。

---

## 5. `INTEROP-01` `INT-GAP-01` の契約分離分析と RT 側改善提案

`INTEROP-01` 63 ケース三者実測（Kagero `f986517`・RT `c3ead9d`・GMN-02 `225e241`）で検出された 5 件の乖離（`I31`: 先行ゼロ持駒、`O32_C29..C32`: 初期二歩・行き所のない駒・非手番玉の王手放置）について、RT `c3ead9d` の実装を直接確認した結果、以下の **2 つの契約が未分離のまま混在している** ことが判明した。

### 5.1 RT `c3ead9d` 実測確認（`src/board.rs`・`src/counterfactual.rs`）

1. **SFEN 解析契約（`Board::from_sfen` → `src/board.rs:255-400`）**:
   - `from_sfen_impl(sfen, true)` は 9 段構成・手番・持駒種別上限・駒総数保存（`validate_material`）を検査する。
   - しかし持駒ループ（`src/board.rs:344-360`）において、数字文字を `count = count * 10 + d` で蓄積した後に `let n = if count == 0 { 1 } else { count };` と処理しているため、**`"0P"` のような先行ゼロ持駒がエラーにならず「歩 1 枚」として黙って受理される構文解析バグ**が存在する（`I31`）。
   - また、SFEN 解析契約自体は意図的に「盤面・持駒の構文デシリアライズ＋駒総数チェック」に限定されており、合成ベンチマーク用には `from_sfen_unchecked` も提供されている。
2. **局面合法性検証契約（`src/counterfactual.rs:265-320`）**:
   - `validate_cf_position(board: &Board)` には既に **(a) 初期二歩（`nifu`）**、**(b) 行き所のない駒（`is_immobile`）**、**(c) 玉枚数・駒総数** の検査が実装されている。
   - しかし本関数は `counterfactual` モジュール内部に閉じており、**`Board::from_sfen`・CLI・証明検証 API の公開入口から呼ばれていない**。さらに **(d) 非手番玉の王手放置禁止** は `validate_cf_position` にも未実装である。

### 5.2 RT 側への具体的改善提案（後方互換性を維持した 2 層分離）

| 改善項目 | 対象契約層 | 具体的な変更提案（RT 側） | 期待効果・互換性 |
| --- | --- | --- | --- |
| **RT-PROP-01**: 先行ゼロ・末尾孤立数字の構文拒否 | **SFEN 解析契約**（`Board::from_sfen`） | `from_sfen_impl` の持駒解析に `has_digits: bool` を導入し、(1) `count == 0 && d == 0`（先行ゼロ `0P`, `01P`）を `Err` で即拒否、(2) 持駒文字列末尾に駒文字を伴わない数字（例: `2`）が残った場合も `Err` で拒否する。 | すべての正当な SFEN と 100% 後方互換。`I31` 乖離を解消。 |
| **RT-PROP-02**: 独立した局面合法性検証 API の抽出・公開 | **局面合法性検証契約**（新設 `Board::validate_legal_position(&self, profile)`） | `counterfactual::validate_cf_position` の二歩・行き所のない駒・玉枚数検査を共通モジュールへ抽出し、**非手番玉の王手放置検査**（`!self.is_in_check(self.turn.opp())` 相当）を追加して公開する。 | 既存の合成ベンチマーク（`from_sfen_unchecked`）や内部テストを破壊せず、検証契約を明示分離。 |
| **RT-PROP-03**: 証明 API・`core.v1` 入口での 2 段階検証強制 | **外部証明・相互運用境界** | 独立証明検証 API（`verify_certificate` 等）および `core.v1` 相互運用アダプタでは必ず `Board::from_sfen(sfen)` → `board.validate_legal_position(CoreV1)` の順で実行し、失敗時は `INVALID (MALFORMED_HEADER_OR_SFEN)` を返す。 | `O32_C29..C32` の 4 件を解消し、`INTEROP-01` 62/62（`explicit` 1 件除く）の完全一致を達成。ゲート B 解除条件を満たす。 |

---

## 6. テスト ID 衝突整理・要求追跡・受入基準・成果物ロックの最新化

### 6.1 敵対的テストケース ID 衝突の検出と正規化ルール（`b4d88dc` 47 件 vs GMN-04 `fe41c063` 61 件）

GMN-00 `b4d88dc` のリポジトリ内マニフェスト（47 件）と GMN-04 `fe41c063` の最終監査スイート（61 件・27 変異体 100% 検出）を突合した結果、以下の **ID 衝突および差分** を検出した。Stage 2B 統合ハーネスでは必ず正規化エイリアス表を用いて二重管理を防止すること。

| 対象ケース内容 | GMN-00 `b4d88dc`（47 件）ID | GMN-04 `fe41c063`（61 件）ID | 統合運用での扱い |
| --- | --- | --- | --- |
| 空 `ATTACK_ALL`（辺 0 本・空虚真禁止） | `ADV-03D_empty_attack_all` | `ADV-01E_empty_attack_all_vacuous` | 同一欠陥カテゴリ（変異体 `M02`）。Stage 2B では双方を同値エイリアスとして照合。 |
| 非空履歴＋`positional_and_history` `claim_scope` 不整合 | `ADV-11F_nonempty_history_with_positional_scope` | （`claim_scope` 追加前ベース） | **ID 衝突**: GMN-04 側の `ADV-11F` と別ケース。`ADV-11F_SCOPE` と `ADV-11F_TRUNCATED_JSON` に明確分離して両方必須実行。 |
| 途中切断 JSON（構文エラー） | `ADV-11` 系（JSON 構文エラー） | `ADV-11F_truncated_json_input` | 同上（`ADV-11F_TRUNCATED_JSON` として必須実行）。 |
| 40 枚駒総数超過 SFEN（`BLK-03`・変異体 `M03`） | `BLK-03` 仕様規定 | `ADV-11J`（`fe41c063` 追加） | Stage 2B 受入テストへ必須編入。 |
| 非王手 `ATTACK_OR`（変異体 `M01`） | 仕様規定 | `ADV-02F`（`fe41c063` 追加） | Stage 2B 受入テストへ必須編入。 |
| `ContractA` index 0 除外境界 | `ADV-05F`（`ContractA` 除外規定） | `ADV-05F`（`open`・1 件） | `OPEN-01` 最終接続まで `non-formal/open` として隔離記録。 |

### 6.2 最新基準に基づく要求追跡・受入基準の更新要約

- **数学的裏付け（GMN-01 `169b25a`）**: `formal/KageroPhase2.lean`（Lean 4.36.0、0 `sorry` / 0 カスタム公理）により、`wpos_mono`, `histB_implies_pos`, `wpos_to_histB_inv`, `root_equiv_empty`, `thm_08_nomate_soundness`, `thm_05_hand_dominance_pos`, `thm_dag_01_counterexample`, `thm_01_path1_wins/_path2_loses` が機械証明済み。単一共通起点 9×9 GHI（`OPEN-01`）および `THM-06` は有界探索（1,769 / 458 節点）未発見のまま `[UNPROVEN]` 隔離維持。
- **検証器・変異・並列受入基準（GMN-04 `fe41c063`）**:
  - フォーマルゲート（`confirmed` 52 件）偽受入 0・全一致 + GMN-00 正本 47 件全一致。
  - 変異テスト **27/27（100.0%）検出**（Stage 2B 独立検証器の完了条件へ編入）。
  - 並列探索（1T/2T/4T/8T）受入基準 **`PAR-01`〜`06`**（作品属性と証人属性の分離）を Stage 2C/2G へ編入。
- **独立オラクル差分基準（GMN-02 `9ad2e9f`）**: Stage 2G にて `tsume.oracle.v1` / `oracle.cert.v1`（`cert_checker.py`）による小規模局面差分および `MATE_PROOF` / `BOUNDED_NO_MATE_PROOF` クロス検証を実施。
- **成果物ロック最新化**: `docs/RESEARCH_ARTIFACT_LOCK.json` を `phase2.artifact_lock.v2` へ更新し、全 4 リポジトリ最新 SHA と全関連ファイル SHA-256 を固定完了。
- **実装ロードマップ最新化**: `docs/PHASE2_IMPLEMENTATION_ROADMAP.md` および `docs/PHASE2_FREEZE_READINESS.md` を `b4d88dc` / `5faf988` / `fd690fb` 準拠へ更新完了。

---

## 7. 残存課題および実装移行可否の総合判断（主任への提出）

### 7.1 残存課題一覧（重複研究なしの未解決項目のみ）

| 優先度 | 課題 ID | 内容 | 対象ゲート / ステージ | 必要な意思決定・作業 |
| --- | --- | --- | --- | --- |
| **P0（Stage 2B 着手前必須）** | **REC-01** | `SatBound` の `proven_lb(root) >= Finite(d)` 1 手オフセット問題（GMN-01 `169b25a` 指摘） | ゲート A / **Stage 2B 着手前** | GMN-00 にて `>= Finite(d + 1)`（または `> Finite(d)`）への正本補遺裁定を実施。 |
| **P1（Stage 2B 着手前推奨）** | **REC-02** | `ADV-11F`（および `ADV-03D`/`ADV-01E`）のテストケース ID 衝突（`b4d88dc` 47 件 vs `fe41c063` 61 件） | ゲート A / **Stage 2B** | 統合ハーネスでの正規化 ID 表確定および `ADV-01E`, `ADV-02F`, `ADV-11J`（27 変異体 100% 検出セット）の編入。 |
| **P1（Stage 2B 着手前推奨）** | **REC-03** | `ADV-05F`（`OPEN-01`：`ContractA` を `kagero.cert.v1` 内部互換として残すか `UNKNOWN` 隔離とするか） | ゲート A / **Stage 2B** | GMN-00 最終裁定の明示確認（`b4d88dc` 現状維持なら `ADV-05F` の期待値を `ContractA` 契約下で確定）。 |
| **P2（ゲート B / Stage 2F 以降）** | **REC-04** | `INT-GAP-01`（RT `c3ead9d` の先行ゼロ持駒バグ＋合法性検証 API 未接続） | **ゲート B（Phase 2F+）** | §5.2 の `RT-PROP-01..03` を RT 側へ提案・反映後、`INTEROP-01` 再実測。 |
| **P2（研究継続・契約外）** | **REC-05** | `oracle.cert.v1` `UNBOUNDED_NO_MATE_PROOF` → 閉位置戦略（`positional.nomate.v1`）自動正規化器（`UNPROVEN`）、および単一共通起点 9×9 GHI（`OPEN-01`） | 契約外（将来フェーズ） | 現行 Phase 2 契約には含めず、`UNKNOWN` 隔離を維持。 |

### 7.2 実装移行可否の判断

- **Stage 2A（型・基盤：`ExactBoardKey`, `SatBound`, `VerifyBudget`）**: **移行可（承認・着手済み：`5faf988` / `fd690fb`）**。`REC-01` は `SatBound` 型の定義自体は変えず、比較条件（`>=` vs `>`）のみに影響するため Stage 2A を阻害しない。
- **Stage 2B（独立検証器・厳格パーサ）**: **条件付き移行可**。着手前に **REC-01（`SatBound` `d+1` オフセット）** の GMN-00 裁定確定、および **REC-02 / REC-03** のテストマニフェスト統合を完了することを必須条件とする。
- **Stage 2C〜2G（抽出器・CLI・統合検証）**: Stage 2B 独立検証器が **47 件＋GMN-04 61 件（`confirmed`）＋27 変異体 100% 検出**を通過した後に順次着手する。
- **ゲート B（RT 完全相互運用・Phase 2F 以降）**: **分離継続（未解除）**。`REC-04`（RT 側 `RT-PROP-01..03`）解消まで `tsume.cert.v1` は `core.v1` 適合部分集合のみ運用し、未対応項目は Fail-Closed（`UNKNOWN`）で隔離する。
