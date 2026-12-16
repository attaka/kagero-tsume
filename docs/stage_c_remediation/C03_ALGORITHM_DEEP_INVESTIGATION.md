# C-03 アルゴリズム深掘り調査報告書（TT `MATE` 再利用 GHI・`verify_proof=false`・TCB 境界・Lean 対応）

- **調査対象ブランチ / 基準 RC**: `fix/stage-c-audit-remediation`（基点 RC `9c5b6bf6d669b761684af6de2a9eb8b6aee5f8b1`、検索／証明コア無変更）
- **監査参照**: [algorithm_audit.md](file:///private/tmp/kagero-stage-c-audit/algorithm_audit.md), [THEOREM_ASSUMPTION_MATRIX.md](file:///Users/ataka/kagero-tsume-stage-c-fix/THEOREM_ASSUMPTION_MATRIX.md), [PHASE2_SPEC.md](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/PHASE2_SPEC.md)
- **検証位置づけ**: 本書は調査および安全側未適用パッチ提案のみを行い、本体探索コード（`src/kagero_tsume.cpp` 探索ロジック・`src/proof/*`）および形式証明（`formal/KageroPhase2.lean`）の変更、ならびに GMN-00 正式裁定の代行は行わない。**反例未発見は一般健全性の証明ではない。**

---

## 1. TT `MATE` 再利用における GHI・履歴依存性

### 実装経路の実態
- **単一スレッド探索 (`mid`, `src/kagero_tsume.cpp:4644-4675, 4747-4777`)**:
  - `tt_.probe(pos.board_hash, pos.hand[BLACK])` が `ST_PROVEN` を返すと、`stats_.tt_hits++` として `{0, INF_PN, tt_res.dom_hand, tt_res.best_move, false}` を直ちに返す（子展開時 `:4763-4768` でも同様に `ST_PROVEN` を即時採用）。
  - 現在の探索経路 `path_` との反復検査（`:4661-4669`, `:4748-4755`）は `board_hash`・`side`・`hand_ge(anc.black_hand, cur.black_hand)` を照合するが、**過去の手順で TT に書き込まれた証明木 $\Pi_p$ の到達局面集合 $\mathrm{Reach}(\Pi_p)$ 自体は TT に保存されておらず、返却前に現在の祖先集合との交差判定を行っていない**。
- **並列探索 (`mid_worker`, `src/kagero_tsume.cpp:4023-4044`)**:
  - `tt_.probe` で `ST_PROVEN` を無条件に再利用し、`lpath` との交差判定も直接の祖先のみに限定される（同様）。
- **有界探索 (`mid_bounded` / `btt_probe`, `:3569-3608`)**:
  - `bdom_` テーブルで `epl <= pl && hand_ge(black_hand, eh)` により `ST_PROVEN` を返すが、履歴非依存の位置的優越に依存している。

### 数学的意味と `ContractB` / `ContractA` での違い
1. **空初期履歴（標準詰将棋・`PRE-05` + 連続王手）**:
   - 定理 `THM-02` / `root_equiv_empty`（`KageroPhase2.lean:1026-1028`）および `COR-REP-01` により、ルート局面が空初期履歴から開始する場合は位置ゲーム値 $\mathsf{WPos}(G, d, s)$ と `ContractB` 上の歴史付きゲーム値 $\mathsf{WHist}_B(G, d, s, [])$ が一致する。
   - この範囲に限り、純粋に位置的に存在する詰み部分木を循環なしに再構築できるため、後段の非巡回検証器（`verify_from_tt` / `IndependentVerifier`）を通過できる限り結論の健全性は回復可能である。
   - **注意**: 探索中に `ST_PROVEN` を誤った祖先文脈で一時的に返した場合でも、**`ST_PROVEN` には `hand_ge` 優越や 64bit Zobrist ハッシュ衝突（理論上の零確率でない衝突リスク）、`best_move` 欠損・不整合が混入し得る**。
2. **非空初期履歴・任意経路共有**:
   - 非空の `Rec(ρ')` を持つ途中経路では、位置的には詰みでも $\mathrm{Rec}(\rho') \cap \mathrm{Reach}(\Pi_p) \neq \emptyset$ であれば千日手禁止により無効になり得る（`THEOREM_ASSUMPTION_MATRIX.md:21, 40`）。`DfPnSolver` 本体エントリ（`solve`）は初期履歴なし（`path_.clear()` at `:2229`）のみを受ける一方、中間ノード探索では `path_` 上の祖先が非空であるため、探索器単体では `THM-03(1)` の前提を TT ルックアップ時点で直接検証していない。

---

## 2. 到達集合非交差条件の必要性と現行コードとの差異

| 要件 (`THEOREM_ASSUMPTION_MATRIX.md` M6 / `THM-03(1)`) | `DfPnSolver` TT 探索 (`mid` / `mid_worker`) | `verify_from_tt` / `verify_rec_impl` (`5015-5100`) | `IndependentVerifier` (`src/proof/verifier.cpp`) |
|---|---|---|---|
| $\mathrm{Rec}(\rho') \cap \mathrm{Reach}(\Pi_p) = \emptyset$ | **未検査**（TT エントリは 24B 固定で `Reach` 集合を保持しない） | 128-bit Bloom (`bloom_lo`, `bloom_hi`) による `bloom_may_intersect(..., active)` 検査あり（false positive は再検証へフォールバック） | **厳格検査**: DFS 上の `active` 集合および `AncUnion(v) ∩ Reach(v) = \emptyset` を全ノード・全辺で厳密検証 |
| `best_move` / 合法手 / 全応手網羅の再確認 | `ST_PROVEN` ヒット時は再展開せず信頼 | **必須再検証**: 詰方全王手・玉方全合法応手・打ち歩詰めを再生成し、未確認時は `UNKNOWN` へ降格 | **必須再検証**: 独立 `ExactBoardKey` と合法手生成のみで全辺・終端を検証 |
| 64bit Zobrist 衝突耐性 | `board_hash` (64bit) + `Hand` (28bit) で比較 | `ExactVerifyKey`（盤面完全配列＋持駒＋手番）をキー比較 | `ExactBoardKey`（98B パディングゼロ完全鍵）を全辺で厳密一致照合（`STATE_MISMATCH`） |

**結論**: 探索 `TT` 単体は `THM-03(1)` の到達集合非交差条件を強制しておらず、**証明健全性の実装上の担保は、`DfPnSolver` 側で既定有効な `verify_from_tt` と TCB である `IndependentVerifier`（Zero-Trust 分離、`PHASE2_SPEC.md` §1 AD-01）に依存している**。

---

## 3. `verify_proof=false` の全到達経路

`src/kagero_tsume.cpp` 内の全 `verify_proof` 参照箇所を網羅監査した：

| 入口 / 経路 | ファイル行番号 | `cfg.verify_proof` の値 | 未検証 `MATE` 外部返却の可能性 |
|---|---|---|---|
| CLI `--self-test` / `--bench` / `run_self_test` | `:9427-10111` | **全箇所 `true` 固定** | なし（さらに検証失敗時は `VERIFICATION_FAILED` に降格） |
| CLI `--sfen` | `:10454` | **`true` 固定** | なし |
| USI `go` | `:10303`, `:10349` | **`true` 固定**（かつ `res.verified` を出力条件で再要求） | なし |
| `tests/test_phase2c..2f.cpp` | `test_phase2c:70` 他 | `true`（`SolverConfig` 既定値 `:2069` も `true`） | なし |
| **C++ ライブラリ API `DfPnSolver::solve(pos, cfg)`** | `:2069, :2269-2291, :2311-2330, :2623` | **呼出側が `false` に変更可能** | **あり**（以下に詳細） |

### `cfg.verify_proof = false` 指定時に生じる不整合挙動（実測確認済み）
[probe_c03_ghi_and_verify.cpp](file:///Users/ataka/kagero-tsume-stage-c-fix/tools/stage_c/probe_c03_ghi_and_verify.cpp) の実行（`c03_probe.log`）により以下を実測確認した：
1. **1手詰経路（`:2247-2297`）**: `Verdict::MATE` (`0`) を返すが `res.verified == false`、`res.verified_max_plies == 0`、**`res.strict_claim == "unknown"`**（初期値のまま残存）。
2. **一般 `root.pn == 0` 経路（`:2310-2330`）**: `verify_from_tt(pos)` を完全にスキップするため、`Verdict::MATE` が返る一方で `res.verified == false`、`res.pv` 空、`res.verified_max_plies == 0`、`res.strict_claim == "unknown"`。探索中の TT 汚染や GHI 誤証明があっても `DfPnSolver::solve` 単体では遮断されない。
3. **`cfg.generate_shortest_proof = true` 併用時の不整合（`:2765-2801`）**:
   - 3手詰局面 `"7lk/7n1/6R2/6B2/9/9/9/9/9 b p 1"` で `cfg.verify_proof = false; cfg.find_shortest = true; cfg.generate_shortest_proof = true;` を実行したところ、**`res.verdict == MATE` なのに `res.verified_max_plies == 0` のため `ub_bound = std::nullopt` となり、`VALUE_UPPER_BOUND` 抽出が `UNKNOWN/MALFORMED_HEADER_OR_SFEN` で失敗し、`shortest_status = LB_ONLY`（LB(0) のみ `VALID`）を返す**（実測 `[VP_FALSE_SHORTEST]`）。
4. **`cfg.generate_proof_cert = true`（`MATE` 指定）時**: `:2623` の `if (!res.verified && cfg.verify_proof)` は `verify_proof=false` のため通過するが、後続の `MateDagExtractor::extract` → `IndependentVerifier::verify` が独立実行されるため、不正証明書が `VALID` になることは防がれる（ただし検索の `res.verdict == MATE` 自体は `UNKNOWN` へ自動降格されない）。

---

## 4. 証明書生成失敗・検証失敗・予算超過時の成功判定漏れ監査

`extract_and_verify_proof_cert`（`src/kagero_tsume.cpp:2518-2922`）の全分岐を精査した：
1. **探索非完了時（`run_mate_or_ub` `:2606-2622`, `run_lb` `:2695-2708`, `NO_MATE` `:2824-2840`）**:
   - `NO_MATE` / `UNKNOWN`（`EXTERNAL_STOP` / `TIME_LIMIT` / `NODE_LIMIT` / `DEPTH_LIMIT`）時にそれぞれ適切な `VerificationFailureKind` と `VerificationStatus::UNKNOWN` を設定し `return false`。`VALID` への昇格経路なし。
   - 注記: `run_lb` `:2695` は `res.verdict == Verdict::UNKNOWN` でも明示的な `cfg.proof_bound_plies` または `cfg.generate_shortest_proof` 指定があれば独立下界抽出を試みる設計だが、下界抽出自体が `LowerBoundDagExtractor` → `IndependentVerifier::verify` を必須通過するため、`bound_plies` 未達時は `FAILED/UNKNOWN` で遮断される。
2. **抽出ステータス分離（`RULING-06` `:2642-2647, :2721-2726, :2863-2868`）**:
   - `ext.status != ExtractionStatus::EXTRACTED || !ext.cert.has_value()` を要求し、失敗・予算枯渇時は無条件に `VerificationStatus::UNKNOWN` で `return false`。
3. **独立検証器・JSON 変換・保存失敗（`:2648-2677, :2727-2756, :2869-2898`）**:
   - `IndependentVerifier::verify` が `VALID` 以外のすべてを遮断。
   - `ProofStore::certificate_to_json` の `std::nullopt` 時は `INVALID / UNSUPPORTED_PROFILE`。
   - `ProofStore::save_json_atomic` 失敗時は `UNKNOWN / VERIFY_EXTERNAL_STOP` で `out_saved = false`。
4. **最短性統合（`:2765-2801`）**:
   - `ub_ok && lb_ok` の両立時のみ `ShortestProofIntegrator::integrate` を呼び、それ以外は `UB_ONLY` / `LB_ONLY` / `UNDETERMINED_VERIFICATION_FAILED` に倒れる。`probe_c03_ghi_and_verify` により `BUDGET_EXTRACT`, `BUDGET_VERIFY`, `EXT_STOP`, `STRICT_HINT_MATE`, `SAVE_FAIL` 全件の fail-closed を実測確認した。

---

## 5. 探索器と独立証明検証器の責任境界（`AD-01`）

- **`DfPnSolver`（非 TCB・候補探索／ヒント生成）**: 探索速度のため `TT`/`BoundedTT`/`hand_ge` 優越/段階合駒/無駄合スキップを使用。既定値 `verify_proof = true` 下では返却前にも `verify_from_tt` により内部検証を行うが、**公式の数学的証明保証の境界は `DfPnSolver` ではなく `IndependentVerifier` である**。
- **`IndependentVerifier`（TCB コア、`src/proof/verifier.cpp`）**: `DfPnSolver`・`TT` を一切 `include` せず、`ExactBoardKey`（盤面＋両者持駒＋手番）、`generate_legal_checks`/`generate_legal_evasions`、厳格 JSON、非循環 `AncUnion`／経路依存 `Dep(v)`／`SatBound` のみから独立に `VALID` / `INVALID` / `UNKNOWN` を判定する。
- **現状のリスク境界**: もし外部呼出側が C++ API で `cfg.verify_proof = false` と `generate_proof_cert = false` を同時に指定した場合に限り、TCB を一切通らない未検証の `Verdict::MATE` が返却され得る。

---

## 6. 最小反例探索結果

`probe_c03_ghi_and_verify` により空初期履歴 6 局面・予算/障害 5 条件・TT 汚染 1 条件を実測検証した（`c03_probe.log`、`assertions_checked=39`）：
- 空初期履歴の合法局面において `verify_proof = true`（既定）または `IndependentVerifier` が誤った `MATE` / `NO_MATE` を返却する反例は**発見されなかった**。
- 一方、C++ API で意図的に `ST_PROVEN` を TT に事前注入するテスト（`test_verification_failure_downgrade_regression`）では `verify_proof = true` が `UNKNOWN (VERIFICATION_FAILED)` へ降格する一方、`cfg.verify_proof = false` は探索結果を検証せず `Verdict::MATE` (`strict_claim="unknown"`) を返し、`generate_shortest_proof = true` 併用時は `MALFORMED_HEADER_OR_SFEN` / `LB_ONLY` を誘発することを再現した。

> **重要**: **空初期履歴・有限試行数での反例未発見は、TT GHI や C++ 実装の一般的健全性証明ではない**（`THM-03(1)` の TT 到達集合条件未実装および 64bit Zobrist 非衝突性の形式的未証明というギャップは残存する）。

---

## 7. Lean 4 定理仮定（`formal/KageroPhase2.lean`）と C++ 実装の対応表

| Lean 定理・定義 (`formal/KageroPhase2.lean`) | Lean 側の明示的仮定 | C++ 実装での対応状況 | 乖離・未検証ギャップ |
|---|---|---|---|
| `ShogiRulesetBridge.toGame` (`:1002-1015`) | 抽象型 `State`, `Move`, `legalChecks`, `legalEvasions`, `applyMove` が実将棋規則に一致 | `ExactBoardKey` + `src/proof/verifier.cpp` 合法手生成 (`generate_legal_checks`, `generate_legal_evasions`, `apply_move`) | 盤面配列・駒種表現から `ShogiRulesetBridge` への機械検証済み refinement（対応証明）は存在しない（`AGY-12` 分離対象） |
| `thm_40_bridge_root_equiv` (`:1026-1028`) | 初期履歴が空 (`[]`) かつ `ContractB` 準拠 | CLI/USI `solve()` 入口は常に空履歴。証明書検証は `initial_history_moves` が非空なら `CONDITIONAL_ON_INITIAL_HISTORY` に限定 (`CORE_V1` は `UNKNOWN`) | 探索中間ノード（非空 `path_`）での TT `ST_PROVEN` 再利用時に `Rec ∩ Reach = ∅` の形式検証なし（`C-03` 本質ギャップ） |
| `thm_40_bridge_hand_dominance_pos` (`:1050-1054`) | `ShogiHandDominates B le`（手番一致・王手保存・詰方手／玉方応手の単調保存）を仮定として外挿 | `PRE-03a`（駒数保存）＋単玉・実駒数制限下で `hand_ge` 比較。ただし無効 `PRE-03b`（盤外駒自由）では双方向不等式が必須 (`matrix:39,42`) | 実際の `verifier.cpp` の全合法手生成が `ShogiHandDominates` を満たすこと自体は Lean 上で未証明（仮定入力）。`parse_sfen_checked` が盤外駒なし・駒数保存を強制することで前提領域を限定 |
| `thm_40_bridge_satbound_sound` (`:1030-1033`) | `ValidLBTree B.toGame true [] t`（空履歴上の正当木） | `IndependentVerifier::verify` + `SatBound` (`src/proof/sat_bound.hpp`) + `classify_shortest_bounds` | 有向 DAG (`Indegree >= 1`) 上の `Dep(v)` 計算と Lean 木帰納法との同値性の完全機械化は未完了（`RULING-05` 23ケース + テストで経験的に整合） |
| `thm_40_bridge_nomate_sound` (`:1035-1037`) | `IsClosedDefenderSet B.toGame S`（閉じている防御不変集合） | `NoMateDagExtractor` + `IndependentVerifier`（`BOUND_EXHAUSTED`/`REPETITION` 禁止、`ATTACK_ALL`/`DEFEND_CHOICE`/`NO_CHECKS` のみ許可） | 閉包集合の全網羅性が実将棋合法手関数の一致に依存（オラクル差分・35変異で経験的検証、形式的 refinement 未完了） |

---

## 8. 安全側の最小修正パッチ（未適用）

GMN-00 が `C-03` でソフトガード追加を採択する場合に備えた最小限の防御パッチを以下に保管している（本ブランチでは未適用）：

- **パッチファイル**: [c03_minimal_safe_guard.patch](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/patches/c03_minimal_safe_guard.patch)
- **内容**:
  1. `cfg.verify_proof == false` で `Verdict::MATE` を返す場合、`res.strict_claim` を初期値 `"unknown"` のままにせず明示的な **`"unverified_search_only"`** に設定。
  2. `run_mate_or_ub` にて `CertificateKind::VALUE_UPPER_BOUND` かつ `!bound_plies.has_value()` の場合に早期に `VerificationStatus::UNKNOWN` へ fail-closed し、`verify_proof=false` + `generate_shortest_proof=true` 併用時の `MALFORMED_HEADER_OR_SFEN` / `LB_ONLY` 誤誘発を遮断。
- **適用可否確認**: `git apply --check docs/stage_c_remediation/patches/c03_minimal_safe_guard.patch` は終了コード `0` を確認済み。
