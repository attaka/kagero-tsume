# TASK-45：KT・RT 実装引渡し仕様書

- **作成日**: 2026-12-16
- **担当**: GMN-01（独立数学研究・監査責任者）
- **対象**: `mudaai.v1` / `sakui.cert.v1` 検証契約、RT `#245`（`derive_basic_nr`）および無駄合認証基盤への適用

---

## 1. `mudaai.v1` / `sakui.cert.v1` 検証契約と擬似コード

### 1.1 `mudaai.v1` 独立検証擬似コード `[証明済み契約]`
```text
function VerifyMudaaiV1(cert):
  // 1. core.v1 の基本構造検査（到達性・非循環・ExactBoardKey・全合法手）
  if VerifyCoreStructure(cert) != VALID: return INVALID

  p := { e -> 1 | e in E(cert.dag) }
  // 2. reduction_order に従って1辺ずつ逐次検査（同時適用を禁止）
  for e = (u, w) in cert.reduction_order:
    if node[u].kind not in {DEFEND_AND, DEFEND_CHOICE}: return INVALID
    if edge[e].edge_cost != 0: return INVALID
    if not VerifyFutilityWitness(cert.dag, p, u, e, edge[e].futility_witness):
      return INVALID
    p[e] := 0

  // 3. reduction_order 以外の辺に edge_cost == 0 がないことを検査
  for e in E(cert.dag):
    if edge[e].edge_cost == 0 and e not in cert.reduction_order:
      return INVALID(UNPROVEN_ZERO_COST_EDGE)

  return VALID
```

### 1.2 `sakui.cert.v1` 合成検証擬似コード `[証明済み契約]`
```text
function VerifySakuiBundle(bundle):
  // 1. ヘッダ・規則セット・起点局面・履歴一致
  AssertSameRulesetAndStart(bundle.ub_cert, bundle.lb_cert)
  U := bundle.ub_cert.proven_upper_bound
  if bundle.lb_cert.bound_plies != U - 1: return INVALID(BOUND_VIOLATION)

  if VerifyCore(bundle.ub_cert) != VALID: return INVALID
  if VerifyCore(bundle.lb_cert) != VALID: return INVALID
  if not IsMainlinePathInDag(bundle.ub_cert.dag, bundle.sakui_pv, U): return INVALID

  // 2. 本線上全攻方節点の余詰排除検査
  for each atk_ply i in {0, 2, ..., U - 1}:
    P_i := ApplyMoves(bundle.initial_sfen, bundle.initial_history_moves + sakui_pv[0..i])
    expected_hist := bundle.initial_history_moves + sakui_pv[0..i]
    for each m_alt in LegalChecks(P_i) \ {sakui_pv[i]}:
      c_alt := LookupCookCert(bundle.cook_free_proofs, i, m_alt)
      if c_alt == null: return INVALID(MISSING_COOK_PROOF)
      if c_alt.initial_history_moves != expected_hist + [m_alt]: return INVALID(HISTORY_MISMATCH)
      if c_alt.bound_plies < U - i - 1: return INVALID(BOUND_VIOLATION)
      if VerifyCore(c_alt) != VALID: return INVALID

  // 3. 末端駒余り検査
  if bundle.leftover_pieces_check.mainline_clean:
    P_end := ApplyMoves(bundle.initial_sfen, bundle.initial_history_moves + sakui_pv)
    if HasLeftoverPieces(P_end): return INVALID(LEFTOVER_PIECES)

  return VALID
```

---

## 2. 識別反例と受入テスト項目

| テストID | 対象契約 | 入力 / 変異内容 | 期待結果 |
| --- | --- | --- | --- |
| **`ACC-MU-01`** | `mudaai.v1` 同時破綻防止 | `CE-SHOGI-01`（`L*2b`, `P*2b`）の両方を `edge_cost=0` かつ `reduction_order` で逐次検証 | **`INVALID`**（2本目で `VerifyFutilityWitness` 失敗） |
| **`ACC-MU-02`** | `mudaai.v1` 攻方辺禁止 | `ATTACK_OR` 辺に `edge_cost=0` を設定 | **`INVALID`** |
| **`ACC-SK-01`** | `sakui.cert.v1` 途中余詰検知 | 3手目（`i=2`）の別王手 `alt_move` の下界証明を欠落させる | **`INVALID(MISSING_COOK_PROOF)`** |
| **`ACC-SK-02`** | `sakui.cert.v1` 履歴改ざん検知 | `c_alt.initial_history_moves` を空配列に置換 | **`INVALID(HISTORY_MISMATCH)`** |
| **`ACC-SB-01/02`** | `core.v1` `SatBound` | `BOUNDARY-SB-01` / `BOUNDARY-SB-02` | `SB-01`: `INVALID_TERMINAL` / `SB-02`: `VALID` |

---

## 3. RT `#245`（`derive_basic_nr`）および無駄合認証基盤への適用可能性

1. **RT `#245`（`edd2470`, `53d4ce9`, `082321b`）の数学的位置づけ `[実測確認済み]`**:
   - `derive_basic_nr` は df-pn `ProofDagOnly` 被覆 DAG 上で無駄合フィルタリングを行わず、基本モデルの `(n, r)` 代表手順（`n` = 手数、`r` = 駒余りなし `1` / あり `0`、玉方 `r=1` 優先・攻方 `r=0` 優先）を選択する。
   - **TASK-38 との整合**：これは正確に **Layer 1 基本モデル上の代表手順選択 $\text{SelectRep}$** であり、無余詰証明（`CookFreeAt`）を含まない点、および複数候補時の代表選択を数学的一意性と分離すべき点が TASK-38 の定義と一致する。
   - **RT `#245` への引渡し推奨事項**：`derive_basic_nr` が出力する `(n, r)` 手順に対し、ルート下界 $d = n - 1$（最短性）および本線 `CookFreeAt` 下界を `sakui.cert.v1` として外部出力できれば、KT 側検証器との相互認証が可能となる（ただし現在 RT 側に残存する `value_lower_bound` DAG 抽出未実装＝`G-05` の解消が前提）。

---

## 4. 確実性ステータス総括

- **証明済み（Lean 4 `v4.36.0` 全39定理）**: 位置/履歴ルート同値、不詰み閉戦略健全性、`SatBound` 案1閾値、価格単調性、逐次再評価合成健全性、同時縮約非合流性、作意順序独立性。
- **条件付き証明済み**: `ShogiRulesetBridge`（`ASM-BRIDGE-01..03` 前提）上の9×9実将棋適用定理群および位置ゲーム純粋攻方持駒優越単調性。
- **実測済み**: `BOUNDARY-SB-01/02`、`CE-SHOGI-01/02`、連鎖移動合 `5c4d`、看寿賞7作品のベンチマーク実測値。
- **未証明**: `G-01..G-06`（9×9合法手実装同型性、`OPEN-01`/`THM-06`、4回千日手完全接続、RT `value_lower_bound` DAG 抽出、持駒消費非単調最小SFEN）。
