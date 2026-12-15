# TASK-26：SatBound 最終数学監査報告書

- **作成日**: 2026-12-15
- **担当**: GMN-01（独立数学研究・監査責任者）
- **固定基準**: `audit/phase2-theory`（`cb5f478` 以降）、および Stage 2B 実装 `kagero-tsume/src/proof/verifier.cpp`（読み取り専用監査）
- **対象**: `SatBound` 下界閾値裁定案1の最終厳密化、`BOUNDARY-SB-01` / `02` の独立オラクル実測、および Stage 2B 実装と裁定文書の整合監査

---

## 1. 案1（Option 1）の必要十分条件の厳密化

Phase 2 における `value_lower_bound` 証明書（主張：`bound_plies = d`、すなわち $d$ 手以内の強制詰み不在）の健全性・完全性について、案1（`BOUND_EXHAUSTED_LB = Finite(0)` + `BOUND_EXHAUSTED` 葉での `¬IsMated` 検査 + ルート判定 `proven_lb(root) >= Finite(d)`）の数学的仕様を以下で確定する。

### 1.1 深度 $d$・包含境界・偶奇の意味論
1. **深度 $d$ の意味**:
   `bound_plies = d`（$d \in \mathbb{N}_{\ge 0}$）は、ルート局面 $P_0$（および初期履歴 $\text{hist}_0$）において **「$d$ 手以下での攻方強制詰みが存在しない」** こと、すなわち $\neg W^{\text{pos}}_d(P_0)$ かつ $\neg W^{(B)}_d(P_0, \text{hist}_0)$ を主張する。
2. **包含境界（Inclusive Bound）**:
   証明木の各 `ATTACK_ALL` / `DEFEND_CHOICE` 節点が下界を $+1$ 加算し、`BOUND_EXHAUSTED` 葉が `Finite(0)` を返すとき、ルートに到達する最小経路長が $d$ 以上であれば `proven_lb(root) >= Finite(d)`（包含境界）が成立する。
   - $d = 0$: ルート自身が `BOUND_EXHAUSTED`（または `NO_CHECKS` / `REPETITION`）であり、`Finite(0) >= Finite(0)` で受理。これは「$0$ 手詰みではない（$P_0$ が詰み局面ではない）」に対応し、$P_0$ が攻方手番である限り自明に真、玉方手番を許す拡張でも `¬IsMated` 検査により健全である。
   - $d = 1$: 全合法王手の子局面（玉方手番）が `BOUND_EXHAUSTED` かつ `¬IsMated` であれば、`proven_lb(root) = Finite(1) >= Finite(1)` で受理。これは「$1$ 手詰みが存在しない」ことを意味する。
3. **偶奇性（Parity）**:
   $P_0$ は攻方手番（`turn = ATK`）であるため、ルートからの深さ $k$ の偶奇により手番が一意に定まる。
   - $k$ が偶数（$d$ が偶数）の `BOUND_EXHAUSTED` 葉は **攻方手番（`turn = ATK`）** であり、詰み状態（玉方手番かつ王手かつ応手なし）にはなり得ないため、`¬IsMated` は自動的に成立する。
   - $k$ が奇数（$d$ が奇数）の `BOUND_EXHAUSTED` 葉は **玉方手番（`turn = DEF`）** であり、実際に `is_in_check(P, DEF) && generate_legal_evasions(P).empty()` が偽であることを検査しなければ $k$ 手詰みを見逃す。

### 1.2 必要十分条件と終端優先順位
**[定理（案1の健全性・完全性条件：`formal/KageroPhase2.lean` 機械検証済み）]**
1. **健全性（`thm_17_guarded_lb_hist_soundness`, `thm_17_guarded_lb_root_soundness`）**:
   `BOUND_EXHAUSTED` 葉に対して `G.turn p = ATK ∨ G.isMated p = false`（すなわち `¬IsMated(p)`）を課し、`BOUND_EXHAUSTED_LB = Finite(0)`・`NO_CHECKS_LB = Infinite`・`REPETITION_LB = Infinite` とするとき、
   $$\text{ValidLBTree}(\text{true}, \text{hist}_0, T) \land \text{Finite}(d) \le \text{lbVal}(T) \implies \neg W^{(B)}_d(T.\text{pos}, \text{hist}_0)$$
   特に $\text{hist}_0 = []$ において $\neg W^{\text{pos}}_d(T.\text{pos})$ が成立する。
2. **終端優先順位（`rep_first` vs `bound_first`）**:
   残り許容手数 $0$ の局面 $P$ が同時に履歴再到達（$P \in \text{Rec}(\pi)$）を満たす場合：
   - 健全性：`BOUND_EXHAUSTED`（`Finite(0)`）でも `REPETITION`（`Infinite`）でも、いずれも $\neg W_0(P)$ のもとで $\text{Finite}(0) \le \text{lbVal}$ を満たすため**どちらも健全**である（ただし `REPETITION` 葉を用いる場合は `Dep(v) ≠ ∅` により経路共有禁止が課される）。
   - 仕様整合：Stage 2B `verifier.cpp` では `BOUND_EXHAUSTED` 葉に `REPETITION` 検査を強制せず、`¬IsMated` のみを検査する（これは `bound_first` に相当する表現を許すが、`REPETITION` を出した場合も `Dep(v)` で厳密検査されるため両立する）。

---

## 2. `BOUNDARY-SB-01` / `BOUNDARY-SB-02` の独立オラクル実測結果

独立参照オラクル `/Users/ataka/kagero-tsume-oracle/oracle/tsume_oracle` を用いて、両境界テストケースの全合法王手・全合法応手・`--check-bounds` スイープ（$d = 0..3$）を実測した（実測日: 2026-12-15）。

### 2.1 `BOUNDARY-SB-01`（`8k/9/8P/9/9/9/9/9/9 b G 1`, `bound_plies = 1`）
- **ルート合法王手（5手）**: `["1c1b", "1c1b+", "G*1b", "G*2a", "G*2b"]`
- **各子局面の合法応手（実測）**:
  - `1c1b` → 3手: `["1a1b", "1a2a", "1a2b"]`
  - `1c1b+` → 1手: `["1a1b"]`
  - **`G*1b` → 0手: `[]`（詰み / `IsMated = true`）**
  - `G*2a` → 1手: `["1a2a"]`
  - `G*2b` → 1手: `["1a2b"]`
- **`--check-bounds --max-plies 3` 実測**:
  - `d=0`: `BOUNDED_NO_MATE`（nodes=1, `bound_exhausted_leaves=1`）
  - `d=1`: `MATE`（`plies=1`, `pv=["G*1b"]`, nodes=6, `mate_leaves=1`, `bound_exhausted_leaves=4`）
  - `d=2`: `MATE`（`plies=1`, `pv=["G*1b"]`）
  - `d=3`: `MATE`（`plies=1`, `pv=["G*1b"]`）
- **監査結論**: `G*1b` の子局面は実際に $1$ 手詰み局面である。`BOUND_EXHAUSTED` に `¬IsMated` 検査が欠落している検証器は本ケースを誤って `VALID` と受理してしまう（`thm_17_unchecked_bound_exhausted_unsound` の実将棋具現化）。案1の実装では `INVALID(INVALID_TERMINAL)` として正しく拒否される。

### 2.2 `BOUNDARY-SB-02`（`8k/9/9/9/9/9/9/9/9 b G 1`, `bound_plies = 1`）
- **ルート合法王手（3手）**: `["G*1b", "G*2a", "G*2b"]`
- **各子局面の合法応手（実測）**:
  - `G*1b` → 1手: `["1a1b"]`
  - `G*2a` → 2手: `["1a1b", "1a2a"]`
  - `G*2b` → 1手: `["1a2b"]`
- **`--check-bounds --max-plies 3` 実測**:
  - `d=0`: `BOUNDED_NO_MATE`（nodes=1, `bound_exhausted_leaves=1`）
  - `d=1`: `BOUNDED_NO_MATE`（nodes=4, `bound_exhausted_leaves=3`）
  - `d=2`: `UNBOUNDED_NO_MATE`（nodes=8, `no_check_leaves=3`, `bound_exhausted_leaves=1`）
  - `d=3`: `UNBOUNDED_NO_MATE`（nodes=10, `no_check_leaves=3`, `bound_exhausted_leaves=2`）
- **監査結論**: 玉は全王手に合法応手があり、$1$ 手詰みは存在しない（さらに $2$ 手以上で無制限不詰み）。案1では `proven_lb(root) = Finite(1) >= Finite(1)` により正しく `VALID` となる。

---

## 3. 非詰み検査欠落反例 vs 閾値変更（`Finite(d+1)`）の完全性への影響

| 方式 | `BOUND_EXHAUSTED` の `¬IsMated` 検査 | ルート閾値判定 | `BOUNDARY-SB-01`（誤詰み） | `BOUNDARY-SB-02`（正当な1手不詰み） | 数学的評価 |
| --- | --- | --- | --- | --- | --- |
| **旧仕様（欠陥）** | なし | `>= Finite(d)` | 誤受理（`VALID`） | `VALID` | **不健全**（`thm_17_unchecked_bound_exhausted_unsound`） |
| **案1（推奨・Stage 2B 実装）** | **あり** | **`>= Finite(d)`** | **正当拒否（`INVALID_TERMINAL`）** | **正当受理（`VALID`）** | **健全かつ完全**（`thm_17_guarded_lb_root_soundness`） |
| **案2（閾値 `d+1` 変更）** | なし（または冗長） | `>= Finite(d+1)` | 正当拒否（`BOUND_VIOLATION`） | **誤拒否（`BOUND_VIOLATION`）** | **健全だが不完全**（`thm_17_unguarded_lb_root_requires_d_plus_1`：高さ $d$ の正当な証明木をすべて拒否し、$d = \text{UINT32\_MAX}-1$ で不要な飽和/オーバーフローを誘発） |

---

## 4. Stage 2B 実装（`verifier.cpp`）と裁定文書の差分監査

### 4.1 `kagero-tsume/src/proof/verifier.cpp` の実装確認（読み取り専用）
- **L662-673（`BOUND_EXHAUSTED` 検査）**: `if (st.turn != atk)` のとき `!rules::is_in_check(st, def) || rules::generate_legal_evasions(st, cert.header.ruleset).empty()` なら `INVALID(INVALID_TERMINAL)` を返す。すなわち `¬IsMated` 検査を実装済み。
- **L838（葉の下界値）**: `proven_lb[u_idx] = BOUND_EXHAUSTED_LB;`（`SatBound::zero()` = `Finite(0)`）。
- **L941（ルート下界判定）**: `if (!meets_lower_bound(proven_lb[root_idx], *cert.header.bound_plies))` により `proven_lb(root) >= Finite(d)` を判定。
- **監査所見**: Stage 2B `verifier.cpp` は**案1を忠実に実装しており、数学的健全性・完全性ともに P0 違反なし**。

### 4.2 `docs/PHASE2_FREEZE_READINESS.md` との差分（GMN-00 への上申事項）
- `kagero-tsume/docs/PHASE2_FREEZE_READINESS.md` §3 の `REC-01`（GMN-03 作成）には、依然として：
  > `proven_lb(root) >= Finite(d)` を **`proven_lb(root) >= Finite(d + 1)`**（または `> Finite(d)`）へ補遺確定すること
  という記述（案2相当）が残存している。
- **推奨措置（GMN-00 裁定要請）**: Stage 2B 実装（`verifier.cpp`）は既に案1（`¬IsMated` 検査 + `>= Finite(d)`）で正しく実装されているため、文書側 `PHASE2_FREEZE_READINESS.md` §3 `REC-01` の記載を案1へ整合更新し、仕様・実装・Lean 形式証明の三者を完全に一致させることを上申する（最終裁定権は GMN-00 に留保）。
