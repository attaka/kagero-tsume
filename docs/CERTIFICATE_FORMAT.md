# Kagero-Tsume Phase 2 証明書設計・シリアライズ仕様（CERTIFICATE_FORMAT — 改訂候補）

本書は、Phase 2 で導入する証明書型・検証結果型・シリアライズ形式（`kagero.cert.v1`）・および外部相互運用規格 `tsume.cert.v1` との分離契約を定義する。

---

## 1. 規格の分離と 3 層アーキテクチャ（`BLK-06`）

**`kagero.cert.v1`**（Phase 2 内部独立検証用）と **`tsume.cert.v1`**（RT 等の外部システムとの相互運用交換用、定義は `docs/interop/CERTIFICATE_SPEC.md`）は**別個の規格**として管理する。両規格は共通の 3 層モデルに立脚する：

1. **命題層（Proposition Layer）**: `claim` と `claim_scope`（位置ゲームの命題か、非空 `initial_history_moves` に条件付けられた命題か）。
2. **証明規則層（Proof Rule Layer）**: `ruleset`（`king_mode`, `defender_hand_mode`, `history_contract`, `mudaai_mode`, `uchifuzume`）と許可ノード種別・証明義務。
3. **ペイロード表現層（Payload Representation Layer）**: Kagero は `ProofDag` アリーナ形式（`kagero.cert.v1`）、RT は `ProofDag` / `DisproofCertificate` / `PositionalDefenderStrategy` 等。

### 相互変換性に関する 4 概念の厳格区別（必須契約からの隔離）
1. **同一命題を証明可能であること**: `core.v1` 上で両系が同じ数学的命題を証明対象とすること（`[PROVEN]`）。
2. **証明書を構造保存変換可能であること**: 例えば `NoMate`（`THM-08`）や履歴整合 `Mate` DAG は構造保存変換が可能（`[PROVEN]`）。一方、`REPETITION` 葉を含む Kagero の `ValueLowerBoundCertificate` は RT の位置的不変包絡へ**構造保存変換不能**。
3. **証明書を再探索なしに変換可能であること**: RT の `PositionalDefenderStrategy` から Kagero の `ProofDag` への変換は再探索なしでも定義可能だが、`REPETITION` 葉付き Kagero DAG から RT への逆変換は再探索なしでは不能。
4. **多項式サイズで変換可能であること**: RT の持駒包絡から Kagero `ProofDag` への展開は持駒組合せ数に対して**最悪指数サイズ**となり多項式サイズ変換は**未証明**（`[UNPROVEN]`）。

したがって、**RT 固有の持駒包絡型証明と Kagero 固有の履歴依存 DAG の相互変換は Phase 2 の必須契約に含めない**。未対応形式・未対応変換を受信した場合は必ず **`UNKNOWN (UNSUPPORTED_*)`** を返す。

---

## 2. 共通メタデータ契約（`CertificateHeader`）

| フィールド | 型 | 必須 | 説明 |
| --- | --- | :---: | --- |
| `format_version` | `string` | 必須 | `"kagero.cert.v1"` 固定。未知のバージョンは `UNKNOWN (UNSUPPORTED_FORMAT_VERSION)`。 |
| `certificate_kind` | `enum` | 必須 | `"mate"` / `"no_mate"` / `"value_upper_bound"` / `"value_lower_bound"` |
| `ruleset` | `object` | 必須 | `{ "king_mode": "single_king" \| "dual_king", "defender_hand_mode": "remaining" \| "explicit", "history_contract": "contract_a" \| "contract_b", "mudaai_mode": "none_base_model", "uchifuzume": "forbidden" }` |
| `initial_sfen` | `string` | 必須 | 履歴の起点局面 $P_{\text{start}}$ の正規 SFEN。 |
| `initial_history_moves` | `string[]` | 必須 | $P_{\text{start}} \to P_0$ の順方向 USI 着手列（通常 `[]`）。 |
| `attacker` | `enum` | 必須 | `"black"` / `"white"`。$P_0$ の手番と一致必須。 |
| `bound_plies` | `uint32 \| null` | 条件必須 | `value_upper_bound`: **奇数 $1 \le U \le \text{UINT32\_MAX} - 2$**（`UINT32_MAX - 1` は偶数のため実質上限は `UINT32_MAX - 2`）。<br>`value_lower_bound`: 非負整数 $0 \le d \le \text{UINT32\_MAX} - 1$。<br>`mate` / `no_mate`: `null` 必須。違反（偶数・0・超過・非 `null`）は `INVALID (MALFORMED_HEADER_OR_SFEN)`。 |
| `claim` | `string` | 必須 | `"forced_mate"` / `"unbounded_no_mate"` / `"mate_upper_bound"` / `"mate_lower_bound"`（`certificate_kind` と 1 対 1 一致必須） |
| `claim_scope` | `enum` | 必須 | `"positional_and_history"`（`initial_history_moves == []` 時のみ必須）または `"conditional_on_initial_history"`（`initial_history_moves != []` 時のみ必須）。 |

> **ヘッダ整合・スキーマ・評価順序規則（`BLK-01`, `BLK-03`, `BLK-06`）**:
> - **未知 JSON フィールド禁止**: `kagero.cert.v1` はヘッダ・`ruleset`・`dag`・各ノード／辺における未知フィールド（`additionalProperties: false`）を全面禁止し、検出時は `INVALID (MALFORMED_HEADER_OR_SFEN)` とする（`tsume.cert.v1` の `producer` は任意オブジェクトで型検査のみ・正当性根拠不使用）。
> - **評価順序の固定**: 検証器は必ず **(1) JSON 構文・`format_version`**（未知バージョンは `UNKNOWN: UNSUPPORTED_FORMAT_VERSION`）→ **(2) 未知フィールド検査・`profile` / `ruleset`**（未知/未対応組合せは `UNKNOWN: UNSUPPORTED_PROFILE`）→ **(3) ヘッダ構文・SFEN・`claim_scope`・`bound_plies` 整合**（不整合は `INVALID: MALFORMED_HEADER_OR_SFEN`）→ **(4) DAG 構造・`ProofDag` 規則**（未知規則種別は `UNKNOWN: UNSUPPORTED_PROOF_RULE`）・**局面遷移** の順に評価する。
> - **`claim_scope` 一意化**: `initial_history_moves` 非空で `claim_scope == "positional_and_history"`、空で `claim_scope == "conditional_on_initial_history"`、または `no_mate` で `initial_history_moves != []` の証明書はいずれも一貫して **`INVALID (MALFORMED_HEADER_OR_SFEN)`** を返す。
> - **`explicit` プロファイル**: `defender_hand_mode == "explicit"` や未知プロファイルは **`UNKNOWN (UNSUPPORTED_PROFILE)`** を返す（`INVALID` と混同しない）。

---

## 3. 証明書型と各証明規則の証明義務

### 3.1 `ProofDag` 基盤構造
```cpp
using NodeId = uint32_t;

enum class DagNodeKind : uint8_t {
    MATED = 0,           // 玉方手番・王手状態・Legal_def(P) == ∅
    ATTACK_OR = 1,       // 攻方手番: 単一選択手 (mv, child)
    DEFEND_AND = 2,      // 玉方手番: 全合法応手網羅 edges[(mv, child)]
    NO_CHECKS = 3,       // 攻方手番: Legal_atk(P) == ∅
    REPETITION = 4,      // 履歴契約下の既出局面再到達（value_lower_bound 専用）
    BOUND_EXHAUSTED = 5, // 残り手数 0 到達（value_lower_bound 専用）
    ATTACK_ALL = 6,      // 攻方手番（不詰み側）: 全合法王手網羅 edges[(mv, child)], edges.size() >= 1
    DEFEND_CHOICE = 7    // 玉方手番（不詰み側）: 単一逃れ手選択 (mv, child)
};
```
共通不変条件：
1. `nodes` 非空、`root < nodes.size()`、全 `edge.child < nodes.size()`（`INVALID: NODE_ID_OUT_OF_RANGE`）。
2. 全ノード `0..N-1` が `root` から到達可能（`INVALID: UNREACHABLE_NODE`）。
3. 初回到達時 `ExactBoardKey` を `node_state[v]` に束縛し、全流入エッジで一致（`INVALID: STATE_MISMATCH`）。
4. **`path_dependent`（ノード JSON フィールド、`2B-01` 案 A 正式裁定）**:
   - `value_lower_bound`: **`path_dependent`（bool）を必須**とする（欠落・非 bool は `INVALID: MALFORMED_HEADER_OR_SFEN`）。
   - `mate` / `value_upper_bound` / `no_mate`: **`path_dependent` は省略可（省略時は既定値 `false`、記載時は bool 厳格検証、非 bool は `INVALID: MALFORMED_HEADER_OR_SFEN`）**とする。
   - **Fail-Closed 保証**: 検証器は常に全ノードの実依存集合 $\mathrm{Dep}(v)$ をボトムアップで独立再計算し、$\mathrm{Dep}(v) \neq \emptyset$ かつ `!path_dependent` または入次数 $> 1$ のノードを無条件で `INVALID: PATH_DEPENDENT_SHARING` として拒否するため、省略時の `false` 補完が誤受理（False Accept）を引き起こすことは構造上不可能である。

### 3.2 各証明書型の証明義務一覧
| 証明書型 | 許可ノード | 固有の証明義務（違反時は `INVALID`） |
| --- | --- | --- |
| **`MateCertificate`** | `MATED`, `ATTACK_OR`, `DEFEND_AND` | 1. 非循環（`CYCLE_DETECTED`）。<br>2. `DEFEND_AND` は `Legal_def(P) != ∅` かつ重複なく全件一致（`MISSING_BRANCH` / `EXTRA_OR_DUPLICATE_BRANCH`）。<br>3. 全経路で `AncUnion(v) ∩ Reach(v) == ∅`（`HISTORY_REVISIT`）。 |
| **`ValueUpperBoundCertificate`** | 同上 | `MateCertificate` の全義務 ＋ ボトムアップ最長パス長 $h(\text{root}) \le U$（`BOUND_VIOLATION`）。 |
| **`ValueLowerBoundCertificate`** | `ATTACK_ALL`, `DEFEND_CHOICE`, `NO_CHECKS`, `REPETITION`, `BOUND_EXHAUSTED` | 1. 非循環。<br>2. `ATTACK_ALL` は **`edges.size() >= 1` を先に検査（`edges.size() == 0` は `MISSING_BRANCH`）** した上で `Legal_atk(P) != ∅` かつ全合法王手一致（空虚真禁止）。<br>3. `BOUND_EXHAUSTED` は攻方手番、または `Legal_def(P) != ∅` の玉方手番のみ（詰み偽装は `INVALID_TERMINAL`）。<br>4. `REPETITION` は到達時 `P ∈ Rec(π)`。<br>5. `path_dependent`（bool）必須、検証器算出 `Dep(v)` と整合、かつ `Dep(v) != ∅` の共有禁止（`PATH_DEPENDENT_SHARING`）。<br>6. `SatBound` 案 1 による `proven_lb(root) >= Finite(d)`（`BOUND_VIOLATION`、`oracle.cert.v1` 変換オフセット `0`）。 |
| **`NoMateCertificate`** | `ATTACK_ALL`, `DEFEND_CHOICE`, `NO_CHECKS` | 1. `initial_history_moves == []`。<br>2. `MATED`, `BOUND_EXHAUSTED`, `REPETITION` 全面禁止（`FORBIDDEN_NODE_KIND`）。<br>3. `ATTACK_ALL` は `edges.size() >= 1` かつ全合法王手一致。<br>4. サイクル・合流を許容しつつ全流入エッジの `STATE_MISMATCH` なし。 |

---

## 4. `VerificationResult`（`INVALID` と `UNKNOWN` の厳格分離）

```cpp
enum class VerificationStatus : uint8_t {
    VALID = 0,
    INVALID = 1, // 証明義務違反を確定的に検出
    UNKNOWN = 2  // 未対応規格・未対応プロファイル・予算枯渇・抽出不能
};

enum class VerificationFailureKind : uint8_t {
    NONE = 0,
    // INVALID 系（証明義務違反）
    MALFORMED_HEADER_OR_SFEN,
    ILLEGAL_MOVE,
    MISSING_BRANCH,
    EXTRA_OR_DUPLICATE_BRANCH,
    INVALID_TERMINAL,
    BOUND_VIOLATION,
    CYCLE_DETECTED,
    HISTORY_REVISIT,
    PATH_DEPENDENT_SHARING,
    NODE_ID_OUT_OF_RANGE,
    UNREACHABLE_NODE,
    STATE_MISMATCH,
    FORBIDDEN_NODE_KIND,
    // UNKNOWN 系（非対応・予算超過 — INVALID と厳格分離）
    UNSUPPORTED_FORMAT_VERSION,
    UNSUPPORTED_PROFILE,
    UNSUPPORTED_PROOF_RULE,
    VERIFY_NODE_LIMIT,
    VERIFY_TIME_LIMIT,
    VERIFY_MEMORY_LIMIT,
    VERIFY_EXTERNAL_STOP,
    VERIFY_BOUND_OVERFLOW
};
```

> **重要（`BLK-06`）**:
> - 旧仕様では `UNSUPPORTED_FORMAT_VERSION` が `INVALID` 相当と混在し得たため、改訂版では**未知バージョン・未知プロファイル・未知証明規則・予算枯渇・算術表現上限超過をすべて `VerificationStatus::UNKNOWN` 側へ明確に分離**する。
> - `UNSUPPORTED_PROFILE` は `profile` 名または `ruleset` フィールド組合せが未対応の場合、`UNSUPPORTED_PROOF_RULE` は `ProofDag` 内の個別ノード／証明規則種別が未対応の場合に返す。
> - `SatBound` の飽和算術で表現上限（`UINT32_MAX - 1` への `sat_add1`）に達した場合は、飽和値のまま継続評価せず**即座に `UNKNOWN (VERIFY_BOUND_OVERFLOW)`** を返す。

---

## 5. 正準 JSON (`kagero.cert.v1`) と `tsume.cert.v1` の関係

`kagero.cert.v1` は Phase 2 本体（`2A`〜`2F`）の一次検証形式であり、`claim_scope` を必須フィールドとして保持する。`tsume.cert.v1`（`docs/interop/CERTIFICATE_SPEC.md`）への変換出力は Phase 2F 以降の外部アダプタとして実装し、未対応プロファイル（`dual_king`, `explicit`, `contract_a`）や未証明変換（`payload.positional_envelope.v1`）に対しては `UNKNOWN` を返す。

---

## 6. 価格付き証明書 `kagero.cert.v2`（Phase 3、`PHASE3_SPEC.md` §2.1・§5.1）

v1 の全フィールドに加えて、ヘッダの `price` と各辺の `cost` を**必須**とする。v1 のパーサは `format_version` 不一致で `UNKNOWN(UNSUPPORTED_FORMAT_VERSION)` を返す。

### 6.1 フィールド
| フィールド | 型 | 内容 |
|---|---|---|
| `price.mode` | `"zero_set"` / `"one_set"` | `zero_set`: 列挙した対だけを 0 手（S = 列挙）。`one_set`: 列挙した対以外の全ての指定対を 0 手（S = 全指定対 − 列挙） |
| `price.pairs[]` | `{parent_sfen, interposition, capture}` | 指定対 e = (P, a, c)。P は玉方手番で王手がかかった局面、a は P での合駒、c は P·a で a を取る合法な王手 |
| `edges[].cost` | `0` / `1` | 辺の価格 |
| `root_move` | USI 文字列（任意） | 根の攻方節点をこの 1 手だけに制限する（Phase 4、`PHASE4_SPEC.md` §9.1 (a)） |

- `root_move` がある証明書の主張は「根の局面で攻方が `root_move` を指した後」に限る。検証器は、根が攻方手番の `ATTACK_OR` / `ATTACK_ALL` / `BOUND_EXHAUSTED` で、**根に入る辺が無く**、`root_move` が合法な王手であることを確認し、根の辺集合（`ATTACK_ALL` なら全王手の代わりに `root_move` 1 手）だけを検査する。v1 では禁止。制限は主張を弱めるだけで、根以外には及ばない。
- `no_mate` は価格に依存しないため v2 では禁止（`MALFORMED_HEADER_OR_SFEN`）。
- `value_upper_bound` の `bound_plies` は v2 では奇数制約を外す（0 手の捕獲で手数の偶奇が変わるため）。
- 対の識別子は保存しない。検証器が辺の構造（親局面・直前の合駒・捕獲手）から再計算する。

### 6.2 合駒と捕獲の判定
- **合駒**: 王手を受けている玉方局面での合法な応手のうち、玉を動かさず、駒を取らないもの（駒打ちは常に合駒）。
- **捕獲**: 盤上の駒を合駒の着地点へ動かす攻方の合法な王手。

### 6.3 検証規則（`IndependentVerifier`）
1. `price.pairs` の各対を検査する（P が玉方手番で王手中、a が合駒、c が合駒を取る合法な王手、重複なし）。違反は `MALFORMED_HEADER_OR_SFEN`。
2. 攻方ノード u の**価格文脈**を、u へ入る各辺から作る: 合駒 a による入辺は (親局面 P, a)、それ以外の入辺（および根、ただし初期履歴の最後の手が合駒ならその手）は「通常」。
3. 攻方の辺 c の必要価格は、各文脈で「(P, a, c) が捕獲で S に属すれば 0、それ以外は 1」。文脈ごとに値が食い違う共有ノードは `PRICE_MISMATCH`。玉方の辺は常に 1。
4. 各辺の `cost` が必要価格と一致しなければ `PRICE_MISMATCH`。v1 で `cost != 1` の辺も `PRICE_MISMATCH`。
5. 値の再計算:
   - 上界（`mate` / `value_upper_bound`）: h(u) = max_e (cost(e) + h(child))、葉は 0。
   - 下界（`value_lower_bound`）: `ATTACK_ALL` は min_e (cost(e) + lb(child))、`DEFEND_CHOICE` は +1。
6. 価格付き下界の攻方 `BOUND_EXHAUSTED` 葉は「L*_S ≥ 1」を主張するので、その局面の 0 手の王手がどれも即詰みにならないことを検査する。違反は `INVALID_TERMINAL`。

`PRICE_MISMATCH` は `INVALID` に分類する（列挙子は既存値を変えないよう末尾に追加）。

## 7. 根拠バンドル `kagero.bundle.v1`（Phase 3、`PHASE3_SPEC.md` §3・§5.2〜§5.4）

D_nominal の区間と対ごとの判定を、参照する全証明とともに 1 ファイルにまとめる。実装は `src/proof/nominal.{hpp,cpp}`（`NominalEvaluator`・`bundle_to_json`・`parse_bundle_json`・`verify_bundle`）。

### 7.1 フィールド
| フィールド | 内容 |
|---|---|
| `format_version` | `"kagero.bundle.v1"`（それ以外は `UNKNOWN(UNSUPPORTED_FORMAT_VERSION)`） |
| `root_sfen`, `attacker` | 根（空履歴、契約A） |
| `root_move` | USI 文字列（任意、Phase 4-2a）。根の攻方の第 1 手をこの 1 手に制限し、`strict`・`nominal` の値はすべて「根で `root_move` を指した後」の値になる。無いときはフィールド自体を書かない（従来の束と同一の JSON） |
| `strict` | `{proof, ub}`: 根の単位価格の詰み証明と、その値 |
| `nominal` | `{status, lb, ub, reason, ub_proof, lb_proof}`: D_nominal の区間・状態・理由と、上界（`zero_set` = YES の対）・下界（`one_set` = NO の対）の証明 |
| `records[]` | `{pair_id, parent_sfen, interposition, capture, v_base, v_pair, verdict, reason, proofs}`。区間は `[lb, ub]`（未証明は `null`） |
| `records[].proofs` | `base_ub[]`・`pair_ub[]`（`{move, proof}`、P の全応手 x を 1 つずつ）、`after_capture`・`pair_lb`・`base_lb`（ハッシュか `null`） |
| `proofs` | `{ハッシュ: 証明書 JSON 文字列}`。ハッシュは文字列の SHA-256（16 進小文字） |

- 未知のフィールド・重複フィールドは `MALFORMED_HEADER_OR_SFEN`。
- `pair_id` は `sha256("kagero.pair.v1|" + sfen(P) + "|" + a + "|" + c)` の先頭 16 桁（sfen は手数 1 で正規化）。
- 対の証明はすべて P を `initial_sfen`、`[x]`（x は P の応手）を `initial_history_moves` とする。V_S(P) = 1 + max_x V_S(P·x) をこの形の証明で表す。

### 7.2 判定ごとの証明（`PHASE3_SPEC.md` §3.2）
| 判定 | 必要な証明 | 導く値 |
|---|---|---|
| YES | `base_ub`: 全応手の単位価格の詰み証明（u = 1 + max）。`after_capture`: P·a から根の手 c を指す単位価格の詰み証明。`pair_lb`: `zero_set {e}` の下界証明（ある応手 x、`bound_plies` ≥ u − 2） | `v_base` = `v_pair` = [u, u] |
| NO | `pair_ub`: 全応手の `zero_set {e}` 詰み証明（u' = 1 + max）。`base_lb`: 単位価格の下界証明（ある応手 x、`bound_plies` ≥ u' − 1）。`base_ub` は任意 | `v_pair` = [null, u']、`v_base` = [u' + 1, u または null] |
| UNKNOWN | なし（値は主張しない） | `v_base` = `v_pair` = [null, null] |

NoMate による NO（`PHASE3_SPEC.md` §3.2 の 1・2 番目）は v1 では扱わず UNKNOWN（`out_of_scope`）とする（`no_mate` 証明は初期履歴を持てないため）。

### 7.3 検証規則（`verify_bundle`）
1. 全証明のハッシュを再計算し、証明書 JSON が正規形（パース後の再出力と一致）であることを確かめ、`IndependentVerifier` で検証する。規則・攻方は strict 証明と一致すること。
2. 各レコード: P・a・c の合法性（a は合駒、c は a を取る合法な王手）、`pair_id`、7.2 の証明の根の形（初期局面 P、初期履歴 `[x]`、種別、価格）、応手の網羅（`base_ub` / `pair_ub` が P の合法応手と一致）、値の再計算と主張の一致。
3. 局所網羅: 上界証明の `zero_set` の対はすべて YES のレコード、下界証明の `one_set` の対はすべて NO のレコードに一致すること。
   - `root_move`（§6.1 と同じ制限）: `root_move` があれば、`strict` と上界証明は根の `ATTACK_OR` の辺が `root_move` の 1 本だけ（ヘッダに `root_move` を持つならそれも一致）、下界証明はヘッダの `root_move` が束の `root_move` と一致すること。`root_move` が無ければ根の証明のヘッダに `root_move` があってはならない。違反（削除・差し替え・追加）は `INVALID`。レコードの証明は根に依らないので制限を受けない。
   - 評価器（`NominalRequest::root_move`）は、`root_move` が根の合法な王手でなければ何も主張しない束（`UNKNOWN`、`out_of_scope`）を返す。下界は価格付き（v2）でしか制限できないため、根の単位価格の下界は空の `zero_set` で求め、価格なしの下界に制限を付ける要求は `out_of_scope` で失敗させる（制限を黙って外さない）。
4. 主張された区間・状態・理由（`CERTIFIED` のときだけ `none`）が再計算と一致すること。
5. 結果: すべて一致すれば `VALID`。改ざん・証明の失敗・裏付けのない主張は `INVALID`、予算超過だけなら `UNKNOWN`。再計算した判定・区間は失敗した主張を `UNKNOWN` に落とした値で返す（昇格はしない）。
6. strict 証明のないバンドルは、何も主張しない（区間・レコード・証明が空で `UNKNOWN`）場合に限り `VALID`。

## 8. 完全性証明書 `kagero.completeness.v1`（Phase 4-3、`PHASE4_SPEC.md` §2〜§6・§8）

詰将棋の完全性検証（解図木走査・余詰・非限定・変長・余り駒・打歩詰・双玉除外・4 値判定）の結果と、その根拠となるすべての `kagero.bundle.v1` / `kagero.cert.v2` を 1 ファイルにまとめる。実装は `src/proof/completeness_cert.{hpp,cpp}`（`build_completeness_certificate`・`completeness_to_json`・`parse_completeness_json`・`verify_completeness`）および独立検証 CLI `--verify-completeness`。

### 8.1 フィールド
| フィールド | 内容 |
|---|---|
| `format_version` | `"kagero.completeness.v1"`（それ以外は `UNKNOWN(UNSUPPORTED_FORMAT_VERSION)`） |
| `root_sfen`, `attacker`, `ruleset` | 根局面（空履歴）、攻方（`"black"` / `"white"`）、規則（`"core_v1"` のみ。未知規則は `UNKNOWN(UNSUPPORTED_PROFILE)`） |
| `surplus_policy` | 余り駒方針（`"defect"` / `"note"`） |
| `main_pv` | 作意手順（USI 文字列の配列） |
| `verdict` | `{status, reason, defects, notes, unknown, coverage, coverage_complete, two_kings}`。`status` は `"Complete"` / `"CompleteWithNotes"` / `"Incomplete"` / `"Unknown"`、`coverage` は `{attacker_nodes, defender_nodes}`、`coverage_complete` は全分岐被覆の完了（`bool`）、`two_kings` は根局面の攻方玉の有無（`bool`。`true` のときは D5 により常に `Unknown / unsupported_ruleset`） |
| `findings[]` | `{path, move, kind, cert_sha256}` |
| `unknown_branches[]` | `{path, reason}` |
| `evaluations` | `{ハッシュ: 脱水済み kagero.bundle.v1 オブジェクト}`。各評価は `kagero.bundle.v1` から `format_version` と `proofs` を除いた正規 JSON で、キーはその正規 JSON の SHA-256（16 進小文字） |
| `proofs` | `{ハッシュ: kagero.cert.v2 正規 JSON 文字列}`。ハッシュは文字列の SHA-256（16 進小文字）。任意の `proofs[sha]` を取り出してそのまま `--verify-cert` に渡せる |

- 未知のフィールド・重複フィールド・末尾ゴミは `INVALID(MALFORMED_HEADER_OR_SFEN)`。

### 8.2 検証規則（`verify_completeness` / `--verify-completeness`）
Zero-Trust 独立検証器であり、置換表（TT）および `DfPnSolver` を一切初期化しない。

1. `proofs` の全エントリについて、SHA-256 一致・`parse_certificate_json` 成功・再シリアライズによる正規形一致を確認する。また、いずれの `evaluations` からも参照されない孤立証明は `INVALID(EXTRA_OR_DUPLICATE_BRANCH)` とする。
2. `evaluations` の全エントリについて、キーの SHA-256 一致と `(root_sfen, root_move)` の一意性を確認し、参照する証明書を `proofs` から復元した `NominalBundle` を `nominal::verify_bundle(bundle, sub_budget, scope)` で独立検証する（復元バイト総量が `max_verify_bytes` を超える場合は `UNKNOWN(VERIFY_MEMORY_LIMIT)`）。
3. 検証済み評価マップのみをオラクルとして `completeness::walk` と `completeness::judge` を再実行し、`verdict`・`coverage_complete`・`two_kings`・`findings`・`unknown_branches` をゼロから再導出する。走査中に一度も参照されなかった `evaluations` エントリが存在する場合は `INVALID(EXTRA_OR_DUPLICATE_BRANCH)` とする。
4. 証明書内の主張（`verdict`（`reason` を含む）, `coverage`, `coverage_complete`, `two_kings`, `findings`, `unknown_branches`（経路および理由））が再導出結果と完全一致すれば `VALID`、改ざん・欠落・不一致があれば `INVALID`、予算超過（`max_verify_nodes` / `max_verify_bytes` / 期限切れ / 外部停止）や未対応バージョン・規則のみなら `UNKNOWN` を返す。

### 8.3 CLI（`--verify-completeness`）
```
kagero_tsume --verify-completeness <path> [--scope internal|core_v1] [--max-verify-nodes N] [--max-verify-bytes N]
```
終了コードは `--verify-cert` と同一: `0` = `VALID`、`1` = `INVALID`（またはファイル不在・非通常ファイル）、`2` = `UNKNOWN`（予算超過・未対応バージョン・規則・CLI 引数不正）。`--sfen` との併用は不可（終了コード `2`）。
