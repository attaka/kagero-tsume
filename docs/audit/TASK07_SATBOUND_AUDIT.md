# TASK-07：`SatBound` 数理契約の独立再監査報告書

- **作成担当**: GMN-03（相互運用性・仕様整合性 独立監査責任者）
- **提出先**: 主任エージェント（GMN-00）
- **監査対象**: `REC-01`（GMN-00 `b4d88dc:docs/PROOF_MODEL.md` §4.2 / `CERTIFICATE_FORMAT.md` §3、GMN-01 `169b25a:SPEC_DIFF_FINAL_AUDIT.md` §3、GMN-02 `9ad2e9f:oracle/verifier/cert_checker.py`、`fd690fb:src/proof/sat_bound.hpp`）
- **権限境界**: 本書は独立再監査結果と仕様補遺提案であり、正式仕様の独断変更は行わない。

---

## 1. 独立再監査の結論（エグゼクティブ・サマリ）

GMN-00（`>= Finite(d)`）と GMN-01（`>= Finite(d + 1)`）の双方の裁定から独立に、`BOUND_EXHAUSTED`・有限下界・`Infinite`・深度 $d$ の帰納的意味論を再検証した結果、以下が数学的に確定した。

1. **GMN-00 `b4d88dc` の `proven_lb(root) >= Finite(d)` は、玉方 `BOUND_EXHAUSTED` 葉に対する「非詰み検査（$\text{Legal}_{\text{def}}(P) \neq \emptyset$）」を必須不変条件とする限り、命題 $\mathsf{NoMate}_{\le d}(P_0) \iff L^*(P_0) > d$ に対して【健全かつ完全（Sound & Complete）】である**。
2. **GMN-01 `169b25a` が 1 手オフセット（`d + 1`）を指摘した根本原因**は、`BOUND_EXHAUSTED` 葉の帰納基底を「$L^*(P) \ge 0$（詰み終端 `MATED` と未区別）」と仮定した点にある。実際には `PROOF_MODEL.md` §3.1・`CERTIFICATE_FORMAT.md` §3 および `oracle/verifier/cert_checker.py:211-213` が玉方 `BOUND_EXHAUSTED` で $\text{Legal}_{\text{def}}(P) \neq \emptyset$ を強制するため、`BOUND_EXHAUSTED` 葉は **$L^*(P) > 0$（0 手詰みでない）** を厳密に証明する。
3. **`>= Finite(d + 1)` へ変更した場合、$d = 0$ および $d = \text{UINT32\_MAX} - 1$ で完全性が破綻**し（$d = 0$ で 1 手詰み局面の正当な 0 手不詰み証明が構成不能）、さらに `oracle.cert.v1` との変換時に不要な `+1` オフセットが発生する。
4. **`oracle.cert.v1`（GMN-02 `9ad2e9f`）との変換オフセットは厳密に `0`**（`kagero.bound_plies == oracle.max_plies`）である。
5. **ただし健全性の核心は玉方 `BOUND_EXHAUSTED` の $\text{Legal}_{\text{def}}(P) \neq \emptyset$ 検査に全面依存する**ため、仕様補遺として (a) 帰納基底の明文化（`proven_lb(v) = Finite(k)` $\implies L^*(v) > k$）、(b) 専用変異体 `M02_SKIP_BOUND_EXHAUSTED_MATED_CHECK` の追加を主任へ提案する。

---

## 2. 基礎定義と帰納的意味論の厳密突合

### 2.1 命題と値域の定義

- 最短強制詰み手数 $L^*(P, \pi) \in \mathbb{N} \cup \{\infty\}$（$L^* = 0$ は玉方手番かつ王手かつ $\text{Legal}_{\text{def}}(P) = \emptyset$ の `MATED` 状態のみ）。
- `ValueLowerBoundCertificate(d)` が主張する命題：
  $$\mathsf{NoMate}_{\le d}(P_0, \pi_0) \;\overset{\mathrm{def}}{\Longleftrightarrow}\; L^*(P_0, \pi_0) > d$$
  すなわち「残余 $d$ 手以内では攻方の強制詰みが存在しない」。
- `SatBound` 定義（`b4d88dc` / `src/proof/sat_bound.hpp`）：
  $$\mathrm{SatBound} := \mathrm{Infinite} \;\mid\; \mathrm{Finite}(v) \quad (0 \le v \le \mathrm{MAX\_FINITE} = \mathrm{UINT32\_MAX} - 1)$$
- 葉の割り当ておよび内部節点の漸化式：
  - `BOUND_EXHAUSTED` $\mapsto \mathrm{Finite}(0)$
    - **必須合法条件（`CERTIFICATE_FORMAT.md` §3）**:
      - $\text{turn}(P) = \text{ATK}$ のとき $\text{Legal}_{\text{atk}}(P) \neq \emptyset$（非 `NO_CHECKS`）
      - $\text{turn}(P) = \text{DEF}$ のとき $\text{InCheck}(P) \land \text{Legal}_{\text{def}}(P) \neq \emptyset$（**非 `MATED`**）
  - `NO_CHECKS` $\mapsto \mathrm{Infinite}$（$\text{turn}(P) = \text{ATK} \land \text{Legal}_{\text{atk}}(P) = \emptyset$）
  - `REPETITION` $\mapsto \mathrm{Infinite}$（$P \in \mathrm{Rec}(\pi)$）
  - `ATTACK_ALL`（`edges.size() >= 1`、全 $\text{Legal}_{\text{atk}}(P)$ 一致）：$\text{proven\_lb}(v) = \min_{u} \text{sat\_add1}(\text{proven\_lb}(u))$
  - `DEFEND_CHOICE`（合法応手 1 手）：$\text{proven\_lb}(v) = \text{sat\_add1}(\text{proven\_lb}(u))$

### 2.2 帰納法による厳密定理

**定理 7.1（`>= Finite(d)` の健全性）**:
任意の合法な `ValueLowerBoundCertificate` DAG において、すべての節点 $v$（到達状態 $(P, \pi)$）について、
$$\text{proven\_lb}(v) \ge \mathrm{Finite}(k) \;\Longrightarrow\; L^*(P, \pi) > k \quad (\forall k \in \{0, \dots, \mathrm{MAX\_FINITE}\})$$
および $\text{proven\_lb}(v) = \mathrm{Infinite} \implies L^*(P, \pi) = \infty$ が成り立つ。

**証明（$k$ に関する帰納法）**:
- **基底 $k = 0$**: `proven_lb(v) >= Finite(0)` は任意の合法節点で成立。
  - $v$ が `BOUND_EXHAUSTED` のとき、$\text{turn}(P) = \text{ATK}$ なら攻方手番ゆえ `MATED` ではなく $L^* \ge 1 > 0$。$\text{turn}(P) = \text{DEF}$ なら必須合法条件 $\text{Legal}_{\text{def}}(P) \neq \emptyset$ により `MATED` ではなく、玉方は少なくとも 1 手応手できるため $L^* \ge 2 > 0$（一般ゲームグラフでも $\ge 1 > 0$）。
  - $v$ が `NO_CHECKS` / `REPETITION` のとき $L^* = \infty > 0$。
  - $v$ が `ATTACK_ALL` / `DEFEND_CHOICE` のとき合法手が存在するため `MATED` ではなく $L^* > 0$。
- **帰納段 $k \to k + 1$**:
  - `ATTACK_ALL` で $\min_u (1 + \text{proven\_lb}(u)) \ge \mathrm{Finite}(k+1)$ ならば、すべての攻方合法王手 $m$ の子 $u$ で $\text{proven\_lb}(u) \ge \mathrm{Finite}(k)$。帰納仮定より全子で $L^*(u) > k$ ゆえ $L^*(v) = 1 + \min_u L^*(u) > k + 1$。
  - `DEFEND_CHOICE` で $1 + \text{proven\_lb}(u) \ge \mathrm{Finite}(k+1)$ ならば、選んだ玉方合法応手 $e$ の子 $u$ で $\text{proven\_lb}(u) \ge \mathrm{Finite}(k)$。帰納仮定より $L^*(u) > k$ ゆえ $L^*(v) = 1 + \max_{e'} L^*(u_{e'}) \ge 1 + L^*(u) > k + 1$。$\square$

---

## 3. $d = 0, 1, 2$ の具体証明木構成と `>= Finite(d)` vs `>= Finite(d + 1)` 比較

### 3.1 $d = 0$（命題：$L^*(P_0) > 0$、0 手以内で詰まない）

- **対象局面**: 1 手詰み局面 `BASE-01`（`7kl/9/7P1/9/9/9/9/9/9 b G 1`、$L^*(P_0) = 1 > 0$）。
- **構成証明木 $T_0$**:
  ```
  v0 (root, ATK, Legal_atk != ∅) : BOUND_EXHAUSTED  --> proven_lb(v0) = Finite(0)
  ```
- **比較**:
  - `>= Finite(d)`（`Finite(0) >= Finite(0)`）: **VALID**（健全かつ完全）。
  - `>= Finite(d + 1)`（`Finite(0) >= Finite(1)`）: **INVALID**。しかも `BASE-01` は $L^* = 1$ のため、1 手王手 `G*2b` の先の玉方局面が `MATED` となり、`proven_lb >= Finite(1)` を満たす証明木は**一切存在しない**。真である命題 $L^*(P_0) > 0$ に証明木が存在しないため**完全性が破綻する**。

### 3.2 $d = 1$（命題：$L^*(P_0) > 1$、1 手詰みが存在しない）

- **ケース 1A（偽装攻撃・1 手詰みあり：`BASE-01`、$L^* = 1$）**:
  - 攻撃者が `v0 (ATTACK_ALL)` の配下に `G*2b -> v1 (DEF, MATED: Legal_def == ∅)` を置き、`v1` を `BOUND_EXHAUSTED` と偽装した場合：
    - `v1` は $\text{Legal}_{\text{def}}(v_1) = \emptyset$ により **`INVALID (INVALID_TERMINAL)` で即拒否**される。
    - `v1` を `DEFEND_CHOICE` にしても合法応手が存在しないため `INVALID (ILLEGAL_MOVE)` で拒否される。
    - したがって **`>= Finite(d)` の下でも 1 手詰み局面の偽装証明木は構成不能（健全）**。
- **ケース 1B（正当局面・1 手詰みなし：`L^* = 3` または `L^* = ∞`）**:
  - すべての攻方 1 手目王手 $m_i$ に対し、遷移先玉方局面 $u_i$ に少なくとも 1 手の合法応手（$\text{Legal}_{\text{def}}(u_i) \neq \emptyset$）が存在する。
  - **構成証明木 $T_1$**:
    ```
    v0 (root, ATK) : ATTACK_ALL [m_1 -> u_1, ..., m_k -> u_k]
      ├─ u_1 (DEF, Legal_def != ∅) : BOUND_EXHAUSTED  --> Finite(0)
      └─ ...                                           --> proven_lb(v0) = Finite(1)
    ```
  - **比較**:
    - `>= Finite(d)`（`Finite(1) >= Finite(1)`）: **VALID**（最小深さ 1 で $L^* > 1$ を完全証明）。
    - `>= Finite(d + 1)`（`Finite(1) >= Finite(2)`）: $T_1$ を **REJECT**。玉方局面 $u_i$ ごとに不要な 2 手目 `DEFEND_CHOICE` を展開し、深さ 2 の攻方局面 $w_i$ に `BOUND_EXHAUSTED` を置かせる（実質 $d = 2$ を強制）。

### 3.3 $d = 2$（命題：$L^*(P_0) > 2$、2 手以内で詰まない）

- **対象局面**: 3 手詰み局面（$L^*(P_0) = 3 > 2$）。
- **構成証明木 $T_2$**:
  ```
  v0 (root, ATK) : ATTACK_ALL [m_1 -> u_1, ..., m_k -> u_k]
    └─ u_i (DEF) : DEFEND_CHOICE [e_i -> w_i]
         └─ w_i (ATK, Legal_atk != ∅) : BOUND_EXHAUSTED  --> Finite(0)
                                        u_i: Finite(1), v0: Finite(2)
  ```
- **比較**:
  - `>= Finite(d)`（`Finite(2) >= Finite(2)`）: **VALID**（深さ 2 で $L^* > 2$ を完全証明）。
  - `>= Finite(d + 1)`（`Finite(2) >= Finite(3)`）: **INVALID**。しかも $L^*(P_0) = 3$ の局面では 3 手目で必ず `MATED` に至るため、深さ 3（`Finite(3)`）の証明木は**存在しない**！すなわち **$d = 2$ で真である命題 $L^*(P_0) > 2$（3 手詰みは 2 手以内では詰まない）に対して完全性が破綻する**。

### 3.4 境界値・オーバーフロー・総合比較表

| 評価項目 | `>= Finite(d)`（GMN-00 `b4d88dc`） | `>= Finite(d + 1)`（GMN-01 提案案） |
| --- | --- | --- |
| **健全性（$\text{Legal}_{\text{def}} \neq \emptyset$ 検査あり）** | **健全（全 $d \ge 0$）** | 健全（ただし必要以上に強い $L^* > d+1$ を要求） |
| **健全性（$\text{Legal}_{\text{def}} \neq \emptyset$ 検査欠落時）** | **破綻**（奇数 $d$ で `MATED` を `BOUND_EXHAUSTED` に偽装可） | 偶数 $d$ で破綻（$d=0$ で $L^*=1$ を偽装可。結局検査必須） |
| **完全性（$d = 0$、$L^* = 1$ 局面）** | **完全**（$T_0$ が通過） | **破綻**（真の命題 $L^* > 0$ に証明木なし） |
| **完全性（$d = 1$、$L^* = 3$ 局面）** | **完全**（深さ 1 の $T_1$ が通過） | 深さ 2 を強制（冗長だが詰将棋の偶奇性により $L^*=3$ なら存在） |
| **完全性（$d = 2$、$L^* = 3$ 局面）** | **完全**（深さ 2 の $T_2$ が通過） | **破綻**（真の命題 $L^* > 2$ に証明木なし） |
| **最大境界 $d = \text{UINT32\_MAX} - 1$** | 正常判定（`Finite(MAX_FINITE)` または `Infinite` が通過） | `d + 1 = UINT32_MAX` となり `SatBound` 値域外へ溢れる |
| **ヘッダ超過 $d = \text{UINT32\_MAX}$** | `INVALID (MALFORMED_HEADER_OR_SFEN)`（`ADV-08E`） | 同左 |
| **`sat_add1(Finite(MAX_FINITE))` 飽和** | `UNKNOWN (VERIFY_BOUND_OVERFLOW)`（`ADV-08D`） | 同左 |
| **`oracle.cert.v1` との変換オフセット** | **`offset = 0`（完全一致）** | **`offset = +1`（不一致・要変換）** |

---

## 4. `oracle.cert.v1`（GMN-02 `9ad2e9f`）との変換オフセット明示

`kagero-tsume-oracle` `9ad2e9f:oracle/verifier/cert_checker.py`（L203–217, L264）を直接監査した結果：
- `oracle.cert.v1` の `BOUNDED_NO_MATE_PROOF` はルートで `expected_plies_left = max_plies` ($d$) から開始し、各辺で `-1`、`BOUND_EXHAUSTED` 葉で `expected_plies_left == 0` かつ玉方手番時は `len(legal_tsume_evasions) > 0`（非 `MATED`）を強制する。
- したがって、`oracle.cert.v1` の任意の `BOUNDED_NO_MATE_PROOF(max_plies = d)` を `kagero.cert.v1` の `ValueLowerBoundCertificate` へ木→DAG 変換したとき、すべての `BOUND_EXHAUSTED` 葉は深さ $d$ に位置し、`proven_lb(root) = Finite(d)` となる。
- **結論**:
  - `kagero.cert.v1` が `>= Finite(d)` を維持する限り、**変換オフセットは `0`**（`kagero.bound_plies == oracle.max_plies`）である。
  - 逆方向（`kagero.cert.v1` → `oracle.cert.v1`）では、`kagero` DAG の `proven_lb(root) == Infinite`（`BOUND_EXHAUSTED` 葉が 0 個）の場合は `oracle.cert.v1` の `UNBOUNDED_NO_MATE_PROOF` へルーティングし、`Finite(k)`（$k \ge d$）の場合は深さ $d$ で切り揃えて `BOUNDED_NO_MATE_PROOF(max_plies = d)` へ変換する。

---

## 5. 主任（GMN-00）への仕様補遺提案

正式仕様（`b4d88dc`）の **`>= Finite(d)` 自体は数学的に正しく、変更不要** である。ただし誤読と実装バグを根絶するため、以下の 2 点の補遺（明確化）を主任へ提案する。

1. **仕様文言の明確化（`PROOF_MODEL.md` §4.2 / `CERTIFICATE_FORMAT.md` §3）**:
   - 「`BOUND_EXHAUSTED` は攻方手番（$\text{Legal}_{\text{atk}} \neq \emptyset$）または玉方手番（$\text{InCheck} \land \text{Legal}_{\text{def}} \neq \emptyset$）でのみ合法であるため、葉の値 `Finite(0)` は **$L^*(P) > 0$（0 手詰みでない）** を意味する。したがって帰納的に `proven_lb(v) = Finite(k)` は **$L^*(v) > k$（$k$ 手以内で詰まない）** を意味し、ルート条件 `proven_lb(root) >= Finite(d)` は $\mathsf{NoMate}_{\le d}$ に対して健全かつ完全である（`oracle.cert.v1` との変換オフセットは `0`）。」と明記する。
2. **防御的回帰テスト・変異体の追加（Stage 2B 必須）**:
   - `ValueLowerBound`（$d = 1$）において 1 手詰み直後の玉方 `MATED` 局面を `BOUND_EXHAUSTED` と偽装するケースを必須回帰テスト化し、変異体 **`M02_SKIP_BOUND_EXHAUSTED_MATED_CHECK`**（TASK-08 へ編入）を 100% 検出することを Stage 2B の完了条件に追加する。
