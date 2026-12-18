# Phase 4 調査報告：作品の完全性判定の現状と論点（PHASE4_SURVEY）

- **対象**: ROADMAP Phase 4 の手順 1（現行仕様・実装・既知不具合の調査）。実装変更なし。
- **基準**: Kagero `main`（`d66502b` 以降）。`evaluate_composition`（`src/kagero_tsume.cpp`、`--eval`）と CLI（`--sakui-mode`、`--surplus-policy`）。

## 1. 結論
1. 現行の `evaluate_composition` は**代表 PV 1 本の各手番で代替手を調べる**もので、作品全体の網羅ではない。`complete` は「未確定分岐が 0」という bool で、ROADMAP の 4 分類（`Complete` / `CompleteWithNotes` / `Incomplete` / `Unknown`）は無い。
2. 各所見（余詰・変長・最終手非限定など）に**根拠となる証明書がない**。出力は件数と `AltFinding`（局面の ply・手・手数・種別）だけで、第三者が再検証できない。
3. 玉方の分岐は、代表 PV 上の局面でだけ調べる。**PV に現れない玉方応手の先**（別変化の中の余詰・非限定）は見ない。ROADMAP の完了条件「代表 PV の検査だけで完全性を確定しない」を満たさない。
4. 検査項目 10 のうち、実装があるのは余詰（`shorter_yozume` / `same_len_yozume`）、最終手非限定（`final_move_non_unique`）、駒余り（`surplus`）、変長（`variable_length_defence`）、無駄合（D_nominal）の一部。無い、または不十分なものは §3。

## 2. 現行実装（`evaluate_composition`）
- 入力: 先手の根局面と代表 PV。単玉（先手玉なし）の根のみを評価し、先手玉が盤上にあると何もせず返る（`root_pos.side != BLACK || king_sq[WHITE]==NONE` の早期 return。先手玉の有無そのものは見ていないが、攻方の王手生成は先手玉の存在を前提にしない）。
- PV を 1 手ずつ進め、攻方番では全王手を試して代替手を分類する。残り 1 手なら最終手の非限定・より少ない駒余り、それ以外なら短い詰み（余詰）・同手数の別詰み・駒余りの大小・手数を分ける。
- 玉方番では本手以外の応手（実の応手→合駒の順）について、無駄合を除いた最長手数 `l0` との比較で変長を検出する。
- 未確定は `unknown_branches` に数え、`complete = (unknown_branches == 0)`。
- 慣習は `ConventionRuleset`（同手数駒余り: Defect / AllowedNote。変長: Undetermined 固定）。作意は `author_intent=false`（判定しない）。

## 3. ROADMAP 検査項目の対応表
| 項目 | 現状 | 不足 |
|---|---|---|
| 余詰 | 代表 PV 上の攻方代替手で検出 | 玉方の別変化の中の余詰は未検査。証明書なし |
| 変長 | 玉方の代替応手で検出（上限 `rem+23`） | 上限超えは未確定扱い。全変化の網羅なし |
| 変化同手数 | `same_length_yozume` | 他変化では未検査 |
| 最終手非限定 | 検出（成・不成は R0 で同一視） | 最終手以外の成・不成の同値は対象外 |
| 途中手非限定 | `same_length_yozume`（PV 上のみ） | 玉方の別変化の中は未検査 |
| 駒余り | PV の持駒残りを数える | 全変化での判定なし |
| 成・不成の同値性 | 最終手のみ（R0） | 一般の同値関係は未定義 |
| 無駄合 | D_nominal（`NominalExclusionSolver`）を使用。Phase 3 の候補B（`Nominal :`）とは別系統 | 候補B との接続がない |
| 千日手 | 探索側の経路処理に依存 | 完全性判定としての扱いが未定義 |
| 単玉・双玉 | 単玉のみ評価 | 双玉の規則差異は未定義 |

## 4. 論点（所有者の裁定が要るもの）
- **D1 評価の範囲**: 代表 PV のみ／玉方の全変化（作意手順の木全体）。完了条件の要請から、**全変化**を推奨。ただし変化の数が爆発するため、予算切れは `Unknown` に落とす。
- **D2 4 分類の定義**: `Incomplete` を優先、証明不足は `Unknown`（ROADMAP 記載）。`CompleteWithNotes` に入れる所見（例: 同手数駒余りの `AllowedNote`、最終手の成・不成同値）の一覧を確定する。
- **D3 証明書**: 所見ごとの根拠を、既存の `kagero.cert.v2` と `kagero.bundle.v1` に載せるか、別形式にするか。余詰は代替手の詰み証明書（MATE）、不詰・手数下界は `ValueLowerBound` で再検証できる。**既存形式の再利用を推奨**。
- **D4 無駄合の接続**: 完全性判定の無駄合の扱いを、運用系（D_nominal）から Phase 3 候補B（`D_nominal` 区間・`CERTIFIED` / `GAP`）へ切り替える。切り替え後は、区間が確定しない所見を `Unknown` にする。
- **D5 双玉・千日手**: 双玉は範囲外（`Unknown` ではなく `Unsupported` とするか）、千日手は探索の連続王手の千日手を「攻方の負け」として扱う既存規約に従うか。
- **D6 作意**: 作意は Phase 3 の方針どおり運用値に限定し、完全性判定の `Complete` の条件に含めない。

## 5. 実施順（案）
| PR | 内容 |
|---|---|
| 4-1 | 本調査＋確定仕様（D1〜D6 の裁定後に `PHASE4_SPEC.md`） |
| 4-2 | 所見の分類器と 4 分類の判定器（既存 `evaluate_composition` を置き換え） |
| 4-3 | 所見ごとの証明書とバンドル、独立検証器の検査 |
| 4-4 | CLI（`Completeness :` 行、`--json`）、受入試験、既知の不完全作品（合成）の分類試験 |
