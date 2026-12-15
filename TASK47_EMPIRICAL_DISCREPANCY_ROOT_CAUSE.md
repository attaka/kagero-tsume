# TASK-47：実作品不整合の原因分析

- **作成日**: 2026-12-16
- **担当**: GMN-01（独立数学研究・監査責任者）
- **参照一次資料**: `rust-tsume/bench/results/sakui_agreement_v1.csv`, `pr_c_stage2_50.csv`, `sh_phase7_corpus31.csv`, `docs/research/muse/INT1_Z206.md`, `QUANTITY_LAYER_DISCIPLINE.md`（読み取り専用）
- **用語規約**: 本報告書では「作意」のみを使用する。

---

## 1. 不整合ケースの層別原因分類 `[実測済み / 構造分析]`

| 作品ID | 観測された不整合 | 主原因の層 | 具体的メカニズムと証拠 |
| --- | --- | --- | --- |
| **`z038`** | `sh-rust:full` / `proven_bound` は **23 手**、`pr_c_stage2_50.csv`（`legacy` / `tt64`）は **`pvlen = 19`, `proven_bound = 23`, `pv_minimal = 0`** | **代表選択層** ＋ **証明不足層** ＋ **無駄合認定層** | 1) 基本モデルの上界は 23 手で一致しているが、`pr_c_stage2_50.csv` では `pv_minimal = 0`（最短・最小性未確定のまま打ち切り／`refine_andor` での探索不足）。<br>2) `pvlen = 19` は `filter_pv`（無駄合フィルタ）による 2 対（4 手）除去後の数値であり、23 手（Layer 1）と 19 手（Layer 2 候補）の層混在および最小性未認証が原因。 |
| **`z123`** | 原作意 **9 手** に対し `sakui_agreement_v1.csv` / `pr_c_stage2_50.csv` では **`len_rt_raw = 11`, `len_rt_filtered = 11`, `removed_pairs = 0`, `proven_bound = 11`**（別設定 `NOMINAL_CERTIFICATION_PHASE1.md` では 9 手記録あり） | **代表選択層** ＋ **無駄合認定層（縮約不足）** | `first_divergence_ply = 2 (defender)`・`ply_match_rate = 22.2%`。玉方 2 手目で非合駒の別変化（または別応手）へ代表手順が分岐し、その 11 手変化では `removed_pairs = 0`（除去対象合駒なし）となるため 11 手がそのまま出力された。 |
| **`z177`** | 原作意 **7 手** に対し `pr_c_stage2_50.csv` で **`legacy = 7`** vs **`tt64 = 9`**（`sakui_agreement_v1.csv`: `len_rt_raw = 9`, `filtered = 9`, `removed_pairs = 0`, `proven_bound = 9`） | **探索・TT 履歴影響** ＋ **代表選択層** ＋ **無駄合認定層（縮約不足）** | `first_divergence_ply = 4 (defender)`・`ply_match_rate = 57.1%`。`tt64` では TT 再利用・探索順の変化により玉方 4 手目で別最長抵抗枝（9 手）が選択され、`filter_pv` が 1 対を除去できない（`removed_pairs = 0`）手順が代表に選ばれた。なお `SAKUI_RESTORATION_CORPUS.md` でも `z177` における除去漏れ・探索条件依存が記録されている。 |
| **`z206`** | 原作意 **43 手** / 基本 **49 手** に対し `first_divergence_ply = 11 (attacker)`（**`9h9b` vs `9h9b+`**）、`ply_match_rate = 97.7%` | **代表選択層（攻方非限定・成不成）** | 11 手目において `9h9b`（角不成）と `9h9b+`（角成）がいずれも最短詰み（49 手 / 縮約 43 手）を与えるため、ソルバの代表手順選択が原作意と 1 手のみ分岐した。合法手生成の誤りではなく、**複数最短手順（非限定）のタイブレーク仕様差**に起因する。 |

### 層別サマリ
- **合法手生成層・履歴意味論層**：上記 4 作品の不整合において、合法手生成バグや履歴千日手意味論の破綻は一次原因として観測されていない（`z010`〜`z206` の手順は `verify_pv` / `filtered_verified = 1` を通過）。
- **主因**：(1) Layer 1（`proven_bound`）と Layer 2（`filter_pv` 後手数）の混同・最小性未確定（`z038`）、(2) 玉方同手数分岐における代表手順選択と `filter_pv` 縮約漏れの相互作用（`z123`, `z177`）、(3) 攻方非限定（成・不成）の代表選択差（`z206`）。

---

## 2. `z206` の `disproof41` に関する証明義務と検証方法 `[未解決]`

1. **現状の位置づけ**：`INT1_Z206.md` の通り、`z206` の 49 手手順は厳密詰みとして確認済み、43 手手順は無駄合 3 対（44〜49 手目）除去後の縮約手順として確認済みである。一方、**41 手（および 43 手 modulo）以下で詰まないこと（`disproof41`）は 300 秒制限で未成立（Deadline）であり `[未解決]`** である。
2. **必要な証明義務**：
   - **基本モデル側（Layer 1）**：`ValueLowerBound` 証明書 `c_47` により `proven_lb(root) ≥ Finite(48)`（すなわち 47 手以内不詰み）を示すことで、49 手の厳密最短性が確定する。
   - **縮約モデル側（Layer 2 / `disproof41`）**：41 手以下で詰まない（あるいは縮約コスト 42 以下で `ExactPrice` が成立しない）ことを示すには、単なる `filter_pv` ではなく、ルートから `bound = 41`（縮約コスト空間）での全攻方王手網羅および玉方最長抵抗選択 DAG を `mudaai.v1` + `ValueLowerBound` として構成する必要がある。
3. **検証方法（独立検証器）**：
   - `INT1_Z206.md` が示す通り、単独隔離実行（`verify41`）では探索予算が枯渇するため、`SharedBounds`（反復間不詰み共有）で生成した証明書を出力させ、KT の独立検証器（Stage 2D：`BOUND_EXHAUSTED` 非詰み検査 + `Dep(v) ≠ ∅` 共有禁止 + `SatBound` 案 1）により機械的に検証する。
   - 期限切れ（`Deadline`）や予算打ち切りは**不詰み証明の未完であり、反証成功でも反証失敗でもない**。
