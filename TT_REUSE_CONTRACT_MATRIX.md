# TT格納・再利用条件の完全契約マトリクス（TT_REUSE_CONTRACT_MATRIX）
## THM-03〜THM-07に基づく全条件組合せと `path_dep` フラグの表現力限界（TASK-04）

- **作成**: 独立数学研究担当（GMN-01）
- **提出先**: 主任エージェント（GMN-00）
- **対象定理**: `THM-01`〜`THM-07`, `COR-01`, `COR-02`

---

## 1. 整理軸と記号

本マトリクスでは、`MATE`, `NO_MATE`, `UB(U)`, `LB(D)` の 4 つの証明命題について、以下の 7 軸の組合せに対する **TT 格納条件** と **TT 再利用条件** を整理する：
1. **初期履歴**: 空（$\rho_0 = (p_0)$） vs 非空（$\mathrm{Anc}(\rho_0) \neq \emptyset$）
2. **意味論**: 純粋位置証明（$\mathcal{G}_{\mathrm{pos}}$） vs 履歴依存証明（$\mathcal{G}_{\mathrm{hist}}^{(r)}$ / `ContractA` / `ContractB`）
3. **比較キー**: 完全局面一致（`Exact`：$p = p'$） vs 持駒優越（`Dom`：$p \preceq p'$）
4. **探索境界**: 無制限探索 vs 純粋有界探索（千日手カットなし）
5. **履歴契約**: `ContractA` vs `ContractB`
6. **外部祖先依存性**: $\mathrm{Dep}_{\mathrm{ext}} = \emptyset$（`path_dep = false`） vs $\mathrm{Dep}_{\mathrm{ext}} \neq \emptyset$（`path_dep = true`）
7. **操作**: TT 格納可能性（Store） vs TT 再利用可能性（Reuse）

---

## 2. 完全契約マトリクス（Store / Reuse）

### 2.1 `MATE` および `UB(U)`（詰み・手数上界）

| # | 探索系・意味論 | 比較キー | 初期履歴 / 契約 | 操作 | 適用定理 | 必要条件（NC） / 十分条件（SC） | 反例有無 |
|---|---|---|---|---|---|---|---|
| M1 | 位置ゲーム / 純粋有界 | Exact | 任意 / N/A | **Store** | `THM-04`, `THM-09` | **[NC/SC]** $\mathsf{Mate}_{\le U}^{\mathrm{pos}}(p)$ が証明済み（打ち切りなし） | なし |
| M2 | 位置ゲーム / 純粋有界 | Exact | 任意 / N/A | **Reuse** | `THM-04`, `THM-09` | **[NC/SC]** 要求 $U_{\mathrm{req}} \ge U$（無制限なら無条件） | なし |
| M3 | 位置ゲーム / 純粋有界 | Dom ($p \preceq p'$) | 任意 / N/A | **Reuse** | `THM-05` | **[SC]** $p \preceq p'$ かつ $U_{\mathrm{req}} \ge U$（`PRE-03b` では $H_{\mathrm{def}}$ 逆不等式必須；NCではない） | 反例なし（`M_0`） |
| M4 | 履歴探索（無制限/有界） | Exact | 空 / `A`・`B` | **Store** | `THM-02` | **[SC]** 常に $\mathsf{Mate}_{\le U}^{\mathrm{pos}}(p)$ を含意するため位置上界 `UB_POS(U)` として格納可 | なし |
| M5 | 履歴探索（無制限/有界） | Exact | 非空または途中節点 / `A`・`B` | **Reuse**（位置証拠として） | `THM-02`, `THM-03`(1c) | **[SC]** ルートが位置ゲーム（空初期履歴）で後から非巡回DAGを再抽出するなら参考利用可 | そのまま連結は反例あり（`THM-01`） |
| M6 | 履歴探索（無制限/有界） | Exact | 非空または途中節点 $(p, \rho')$ / `B` | **Reuse**（現経路 $\rho'$ 上の連結） | `THM-01`, `THM-03`(1a) | **[SC]** $\mathrm{Rec}_B(\rho') \cap \mathrm{Reach}(\Pi_p) = \emptyset$ かつ $U_{\mathrm{req}} \ge U$（**無条件再利用は不可**） | **あり**（`THM-01`, `GHI_COUNTEREXAMPLES.md`） |
| M7 | 履歴探索（無制限/有界） | Exact | 非空または途中節点 $(p, \rho')$ / `A` | **Reuse**（現経路 $\rho'$ 上の連結） | `THM-03`(1a), `THM-DAG-03` | **[SC]** $\mathrm{Rec}_A(\rho') \cap \mathrm{Reach}(\Pi_p) = \emptyset$、かつ $P_{\mathrm{start}}$ が $\Pi_p$ 内で高々1回出現 | **あり**（`THM-01`） |
| M8 | 履歴探索（厳密一致千日手） | Dom ($p \preceq p'$) | 途中節点 $(p', \rho')$ / `A`・`B` | **Reuse** | `THM-06`, `THM-07` | **一般には不健全（利用禁止）**。ただし **ルート空履歴**（`THM-07`(1)）または **探索後再検証** 時のみ可 | **あり**（`THM-06`） |

### 2.2 `NO_MATE`（無制限不詰み）

| # | 探索系・意味論 | 比較キー | 外部依存 $\mathrm{Dep}_{\mathrm{ext}}$ | 操作 | 適用定理 | 必要条件（NC） / 十分条件（SC） | 反例有無 |
|---|---|---|---|---|---|---|---|
| N1 | 位置ゲーム（閉戦略グラフ） | Exact | 常に $\emptyset$ | **Store / Reuse** | `THM-08` | **[NC/SC]** `DEF-07` 閉戦略グラフ存在 $\implies$ 全経路・全履歴で無条件再利用可 | なし |
| N2 | 位置ゲーム（閉戦略グラフ） | Dom ($p' \preceq p$, 逆向き!) | 常に $\emptyset$ | **Reuse**（$p$ の不詰みを $p'$ で引く） | `THM-05` | **[SC]** $p' \preceq p$（攻方劣後・玉方優越側への継承のみ健全！ $p \preceq p'$ 方向は **不健全**） | 逆方向は反例あり |
| N3 | 履歴探索 | Exact | $\mathrm{Dep}_{\mathrm{ext}} = \emptyset$（`path_dep = false`） | **Store** | `THM-03`(2), `THM-08` | **[SC]** 外部祖先千日手に一切依存せず閉じた不詰みのみ `NO_MATE_POS` として格納可 | なし |
| N4 | 履歴探索 | Exact | $\mathrm{Dep}_{\mathrm{ext}} \neq \emptyset$（`path_dep = true`） | **Store** | `THM-01`, `CNT-01` | **格納禁止**（局面キーのみの TT への格納は `THM-01` の経路2で得た偽不詰みを経路1へ汚染） | **あり**（`THM-01`） |
| N5 | 履歴探索 | Exact | $\mathrm{Dep}_{\mathrm{ext}} \neq \emptyset$（祖先集合付キー時） | **Reuse**（$(p, \rho')$ で引く） | `THM-03`(4) | **[SC]** $\mathrm{Dep}_{\mathrm{ext}} \subseteq \mathrm{Rec}(\rho')$（`ContractA`/`B` の定義通りの $\mathrm{Rec}$ に全依存祖先が含まれること） | 欠落時は反例あり |
| N6 | 履歴探索（劣後ループ `PRE-06c`） | Dom ($p' \preceq p$) | $\mathrm{Dep}_{\mathrm{ext}} = \emptyset$ vs $\neq \emptyset$ | **Reuse** | `THM-07`(2), `COR-02` | $\mathrm{Dep}_{\mathrm{ext}} = \emptyset$ なら $p' \preceq p$ で健全。$\mathrm{Dep}_{\mathrm{ext}} \neq \emptyset$ なら $\forall a \in \mathrm{Dep}_{\mathrm{ext}},\, \exists a' \in \mathrm{Anc}(\rho'),\, a \preceq a'$ が必要（`PRE-03b` 時双方向不等式） | 条件違反で反例あり |

### 2.3 `LB(D)`（有界不詰み / 手数下界 $L^* > D$）

| # | 探索系・意味論 | 比較キー | 外部依存 / 千日手葉 | 操作 | 適用定理 | 必要条件（NC） / 十分条件（SC） | 反例有無 |
|---|---|---|---|---|---|---|---|
| L1 | 純粋有界探索（千日手カットなし） | Exact | $\mathrm{Dep}_{\mathrm{ext}} = \emptyset$（常に） | **Store / Reuse** | `THM-04`, `THM-10` | **[NC/SC]** 要求下限 $D_{\mathrm{req}} \le D$ かつ打ち切りなし完全探索（経路完全独立） | なし |
| L2 | 純粋有界探索（千日手カットなし） | Dom ($p' \preceq p$) | $\mathrm{Dep}_{\mathrm{ext}} = \emptyset$ | **Reuse** | `THM-05`, `THM-10` | **[SC]** $p' \preceq p$ かつ $D_{\mathrm{req}} \le D$（攻方劣後方向のみ健全） | 逆方向は反例あり |
| L3 | 履歴付き有界探索 | Exact | `REPETITION` 葉なし（`path_dep = false`） | **Store / Reuse** | `THM-03`(3), `THM-10` | **[SC]** 純粋 `LB_POS(D)` として格納可、$D_{\mathrm{req}} \le D$ で無条件再利用可 | なし |
| L4 | 履歴付き有界探索 | Exact | `REPETITION` 葉あり（`path_dep = true`） | **Store** | `CNT-01`, `THM-11` | **局面キーのみの TT への格納禁止**（途中節点 `REPETITION` 依存の汚染防止） | **あり**（`THM-01`） |
| L5 | 履歴付き有界探索（ProofDag共有） | Exact | $\mathrm{Dep}(v) \neq \emptyset$ | **DAG共有** | `THM-03`(4), `THM-11` | **[SC]** `in-degree(v) <= 1`（木展開）。**[真の必要十分]** 全流入経路 $\rho_i$ で $\mathrm{Dep}_{\mathrm{ext}}(v) \subseteq \mathrm{Rec}(\rho_i)$ | **あり**（`REJ-15`） |
| L6 | 最短性確定（`UB(n)` + `LB(n-2)`） | Exact | `REPETITION` 葉あり | **位置 $L_{\mathrm{pos}}^*$ 昇格** | `THM-02`, `THM-11`, `THM-12` | **[SC / 必須]** 初期履歴空 $\rho_0 = (p_0)$ であること（非空時は履歴条件付き $L_{\mathrm{hist}}$ のみ） | **あり**（`REJ-06`） |

---

## 3. 実装上の `path_dep` フラグだけで数学的依存性は完全に表現できるか？

### 結論：**「No（不完全）」。`path_dep` は健全な保守的近似（上界近似）に過ぎない。**

| 観点 | `path_dep`（1 bit ブール値）でできること | `path_dep` だけでは表現できないこと |
|---|---|---|
| **1. TT 格納可否の判定（`NO_MATE` / `LB`）** | `path_dep == false` $\implies$ 格納可（**健全十分条件**） | (a) 部分木内部で閉じた自己ループ（$\mathrm{Dep}_{\mathrm{ext}} = \emptyset$）と外部祖先ループ（$\mathrm{Dep}_{\mathrm{ext}} \neq \emptyset$）を区別しない実装では偽陽性（格納拒否過多）になる。<br>(b) `path_dep == true` でも依存祖先集合 $\mathrm{Dep}_{\mathrm{ext}}$ が小さければ、`DepSet` 付き TT では再利用可能。 |
| **2. ProofDag 共有可否の判定（`ValueLowerBound`）** | `path_dep == false` なら共有可、`true` なら `in-degree <= 1` に制限（**健全十分条件**） | 2 つの流入経路 $\rho_1, \rho_2$ の共通祖先 $\mathrm{Rec}(\rho_1) \cap \mathrm{Rec}(\rho_2)$ に $\mathrm{Dep}_{\mathrm{ext}}(v)$ が収まる場合の健全な共有を判定できない（集合 $\mathrm{Dep}(v)$ の追跡が必須）。 |
| **3. `MATE` / `UB` の再利用判定** | **表現不能** | `MATE` 再利用に必要なのは「外部祖先との非交差 $\mathrm{Rec}(\rho') \cap \mathrm{Reach}(\Pi_p) = \emptyset$」であり、$\Pi_p$ 自身の到達局面集合 $\mathrm{Reach}(\Pi_p)$ は 1 bit フラグでは表現不可能。 |
| **4. 持駒優越 TT 再利用（`THM-06`, `THM-07`）** | **表現不能** | 厳密一致千日手 vs 劣後ループ規則（`PRE-06c`）の区別、および `PRE-03b` 時の $H_{\mathrm{def}}$ 方向性を表現できない。 |

---

## 4. 主任仕様への反映提案
1. `PROOF_MODEL.md` §5.3 における `path_dependent` フラグの役割を「ソルバが宣言する保守的フラグであり、検証器は `Dep(v)` 集合を独立計算して検証する」と明記し、`in-degree <= 1` が必要条件ではなく **健全な十分条件** であることを明文化すること。
2. 探索器（`DfPnSolver`）の TT 実装契約（`PHASE2_CONTRACTS.md`）に、表 2.1〜2.3 の規則（特に `M6`/`M7` の履歴付き `MATE` 連結条件と `N4`/`L4` の `path_dep == true` 格納禁止、および `PRE-03b` 採用時の `N2`/`L2`/`M3` の双方向持駒不等式）を明記すること。
