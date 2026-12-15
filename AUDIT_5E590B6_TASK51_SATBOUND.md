# TASK-51：固定コミット `5e590b6` における SatBound 案 1 の正式裁定と数学的健全性検証

- **監査対象**: `/Users/ataka/kagero-tsume` コミット `5e590b683ff50397d46227723490590c643604e2`
- **監査担当**: GMN-01（独立数学監査担当）
- **作成日**: 2026-12-16（JST）
- **権限留保**: `SatBound` の最終正式裁定権は主任 **GMN-00** に留保される。本文書は `5e590b6` における代理主任裁定（案 1）の数学的健全性と実装整合性を独立に検証し、GMN-00 による正式追認の可否を判定するものである。

---

## 1. 検証結論

- **数学的健全性**: **`[証明済み]`（Lean 4.36.0、`thm_17_guarded_lb_hist_soundness` / `thm_17_guarded_lb_root_soundness`、0 `sorry`・0 カスタム公理）**
- **実装およびオラクル整合性**: **`[実測済み]`（C++ `5e590b6` ASan/UBSan 実測 + `tsume_oracle` 実測）**
- **GMN-00 への勧告**: 固定コミット `5e590b6` における **SatBound 案 1** は数学的に完全に健全であり、旧来の `d+1` 補遺との矛盾も解消されているため、GMN-00 による正式裁定の追認を推奨する。

---

## 2. 案 1 の数学的定式化と健全性証明（`[証明済み]`）

### 2.1 案 1 の 3 要件
1. **葉値**: `BOUND_EXHAUSTED` 葉の初期下界を `SatBound::zero()`（`Finite(0)`）とする。
2. **非詰み検査の必須化**: 玉方手番（`st.turn != atk`）の `BOUND_EXHAUSTED` 葉に対し、$\text{IsInCheck}(P, \text{def}) \land \text{Legal}_{\text{def}}(P) \neq \emptyset$（すなわち $\neg \text{IsMated}(P)$）を必須検査とする。違反時は `INVALID / INVALID_TERMINAL` を返す。
3. **ルート包含境界**: ルート $P_0$ における下界判定を **`proven_lb(root) >= Finite(d)`**（変換オフセット `0`）とする。

### 2.2 意味論的対応と帰納的保存
`Finite(k)` は「$P$ から少なくとも $k + 1$ 手以上詰まない」（$\forall j \le k.\; \neg W_j^{\mathrm{hist}}(P, \pi)$、すなわち $L^*(P) \ge k + 1$）を意味する。
- **基底（$k = 0$）**:
  - `BOUND_EXHAUSTED`（攻方手番）: $\text{turn}(P) = \text{ATK} \neq \text{DEF}$ ゆえ $\neg W_0^{\mathrm{hist}}(P, \pi)$。
  - `BOUND_EXHAUSTED`（玉方手番）: 必須検査 $\neg \text{IsMated}(P)$ により $\neg W_0^{\mathrm{hist}}(P, \pi)$。
  - `NO_CHECKS` / `REPETITION`: `Infinite` を返し、全 $d \in \mathbb{N}$ について $\neg W_d^{\mathrm{hist}}(P, \pi)$。
- **帰納段**:
  - `ATTACK_ALL`: 全合法王手 $q \in \text{Legal}_{\text{atk}}(P)$ について子ノードが `proven_lb(q) >= Finite(k)` を満たせば、任意の $d \le k + 1$ について $W_d^{\mathrm{hist}}(P, \pi)$ は成立し得ない（`sat_add1(min_c)`）。
  - `DEFEND_CHOICE`: 合法逃れ手 $q \in \text{Legal}_{\text{def}}(P)$ の存在と子の下界 `Finite(k)` により、`sat_add1` で `Finite(k + 1)` が保存される。
- **反証（非詰み検査欠落時）**: `thm_17_unchecked_bound_exhausted_unsound`（`formal/KageroPhase2.lean`）により、`BOUND_EXHAUSTED` の $\neg \text{IsMated}(P)$ 検査を省略した場合、1 手詰み局面（`mate1Game`）で `lbVal = Finite(1)` が `d = 1` を誤通過する（不健全）。

---

## 3. `5e590b6` における実装・仕様の独立検証結果

### 3.1 正本仕様（`docs/`）の確認（`[実測済み]`）
`5e590b6` の正本仕様を直接突合した：
- `docs/PROOF_MODEL.md` §4.2: 案 1（`BOUND_EXHAUSTED` 葉 `¬IsMated` 必須・`proven_lb(root) >= Finite(d)`・`Finite(k) ⇔ L*(P) >= k + 1`・`oracle.cert.v1` オフセット `0`）が明記されている。
- `docs/CERTIFICATE_FORMAT.md` §3.2: `ValueLowerBoundCertificate` に案 1・`BOUND_EXHAUSTED` の `¬IsMated` 検査・オフセット `0` が明記されている。
- `docs/PHASE2_FREEZE_READINESS.md` §2・§3: 旧来の `>= Finite(d + 1)` 補遺が除去され、案 1 で統一されている。

### 3.2 C++ 実装（`src/proof/`）の確認（`[実測済み]`）
- `src/proof/sat_bound.hpp`:
  - `BOUND_EXHAUSTED_LB = SatBound::zero()`、`NO_CHECKS_LB = SatBound::infinite()`、`REPETITION_LB = SatBound::infinite()`。
  - `meets_lower_bound(proven_lb, d)` は `d <= MAX_FINITE` かつ `proven_lb >= Finite(d)` を厳密判定。
- `src/proof/verifier.cpp`（658–668 行目）:
  - `BOUND_EXHAUSTED` 検証で `st.turn != atk` のとき `!rules::is_in_check(st, def) || rules::generate_legal_evasions(st, cert.header.ruleset).empty()` なら即座に `INVALID / INVALID_TERMINAL` を返す。
  - **注意（`NO_CHECKS` 局面での `BOUND_EXHAUSTED`）**: 攻方手番で合法王手が 0 件の局面に `BOUND_EXHAUSTED` を置いた場合も `proven_lb = Finite(0)` となるが、この局面の真の最短詰手数は $+\infty \ge 1$ であるため数学的健全性は保たれる（独立プローブ `SB-BE-d0-nochecks` で `VALID` を実測確認）。

### 3.3 境界識別反例（`NAT-BE-01` / `NAT-BE-02`）の独立実測（`[実測済み]`）
- `NAT-BE-01`（`7kl/9/7P1/9/9/9/9/9/9 b G 1`, `G*2b` 詰みを `BOUND_EXHAUSTED` 偽装）:
  - C++ 検証器（`5e590b6`）: `INVALID / INVALID_TERMINAL`
  - `tsume_oracle --max-plies 1`: `verdict="MATE"`, `plies=1`, `pv=["G*2b"]`
- `NAT-BE-02`（`7kl/9/7P1/9/9/9/9/9/9 b S 1`, 非詰み 1 手先 `BOUND_EXHAUSTED`, `d=1`）:
  - C++ 検証器（`5e590b6`）: `VALID / NONE`
  - `tsume_oracle --max-plies 1`: `verdict="BOUNDED_NO_MATE"`, `mate_leaves=0`, `bound_exhausted_leaves=5`
