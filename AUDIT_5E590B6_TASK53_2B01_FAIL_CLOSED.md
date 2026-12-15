# TASK-53：固定コミット `5e590b6` における `2B-01` 案 A の Fail-Closed 性数学検証

- **監査対象**: `/Users/ataka/kagero-tsume` コミット `5e590b683ff50397d46227723490590c643604e2`
- **監査担当**: GMN-01（独立数学監査担当）
- **作成日**: 2026-12-16（JST）

---

## 1. 検証対象仕様（`2B-01` 案 A）

`docs/CERTIFICATE_FORMAT.md` §3.1（`5e590b6`）および `src/proof/cert_json.cpp`（440–453 行目）の規則：
- **`value_lower_bound`**: ノードの `path_dependent`（`bool`）を**必須**とする。欠落または非 `bool` は `INVALID / MALFORMED_HEADER_OR_SFEN`。
- **`mate` / `value_upper_bound` / `no_mate`**: `path_dependent` は**省略可**。省略時は **`false`** を補完し、記載時は `bool` 型を厳格検査する（非 `bool` は `INVALID / MALFORMED_HEADER_OR_SFEN`）。

---

## 2. Fail-Closed 性の数学的証明（`[証明済み]`）

命題：**「`2B-01` 案 A による `path_dependent` の構文受理規則および省略時 `false` 補完は、いかなる証明書種別においても誤受理（False Accept）を許容しない（Fail-Closed である）。」**

### 証明
証明書種別を以下の 3 群に分割して示す。

1. **`value_lower_bound` の場合**:
   - 構文層（`cert_json.cpp`）は `path_dependent` の欠落および非 `bool` を無条件に `INVALID / MALFORMED_HEADER_OR_SFEN` で拒否するため、既定値補完自体が発生しない。
   - 検証層（`verifier.cpp` 774–845 行目）は、トポロジカル逆順（葉から根へ）で全ノードの実依存集合
     $$\mathrm{Dep}(v) = \begin{cases} \emptyset & v \in \{\texttt{BOUND\_EXHAUSTED}, \texttt{NO\_CHECKS}\} \\ \{\lambda(v)\} & v = \texttt{REPETITION} \\ \bigcup_{(v, w) \in E} \mathrm{Dep}(w) & v \in \{\texttt{ATTACK\_ALL}, \texttt{DEFEND\_CHOICE}\} \end{cases}$$
     を独立再計算し、$\mathrm{Dep}(v) \neq \emptyset \implies (v.\text{path\_dependent} = \text{true} \land \text{in\_degree}(v) \le 1)$ を強制する（違反時は `INVALID / PATH_DEPENDENT_SHARING`）。
   - さらに $\exists v.\; v = \texttt{REPETITION}$ の場合はルートからの一意経路上で実際に $\lambda(v) \in \text{Rec}(\pi)$ が成立することを検証する。したがって偽装による誤受理は不可能である。

2. **`mate` / `value_upper_bound` の場合**:
   - これら 2 種の健全性は、すべての根葉パスが履歴契約 $\mathcal{C}_{\text{hist}}$ 上の祖先再到達を含まないこと（$\forall v \in V.\; \lambda(v) \notin \text{AncUnion}(v)$）、および（`value_upper_bound` では）最長パス長 $h(\text{root}) \le U$ にのみ依存する。
   - `verifier.cpp`（710–771 行目）における `AncUnion(v)` 検査および `longest_path` 計算は **`u.path_dependent` の真偽値を一切参照しない**。すなわち、`path_dependent` を省略して `false` が補完されても、あるいは明示的に `true` を指定しても、履歴再到達検査や手数上界検査が緩和される経路は存在しない。

3. **`no_mate` の場合**:
   - `no_mate` の健全性は、閉じた位置不変玉方戦略グラフ（`IsClosedDefenderSet`、`thm_08_nomate_soundness`）の存在、すなわち許容ノード種別が `ATTACK_ALL`, `DEFEND_CHOICE`, `NO_CHECKS` に限定され（`REPETITION` / `BOUND_EXHAUSTED` 全面禁止）、全流入辺の `ExactBoardKey` 一致と全分岐網羅が成立することにのみ依存する。
   - `verifier.cpp` の `no_mate` 検証経路も `u.path_dependent` を一切緩和条件に用いない。

以上 (1)〜(3) より、いずれの証明書種別でも `2B-01` 案 A は厳格に Fail-Closed であり、数学的健全性を一切損なわない。$\square$

---

## 3. C++ 独立実測結果（`[実測済み]`）

`5e590b6` に対する `audit_probe_5e590b6`（ASan/UBSan 有効）にて以下を確認した：
- `2B01-LB-omit`（`value_lower_bound` で `path_dependent` 欠落）→ `INVALID / MALFORMED_HEADER_OR_SFEN`
- `2B01-LB-str`（`value_lower_bound` で `path_dependent: "false"`）→ `INVALID / MALFORMED_HEADER_OR_SFEN`
- `2B01-MATE-omit` / `2B01-UB-omit` / `2B01-NOMATE-omit`（省略時 `false` 補完）→ `VALID / NONE`
- `2B01-MATE-nonbool`（`mate` で `path_dependent: 1`）→ `INVALID / MALFORMED_HEADER_OR_SFEN`
- `2B01-MATE-true`（`mate` で明示 `true`）→ `VALID / NONE`（正当な `mate` のみ受理、`ADV-05A` 等の履歴再到達は引き続き `HISTORY_REVISIT` で拒否）
