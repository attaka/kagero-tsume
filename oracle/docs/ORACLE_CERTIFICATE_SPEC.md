# 独立証明木証明書仕様・ゼロトラスト検査器報告書 (`ORACLE_CERTIFICATE_SPEC.md`)

- **証明書スキーマ**: `oracle.cert.v1`
- **出力機能**: `oracle/src/tsume_oracle.cpp` (`--emit-cert <path|->`)
- **独立規則エンジン**: `oracle/verifier/independent_shogi.py`（C++ オラクル・Kagero 本体の双方から構造的に完全独立した純 Python 実装）
- **ゼロトラスト検査器**: `oracle/verifier/cert_checker.py`

---

## 1. 設計原則（ゼロトラスト検証） `[PROVEN]`

本証明書検査器は**探索器（オラクル本体または外部ソルバ）の判定結果・手数・`path_dependent` フラグ・合法手生成を一切信用しない**。検査器は以下をすべて独立に再計算し、1 項目でも不整合があれば証明書を即座に拒否する：

1. `initial_sfen` を独自の厳格 SFEN パーサ（`independent_shogi.parse_sfen_strict`）で再パース・駒総数／二歩／行き所のない駒／非手番玉王手放置を再検証。
2. `prefix_moves` を 1 手ずつ合法性検査しながら適用し、探索開始局面 $s_{\text{root}}$ と初期祖先履歴 $H_0$ を独立に再構築。
3. 証明木の各節点において、現在局面 $s$・現在履歴 $H$・現在残余手数 $d$ を追跡し、以下を独立に検証する：
   - **手番整合性**: OR 節点＝攻方（`b`）、AND 節点＝玉方（`w` かつ王手状態）。
   - **全玉方合法応手の完全被覆**（`AND_ALL`）および**全攻方合法王手の完全被覆**（`OR_ALL`）：独自合法手生成器で計算した集合と**厳密集合一致**（欠落・余剰・重複をすべて禁止）。
   - **終端条件**: `MATED`（玉方王手かつ合法応手 0 かつ非反復）、`NO_CHECKS`（攻方合法王手 0）、`REPETITION`（ポリシー $\Pi$ に従い $\text{Rec}_\Pi(H)$ 中に $\text{rep\_threshold} - 1$ 個以上の一致祖先が存在）、`BOUND_EXHAUSTED`（$d = 0$ かつ `terminal_order` に整合）。
   - **深度境界**: ルートで $d = \text{max\_plies}$、1 手進めるごとに $d \leftarrow d - 1$、すべての節点で $d \ge 0$。
   - **主張値との照合**: 証明書木から独立計算した `verified_verdict`, `verified_plies`（詰みの場合）, `verified_path_dependent` が探索器の主張値と矛盾しないことを照合。

---

## 2. 証明書種別の厳密な区別 (`oracle.cert.v1`) `[PROVEN]`

| `cert_kind` | 対応判定値 | 許可される節点種別 | 禁止される葉 | 数学的意味 |
|---|---|---|---|---|
| `MATE_PROOF` | `MATE` | `OR_CHOICE`, `AND_ALL`, `MATED` | `NO_CHECKS`, `REPETITION`, `BOUND_EXHAUSTED` | すべての玉方合法応手に対し `max_plies` 手以内で強制詰みに至る戦略木 |
| `UNBOUNDED_NO_MATE_PROOF` | `UNBOUNDED_NO_MATE` | `OR_ALL`, `AND_CHOICE`, `NO_CHECKS`, `REPETITION` | `MATED`, `BOUND_EXHAUSTED` | 手数上限に一切依存せず、すべての攻方王手に対し詰みを回避する反駁戦略木 |
| `BOUNDED_NO_MATE_PROOF` | `BOUNDED_NO_MATE` | `OR_ALL`, `AND_CHOICE`, `NO_CHECKS`, `REPETITION`, `BOUND_EXHAUSTED` | `MATED`（かつ少なくとも 1 つの `BOUND_EXHAUSTED` 葉を含むこと） | `max_plies` 手以内では詰まないことの反駁戦略木（手数延長で詰む可能性を排除しない） |
| `NONE` | `UNKNOWN` | `root: null` | — | 資源枯渇により未確定（証明書として受理されない） |

---

## 3. JSON スキーマ定義 (`oracle.cert.v1`)

```json
{
  "schema": "oracle.cert.v1",
  "cert_kind": "MATE_PROOF | UNBOUNDED_NO_MATE_PROOF | BOUNDED_NO_MATE_PROOF | NONE",
  "initial_sfen": "<SFEN>",
  "prefix_moves": ["<USI>", "..."],
  "max_plies": 3,
  "claimed_verdict": "MATE | UNBOUNDED_NO_MATE | BOUNDED_NO_MATE | UNKNOWN",
  "claimed_plies": 3,
  "claimed_shortest_guaranteed": true,
  "claimed_path_dependent": false,
  "policy": {
    "history_contract": "contract_b | contract_a",
    "rep_threshold": 2,
    "rep_key": "exact | inferior_hand",
    "white_hand": "remaining | explicit",
    "def_uchifuzume": "forbid | allow",
    "terminal_order": "rep_first | bound_first",
    "model": "strict"
  },
  "root": { "...": "CertNode | null" }
}
```

### `CertNode` の構造
- `OR_CHOICE` / `AND_CHOICE`: `{"kind": "...", "plies_left": d, "move": "<USI>", "child": <CertNode>}`
- `AND_ALL` / `OR_ALL`: `{"kind": "...", "plies_left": d, "branches": [{"move": "<USI>", "child": <CertNode>}, ...]}`
- `MATED` / `NO_CHECKS` / `BOUND_EXHAUSTED`: `{"kind": "...", "plies_left": d}`
- `REPETITION`: `{"kind": "REPETITION", "plies_left": d, "matched_ancestor_indices": [i1, ...]}`

---

## 4. 構造的独立性（実装の二重化） `[PROVEN]`

| コンポーネント | C++ オラクル (`tsume_oracle.cpp`) | Python 独立検査器 (`independent_shogi.py` + `cert_checker.py`) |
|---|---|---|
| 言語・実行系 | C++20 (`-Wall -Wextra -Werror -pedantic`) | Python 3 標準ライブラリのみ |
| 盤面表現 | 固定長 2 次元配列 `board[y][x]`（0-indexed, x=file 9..1） | 疎辞書 `dict[(file, rank)]`（1-indexed, file 1..9） |
| 利き判定 | `switch` 分岐による幾何判定 | 明示的ステップ表 `STEP_DELTAS` ＋レイ方向表 `RAY_DIRS` |
| 合法手突合結果 | — | Task 4 P2 にて 700 局面（攻方 500 ＋玉方 200）で**不一致 0 件** (`EMPIRICALLY_VERIFIED`) |

---

## 5. 敵対的改ざんテストおよび大規模検証結果 `[EMPIRICALLY_VERIFIED]`

### 5.1 敵対的改ざんセルフテスト (`cert_checker.py --test-adversarial`): **11/11 PASS**

| テスト ID | 種別 | 内容 | 期待結果 | 実測 |
|---|---|---|---|---|
| `T01` | 正常受理 | 1 手詰み `MATE_PROOF` | ACCEPT | PASS |
| `T02` | 正常受理 | 3 手詰み `MATE_PROOF`（全応手被覆） | ACCEPT | PASS |
| `T03` | 正常受理 | 境界枯渇 `BOUNDED_NO_MATE_PROOF` | ACCEPT | PASS |
| `T04` | 正常受理 | 4 手反復 `UNBOUNDED_NO_MATE_PROOF` | ACCEPT | PASS |
| `T05` | 改ざん拒否 | `AND_ALL` から玉方合法応手を 1 手削除（欠落偽詰み） | REJECT | PASS |
| `T06` | 改ざん拒否 | `UNBOUNDED_NO_MATE_PROOF` に `BOUND_EXHAUSTED` 葉を混入 | REJECT | PASS |
| `T07` | 改ざん拒否 | `OR_ALL` から攻方合法王手を 1 手削除（偽不詰み） | REJECT | PASS |
| `T08` | 改ざん拒否 | 履歴一致が存在しない局面で `REPETITION` 葉を偽装 | REJECT | PASS |
| `T09` | 改ざん拒否 | 応手が残っている局面で `MATED` 葉を偽装 | REJECT | PASS |
| `T10` | 改ざん拒否 | `plies_left` を不正改ざん（深度境界違反） | REJECT | PASS |
| `T11` | 改ざん拒否 | `OR_CHOICE` に非合法手（非王手／盤外）を混入 | REJECT | PASS |

### 5.2 大規模実測検証（Task 2 G5 ＋ Task 4 P3・P6・P7）
- `ghi_research.py` G1–G5: **162 件**の証明書を独立検証 $\implies$ 失敗 **0 件**。
- `property_tests.py` P3（重点エッジ 9 局面）＋ P6（資源制限非 `UNKNOWN` 113 件＋`UNKNOWN` 207 件の `NONE` 拒否確認）＋ P7（ランダム 150 局面：`BOUNDED_NO_MATE_PROOF` 103 / `UNBOUNDED_NO_MATE_PROOF` 38 / `MATE_PROOF` 9）$\implies$ 失敗 **0 件**。

---

## 6. 制限事項・未証明事項

- **証明書サイズ `[PROVEN]`**: 本証明書は TT 圧縮を行わない全幅木表現であるため、小規模局面（概ね $\le 7$ 手、ノード数数万以下）の参照検証用途に適する。大規模局面向けの DAG / 閉位置戦略圧縮形式（`AD-04`）との橋渡しは `CROSS_ENGINE_ORACLE_SPEC.md` で定義する。
- **検査器自身の形式的検証**: `independent_shogi.py` と `cert_checker.py` は C++ オラクル・Rust `rust-tsume` との独立三者突合および 15 種敵対的テストで `EMPIRICALLY_VERIFIED` だが、定理証明支援系（Coq/Lean 等）による機械検証は未実施（`UNPROVEN`）。

---

## 7. 拡張仕様と実測検証（TASK-07・TASK-08）

### 7.1 `shorter_refutation` による最短手数保証のゼロトラスト検証（TASK-07）
- `oracle.cert.v1` に `shorter_refutation` フィールド（`BOUNDED_NO_MATE_PROOF` または `null`）を導入。
- `claimed_shortest_guaranteed == true` かつ証明木高さ $h \ge 2$ の場合、検査器 `cert_checker.py` は `shorter_refutation` に対し以下を独立検査する：
  1. `cert_kind == "BOUNDED_NO_MATE_PROOF"` かつ `initial_sfen` / `prefix_moves` / `policy` が主証明書と完全一致。
  2. `max_plies == h - 2`（OR ルート奇数手詰み）または `h - 1`。
  3. `verify_certificate(shorter_refutation)` がゼロトラストで受理されること。
- **敵対的テスト拡充結果（`cert_checker.py --test-adversarial`）**: **15/15 PASS**（`T01`–`T11` に加え、`T12` 随伴欠落偽造拒否、`T13` 上界過小偽造拒否、`T14` 随伴内部改竄拒否、`T15` `--any-mate` 正常受理）。

### 7.2 `oracle.cert.v1` $\to$ `positional.nomate.v1` 正規化変換器（TASK-08）
- `oracle/verifier/cert_normalizer.py` を新規実装し、空履歴ルート（`prefix_moves == []`、`history_contract == "contract_b"`、`rep_key == "exact"`）の `UNBOUNDED_NO_MATE_PROOF` を位置的不詰み証明書 `positional.nomate.v1`（各 `ExactKey` に一意の `state_id`、OR 状態は全王手遷移を被覆、AND 状態は単一の合法応手 `chosen_move` と遷移先を保持）へ正規化する。
- **Collapse Lemma 正規化アルゴリズム `[PROVEN]`**: DFS 証明木内の同一 AND `ExactKey` に複数応手が現れた場合、最小深度（または最初に現れた合法閉包）の単一選択へ縮約し、ルートからの BFS 到達可能状態のみを残すことで位置戦略の閉性を保存する（TASK-18 にて Lean 4 定理 `thm_positional_nomate_sound` / `thm_collapse_tree_to_positional` として機械証明済み）。
- **ゼロトラスト独立検査器 `verify_positional_nomate` 結果**:
  - 敵対的改竄テスト（`N01`–`N07`: 正常受理、ルート欠落、OR 王手欠落、AND 非合法応手、閉包外遷移、到達不能孤立サイクル、重複 `ExactKey`）: **7/7 PASS**（`EMPIRICALLY_VERIFIED`）。
  - **G5 全件回帰テスト（23 件の複数選択 AND 事例を含む）**: **152/152** の `UNBOUNDED_NO_MATE_PROOF` すべてが `positional.nomate.v1` へ正規化され、ゼロトラスト独立検証を **失敗 0 件** で通過（`oracle/results/cert_normalizer_g5.json`、`EMPIRICALLY_VERIFIED`）。

---

## 8. 最短証明厳格化と作意手順証明書 `sakui.cert.v1`（TASK-14・TASK-17・TASK-18）

### 8.1 TASK-14：`shorter_refutation` 厳格検査と敵対的テスト `T16`–`T21` `[PROVEN]` / `[EMPIRICALLY_VERIFIED]`
- `cert_checker.py` に対し以下の厳格検査を追加し、`--test-adversarial` を **21/21 PASS** へ拡充した：
  - `T16_policy_mismatch_in_shorter_refutation`: 随伴証明の `policy`（例：`white_hand` や `rep_key`）改竄を拒否。
  - `T17_prefix_mismatch_in_shorter_refutation`: 随伴証明の `prefix_moves` 不一致を拒否。
  - `T18_sfen_mismatch_in_shorter_refutation`: 随伴証明の `initial_sfen` 不一致を拒否。
  - `T19_unbounded_nomate_as_shorter_refutation`: `UNBOUNDED_NO_MATE_PROOF` を随伴証明として偽装する攻撃を拒否。
  - `T20_valid_and_root_2ply_even_shortest_mate`: 玉方手番（AND ルート）からの 2 手最短詰み＋`d=0` `BOUNDED_NO_MATE_PROOF` を正当受理。
  - `T21_non_null_shorter_refutation_on_1ply_mate`: $h = 1$（自明最短）での不要な随伴証明添付を拒否。
- `inferior_hand` で生成した `REPETITION` 葉を `exact` 証明書へ密輸する攻撃も `cert_checker.py` により拒否される（TASK-15 で確認済み）。

### 8.2 TASK-17：作意手順認証バンドル `sakui.cert.v1` `[PROVEN]` / `[EMPIRICALLY_VERIFIED]`
- `oracle/verifier/mudaai_sakui_oracle.py` にて、GMN-01 `TASK-34`（`CookFreeAt` 定理）に基づく作意手順証明書スキーマ `sakui.cert.v1` および独立ゼロトラスト検査器 `verify_sakui_certificate` を実装した。
- **構成要素**:
  1. `mainline`: 申告作意手順 $[a_1, d_1, \dots, a_m]$ の全合法性（攻方王手・玉方応手・終端 `MATED`）および `leftover_hand`（余り駒フラグ）。
  2. `mainline_defense_certificates`: 各攻方手 $a_i$ 後の全合法応手に対する強制詰み `oracle.cert.v1`（`MATE_PROOF`）。
  3. `alternative_attack_refutations`: 作意上の各攻方節点 $s_i$ における作意手 $a_i$ 以外の**全合法王手** $a' \neq a_i$ に対し、残余手数 $B_i = (2m - 1) - 2i$ 以内で詰まないことを独立証明する `BOUNDED_NO_MATE_PROOF` または `UNBOUNDED_NO_MATE_PROOF`。
- **判定値**: `COOK_FREE_CLEAN`（余詰めなし・余り駒なし）／`COOK_FREE_WITH_LEFTOVER`（余詰めなし・余り駒あり）／`COOKED`（代替王手で詰みあり）／`UNKNOWN`（資源制限等で未確定）。
- **実測結果**: 作意認証 5/5 PASS、敵対的改竄テスト（`SAKUI_ADV_01..04`: 正常受理、代替王手反駁欠落拒否、余り駒フラグ偽造拒否、予算不足の代替証明拒否）**4/4 PASS**（詳細は `oracle/docs/MUDAAI_SAKUI_ORACLE_REPORT.md`）。

### 8.3 TASK-18：Lean 4 による検査器中核論理の形式検証
- 従来のセクション 6 で `UNPROVEN` としていた検査器中核論理について、`oracle/formal/OracleVerifierSoundness.lean` にて最短手数二重証明・位置的不詰み縮約・DAG 詰み健全性の抽象定理を Lean 4 で機械証明した（`PROVEN`）。Python 実装層（パーサ・合法手生成・JSON 走査）の完全形式検証は引き続き `UNPROVEN`（TCB として明示隔離）。
