# TASK-72：`OBL-68-DUAL-KING` 双玉仕様整合・`GMN-00` 裁定パッケージ

- **監査対象**:
  - KT (`5e590b6` / `d352ab7`): `src/proof/verifier.cpp:259-293`
  - RT (`/Users/ataka/rust-tsume/rust-tsume/src`): `movegen.rs:962-969, 1369`, `proof.rs:2531`
  - 独立オラクル (`/Users/ataka/kagero-tsume-oracle/oracle`): `--def-uchifuzume forbid|allow`（既定 `forbid`）
  - Lean 4 モデル: `formal/KageroPhase2.lean`（`dualKingEvasions`, `thm_72_single_king_obs_equiv`, `thm_72_dual_king_uchifuzume_separation`）

---

## 1. 受方打ち歩詰め `forbid` / `allow` 両仕様の形式化 `[証明済み]`

Lean 4 で双玉対応受方応手生成関数 `dualKingEvasions` を以下のように定義した：
- `forbidDefUchifuzume = true`（`forbid`）: 自玉王手放置（`isInCheckAfter m.2 Turn.def`）の排除に加え、`hasAtkKing && m.1 (歩打ち) && isInCheckAfter m.2 Turn.atk && (tier0AtkChecks m.2).isEmpty`（攻方玉への打ち歩詰め）を除外する。
- `forbidDefUchifuzume = false`（`allow`）: 自玉王手放置のみを除外し、受方歩打ちによる逆王手打ち歩詰めを合法応手として残す。

---

## 2. 片玉における観測同値性 `[証明済み]`

- **定理 `thm_72_single_king_obs_equiv`**:
  `hasAtkKing = false`（`SINGLE_KING`）のとき、任意の盤面・手番・擬似応手集合に対して
  `dualKingEvasions false ... true s = dualKingEvasions false ... false s`
  が恒等的に成立する（`[証明済み]`、公理 `[propext, Quot.sound]` のみ）。
- したがって片玉詰将棋においては、`forbid` と `allow` の仕様差は**一切観測されず**、KT・RT・`tsume_oracle` の 3 者は完全に同値である。

---

## 3. 双玉・逆王手・連鎖打ち歩詰めの具体的反例 `[証明済み]`

### 3.1 Lean 抽象分離反例（`thm_72_dual_king_uchifuzume_separation`）

- 受方手番 `s = 0` に唯一の歩打ち擬似応手 `(true, 1)` があり、局面 `1` では受方玉への王手は解除され（`isInCheckAfter 1 def = false`）、攻方玉に王手がかかり（`isInCheckAfter 1 atk = true`）、攻方の応手が空（`tier0AtkChecks 1 = []`）とする。
- このとき `forbid` 仕様では合法応手 `[]`（詰み）、`allow` 仕様では合法応手 `[1]`（逆王手で詰み回避）となり、両仕様が分離する（`decide` により `[証明済み]`）。

### 3.2 9×9 実将棋・連鎖打ち歩詰め反例構造

RT `proof.rs:2531`（「Sougyoku where defender pawn drop interposition would be uchifuzume on attacker king」）に即した実将棋構成：
1. 攻方玉が自陣（例：9九玉）におり、周辺を金銀等で塞がれており、2手前に移動・合駒できる駒も持たない（受方 `P*9八` に対して即詰みになる状態）。
2. 攻方が受方玉（例：1一玉）に対して「歩打ち」で王手をかける（例：`P*1二`）。
3. 受方に他の合法応手が一切なく、唯一 `P*9八`（逆王手歩打ち）のみが受方玉の王手を外しつつ攻方玉へ王手をかける場合：
   - **`forbid` 仕様（日本将棋連盟ルール / RT / `tsume_oracle` 既定）**: 受方の `P*9八` は打ち歩詰め反則で非合法 → 受方の合法応手は 0 個 → 攻方の `P*1二` が**連鎖的打ち歩詰め（反則）**となり攻方不詰み。
   - **`allow` 仕様（現行 KT `5e590b6:verifier.cpp` 相当）**: 受方の `P*9八` が合法応手として残る → 攻方の `P*1二` は打ち歩詰めではなく合法手となるが、受方が `P*9八` で逃れて不詰み（あるいは別変化がある場合は手数・詰不詰が逆転し得る）。

---

## 4. KT / RT / `tsume_oracle` 差異整理

| 項目 | KT (`5e590b6:verifier.cpp`) | RT (`rust-tsume`) | `tsume_oracle` |
|---|---|---|---|
| 片玉 (`SINGLE_KING`) | `forbid`（`generate_legal_checks`） | `forbid` | `forbid` |
| 双玉 (`DUAL_KING`) 攻方打ち歩詰め | `forbid`（`generate_legal_checks`） | `forbid` | `forbid` |
| 双玉 (`DUAL_KING`) 受方打ち歩詰め | **未検査（実質 `allow`）** | **`forbid`**（`movegen.rs:962-969, 1369`） | `--def-uchifuzume forbid\|allow`（**既定 `forbid`**） |
| 影響範囲 | 双玉証明書のみ（片玉無影響） | 双玉整合済み | 両仕様テスト可能 |

---

## 5. `forbid` 統一の数学的妥当性と `GMN-00` 裁定用パッケージ

1. **数学的妥当性**:
   - 実将棋（日本将棋連盟対局規定）では先後対称に打ち歩詰めを反則としており、手番対称性・RT/Oracle 既定との整合性の観点から **`forbid` 統一が唯一自然な仕様**である。
   - 計算構造上も、`DUAL_KING` 時のみ `generate_shogi_legal_moves` / `generate_legal_evasions` に「歩打ちかつ相手玉に王手かつ相手合法応手が空なら除外」という **3 層非循環フィルタ**（深さ上限 2 で停止性保存）を追加するだけで完結する。
2. **影響範囲**:
   - **片玉（`SINGLE_KING`）**: `thm_72_single_king_obs_equiv` により既存証明書・Stage 2A〜2E テストへの影響は **ゼロ**。
   - **双玉（`DUAL_KING`）**: `forbid` 採用時は、`verifier.cpp` の双玉応手生成に上記フィルタを追加し、`Ruleset` に明示フラグまたは `DUAL_KING` 既定規約として記載する必要がある。
3. **`GMN-00` への裁定依頼事項**:
   - `DUAL_KING` における受方打ち歩詰め仕様を **`forbid`（RT / `tsume_oracle` 既定準拠）** として公式仕様に確定することの是非を裁定されたい（本報告書では公式仕様ファイルの変更は実施していない）。
