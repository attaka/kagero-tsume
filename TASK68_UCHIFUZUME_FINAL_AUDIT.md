# TASK-68：打ち歩詰め完全性の最終監査

- **監査対象**:
  - **KT (`5e590b6`)**: `src/proof/verifier.cpp:259-293`（`generate_shogi_legal_moves`, `generate_legal_evasions`, `generate_legal_checks`）
  - **RT (`/Users/ataka/rust-tsume/rust-tsume/src`)**: `movegen.rs:962-969, 1369`, `proof.rs:2531`
  - **独立オラクル (`tsume_oracle`)**: `/Users/ataka/kagero-tsume-oracle/oracle`（`--def-uchifuzume forbid|allow`）
  - **Lean 4 モデル**: `formal/KageroPhase2.lean` Section `Task63UchifuzumeCompleteness`（`tier0Evasions`, `tier1Checks`, `thm_63_tier0_evasions_iff`, `thm_63_uchifuzume_sound_complete`, `thm_63_uchifuzume_allow_all_checks`）

---

## 1. 2層非循環モデルの構造と停止性 `[証明済み]`

KT `verifier.cpp` の合法手生成は以下の **2 層（Tier 0 / Tier 1）非循環構造** を持つ：

1. **Tier 0 (`generate_legal_evasions` / `tier0Evasions`)**:
   - `generate_shogi_legal_moves` を呼び出し、擬似合法手から `!is_in_check(nk, k.turn)`（自玉王手放置の排除）のみをフィルタする。
   - **打ち歩詰め判定を再帰呼び出ししない**。
2. **Tier 1 (`generate_legal_checks` / `tier1Checks`)**:
   - 擬似合法手から `!is_in_check(nk, k.turn)` かつ `is_in_check(nk, def)` を抽出し、`uchifuzume == FORBIDDEN && m.is_drop && m.drop_pt == PAWN` の場合のみ Tier 0 (`generate_legal_evasions(nk, r).empty()`) を 1 回呼び出す。

この構造により再帰の深さは最大 1（Tier 1 → Tier 0）で打ち切られ、停止性・整礎性・入出力の必要十分条件は `thm_63_tier0_evasions_iff` および `thm_63_uchifuzume_sound_complete` として `[証明済み]` である。

---

## 2. 片玉・双玉・逆王手・連鎖打ち歩詰めの網羅監査

### 2.1 片玉（`SINGLE_KING`）における完全性 `[証明済み]`（`OBL-IMPL-01` 除く）

- **前提**: 片玉詰将棋では攻方に玉が存在しない（`attacker king = none`）。
- **性質**: 受方のいかなる応手（歩打ちを含む）も「攻方玉に王手をかけること」が不可能であるため、**受方の打ち歩詰めは定義上発生し得ない**。
- **結論**:
  - 受方応手生成（Tier 0）が打ち歩詰めを検査しなくても、実将棋の合法応手を 1 手も欠落・過剰生成しない。
  - したがって攻方王手（Tier 1）の打ち歩詰め判定も Tier 0 呼び出しのみで**健全かつ完全**であり、連鎖的打ち歩詰めも片玉では原理的に発生しない。

### 2.2 双玉（`DUAL_KING`）・逆王手・連鎖打ち歩詰め `[構文対応]` + 仕様差特定

双玉局面では、受方が攻方玉へ**逆王手（歩打ち含む）**を行うことが可能となり、以下の連鎖構造が発生する：

1. **受方歩打ち逆王手（1次連鎖）**:
   - 攻方の王手に対し、受方が「歩を打って逆王手をかけ、攻方玉を詰ます」応手。
   - 実将棋（日本将棋連盟ルール / RT / `tsume_oracle` 既定）では、受方の打ち歩詰めも反則（禁手）であるため、**その歩打ち逆王手は非合法**となる。
2. **連鎖的打ち歩詰め（2次連鎖）**:
   - 攻方が「歩を打って」受方玉に王手をかけたとき、受方に他の応手がなく、唯一の「歩打ち逆王手」が受方にとって打ち歩詰め（反則）になる場合。
   - 受方打ち歩詰めが**禁止**されるなら、受方に合法応手が 0 個となるため、最初の攻方歩打ちは**攻方の打ち歩詰め（反則）**となる。
   - 逆に受方打ち歩詰めが**許容**されるなら、受方に合法応手が 1 個残るため、最初の攻方歩打ちは**打ち歩詰めではない合法手**となる。

---

## 3. KT / RT / `tsume_oracle` 間の仕様差と実装欠陥の分離

| 項目 | KT (`5e590b6:verifier.cpp`) | RT (`rust-tsume`) | `tsume_oracle` | 分類 |
|---|---|---|---|---|
| 片玉 (`SINGLE_KING`) 攻方打ち歩詰め | 禁止 (`FORBIDDEN` 既定) | 禁止 | 禁止 | **3者一致** |
| 片玉 (`SINGLE_KING`) 逆王手・連鎖 | 発生しない（攻方玉なし） | 発生しない | 発生しない | **3者一致** |
| 双玉 (`DUAL_KING`) 受方打ち歩詰め | `generate_shogi_legal_moves` で**未検査**（事実上 `allow` 動作） | `movegen.rs:962-969, 1369`・`proof.rs:2531` で**両者禁止** | `--def-uchifuzume forbid\|allow`（既定 `forbid`） | **仕様差**（KT の `DUAL_KING` 方針未明文化） |
| 双玉 (`DUAL_KING`) 連鎖打ち歩詰め | 2層非循環（最大1段）のため受方逆王手打ち歩詰めを合法応手として残す | 3層（受方側も `is_uchifuzume` 検査） | `forbid` 設定時は受方側も禁止 | **仕様差**（双玉時のみ影響） |

### 監査判定

1. **片玉（`SINGLE_KING`）**: KT の 2 層非循環モデルは実将棋の合法応手を欠落させず、仕様差も実装欠陥も存在しない（`[証明済み]`、C++ AST 抽出 `OBL-IMPL-01` は別途）。
2. **双玉（`DUAL_KING`）**:
   - これは「片玉ソルバのバグ」ではなく、**KT `verifier.cpp` が双玉時の受方打ち歩詰めを `--def-uchifuzume allow` 相当で扱っている仕様差**である（`OBL-68-DUAL-KING`）。
   - 双玉証明書の公式受入には、(a) 公式仕様で `--def-uchifuzume forbid`（RT / 日本将棋連盟ルール準拠）を採用するか `allow` を明文化するかの裁定、および (b) `forbid` 採用時には KT `generate_shogi_legal_moves` / `generate_legal_evasions` に `DUAL_KING` 時の受方打ち歩詰め検査（`is_in_check(nk, atk)` のときのみ最大 1 段の応手有無検査、全体では最大 3 層非循環）を追加する実装対応が必要である。
