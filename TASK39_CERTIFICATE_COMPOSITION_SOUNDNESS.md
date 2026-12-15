# TASK-39：証明書の合成健全性

- **作成日**: 2026-12-16
- **担当**: GMN-01（独立数学研究・監査責任者）
- **対象**: `kagero.cert.v1`（`core.v1`）、`mudaai.v1`、`sakui.cert.v1` の合成健全性と共通認証契約

---

## 1. 3種証明書の合成健全性

単一の証明書だけでなく、複数の証明書を組み合わせて「最短詰み確定（$M^* = U$）」「無余詰作意認証」「無駄合縮約下での手数同値」を主張する場合、各証明書が単独で `VALID` であるだけでは不十分であり、**合成境界（Composition Boundary）での一致検査**が必須となる。

---

## 2. 証明書間の一致条件（局面・規則・履歴・手数）

合成検証器（Composite Verifier）が証明書束 $(C_1, \dots, C_m)$ を結合する際に検査すべき必須一致条件：

1. **規則セット一致（Ruleset Consistency）**:
   `king_mode`, `history_contract`, `uchifuzume`, `defender_hand_mode` が全証明書で完全一致すること。特に `mudaai_mode` については、`core.v1`（`none_base_model`）と `mudaai.v1`（`sound_futility_v1`）を混在させる場合、`thm_33_seq_exact_preservation` による値同値証跡が検証済みであること。
2. **起点局面・履歴一致（Position & History Consistency）**:
   - ルート対（本線 `mate/value_upper_bound` と下界 `value_lower_bound`）では、`initial_sfen` と `initial_history_moves`、および `attacker` が完全一致すること。
   - 本線途中の余詰排除証明書 $C_{\text{cook}}(2i, m')$ については、その `initial_sfen` が親証明書の `initial_sfen` と一致し、かつ `initial_history_moves` が親証明書の `initial_history_moves` に本線手列 $(m^*_1, \dots, m^*_{2i}, m')$ を連結した列と**完全一致**すること（履歴引き継ぎの厳密検査）。
3. **手数整合（Ply Consistency）**:
   - 最短性確定：$C_{\text{ub}}$ の主張上界 $U$（奇数）と $C_{\text{lb}}$ の `bound_plies` $d$ について、$d = U - 1$ であること。
   - 途中余詰排除：深さ $2i$ の代替手 $m'$ に対する下界証明書は `bound_plies >= U - 2i - 1` であること。

---

## 3. 独立検証器の最小検証義務・計算量・信頼基盤（TCB）

| 構成要素 | 最小検証義務 | 計算量（DAG 頂点数 $V$, 辺数 $E$） | TCB に含まれる要素 |
| --- | --- | --- | --- |
| **`core.v1`（Stage 2B 実装済み）** | 到達性、非循環（`no_mate` 除く）、`ExactBoardKey` 一致、全合法手一致、`¬IsMated`、`AncUnion`、`Dep(v)`、`SatBound` | $O(V + E)$（`AncUnion` / `Dep(v)` の集合伝播を含め予算上限付き） | SFEN パーサ、`ExactBoardKey`、合法手生成器、DAG 検査器 |
| **`mudaai.v1`（Phase 3+）** | 上記に加え、`reduction_order` に沿った各辺の `futility_witness` 逐次検証 | $O(V + E + \sum \|W_k\|)$（証跡サイズに線形） | `core.v1` TCB ＋ 局所価格比較器 |
| **`sakui.cert.v1`（Layer 2）** | 本線 `sakui_pv` の追跡、各証明書間の規則・履歴・手数一致検査、末端持駒検査 | $O(U \cdot \text{Cost}(\text{core.v1}))$ | `core.v1` TCB ＋ 合成ヘッダ検査器 |

---

## 4. KT・RT・`tsume-lab` 共通認証契約提案

1. **単一仕様・単一交換形式**：KT・RT はいずれも `tsume.cert.v1`（`core.v1`）を基準交換形式とし、`tsume-lab` が合成検証器（または KT Stage 2B `verifier` の CLI ラッパ）を呼び出して全証明書の正当性を統一判定する。
2. **プロファイル宣言の強制**：`mudaai.v1` や `sakui.cert.v1` を利用する場合も、基本モデルの `core.v1` 証明書を常に基準として併記または変換可能に保ち、未知プロファイルはすべて `UNKNOWN(UNSUPPORTED_PROFILE)` として安全に隔離する。
