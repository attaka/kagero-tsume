# TASK-17: SatBound 下界閾値の最終厳密化と裁定案

- **作成担当**: GMN-01（Phase 2 独立数学監査責任者）
- **対象タスク**: TASK-17（最優先）
- **基準仕様**: `b4d88dc` (`docs/PROOF_MODEL.md`, `docs/CERTIFICATE_FORMAT.md`)
- **関連データ**: `b2da6ed` (`ADV-06F`), `fd690fb` / `d93fdc5` (`src/proof/sat_bound.hpp`)
- **Lean 4 検証**: `formal/KageroPhase2.lean`（Lean `v4.36.0`, `sorry` 0件）

---

## 1. 問題設定

`VALUE_LOWER_BOUND` 証明書（主張: `bound_plies = d` に対し $\mathsf{NoMate}_{\le d}$、すなわち最短強制詰み手数 $L^*(P_0) \ge d + 1$）において、内部検証器が算出する下界 `SatBound` は以下で定義される。

- 葉ノード:
  - `NO_CHECKS`: $\mathrm{Infinite}$
  - `REPETITION`: $\mathrm{Infinite}$
  - `BOUND_EXHAUSTED`: $\mathrm{Finite}(0)$
- 内部ノード:
  - `ATTACK_ALL`: $\mathrm{add1}(\min_{c \in \mathrm{children}} \mathrm{lb}(c))$
  - `DEFEND_CHOICE`: $\mathrm{add1}(\mathrm{lb}(c_{\mathrm{chosen}}))$

ここで、ルートの下界判定条件として $\mathrm{lb}(\mathrm{root}) \ge \mathrm{Finite}(d)$ を採用すべきか、$\mathrm{lb}(\mathrm{root}) \ge \mathrm{Finite}(d + 1)$ を採用すべきかについて、必要十分条件を数学的に導出し、Lean 4 による機械検証を行う。

---

## 2. 必要十分条件の数学的導出

### 2.1 ケース A：`BOUND_EXHAUSTED` に $\neg \mathrm{IsMated}(P)$ 検査を課さない場合

葉 `BOUND_EXHAUSTED` の局面 $P$ に対して $\neg(\mathrm{turn}(P) = \mathrm{DEF} \land \mathrm{IsMated}(P))$ を検査しない場合、詰み局面（$L^*(P) = 0$）が `BOUND_EXHAUSTED` として $\mathrm{Finite}(0)$ を持ち得る。

このとき、各有効部分 DAG 節点 $v$ で成り立つ帰納的不変条件は
$$
\mathrm{lb}(v) = \mathrm{Finite}(k) \implies L^*(v) \ge k
$$
にとどまる（$k=0$ のとき $L^*(v) \ge 0$ は自明であり、詰み局面を排除できない）。

したがって、**$\mathrm{lb}(\mathrm{root}) \ge \mathrm{Finite}(d)$ は $\mathsf{NoMate}_{\le d}$（$L^* \ge d+1$）に対して不健全**である。

#### 境界反例（2節点ゲーム `mate1Game`）
- 節点 0（攻方番）$\to$ 節点 1（玉方番、`IsMated(1) = true`、合法応手なし）
- 証明書: `attackAll(0, [boundExhausted(1)])`
- `lb(0) = add1(Finite(0)) = Finite(1) >= Finite(1)` を満たすが、実際には **1手詰み**（$W_1^{\mathrm{pos}}(0)$）が成立する。

このケースにおける $\mathsf{NoMate}_{\le d}$ 成立の**必要十分閾値**は
$$
\mathrm{lb}(\mathrm{root}) \ge \mathrm{Finite}(d + 1) \quad (\text{同値に } \mathrm{lb}(\mathrm{root}) > \mathrm{Finite}(d))
$$
である。

---

### 2.2 ケース B：`BOUND_EXHAUSTED` に $\neg \mathrm{IsMated}(P)$ 検査を強制する場合

葉 `BOUND_EXHAUSTED` の局面 $P$ に対して
$$
\mathrm{turn}(P) = \mathrm{DEF} \implies \mathrm{Legal}_{\mathrm{def}}(P) \neq \emptyset \quad (\text{すなわち } \neg \mathrm{IsMated}(P))
$$
を必須検査として課す場合、$W_0^{\mathrm{hist}}(P)$ は偽となるため、葉において
$$
L^*(P) \ge 1 = 0 + 1
$$
が成立する。

帰納法により、任意の有効部分 DAG 節点 $v$ について
$$
\mathrm{lb}(v) = \mathrm{Finite}(k) \implies \neg W_k^{\mathrm{hist}}(v) \quad (\text{すなわち } L^*(v) \ge k + 1)
$$
が保存される。特にルート（空履歴）では定理 `root_equiv_empty` より $\neg W_d^{\mathrm{pos}}(P_0)$ が導かれる。

したがって、**`BOUND_EXHAUSTED` における $\neg \mathrm{IsMated}(P)$ 検査を前提とすれば、$\mathrm{lb}(\mathrm{root}) \ge \mathrm{Finite}(d)$ は $\mathsf{NoMate}_{\le d}$ に対して健全かつタイト**である。

---

## 3. Lean 4 による機械検証結果

`formal/KageroPhase2.lean`（セクション `SatBoundThreshold`）に以下を形式化し、Lean `v4.36.0` で検証した（`sorry` 0件、カスタム公理 0件）。

| Lean 定理名 | 内容 | 依存公理 (`#print axioms`) |
|---|---|---|
| `thm_17_unchecked_bound_exhausted_unsound` | `guardNotMated = false` のとき `lb >= Finite(1)` を満たす1手詰み反例 `mate1Game` の構成 | `[propext, Quot.sound]` |
| `thm_17_guarded_lb_hist_soundness` | `guardNotMated = true` のとき `lb(t) >= Finite(d)` ならば `¬ WHistB G d t.pos hist` | `[propext, Quot.sound]` |
| `thm_17_guarded_lb_root_soundness` | 同上のルート（空履歴）版：`¬ WPos G d t.pos` | `[propext, Classical.choice, Quot.sound]` |
| `thm_17_unguarded_lb_hist_requires_d_plus_1` | `guardNotMated = false` のとき `lb(t) >= Finite(d + 1)` ならば `¬ WHistB G d t.pos hist` | `[propext, Quot.sound]` |
| `thm_17_unguarded_lb_root_requires_d_plus_1` | 同上のルート（空履歴）版：`¬ WPos G d t.pos` | `[propext, Classical.choice, Quot.sound]` |

---

## 4. 仕様文書および GMN-04 `ADV-06F` との突合

### 4.1 `b4d88dc` 仕様との整合性
1. `docs/CERTIFICATE_FORMAT.md` §3.2 項目 3 は、`BOUND_EXHAUSTED` に対し「`turn == DEF` のとき $\mathrm{Legal}_{\mathrm{def}}(P) \neq \emptyset$（非詰み）」を明示的に要求している。したがって**仕様全体としてはケース B に該当し健全**である。
2. ただし `docs/PROOF_MODEL.md` §4.2 (L121) の「`SatBound::Finite(d)` 以上の下界（$\ge d$）」という記述は、`Finite(k)` が内部的に「少なくとも $k$ 辺の非詰み保証、すなわち $L^* \ge k + 1$（$k$ 手以内不詰み）」を意味するという**+1 の意味論的オフセット**を明記しておらず、実装者が誤解しやすい。
3. Stage 2A 実装（`src/proof/sat_bound.hpp`）は `BOUND_EXHAUSTED_LB = SatBound::zero()` と `meets_lower_bound(proven_lb, d)`（`proven_lb >= Finite(d)`）を採用しているため、Stage 2B/2D の検証器で `BOUND_EXHAUSTED` の `¬IsMated(P)` 検査が欠落すると即座に P0 健全性バグとなる。

### 4.2 GMN-04 `ADV-06F` との突合
- 対象ケース: `docs/phase2_adversarial_dataset/cases/ADV-06F_rep_threshold_r2_boundary_valid.json`
- 設定: `bound_plies = 1`, `expected_status = "VALID"`, `expected_derived_plies = 1`
- 構造: ルート (`id: 0`, `attack_all`) は4王手（`2b1b`, `2b1b+`, `2b2a`, `2b2a+`）を持ち、うち3本は2手先の `ATK` 側 `BOUND_EXHAUSTED` (`Finite(0)`)、1本 (`2b2a -> 1a1b -> 2a2b -> 1b1a`) は `REPETITION` (`Infinite`) に到達する。
- 算出値: $\mathrm{lb}(\mathrm{root}) = 1 + \min(1, 1, 3, 1) = \mathrm{Finite}(2)$。
- **突合結果**: `ADV-06F` は $\mathrm{Finite}(2)$ を達成するため、`>= Finite(1)`（ケース B）と `>= Finite(2)`（ケース A）の**どちらでも `VALID` になる**。`ADV-06F` は `r = 2` 千日手境界の検証としては妥当だが、`BOUND_EXHAUSTED` 閾値境界（`Finite(d)` vs `Finite(d+1)`）を識別するテストではない。
- **追加テスト推奨**: `d = 1`、玉方番の1手目応手先を `BOUND_EXHAUSTED` とし、実際には1手詰みであるケース（`lb = Finite(1)`）を `INVALID(INVALID_TERMINAL)` として拒絶する境界テストの追加を推奨する。

---

## 5. GMN-00 への裁定案

| 選択肢 | 内容 | 評価 |
|---|---|---|
| **案 1（推奨）** | **現行閾値 `lb >= Finite(d)` を維持し、`BOUND_EXHAUSTED` の `¬IsMated` 検査を P0 必須条件として固定。`PROOF_MODEL.md` §4.2 に意味論的オフセット（`Finite(k)` $\iff L^* \ge k+1$）を明記** | 仕様・Stage 2A 実装・既存テストとの互換性 100%。Lean 機械検証で健全性証明済み。 |
| 案 2 | 閾値を `lb >= Finite(d + 1)` に変更し、`BOUND_EXHAUSTED` の `¬IsMated` 検査を任意化 | `d = UINT32_MAX - 1` 境界で `d + 1` が `MAX_FINITE` を超過し、`test_phase2a.cpp` 等の再調整が必要。不要な破壊的変更。 |
| 案 3 | `BOUND_EXHAUSTED` を `Finite(1)` とし、閾値を `lb >= Finite(d + 1)` に変更 | `d = 0`（ルート非詰み）との不整合・オーバーフロー境界の再設計を要し、利益がない。 |

**裁定提案**: **案 1 を採用されたい。**
同時に、Stage 2B/2D 監査において「`BOUND_EXHAUSTED` 葉の `turn == DEF ⇒ Legal_def(P) ≠ ∅` 検査」を **P0 必須確認項目** として登録する。
