# TASK-71：`OBL-CERT-RUNTIME` 実行時健全性保証（Stage 2D `f7d0236` / Stage 2E `d352ab7` 独立数学監査）

- **監査対象**:
  - Stage 2D `f7d0236`: `src/proof/extractor_lb.hpp`, `src/proof/extractor_lb.cpp`（`LowerBoundDagExtractor`, `ShortestProofIntegrator`）
  - Stage 2E `d352ab7`: `src/proof/extractor_nomate.hpp`, `src/proof/extractor_nomate.cpp`（`NoMateDagExtractor`）, `src/proof/verifier.cpp`（`IndependentVerifier::verify`）
  - Lean 4 モデル: `formal/KageroPhase2.lean`（`thm_71_shortest_from_ub_lb`, `thm_71_fail_closed_gate`, `thm_17_*`, `thm_08_*`, `thm_64_*`, `thm_69_*`）
- **監査原則**: 探索器（Solver）および抽出器（Extractor）の健全性を無条件に仮定せず、**独立検証器（`IndependentVerifier::verify`）のみを信頼境界（TCB）**として誤証明排除の成立条件を明確化する。

---

## 1. 証明書種別ごとの実行時受理条件（`IndependentVerifier::verify`）

| 検査項目 | `MATE` / `VALUE_UPPER_BOUND` | `VALUE_LOWER_BOUND` | `NO_MATE` | 実装箇所 (`d352ab7:verifier.cpp`) |
|---|---|---|---|---|
| **許可ノード種別** | `MATED`, `ATTACK_OR`, `DEFEND_AND` | `ATTACK_ALL`, `DEFEND_CHOICE`, `NO_CHECKS`, `REPETITION`, `BOUND_EXHAUSTED` | `ATTACK_ALL`, `DEFEND_CHOICE`, `NO_CHECKS` | `is_node_kind_allowed` (L348-367) |
| **ルート・履歴一致** | `parse_sfen_checked` + `initial_history_moves` 全合法性 + 非終端 + 履歴契約（`CONTRACT_A`/`B`） | 左に同じ（ただし `P_0 ∈ initial_rec` は `REPETITION` ルートのみ許可） | 左に同じ | Step 4c (L441-516) |
| **状態整合性** | 任意合流辺の `apply_move` 結果が `node_state[v]` と一致（`STATE_MISMATCH` 排除） | 左に同じ | 左に同じ（閉路合流辺含む） | Step 4d (L552-565) |
| **循環排除** | **非循環必須**（3色 DFS `color == 1` で `CYCLE_DETECTED`） | **非循環必須**（同左） | **循環許可**（閉じた受方防衛戦略グラフ `IsClosedDefenderSet`） | `is_acyclic_certificate` (L369-371, 566) |
| **合法応手・王手完全列挙** | `ATTACK_OR`: 1合法王手<br>`DEFEND_AND`: 重複なし全合法応手 (`seen.size() == legal.size()`)<br>`MATED`: 被王手かつ合法応手 0 | `ATTACK_ALL`: `edges >= 1`（空虚防止）かつ重複なし全合法王手<br>`DEFEND_CHOICE`: 被王手かつ 1 合法応手<br>`NO_CHECKS`: 合法王手 0<br>`BOUND_EXHAUSTED`: 攻方手番または `is_in_check && !evasions.empty()`（`¬IsMated`） | `ATTACK_ALL`: `edges >= 1` かつ重複なし全合法王手<br>`DEFEND_CHOICE`: 被王手かつ 1 合法応手<br>`NO_CHECKS`: 合法王手 0 | Step 4e (L587-739) |
| **GHI 依存条件** | `CONTRACT_B && hist.empty()` で全ノード一意なら無条件、それ以外は `AncUnion` 伝播で `HISTORY_REVISIT` 排除 | 葉からボトムアップに `dep[u]` を収集し、`!dep[u].empty()` なら `path_dependent == true` かつ `in_degree[u] <= 1` を強制（`PATH_DEPENDENT_SHARING`）、さらに経路 DFS で全 `REPETITION` 葉の `Rec(pi)` 在籍を検査 | 不要（`IsClosedDefenderSet` は履歴非依存：`thm_08_nomate_hist_soundness`） | Step 4f (L750-949) |
| **到達不能ノード排除** | `color[i] != 2` で `UNREACHABLE_NODE` | 左に同じ | 左に同じ | L742-747 |

---

## 2. 上下界合成による最短性保証（`ShortestProofIntegrator`）

`f7d0236:extractor_lb.cpp:478-582` における `ShortestProofIntegrator::integrate` の監査結果：

1. **独立検証・ヘッダ互換性 (`headers_compatible`, L450-469)**:
   - `ub_cert`（`MATE` または `VALUE_UPPER_BOUND`）と `lb_cert`（`VALUE_LOWER_BOUND`）をそれぞれ `IndependentVerifier::verify` で独立検証する。
   - `ruleset`, `attacker`, `claim_scope`, `initial_history_moves`, および `parse_sfen_checked` 後の `ExactBoardKey` 一致を検証する。
2. **矛盾検出 (`REJECTED_CONTRADICTION`)**:
   - `!lb.is_finite() || lb.value() > ub` の場合、最短認定を行わず `REJECTED_CONTRADICTION` で拒否する（L565-568）。
3. **最短性認定条件（L571）**:
   - `lb == ub` または `(ub >= 1 && (ub % 2) == 1 && lb == ub - 1)` のとき `SHORTEST_CERTIFIED`。
   - Lean 形式化 `thm_71_shortest_from_ub_lb` により、`WPos G U root` かつ `¬ WPos G (U - 1) root` であれば `ShortestPos G root U` が無条件で従う（`[証明済み]`）。奇数手数 `U` で `L = U - 1`（偶数）が棄却されれば、1手短い偶数手詰みは `turn root = atk` のため存在し得ず `L = U - 1` で十分。

---

## 3. タイムアウト・予算枯渇・生成失敗時の Fail-Closed 性

1. **抽出器側（`LowerBoundDagExtractor` / `NoMateDagExtractor`）**:
   - `check_budget`（`external_stop`, `force_deadline_expired`, `max_time_ms`, `max_nodes`, `max_edges`, `max_depth`）超過時は即座に `aborted = true` を返し、`res.status = VerificationStatus::UNKNOWN` かつ `res.cert = std::nullopt` とする（Fail-Closed）。
   - `extractor_nomate.cpp:306-309` では子ノード構築中断時に `visiting_.erase(st)` および `pending_commits_.resize(pending_cp)` を行い、不完全ノードの確定を防ぐ。
2. **検証器側（`BudgetTracker`, `verifier.cpp:299-345`）**:
   - あらゆるノード訪問・メモリ加算・履歴伝播ステップで `BudgetTracker` を検査し、超過時は `VerificationStatus::UNKNOWN`（`VERIFY_TIME_LIMIT` / `VERIFY_NODE_LIMIT` / `VERIFY_MEMORY_LIMIT` / `VERIFY_EXTERNAL_STOP`）を返して `VALID` を絶対に返さない（`thm_71_fail_closed_gate`、`[証明済み]`）。
3. **残存する実装上の検証課題（`[仮定依存]` / `[構文対応]`）**:
   - `parse_certificate_json` 側の JSON 構文・サイズ上限超過が同様に `UNKNOWN`/`INVALID` へ倒れることは `verify_certificate_json` の結合テスト対象（`test_phase2d.cpp`, `test_phase2e.cpp`）。
   - `BOUND_EXHAUSTED` の `¬IsMated` 検査（`verifier.cpp:667-673`）は `st.turn != atk` のとき `is_in_check && !legal_evasions.empty()` を強制しており、`SatBound` 案1（`guardNotMated = true`）と一致している（`[構文対応]`）。
