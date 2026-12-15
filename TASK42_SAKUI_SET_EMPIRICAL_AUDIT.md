# TASK-42：作意集合の実作品検証（看寿賞 7 作品）

- **作成日**: 2026-12-16
- **担当**: GMN-01（独立数学研究・監査責任者）
- **参照データ**: `rust-tsume/bench/results/sakui_agreement_v1.csv`, `pr_c_stage2_50.csv`, `sh_phase7_corpus31.csv`, `NOMINAL_CERTIFICATION_PHASE1.md`, `INT1_Z206.md`（いずれも読み取り専用）
- **用語規約**: 本報告書では「作意」のみを使用する。

---

## 1. 優先対象 7 作品の実測比較表 `[実測済み / 未解決区別]`

| 作品ID | 題名・作者 | 原作意手数 | 通常詰手数（基本モデル `proven_bound`） | 縮約ゲーム値（`filtered` / `tt64`） | 代表手順照合・分岐状況 | 作品完全性（余詰・変化・駒余り） |
| --- | --- | --- | --- | --- | --- | --- |
| **`z010`** | オリンピック記念組曲（安達栄司） | 19 | **19** | **19**（`removed_pairs = 0`） | 本線 19/19 完全一致（`ply_match_rate = 100%`、`class = exact`） | **`[未確定]`**（`uniqueness_class = unverified`、全変化の余詰検証未了） |
| **`z038`** | 曲詰：巣ごもり（小西真人） | 23 | **23**（`sh-rust:full` / `shtsume`） | 23（`rt-native:full` は 19 で `pv_minimal = 0` の不整合あり） | `sh-rust:full` は 23手一致、一部モードで 25/27手や 19手短縮が発生 | **`[未確定]`**（完全認証未了） |
| **`z086`** | （無題）（若島正） | 15 | **25**（無駄合 5対 = +10手） | **15**（`pr_c_stage2_50.csv` `tt64`、`pv_minimal = 1`） | 作意に玉方打ち手 1回を含む | **`[未確定]`**（無駄合・中合の完全切り分け未了） |
| **`z123`** | （無題）（原亜津夫） | 9 | **11**（`sakui_agreement_v1.csv`） | **11**（`sakui_agreement_v1.csv`）※別設定 `NOMINAL_CERTIFICATION_PHASE1.md` では 9手認証記録あり | `first_divergence_ply = 2 (defender)`、`ply_match_rate = 22.2%` | **`[未確定]`**（`shtsume_reproduced`、玉方2手目分岐あり） |
| **`z147`** | （無題）（谷口均） | 7 | **29**（連続無駄合 11対 = +22手） | **7**（`sh-rust:full` / `sakui_agreement_v1.csv`） | `first_divergence_ply = 4 (defender)`、`ply_match_rate = 85.7%` | **`[未確定]`**（`QUANTITY_LAYER_DISCIPLINE.md` で受け完全性 `Unknown`） |
| **`z177`** | （無題）（上谷直希） | 7 | **9** | **9**（`tt64` / `sakui_agreement_v1.csv`）※`legacy` は 7 | `first_divergence_ply = 4 (defender)`、`ply_match_rate = 57.1%` | **`[未確定]`**（`shtsume_reproduced`） |
| **`z206`** | （無題）（岩村凛太朗） | 43 | **49**（無駄合 3対 = +6手） | **43**（`sakui_agreement_v1.csv`、`9h9b` vs `9h9b+` の11手目差） | `ply_match_rate = 97.7%`、`first_divergence_ply = 11 (attacker)` | **`[未解決]`**（41手不詰み反証 `disproof41` が `open`） |

---

## 2. 相互作用の検証結果

1. **無駄合と基本モデル手数の乖離（`z086`, `z147`, `z206`）**:
   `z147`（7手 vs 29手）、`z086`（15手 vs 25手）、`z206`（43手 vs 49手）は、基本モデル（全合法着手1手）では玉方の無駄合がすべて加算されるため、通常詰手数と作意手数に大きな差が生じる。したがって Layer 1（基本モデル）と Layer 2（無駄合縮約後作意）を明確に分離しなければならない。
2. **玉方分岐・変化同手数（`z123`, `z147`, `z177`）**:
   いずれも `first_divergence_ply` が玉方手番（2手目または4手目）で発生している。玉方最長抵抗集合 $|\text{MaxRes}| \ge 2$（変同）や無駄合認定の差により代表手順が原作意と分岐するため、単一手順強制ではなく**作意集合 $\mathcal{S}(P_0)$** による評価が不可欠である。
3. **攻方非限定（`z206`）**:
   11手目 `9h9b`（不成）vs `9h9b+`（成）の分岐は、同一最短手数を与える攻方分岐（非限定／変化内非限定）の典型であり、`sakui.cert.v1` における成・不成の `CookFreeAt` 検査および作品規範上の扱い（生・成の非限定判定）を分離定義する必要がある。
4. **未解決作品に関する厳格制約**:
   `z206`（41手下界未証明）および `z010`〜`z177` の変化完全性未認証項目については、**現時点で作品完全性は未確定／未解決**であり、完全性を主張してはならない。
