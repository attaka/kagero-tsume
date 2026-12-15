# TASK-41：無駄合縮約アルゴリズムの完全仕様化

- **作成日**: 2026-12-16
- **担当**: GMN-01（独立数学研究・監査責任者）
- **固定基準**: `audit/phase2-theory`（`87653cc`）

---

## 1. 逐次再評価方式の擬似コード `[証明済み]`

```text
function SequentialFutilityReduce(G, root, candidates):
  // p[e] in {0, 1}, initialized to 1 for all edges
  p := { e -> 1 | e in E(G) }
  reduction_order := []

  for each e = (u, w) in candidates:
    // 前提: u は玉方節点 (turn(u) = DEF) かつ e は合駒辺
    // 1. 現在の価格関数 p のもとで u の局所保存条件を検査
    //    (a) 兄弟支配: ∃ w0 ∈ succ(u) \ {w} s.t. val_p(w0) >= 1 + val_p(w)
    //    (b) または再探索: ExactPrice(G, p[e:=0], u, v) == ExactPrice(G, p, u, v)
    if VerifyLocalPreservation(G, p, u, e) == FUTILE:
      p[e] := 0
      reduction_order.append(e)
    else:
      // NonFutile または Unknown は必ず 1 を維持（保守的契約）
      continue

  return (p, reduction_order)
```

---

## 2. 停止性・健全性・計算量 `[証明済み]`

1. **停止性**:
   有限 DAG において `candidates` のサイズ $m \le |E|$ は有限であり、各反復で辺コストは $\{0, 1\}$ 上を単調減少する（または不変）ため、ループは必ず $m$ 回で停止する。
2. **健全性**:
   `VerifyLocalPreservation(G, p, u, e) == FUTILE` が `thm_27_global_value_preservation` の条件 (3)（全予算 $b$ の勝利可能性保存）を保証するとき、`thm_33_global_exact_preservation` により単一ステップで全節点の `ExactPrice` が保存され、`thm_33_seq_exact_preservation` により `reduction_order` 全体を通じて $V_{p_{\text{final}}}(s) = V_{p_0}(s)$ が保証される。
3. **計算量**:
   候補辺数 $m$、局所再評価 1 回あたりのコスト $C_{\text{eval}}$ に対し、全体計算量は $O(m \cdot C_{\text{eval}})$。同一節点 $u$ で兄弟下界 $\max_{w' \neq w} (p[(u, w')] + \text{lb}_p(w'))$ を更新管理すれば、1 辺あたりの検査は $O(\text{outdeg}(u))$ に抑えられる。

---

## 3. 一括除去の安全条件・縮約集合の非一意性・極大性と最大性

1. **一括除去（Batch / Simultaneous Reduction）の安全十分条件 `[証明済み]`**:
   - **強兄弟支配条件**：各対象節点 $u$ について、除去対象集合 $R$ に含まれない保護枝 $w_0 \in \text{succ}(u) \setminus R$ が存在し、$w_0$ の部分木が $R$ 内の辺を一切経由せず $u$ の元価値以上の下界を保つこと。
   - **疎独立条件**：$R$ 内の各辺の親節点 $u_i$ について、どの $u_i$ の部分木にも他の $u_j$（$j \neq i$）が含まれないこと。
2. **縮約集合の非一意性と極大性 vs 最大性 `[証明済み / 実測済み]`**:
   - **極大安全集合（Maximal Safe Set）**：それ以上どの辺を追加しても価値が崩落する安全縮約集合。`CE-SHOGI-01`（`{L*2b}` と `{P*2b}`）や `simGame`（`thm_27_non_confluence`）が示す通り、極大安全集合は複数存在し得る。
   - **最大安全集合（Greatest / Maximum Safe Set）**：すべての安全集合を包含する唯一の集合は**一般には存在しない**。

---

## 4. ゲーム値保存と「詰将棋上の無駄合認定」の厳格分離

| 観点 | ゲーム値保存（`ExactPrice` 保存） | 詰将棋上の無駄合認定（Layer 2） |
| --- | --- | --- |
| **定義** | 辺コストを $1 \to 0$ にしても $V_p(u)$ が不変。 | 玉方の抵抗手段として意味がなく（逃げ道等で支配され）、手順から除外すべき合駒。 |
| **`CE-SHOGI-01` での扱い** | `L*2b` 単独または `P*2b` 単独なら値を保存する。 | `L*2b` も `P*2b` も玉方の最長抵抗（2手）そのものであり、**どちらも無駄合ではない**。 |
| **混同の危険** | 値保存のみを根拠に「無駄合」と認定すると、同手数合駒が並んだ局面で誤認定・同時破綻を招く。 | 詰将棋上の無駄合認定には、**非合駒枝（玉移動等）またはより長い他変化による支配**が追加で必要。 |
