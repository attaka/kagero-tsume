# TASK-22：無駄合・作意オラクル強化報告書（GMN-01 TASK-46〜50 整合）

- **実装ファイル**：`oracle/verifier/mudaai_sakui_oracle.py`
- **機械出力**：`oracle/results/mudaai_sakui_report.json`
- **参照数学成果**：GMN-01 TASK-46〜50（コミット `5e477e7`）

## 1. 強化内容と設計原則

GMN-01 の最新数学成果（逐次安全縮約、極大安全縮約と最大安全縮約の分離、非合流性、`varCookGame` による Grade A / Grade B 分離、作意集合と代表手順の分離）を `mudaai_sakui_oracle.py` へ全面反映した。

- **非合流性の厳格取り扱い**：複数の極大安全縮約（Maximal Safe Reduction）が存在し、かつ最大安全縮約（Greatest Safe Reduction）が存在しない場合、単一の縮約結果を無条件で唯一の正解として扱うことを明示的に禁止し、全極大安全縮約集合と縮約順序による作意集合の差異（`sakui_divergence_across_maximal_sets`）を出力する。
- **作意集合と代表手順の分離**：受方に複数の等価な最善応手（非限定応手）が存在する場合、作意集合全体（`sakui_set_size`）と代表 PV（`representative_pv`）を分離し、`is_unique_sakui_line = false` として正確に記録する。
- **Grade A（主手順余詰なし）と Grade B（変化余詰なし）の分離**：`sakui.cert.v1` において Grade B を主張しながら変化手順に余詰を含む偽造証明書を独立検証器が拒否する。

## 2. 実測結果（`mudaai=5/5, sakui=6/6, adv=7/7`、exit 0）

### 2.1 無駄合・逐次安全縮約・非合流性コーパス（5/5 PASS）

| ID | 局面特徴 | 極大安全縮約数 | 最大安全縮約 | 非合流性 | 縮約順序による作意集合差異 |
|---|---|---:|:---:|:---:|:---:|
| `CE-SHOGI-01` | 2合駒（明示 `pl`、3手） | 2 | NO | `True` | `True` |
| `CE-SHOGI-02` | 6合駒（`remaining`、3手） | 6 | NO | `True` | `True` |
| `CE-MOVING-INTERP-03` | 移動合（5手） | 1 | YES | `False` | `False` |
| `CE-MIDDLE-INTERP-04` | 中合（距離2・3＋近接合、`7lk/7l1/9/9/7+Rp/8L/9/9/9 b p 1`、3手） | 3 | NO | `True` | `True` |
| `CE-CONSEC-INTERP-05` | 連続合駒（`... b 2p 1`、5手） | 2 | NO | `True` | `True` |

### 2.2 作意判定・余詰・非限定・駒余りコーパス（6/6 PASS）

| ID | 判定カテゴリ | 特徴 | 証明書検証 |
|---|---|---|:---:|
| `SAKUI-CLEAN-01` | `CLEAN_GRADE_B` | 1手・駒余りなし・変化余詰なし | PASS |
| `SAKUI-CLEAN-02` | `CLEAN_GRADE_B` | 5手・駒余りなし・変化余詰なし | PASS |
| `SAKUI-COOKED-01` | `COOKED` | 攻方初手複数詰み（余詰検出） | PASS |
| `SAKUI-LEFTOVER-01` | `COOK_FREE_WITH_LEFTOVER` | 余詰なし・攻方駒余り検出 | PASS |
| `SAKUI-NONUNIQUE-DEF-01` | `COOK_FREE_WITH_LEFTOVER` | 3手・受方非限定（`sakui_set_size = 3`, `is_unique_sakui_line = False`） | PASS |
| `SAKUI-CORRIDOR-09` | `CLEAN_GRADE_B` | 9手回廊・Grade B 認証 | PASS |

### 2.3 `sakui.cert.v1` 敵対的検証（7/7 PASS）

`SAKUI_ADV_01..07` 全 7 件（非合流局面での唯一縮約主張の偽造、Grade B における変化余詰の隠蔽、余詰局面の清浄偽装、駒余り隠蔽、別局面プレフィックスの流用等）を独立検証器がすべて拒否することを確認した。

## 3. 認識論的分類

- **PROVEN**：逐次安全縮約による詰み手数保存（`thm_seq_safe_reduction_preserves_win`）、極大≠最大・非合流性の存在証明（`thm_mudaai_non_confluent_and_no_greatest`）、および Grade B ⇒ Grade A と Grade A ⇏ Grade B の厳格分離（`thm_gradeB_implies_gradeA`, `thm_gradeA_not_implies_gradeB`）を Lean 4 で機械証明済み（TASK-25）。
- **EMPIRICALLY_VERIFIED**：実将棋 9×9 盤面における移動合・中合・連続合駒・余詰・非限定・駒余り・敵対的 `sakui.cert.v1` の全 18 件（5+6+7）を独立検証済み。
- **UNPROVEN**：大規模長手数局面における全極大安全縮約列挙の多項式時間アルゴリズム（計算量上は指数爆発するため、小規模局面の独立参照判定器として位置づける）。
