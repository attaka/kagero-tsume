# TASK-34：作意・完全性認証定理の構築

- **作成日**: 2026-12-16
- **担当**: GMN-01（独立数学研究・監査責任者）
- **機械検証基盤**: `formal/KageroPhase2.lean`（`thm_34_shortest_pos_unique`, `thm_34_cook_free_unique_move`, `thm_34_order_independent_sakui_cert`）

---

## 1. Layer 1 / Layer 2 主要概念の関係整理

基本モデル（Layer 1）の最短強制詰み手数 $M^*(P_0)$ 上で、作品規範（Layer 2）の各概念は以下の依存関係で結ばれる：

1. **最短詰み（Shortest Mate）**: $M^*(P_0) = U < \infty$ を達成する攻方・玉方の主経路 $\pi^*$。`thm_34_shortest_pos_unique` により $U$ は一意に定まる。
2. **玉方最長抵抗（Defender Max Resistance）**: $\pi^*$ 上の各玉方節点 $P_{2i+1}$ で $\arg\max$ をとる応手。これが最短詰み $U$ の下界（$\ge U$）を支える。
3. **無駄合（Futile Interposition）**: 玉方最長抵抗を変化させない合駒枝（TASK-27/33）。**基本モデル（Layer 1）の $M^*(P_0)$ 自体は変えない**が、Layer 2 の「無駄合を除いた作意長・手順の簡潔性」評価に影響する。
4. **余詰（Cook）と非限定（Non-uniqueness）**: 作意本線上の攻方節点 $P_{2i}$ において、作意手 $m^*_{2i+1}$ 以外に残り手数 $U - 2i$ 以下で詰む王手が存在すること（`CookFreeAt` の否定）。`thm_34_cook_free_unique_move` により、**ある攻方節点で `CookFreeAt` が成立すれば、その節点の作意手は数学的に一意に定まる**。
5. **変化別詰（Variation Mate）と駒余り（Leftover Pieces）**: 玉方が最長抵抗以外（変化）を指した部分木における別詰み（変化別詰）および末端持駒残存（駒余り）。これらは Layer 1 の勝敗・最短手数 $M^*(P_0)$ とは独立であり、Layer 2 の作品適格性述語として別途評価される。

---

## 2. 作意本線・必要変化を含む完全性認証の必要十分条件

与えられた作意候補手順 $\pi^* = (m^*_1, m^*_2, \dots, m^*_U)$（および作意分岐ツリー $\mathcal{T}_{\text{sakui}}$）が、**「基本モデルの意味で最短かつ無余詰の作意手順である」** ことを認証するための必要十分条件は、以下の4条件の連言で与えられる：

1. **上界・詰み成立条件（作意本線 + 全合法玉方変化の詰み）**:
   $\pi^*$ を主経路に含む有効な `value_upper_bound`（または `mate`）証明書が存在し、ルート上界 $h(P_0) \le U$ を満たす（これにより作意本線だけでなく、全合法応手の変化が $U$ 手以内に詰むことが保証される）。
2. **下界・最短性条件（玉方最長抵抗）**:
   ルート $P_0$ に対して `bound_plies = U - 1` の有効な `value_lower_bound` 証明書が存在する（$U = 1$ のときは自明に $M^*(P_0) \ge 1$）。(1) と合わせて **$M^*(P_0) = U$** が確定する。
3. **作意本線上・全攻方節点での無余詰条件（`CookFreeAt`）**:
   作意本線上の**すべての攻方節点 $P_{2i}$（$0 \le 2i < U$、履歴 $\text{hist}_{2i}$）** において、作意手 $m^*_{2i+1}$ 以外のすべての合法王手 $m' \in \text{LegalChecks}(P_{2i}) \setminus \{m^*_{2i+1}\}$ に対し、子局面 $\text{apply}(P_{2i}, m')$（履歴 $P_{2i} :: \text{hist}_{2i}$）が残り許容手数 $U - 2i - 1$ 以内で詰まないこと（すなわち **`bound_plies = U - 2i - 1` の `value_lower_bound` 証明書が存在すること**；例：初手余詰なら $d = U - 1$ の不詰み下界、すなわち代替手初手込みで $U$ 手以内の詰み不在）。
4. **変化長手数・駒余り条件（Layer 2 作品規範）**:
   $\pi^*$ の末端で $\neg \text{HasLeftoverPieces}(P_U)$ が成立すること（および必要に応じ、各変化末端の駒余り・手数検査）。

*(注)*：上記条件 (1)〜(3) は作意本線上の余詰不在を保証するが、**玉方の変化応手先（本線外）における変化別詰の不在**まで要求する場合は、条件 (3) を「作意本線上の攻方節点」から「変化部分木を含む全攻方節点」へ拡張する必要がある。

---

## 3. 集合値意味論に基づく候補集合と代表手順の分離

- **作意候補集合 $\mathcal{S}(P_0)$**: 条件 (1)〜(4) を満たす手順 $\pi^*$ 全体の集合。玉方最長抵抗が複数存在する（変同）場合や、変化評価の閾値により複数候補が残る場合、$|\mathcal{S}(P_0)| \ge 2$ となる。
- **代表手順選択関数 $\text{SelectRep}(\mathcal{S}(P_0))$**: 集合 $\mathcal{S}(P_0)$ から単一の手順を取り出す決定論的射影（例：駒余りなし優先 $\to$ 最終手打ち駒種優先 $\to$ USI 辞書順最小）。
- **分離原則**: 証明書が保証すべき数学的命題は「$\pi^* \in \mathcal{S}(P_0)$ であること」であり、タイブレーク規則の優劣は Layer 1/2 の健全性から分離する。

---

## 4. 無駄合縮約順序に依存しない作意認証の成立条件

TASK-33 で確認した通り、無駄合縮約の適用順序によって縮約後の DAG 構造は変化し得る。しかし、次の定理が保証する通り、**作意の最短手数認証そのものは縮約順序に依存しない**：

**[定理（`thm_34_order_independent_sakui_cert`：`formal/KageroPhase2.lean` 検証済み）]**
2つの異なる縮約順序で得られた価格関数 $p_A, p_B$ が、いずれも基本モデル $p_0$ に対して全節点の `ExactPrice` を保存するならば、すべての局面 $s$・すべての値 $v$ について：
$$\text{ExactPrice}(G, p_A, s, v) \iff \text{ExactPrice}(G, p_B, s, v)$$

すなわち、**TASK-33 の逐次再評価条件（`ChainPreserves`）を満たす限り、どの順序で無駄合を縮約しても最短詰み手数 $M^*(P_0)$ と余詰の有無（他枝が $U$ 以下で詰むか否か）は完全に不変**である。

---

## 5. 完全作意認証に必要な証明書構造案（`sakui.cert.v1` バンドル案）

```json
{
  "format_version": "sakui.cert.v1",
  "target_sfen": "<P_0 SFEN>",
  "sakui_pv": ["m1", "m2", "...", "mU"],
  "mate_upper_bound_cert": "<value_upper_bound / mate (U plies)>",
  "root_lower_bound_cert": "<value_lower_bound (d = U - 1)>",
  "cook_free_proofs": [
    {
      "atk_ply_index": 0,
      "excluded_move": "m1",
      "alt_move": "m1_alt",
      "alt_lower_bound_cert": "<value_lower_bound (d = U - 1) from apply(P_0, m1_alt)>"
    }
  ],
  "variation_policy": "mainline_cook_free_only",
  "leftover_pieces_check": { "mainline_clean": true }
}
```
- **独立検証可能性**: 既存の `kagero.cert.v1` / `tsume.cert.v1` の検証器（Stage 2B）をそのまま部品として呼び出し、(a) `mate_upper_bound_cert` の `VALID` かつ `sakui_pv` がその中の有効経路であること、(b) `root_lower_bound_cert`（$d = U - 1$）の `VALID`、(c) `sakui_pv` 上の全攻方節点・全代替王手に対する `alt_lower_bound_cert` の `VALID`、および (d) 末端局面の `leftover_pieces_check` をゼロトラストで検証できる。
