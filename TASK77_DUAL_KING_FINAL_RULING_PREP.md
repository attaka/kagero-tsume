# TASK-77：双玉規則の最終裁定準備

**担当**: 独立数学監査担当 (`GMN-01`)
**基準コミット**: `9656154`（作業ブランチ `audit/phase2-theory`）
**対象**: 双玉詰将棋における受方打ち歩詰め（`forbid` / `allow`）の規則根拠、実将棋9×9分離反例、KT / RT / `tsume_oracle` 差分試験仕様

---

## 1. `forbid` / `allow` の規則的根拠と各層実装の現状

双玉局面で受方が「攻方玉に対する打ち歩詰めとなる逆王手」を打てるか否かについて、公式ツール・実装間で以下の不整合が存在する。

| 対象 | 該当箇所 | 現在の挙動 | 根拠・性質 |
| :--- | :--- | :--- | :--- |
| **RT (`rust-tsume`)** | `src/movegen.rs:962-975, 1369-1399` | **`forbid`**（`has_opp_king` 時に受方打ち歩詰めを禁止） | `[実測済み]`（L1393: `"a defender pawn drop that mates the attacker's king by reverse check is equally illegal"`） |
| **KT (`kagero-tsume`)** | `src/proof/verifier.cpp:259-293` | **`allow`**（`generate_legal_evasions` が `generate_shogi_legal_moves` をそのまま返し、受方打ち歩詰めを除外しない） | `[実測済み]`（`generate_legal_checks` L265-293 のみ `UchifuzumeMode::FORBIDDEN` を適用） |
| **`tsume_oracle`** | `oracle/tsume_oracle` | **`forbid` / `allow` 切替可能**（`--def-uchifuzume forbid\|allow`、既定 `forbid`） | `[実測済み]` |

将棋の一般ルール（日本将棋連盟対局規定）では打ち歩詰めは先後問わず反則であり、RT および `tsume_oracle` の既定値（`forbid`）が通常将棋規則に整合する。一方、KT の `verifier.cpp` は攻方手番のみ `uchifuzume` を検査しているため、双玉局面では受方逆王手打ち歩詰めを合法と扱う（実質 `allow`）。

---

## 2. 逆王手・移動合・打ち歩詰め・連続王手の相互作用

1. **逆王手 × 打ち歩詰め**:
   受方が攻方玉へ歩を打って王手をかけた際、その歩が取り返せず攻方玉に一切の合法応手（王手回避手）がない場合、`forbid` では当該歩打ちが反則（除外）となり、`allow` では合法応手（受方の勝利・不詰）となる。
2. **移動合との分離**:
   盤上の歩を動かして逆王手で詰ます「突き歩詰め」は通常将棋でも合法であるため、`forbid` / `allow` の双方で合法応手となる。分離が生じるのは**「歩の打込み（`P*`）」かつ「攻方玉が即詰み」**の場合に限られる。
3. **連続王手（千日手・王手千日手）との相互作用**:
   受方逆王手により攻方が王手を外しながら再び王手をかけ直す場合、あるいは攻方の「打ち歩詰め回避の義務」と連続王手の千日手判定が交錯する局面では、受方打ち歩詰めが合法か否かで探索木の終端（`NO_MATE` か継続か）が分岐する。

---

## 3. 実将棋9×9の合法局面による分離反例（`tsume_oracle` 実測済み）

形式モデル上の分離定理 `thm_72_dual_king_uchifuzume_separation` `[証明済み]` を、実将棋9×9盤上の合法局面として具体化し、`tsume_oracle`（`--white-hand explicit`）で検証した。

- **分離反例 SFEN**:
  `5R3/3G+pn+p2/5k+p2/2BN1p+p2/1r1BKN3/3PLP3/9/9/9 w p 1`

### 3.1 合法手集合の分離実測（`--list-moves`）

| モード | 生出力（stdout） | 合法応手数 | 差分の手 |
| :--- | :--- | :--- | :--- |
| `--def-uchifuzume forbid` | `{"count":1,"moves":["8e6e"]}` | 1 | `P*5d` を打ち歩詰めとして除外 |
| `--def-uchifuzume allow` | `{"count":2,"moves":["8e6e","P*5d"]}` | 2 | `P*5d`（受方逆王手打ち歩詰め）を合法手として許可 |

### 3.2 詰み判定結果の分離実測（`--max-plies 7`）

- **`--def-uchifuzume forbid`**:
  `{"sfen":"5R3/3G+pn+p2/5k+p2/2BN1p+p2/1r1BKN3/3PLP3/9/9/9 w p 1","max_plies":7,"verdict":"MATE","abort_reason":"none","plies":4,"shortest_guaranteed":true,"path_dependent":false,"surplus_count":2,"pv":["8e6e","7d6e","B*5d","6e5d"],"stats":{"nodes":952,"mate_leaves":36,"no_check_leaves":3,"rep_leaves":0,"bound_exhausted_leaves":678,"elapsed_ms":9.694},...,"def_uchifuzume":"forbid"}`
  → **4手詰 (`MATE`)**。
- **`--def-uchifuzume allow`**:
  `{"sfen":"5R3/3G+pn+p2/5k+p2/2BN1p+p2/1r1BKN3/3PLP3/9/9/9 w p 1","max_plies":7,"verdict":"UNBOUNDED_NO_MATE","abort_reason":"none","plies":-1,"shortest_guaranteed":false,"path_dependent":false,"surplus_count":-1,"pv":[],"stats":{"nodes":953,"mate_leaves":36,"no_check_leaves":4,"rep_leaves":0,"bound_exhausted_leaves":678,"elapsed_ms":9.615},...,"def_uchifuzume":"allow"}`
  → **不詰 (`UNBOUNDED_NO_MATE`)**（`no_check_leaves` が `3` から `4` へ増加）。

同一の合法9×9局面において、`forbid` と `allow` は**合法手集合・詰み判定 (`MATE` vs `UNBOUNDED_NO_MATE`) の双方を完全に分離する** `[実測済み]`。

---

## 4. KT / RT / `tsume_oracle` 差分試験仕様

| 試験 ID | 対象 SFEN | 検証項目 | 期待結果（`forbid` 統一時） | 現状の乖離 |
| :--- | :--- | :--- | :--- | :--- |
| `DIFF-DK-01` | 上記分離 SFEN | `--list-moves` 出力集合 | `["8e6e"]` のみ（`count=1`） | KT は `P*5d` を含め不一致 |
| `DIFF-DK-02` | 上記分離 SFEN | `--max-plies 7` 判定 | `MATE`（4手） | KT は `NO_MATE` となり不一致 |
| `DIFF-DK-03` | 単玉詰将棋回帰群（`z010` 等） | 片玉時の判定一致 | `forbid` と `allow` が完全一致 | 一致（`thm_72_single_king_obs_equiv`） |

---

## 5. 単玉（`SINGLE_KING`）に対する後方互換性保証

- **`thm_72_single_king_obs_equiv` `[証明済み]`**:
  攻方玉が存在しない単玉局面（`hasAtkKing = false`）においては、受方による「攻方玉への逆王手打ち歩詰め」は定義上発生し得ないため、`forbid` と `allow` の合法応手リストは**恒等的に一致**する。
- したがって、`GMN-00` が双玉規則として `forbid` / `allow` のいずれを正本採択しても、既存の単玉詰将棋に対する全定理・全証明・全ベンチマーク結果への後方互換性は完全に保たれる。

---

## 6. `GMN-00` 裁定留保事項

双玉規則の最終採択権は `GMN-00` に留保する。ただし実装整合上の事実として、RT（`forbid`）と KT（`verifier.cpp` 実質 `allow`）は現在逆の挙動を示しており、双玉問題を扱う場合は `GMN-00` 裁定に従っていずれか一方へ統一し、証明書ヘッダへ `def_uchifuzume` モードを記録する必要がある。
