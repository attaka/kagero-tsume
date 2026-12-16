# TASK-11：`SatBound` 数学的対立の解消および GMN-00 裁定案

- **作成担当**: GMN-03（相互運用性・仕様整合性 独立監査責任者）
- **提出先**: 主任エージェント（GMN-00・最終裁定権留保）
- **突合対象**: GMN-01 `206e95c`（`SATBOUND_THRESHOLD_RULING.md`, `formal/KageroPhase2.lean` `section SatBoundThreshold`）vs GMN-03 TASK-07（`b4ceb9d:docs/audit/TASK07_SATBOUND_AUDIT.md`）vs GMN-00 `b4d88dc` / `d93fdc5`（`src/proof/sat_bound.hpp`）

---

## 1. 結論：数学的対立の完全解消

GMN-01 `206e95c` と TASK-07（`b4ceb9d`）を直接突合した結果、**両者の数学的主張は完全に一致しており、数学的対立は解消された**。

- GMN-01 `169b25a` 時点の「`>= Finite(d + 1)` が必要」という指摘と、GMN-00 `b4d88dc` の「`>= Finite(d)`」という裁定の食い違いは、**`BOUND_EXHAUSTED` 葉に玉方非詰み検査（$\neg \mathrm{IsMated}(P)$ すなわち $\mathrm{Legal}_{\mathrm{def}}(P) \neq \emptyset$）を課すか否か**という単一前提の差に完全に帰着する。
- GMN-01 `206e95c` の Lean 4 機械証明と TASK-07 の帰納証明は、ともに **「`BOUND_EXHAUSTED` に $\neg \mathrm{IsMated}(P)$ を強制する現行仕様（ケース B）では `>= Finite(d)` が健全かつタイトである」** と結論付けた。

---

## 2. 6 軸個別突合（GMN-01 `206e95c` vs TASK-07 `b4ceb9d` vs C++ `sat_bound.hpp`）

| 検証軸 | GMN-01 `206e95c`（Lean 4.36.0） | TASK-07（`b4ceb9d`） | 突合結果・差分注記 |
| --- | --- | --- | --- |
| **1. `Finite(k)` の意味** | ケース B（`guardNotMated = true`）で `Finite(k)` $\implies \neg W_k^{\mathrm{hist}}(v)$（$L^*(v) \ge k + 1$）。ケース A（`false`）では $L^*(v) \ge k$。 | ケース B で `Finite(k)` $\implies L^*(v) > k$（同値に $L^*(v) \ge k + 1$）。 | **完全一致**。 |
| **2. 基底条件（`BOUND_EXHAUSTED`）** | `guardNotMated = true` のとき `G.turn p = Turn.atk ∨ G.isMated p = false` を要求し `lbVal = .finite 0`。 | $\text{turn}=\text{ATK} \land \text{Legal}_{\text{atk}} \neq \emptyset$ または $\text{turn}=\text{DEF} \land \text{InCheck} \land \text{Legal}_{\text{def}} \neq \emptyset$ を要求し `Finite(0)`。 | **一致**（`kagero.cert.v1` は攻方側でも非 `NO_CHECKS` を要求しさらに厳格）。 |
| **3. AND / OR 伝播** | `attackAll`: `add1Bound (lbFold cs)`（`minBound` 畳み込み）、`defendChoice`: `add1Bound (lbVal c)`。 | `ATTACK_ALL`: $\min_u \text{sat\_add1}(\text{lb}(u))$、`DEFEND_CHOICE`: $\text{sat\_add1}(\text{lb}(u))$。 | **重要な契約差分 1 点検出**: Lean の `lbFold [] = .infinite` は空 `attackAll` を `Infinite` 扱いするが、C++ `kagero.cert.v1` では `edges.size() == 0` を `MISSING_BRANCH` で明示禁止する（`CONF-03D-EMPTY-ALL`）。 |
| **4. 終端優先順位** | Lean モデルは `ValidLBTree` の帰納述語で各葉の正当性を独立検査。 | `PROOF_MODEL.md` §3.1 / `oracle.cert.v1` S8=`rep_first` と整合する **`MATED` → `REPETITION` → `NO_CHECKS` → `BOUND_EXHAUSTED`** を確認。 | `REPETITION` と `NO_CHECKS` は共に `Infinite` のため数値は不変。`MATED` を最優先にすることで玉方 `BOUND_EXHAUSTED` 偽装を構造的に遮断。 |
| **5. 飽和算術（`sat_add1`）** | Lean `SatBoundVal` は非有界 `Nat`（`n + 1`）であり、`UINT32_MAX - 1` 飽和はモデル外。 | `MAX_FINITE = UINT32_MAX - 1`、`sat_add1(MAX_FINITE)` は `overflow = true` で即 `UNKNOWN (VERIFY_BOUND_OVERFLOW)`（`Infinite` 昇格禁止）。 | Lean 証明はオーバーフロー非発生領域の健全性を保証。飽和境界は C++ 単体テストおよび `CONF-08D-OVERFLOW` / `CONF-08E-HEADER` で補完。 |
| **6. 健全性・完全性** | Lean で健全性 5 定理（ケース A/B 双方、`sorry` 0）を機械証明。完全性は記述のみ。 | 健全性に加え、**完全性**を $d = 0, 1, 2$ の具体構成で検証し、`>= Finite(d + 1)` が $d = 0, 2$ および $d = \text{MAX\_FINITE}$ で完全性破綻することを実証。 | **相補的に完全補完**（Lean＝健全性機械証明、TASK-07＝完全性＋`oracle.cert.v1` オフセット 0 検証）。 |

---

## 3. GMN-01 Lean 形式化（`206e95c:formal/KageroPhase2.lean`）が採用している下界意味論の確認

`206e95c:formal/KageroPhase2.lean`（L255–480）を直接精査した結果、GMN-01 の Lean 形式化は **両方の意味論を `guardNotMated : Bool` パラメータで同一モデル上に厳密分離して両方証明** している：

1. **`guardNotMated = true`（現行 `b4d88dc` 仕様）**:
   - `thm_17_guarded_lb_hist_soundness`: `ValidLBTree G true hist t → leOptNat d (lbVal t) → ¬ WHistB G d t.pos hist`（依存公理: `[propext, Quot.sound]`）。
   - `thm_17_guarded_lb_root_soundness`: 空履歴ルートで `¬ WPos G d t.pos`（`>= Finite(d)` が $\mathsf{NoMate}_{\le d}$ に対し健全）。
2. **`guardNotMated = false`（非詰み検査省略モデル）**:
   - `thm_17_unchecked_bound_exhausted_unsound`: 2 節点ゲーム `mate1Game` で `leOptNat 1 (lbVal t)` かつ `WPos mate1Game 1 0`（`>= Finite(d)` の不健全反例）。
   - `thm_17_unguarded_lb_hist_requires_d_plus_1`: `leOptNat (d + 1) (lbVal t) → ¬ WHistB G d t.pos hist`（非検査時は `d + 1` が必要）。

---

## 4. 両説を識別する具体的証明木と最小反例

`ADV-06F` は $\mathrm{lb} = \mathrm{Finite}(2)$ のため両説を識別できない（GMN-01 `206e95c` §4.2 で確認済み）。以下の **2 本の最小証明木** で「ケース A vs ケース B」および「`>= Finite(d)` vs `>= Finite(d + 1)`」を完全に識別できる。

### 4.1 識別木 D1（健全性反例：ケース A vs ケース B の識別）
- **最小局面（実将棋 9×9）**: `BASE-01`（`7kl/9/7P1/9/9/9/9/9/9 b G 1`、1 手詰 `G*2b`、$L^* = 1$）。
- **証明木（主張 `bound_plies = 1`）**:
  - `v0` (`ATTACK_ALL`, `b`): 全合法王手を列挙し、`G*2b -> v1` を含む。
  - `v1` (`BOUND_EXHAUSTED`, `w`, **`MATED`: $\text{Legal}_{\text{def}} = \emptyset$**): `lb(v1) = Finite(0)`。
  - ルート算出値: `lb(v0) = Finite(1)`。
- **識別結果**:
  - ケース A（`guardNotMated = false`）＋ `>= Finite(1)` → **`VALID`（誤受理＝不健全）**。
  - ケース B（`guardNotMated = true`）＋ `>= Finite(1)` → **`INVALID (INVALID_TERMINAL)`（正当拒否＝健全）**。

### 4.2 識別木 D2（完全性反例：`>= Finite(d)` vs `>= Finite(d + 1)` の識別）
- **最小局面（実将棋 9×9）**: `BASE-01`（$L^* = 1 > 0$）、主張 **`bound_plies = 0`**（0 手以内で詰まない）。
- **証明木**:
  - `v0` (`BOUND_EXHAUSTED`, `b`, $\text{Legal}_{\text{atk}} \neq \emptyset$): `lb(v0) = Finite(0)`。
- **識別結果**:
  - ケース B ＋ `>= Finite(d)`（`Finite(0) >= Finite(0)`）→ **`VALID`（健全かつ完全）**。
  - ケース B ＋ `>= Finite(d + 1)`（`Finite(0) >= Finite(1)`）→ **`INVALID (BOUND_VIOLATION)`（真の命題 $L^* > 0$ に対し証明木が存在せず完全性破綻）**。
  - 同様に $L^* = 3$ 局面・`bound_plies = 2` の深さ 2 証明木（`lb = Finite(2)`）でも、`>= Finite(d)` は `VALID`、`>= Finite(d + 1)` は `INVALID` となり完全性が破綻する。

---

## 5. GMN-00 への統一裁定案（最終裁定権は GMN-00 に留保）

GMN-01 `206e95c`（案 1）と GMN-03 TASK-07 の結論は完全一致しており、以下を **統一裁定案** として GMN-00 へ提出する：

1. **閾値維持**: `proven_lb(root) >= Finite(d)`（`src/proof/sat_bound.hpp:meets_lower_bound`）を維持する（`oracle.cert.v1` との変換オフセット `0`・完全性維持・`MAX_FINITE` 境界整合）。
2. **P0 不変条件固定**: `BOUND_EXHAUSTED` 葉における「玉方手番時は $\text{InCheck}(P) \land \text{Legal}_{\text{def}}(P) \neq \emptyset$（非 `MATED`）」検査を Stage 2B の P0 必須条件とし、識別木 D1（`CONF-02G-BE-MATED`）および変異体 `M02_SKIP_BOUND_EXHAUSTED_MATED` を必須回帰へ編入する。
3. **仕様補遺文言**: `PROOF_MODEL.md` §4.2 に「`Finite(k)` は非詰み基底により $L^*(v) \ge k + 1$（$k$ 手以内不詰み）を意味する」旨と、「空 `ATTACK_ALL` は Lean 抽象モデルと異なり `kagero.cert.v1` では `MISSING_BRANCH` で明示禁止する」旨を追記する。
