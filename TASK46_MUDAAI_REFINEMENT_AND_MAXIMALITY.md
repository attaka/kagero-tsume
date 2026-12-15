# TASK-46：無駄合縮約理論の最終厳密化

- **作成日**: 2026-12-16
- **担当**: GMN-01（独立数学研究・監査責任者）
- **Lean 検証**: `formal/KageroPhase2.lean`（`Task46MudaaiRefinement`）

---

## 1. 極大元・最大元・最大要素数集合の厳密区別 `[証明済み]`

候補辺集合 $C \subseteq E(G)$ 上で定義される安全縮約集合 $R \subseteq C$（すなわち $p_R$ がルート $s_0$ の `ExactPrice` を保存する縮約）の半順序族 $(\mathcal{S}(C), \subseteq)$ について、以下の 3 概念は厳密に異なる：

| 概念 | Lean 定義・数学的定義 | 存在性・一意性（`simGame` 検証） |
| --- | --- | --- |
| **極大安全集合（Maximal Safe Set）** | `IsMaximalSafeOn`：それ以上 $C$ 内のどの辺も追加縮約できない安全集合（$\forall R' \supsetneq R,\, R' \notin \mathcal{S}(C)$）。 | **存在するが一意ではない**。`thm_46_zero1_maximal`（$\{(1,3)\}$）と `thm_46_zero2_maximal`（$\{(2,3)\}$）の 2 つが極大元。 |
| **最大元（Greatest / Maximum Safe Set）** | `IsGreatestSafeOn`：すべての安全集合を包含する唯一の安全集合（$\forall R' \in \mathcal{S}(C),\, R' \subseteq R$）。 | **一般には存在しない**。`thm_46_no_greatest_safe_set` により `simGame` で非存在を機械証明済み。 |
| **最大要素数集合（Maximum-Cardinality Safe Set）** | $|R| = \max_{R' \in \mathcal{S}(C)} |R'|$ を満たす安全集合。 | **存在するが一意ではない**。`simGame` では $|\{(1,3)\}| = |\{(2,3)\}| = 1$ の両方が最大要素数集合。 |

### TASK-41 および関連 Lean 定理の再監査結果
- TASK-41 の記述（「極大安全集合は複数存在し得る」「最大安全集合は一般には存在しない」）は Lean 4 で `IsMaximalSafeOn` / `IsGreatestSafeOn` として厳密化され、`thm_46_zero1_maximal`, `thm_46_zero2_maximal`, `thm_46_no_greatest_safe_set` により無矛盾に裏付けられた。
- さらに、候補集合 $C$ を明示しない場合、到達不能辺や支配された枝の内部辺を自由に 0 化できるため、極大性の議論は必ず**候補辺集合 $C$（例：玉方合駒辺）への相対化**が必要であることが判明した（`IsSafeReductionOn G C` へ反映）。

---

## 2. 逐次縮約の 4 性質の分離 `[証明済み]`

| 性質 | 成立・非成立 | 根拠 |
| --- | --- | --- |
| **停止性** | **常に成立** | 有限候補列 `candidates`（サイズ $m \le |E|$）に対する 1 パス単調減少反復のため必ず $m$ ステップで停止（TASK-41 §2）。 |
| **値保存性** | **局所保存下で常に成立** | 各ステップが `VerifyLocalPreservation` を満たせば、`thm_33_seq_exact_preservation` により任意の順序で初期 `ExactPrice` を保存。 |
| **順序独立性（集合の一意性）** | **一般には不成立** | `simGame`（`thm_27_non_confluence`）および `CE-SHOGI-01`（`{L*2b}` vs `{P*2b}`）で、候補列の並び順により最終縮約集合が分岐。 |
| **結果の再現性** | **決定論的順序固定で成立** | `candidates` の列挙順序（例：USI 辞書順・`ExactBoardKey` 昇順）と `VerifyLocalPreservation` を固定すれば、出力 $(p, \text{reduction\_order})$ は一意に再現可能。 |

---

## 3. 縮約順序に依存しない無駄合認定条件の存在可能性 `[証明済み]`

縮約順序に依存せず、**どの安全縮約 $p' \le p_0$ の上から追加縮約しても必ず `ExactPrice` を保存する十分条件**が存在する（`thm_46_order_indep_futility_preservation`）：

1. **条件 1（非詰み玉方節点）**：`G.turn u = Turn.def` かつ `G.isMated u = false`。
2. **条件 2（非循環・非影響保護兄弟）**：$w_0 \in \text{succ}(u) \setminus \{w\}$ について、任意の $q \in \text{succ}(u) \setminus \{w\}$ の部分木が $(u, w)$ を経由しない（DAG 性により自動成立）。
3. **条件 3（全縮約価格下の支配）**：すべての $p' \le p_0$ に対して $p'(u, w) \le p'(u, w_0)$ かつ「$w_0$ で予算 $b$ 勝利 $\implies$ $w$ で予算 $b$ 勝利」（すなわち $\text{val}_{p'}(w_0) \ge \text{val}_{p'}(w)$）が成立すること。

**実用的含意**：典型的な「非合駒枝（玉移動・逆王手なし取手等）による厳格支配」、すなわち $w_0$ の部分木が縮約対象候補 $C$ の辺を一切含まず $\text{val}_{p_0}(w_0) \ge 1 + \text{val}_{p_0}(w)$（あるいは同値）を満たす場合、$(u, w)$ の縮約可否は他のどの合駒縮約順序にも依存しない。逆に、同手数合駒同士（`CE-SHOGI-01` の `L*2b` と `P*2b`）はこの条件を満たさず、順序依存領域として逐次再評価（`mudaai.v1`）が必須となる。
