# TASK-22: Stage 2B〜2G 独立数学監査計画および Stage 2A 指摘追跡台帳

- **作成担当**: GMN-01
- **現状確認**: `feat/phase2b-independent-verifier` ブランチに `src/proof/verifier.hpp`（新規）が着手された段階。Stage 2B の本体（`verifier.cpp`・単体テスト）の完了に合わせて各段階の監査を実施する。

---

## 1. Stage 2A 指摘事項（P2/P3）の追跡台帳

| ID | 重要度 | 発見段階 | 指摘内容 | 追跡対象段階 | 状態 |
|---|---|---|---|---|---|
| **AUD-2A-01** | **P2**（P0 ゲート連動） | Stage 2A | `BOUND_EXHAUSTED` 葉の `turn == DEF ⇒ Legal_def(P) ≠ ∅`（$\neg\mathrm{IsMated}(P)$）検査の必須実装（TASK-17 / TASK-21 裁定案 1 の成立条件） | Stage 2B / 2D | **OPEN（Stage 2B 必須確認）** |
| **AUD-2A-02** | **P3** | Stage 2A | 外部証明書 JSON デシリアライズ後の `ExactBoardKey::is_normalized()` 明示検証 | Stage 2B | **OPEN** |
| **AUD-2A-03** | **P3** | Stage 2A | `is_square_attacked_naive`（`types.hpp`）と本格 `MoveGen`（`rules::is_in_check`）の整合性検証テスト追加 | Stage 2B | **OPEN** |

---

## 2. Stage 2B〜2G 段階別 P0 必須監査ゲート

### Stage 2B：独立検証器コア（`verifier.hpp` / `verifier.cpp`）
1. **SFEN・初期履歴 5 条件**: `initial_history_moves` の一般将棋合法性・途中非終端・接頭辞内千日手禁止・終端一致（`ExactBoardKey`）。
2. **`MateCertificate` / `ValueUpperBound`**: 非循環（`CYCLE_DETECTED`）、`DEFEND_AND` 全合法応手一致（`Legal_def != ∅`）、契約別 `AncUnion` による `HISTORY_REVISIT` 検査。
3. **`BOUND_EXHAUSTED` 非詰み検査（AUD-2A-01）**: `turn == DEF` で `Legal_def(P) == ∅` なら必ず `INVALID(INVALID_TERMINAL)`。`BOUNDARY-SB-01` を拒絶し `BOUNDARY-SB-02` を受理すること。
4. **`ATTACK_ALL` 空虚真排除**: `edges.size() == 0` を `INVALID(MISSING_BRANCH)` として拒否。
5. **`SatBound` オーバーフロー**: `sat_add1` オーバーフロー時に `UNKNOWN(VERIFY_BOUND_OVERFLOW)` を即返却。
6. **JSON 評価順序と未知フィールド禁止**: `CERTIFICATE_FORMAT.md` §2 の 4 段階順序遵守。

### Stage 2C：証明ビルダー（`ProofBuilder`）
1. 探索からの抽出 DAG が `ExactBoardKey` 一意性（または `path_dependent` 分離）を壊さないこと。
2. `hand_ge` 等の探索上閉路枝刈りを `REPETITION` 葉へ混入させないこと（`ADV-06C`）。

### Stage 2D：有界不詰み証明（`ValueLowerBound`）
1. `Dep(v)` 算出と `path_dependent` 整合、$\mathrm{Dep}(v) \neq \emptyset$ 節点の共有禁止（`PATH_DEPENDENT_SHARING`）。
2. `REPETITION` 到達時の `P ∈ Rec(π)` 直接検証。
3. `proven_lb(root) >= Finite(d)` の整合性（`BOUNDARY-SB-01`/`02` 通過）。

### Stage 2E：無制限不詰み証明（`NoMateCertificate`）
1. `initial_history_moves == []` 必須、および `MATED`/`BOUND_EXHAUSTED`/`REPETITION` の全面禁止（`FORBIDDEN_NODE_KIND`）。
2. 閉じた位置不変戦略グラフ（THM-08）の循環許容下での全流入 `STATE_MISMATCH` 検査。

### Stage 2F：TT 再利用および外部相互運用（`tsume.cert.v1`）
1. M1〜M8 / N1〜N6 / L1〜L6 の TT 再利用契約（`TT_REUSE_FINAL_AUDIT.md`）の遵守。
2. 未対応プロファイル（`dual_king`, `explicit`, `contract_a`）に対する `UNKNOWN(UNSUPPORTED_PROFILE)` 返却。

### Stage 2G：並列探索整合・最終凍結
1. 並列探索（1T〜8T）下での証明生成の決定性・健全性（TT 競合による部分 DAG 破損がないこと）。
2. 全敵対的テスト（`ADV-01`〜`12` + `BOUNDARY-SB-01`/`02`）および独立オラクル差分テストの 100% 通過。
