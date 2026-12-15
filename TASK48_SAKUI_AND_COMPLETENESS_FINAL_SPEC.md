# TASK-48：作意認証と完全性認証の最終仕様

- **作成日**: 2026-12-16
- **担当**: GMN-01（独立数学研究・監査責任者）
- **Lean 検証**: `formal/KageroPhase2.lean`（`Task48SakuiSoundness`）
- **用語規約**: 本仕様では「作意」のみを使用する。

---

## 1. 7 概念の厳密分離 `[証明済み]`

| 概念 | 数学的定義 | 属する層 | 独立検証可能性 |
| --- | --- | --- | --- |
| **1. 作意集合 $\mathcal{S}(P_0)$** | 縮約後ゲームにおける最短勝利手順（攻方最小・玉方最大抵抗）の集合。 | Layer 2（縮約モデル） | `ub_cert` + `lb_cert(U-1)` + `mudaai.v1` で範囲確定 |
| **2. 代表手順 $\text{SelectRep}(\mathcal{S})$** | $\mathcal{S}(P_0)$ から決定的規則（`(n, r)` 優先・辞書順等）で 1 本選ぶ手順。 | Layer 1 / 2 出力規約 | 単一 PV の合法性・詰みは即検証可（一意性は意味しない） |
| **3. 余詰（Cook）** | 攻方節点において作意手以外に同一最短（またはより短い）勝ち手が存在すること（`¬ CookFreeAt`）。 | 作品完全性 | 攻方代替手ごとの `ValueLowerBound(U - i - 1)` により検査 |
| **4. 非限定（Non-uniqueness）** | 同一駒の成・不成等、最短手数を変えない攻方分岐（例：`z206` 11手目 `9h9b` vs `9h9b+`）。 | 作品完全性（規範依存） | `CookFreeAt` 上で「生・成」を別手として扱うか同一視するかで制御 |
| **5. 変化長手数（Variation Length）** | 玉方分岐 $\notin$ 本線における最長抵抗手数（変同＝本線と同手数、変長＝本線より長い変化）。 | 作品完全性 | 変化別の上界 DAG + 必要なら変化別 `ExactPrice` で検査 |
| **6. 駒余り（Leftover Pieces）** | 詰み終端局面における攻方持駒の残存（本線駒余り vs 変化駒余り）。 | 作品規範 | `HasLeftoverPieces(P_end)` で末端状態から決定論的に判定 |
| **7. 全変化認証（Full-Tree Certification）** | 本線だけでなく、**全玉方分岐内の全攻方節点**について `CookFreeAt`・変長なし・駒余りなしを証明すること。 | 作品完全性（最高水準） | 本線のみの `sakui.cert.v1` とは明確に別等級 |

---

## 2. 本線認証のみで作品全体を完全と誤認する反例 `[証明済み]`

`formal/KageroPhase2.lean` の `varCookGame`（`thm_48_mainline_only_counterexample`）により、以下の最小反例（6 節点）を構成・機械証明した：

- **構造**：`0(atk) -> [1]`、`1(def) -> [2, 3]`、`2(atk) -> [4]`、`3(atk) -> [4, 5]`、`4(def, mated)`、`5(def, mated)`。
- **本線 `0 -> 1 -> 2 -> 4`（3 手）の性質**：
  - ルート `0` は最短手数 3 手（`WPos 3 0 ∧ ¬ WPos 2 0`）。
  - 本線上の全攻方節点（`0` と `2`）は `CookFreeAt` を満たす（`CookFreeAt varCookGame 0 2 1` かつ `CookFreeAt varCookGame 2 0 4`）。
- **破綻**：玉方分岐 `1 -> 3` に入ると、攻方節点 `3` で `4` と `5` の両方が 1 手詰みとなるため、`∀ m, ¬ CookFreeAt varCookGame 3 0 m`（**変化内余詰**）が発生する。
- **結論**：本線上の攻方節点のみに `CookFreeAt` を課す証明書は**「本線無余詰（Mainline-Cook-Free）」のみを保証**し、変化内の余詰・駒余り・変長を排除できない。

---

## 3. `sakui.cert.v1` の健全性定理の補強 `[証明済み]`

`thm_48_sakui_bundle_soundness` および合成仕様に基づき、`sakui.cert.v1` は証明等級を以下の 2 段階へ厳密分離する：

1. **等級 A：`MAINLINE_SAKUI_CERTIFIED`（本線作意認証）**
   - 要件：`ub_cert`（`U` 手）＋ `lb_cert`（`U - 1` 手不詰）＋ 本線上全攻方節点の `CookFreeAt`（`c_alt.bound_plies ≥ U - i - 1`）＋ 本線末端駒余り検査。
   - 保証：`ShortestPos(root, U)` の一意性および本線上各攻方手の局所一意性（`thm_48_sakui_bundle_soundness`）。**全変化の完全性は保証しない**。
2. **等級 B：`FULL_WORK_CERTIFIED`（全変化完全性認証）**
   - 要件：等級 A に加え、DAG 内の**すべての到達可能玉方節点・全攻方節点**について、(a) 変化内 `CookFreeAt`、(b) 変化長 $\le$ 本線残余手数（変長禁止時）、(c) 変化末端駒余り検査（規範が要求する場合）を網羅すること。
