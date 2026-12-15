# TASK-63：打ち歩詰め判定の完全性・停止性証明

- **基準リポジトリ／コミット**: `/Users/ataka/kagero-tsume` (`5e590b6`), `/Users/ataka/kagero-tsume-oracle`, `/Users/ataka/kagero-tsume-theory` (`60cd107` 拡張)
- **形式化ファイル**: `formal/KageroPhase2.lean` (`section Task63UchifuzumeCompleteness`)
- **判定**: `[証明済み]`（2層再帰の整礎性・停止性、および王手・応手集合の健全性と完全性）／`[仮定依存]`（C++ 実装とオラクルの詳細差分）

---

## 1. 打ち歩詰め判定の再帰構造（`5e590b6:src/proof/verifier.cpp`）

C++ 実装における合法手生成の呼び出し階層を精査した結果、以下の厳密な 2 層構造（循環なし）であることを確認した：

- **Tier 1 (`generate_legal_checks`)**:
  - 擬似合法王手 `m` を生成し、相手玉への王手成立を確認する。
  - `uchifuzume == FORBIDDEN && m.is_drop && m.drop_pt == PAWN` の場合に限り、遷移後局面 `nk` に対して `generate_legal_evasions(nk, r)` を 1 回呼び出す。
- **Tier 0 (`generate_legal_evasions`)**:
  - `generate_shogi_legal_moves` を呼び出し、擬似合法手生成 + `is_in_check`（自玉放置の除外）のみを実行する。
  - **`generate_legal_checks` を再帰呼び出ししない**。

したがって、打ち歩詰め判定の呼び出しグラフは深さ高々 1 の DAG（2層構造）であり、無限再帰は構造的に発生し得ない。

---

## 2. Lean 4 形式検証結果（`formal/KageroPhase2.lean`）

| 定理名 | 検証内容 | ステータス | 依存公理 |
| :--- | :--- | :--- | :--- |
| `thm_63_tier0_evasions_iff` | `tier0Evasions` が「擬似応手に含まれ、かつ応手後に受方玉が王手されていない」局面と厳密に同値 | `[証明済み]` | `propext` |
| `thm_63_uchifuzume_sound_complete` | `forbidUchifuzume = true` のもと、`tier1Checks` が「擬似王手に含まれ、王手が成立し、かつ（歩打ち ∧ 合法応手空）でない」手と過不足なく同値（健全性＋完全性） | `[証明済み]` | `propext, Quot.sound` |
| `thm_63_uchifuzume_allow_all_checks` | `forbidUchifuzume = false` のもと、`tier1Checks` がすべての王手（歩打ち詰めを含む）を保存 | `[証明済み]` | `propext, Quot.sound` |

### 停止性・整礎性の証明構造

`tier0Evasions` は `tier1Checks` に依存せず、`List.filter` のみで定義されるため、`tier1Checks` は一般再帰（`partial` や `WF` 整礎再帰の明示的測度）を要さず Lean 4 の構造的停止性検査をそのまま通過する。これにより、打ち歩詰め判定の**停止性・整礎性・健全性・完全性**が単一モデル上で証明された。

---

## 3. 独立オラクル（`tsume_oracle`）との対応と差異

- **受方（玉方）の応手における打ち歩詰め扱い**:
  - 詰将棋（攻方＝先手・受方＝後手）の標準ルールでは、受方の応手は玉を逃げる・王手駒を取る・合駒をする手であり、通常は受方による逆王手での打ち歩詰めは考慮対象外または `--def-uchifuzume` オプションで制御される。
  - C++ 実装の `generate_shogi_legal_moves` は `dual_king` 等において受方側の打ち歩詰めを除外しない一方、`tsume_oracle` には `--def-uchifuzume forbid|allow`（デフォルト `forbid`）が存在する。
  - したがって、攻方側（`generate_legal_checks`）の打ち歩詰め禁止は C++ と `tsume_oracle` で完全に一致するが、逆王手を含む特殊な双玉局面（受方が歩を打って攻方玉を詰ますケース）を比較する場合は `--def-uchifuzume` の設定を明示的に整合させる必要がある（`[仮定依存]`）。

---

## 4. 結論

打ち歩詰め判定は深さ 1 の 2 層非循環構造であり、Lean 4 上で停止性・健全性・完全性が `[証明済み]` である。`tsume_oracle` との突合においては、双玉逆王手時の `--def-uchifuzume` 設定差のみを留意事項として管理する。
