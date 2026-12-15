# TASK-80：Stage 2G 作品完全性証明書の形式化

**担当**: 独立数学監査担当 (`GMN-01`)
**基準コミット**: `9656154`（作業ブランチ `audit/phase2-theory`）
**対象**: 最短詰手数・縮約ゲーム値・余詰なし・非限定・変化長手数・駒余り・作意集合・代表手順の依存構造、合成完全性定理、Stage 2F/2G 引渡しゲート

---

## 1. 作品完全性を構成する各概念の依存構造

```text
[最短詰手数 (U, LB=U-1)] ──> [余詰なし (CookFreeAt: 全攻方節点で代替最短なし)]
        │                                     │
        ├──> [変化長手数 / 非限定 (攻方複数最短 / 変化別詰)] ──> [作意集合 (SakuiSet)]
        │                                                            │
[縮約ゲーム値 (Stage 2F ExactPrice)] ──────────────────────────────> ├──> [代表手順 (RepLine ∈ SakuiSet)]
                                                                     │
[駒余り検査 (SurplusCount == 0 / 許容判定)] ───────────────────────┘
```

### 1.1 作意集合と代表手順の厳格分離

- **作意集合 (`SakuiSet`)**: 最短詰・余詰なし・無駄合縮約後のゲーム値保存・変化長制約を満たす合法手順の同値類集合（非限定や同手数変化を含む場合は単一手順に潰れない）。
- **代表手順 (`RepLine`)**: UI 表示・棋譜比較のために作意集合から決定論的タイブレークで1本選出された手順（`RepLine ∈ SakuiSet`）。
- **禁止事項**: 代表手順のみが余詰なしであることをもって作品全体の余詰なしと主張してはならない（`thm_48_mainline_only_counterexample` `[証明済み]`）。

---

## 2. 全証明義務充足時の合成完全性定理

Stage 2C〜2F の各証明書がすべて `VALID` である場合、作品完全性の主要性質が合成的に導出されることを Lean 4 で形式化した。

- **`thm_80_completeness_composition` `[証明済み]`**:
  `CompletenessCertWitness`（最短性 `ShortestPos G root (v_short + 1)`、無駄合値保存 `mudaai_pres`、縮約値 `ExactPrice G p_mudaai root v_mudaai`、根の余詰なし `CookFreeAt G root v_short m_sakui`、代表手順の作意所属 `m_rep = m_sakui`）が満たされるとき、以下が同時に成立する：
  1. 最短詰手数の一意性：`∀ n, ShortestPos G root n → n = v_short + 1`
  2. 原ゲームの縮約前価格一致：`ExactPrice G p0 root v_mudaai`
  3. 代表手順一意性：`∀ m' ∈ G.succ root, WPos G v_short m' → m' = m_rep`

---

## 3. 全層における `UNKNOWN` 非欠陥誤認防止（Fail-Closed）

どの層（上界、下界、余詰検査、無駄合縮約、駒余り検査）であっても、計算資源枯渇や未検証により `UNKNOWN` となった場合、それを「欠陥なし（余詰なし・無駄合なし・完全）」と誤認することを構造的に禁止する。

- **`thm_75_unknown_not_defect_free` `[証明済み]`**:
  `st = UNKNOWN` の局面では、`¬ CookFreeAt G p 0 m`（余詰が存在する局面）が成立し得る具体反例が存在する。
- **`thm_80_unknown_layer_fail_closed` `[証明済み]`**:
  証明書層のリスト `layers` に1つでも `CertStatus.unknown` が含まれる場合、`∀ s ∈ layers, s = CertStatus.valid` は成立しない。したがって完全性証明書全体は必ず `INCOMPLETE` / `UNKNOWN` として Fail-Closed されなければならない。

---

## 4. Stage 2F / 2G 実装引渡し仕様と独立受入ゲート（更新版）

| ゲート ID | 対象ステージ | 必須条件 | 独立受入判定基準 |
| :--- | :--- | :--- | :--- |
| `GATE-2F-01` | Stage 2F | 逐次再評価・`MudaaiStepCert` 連鎖生成 | 全ステップで `ValidMudaaiStep` が独立検証器を通過すること |
| `GATE-2F-02` | Stage 2F | 予算枯渇・循環時の Fail-Closed | `UNKNOWN` 枝を縮約せず、`INVALID` サイクルを拒否すること |
| `GATE-2G-01` | Stage 2G | 全変化・全攻方節点の余詰検査 | 本手順のみ（`thm_48_mainline_only_counterexample`）を拒否すること |
| `GATE-2G-02` | Stage 2G | `SakuiSet` と `RepLine` の分離出力 | 非限定・駒余り・変化長手数を個別に記録し、`UNKNOWN` 混入時は完全性主張を禁止すること |
| `GATE-2A2B-HOLD` | Stage 2A/2B | `SatBound` 案1／双玉規則裁定 | **`GMN-00` の正式裁定完了まで `HOLD` を維持** |
