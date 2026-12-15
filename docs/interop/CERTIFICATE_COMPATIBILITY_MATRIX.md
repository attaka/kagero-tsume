# 証明書互換性マトリクス（CERTIFICATE_COMPATIBILITY_MATRIX）

- **作成担当**: GMN-00（主任開発・仕様管理・統合管理）
- **位置付け**: 本マトリクスは、**共通意味論（Layer 1）**・**各系内部表現（Layer 2）**・**共通外部交換形式 `tsume.cert.v1`（Layer 3）** の 3 層分離に基づき、種別ごとの変換可能性・未証明仮説の隔離・3 値判定分離（`VALID` / `INVALID` / `UNKNOWN`）を固定する（`BLK-06` 解消の基準表）。

---

## 1. 3 層アーキテクチャ境界

1. **Layer 1（共通数学的意味論）**: `core.v1`（`single_king` + `contract_b` + `none_base_model` + `uchifuzume: forbidden` + `remaining`）。Kagero `PROOF_MODEL.md` と RT `MATHEMATICAL_MODEL.md` が共有する唯一の意味論基準。
2. **Layer 2（内部表現・Phase 2 検証対象）**:
   - **Kagero**: 探索 TT（非信頼）$\xrightarrow{\text{CertificateExtractor}}$ **`kagero.cert.v1`** $\xrightarrow{\text{IndependentVerifier}}$ `VALID` / `INVALID` / `UNKNOWN`。
   - **RT**: `ProofDag` (`proof.rs`)、`HistoryVerdict` (`proof_history.rs`)、`DisproofCertificate` (`tt_dfpn.rs`)、`LengthBounds` + `PositionalDefenderStrategy` (`shortest.rs` / PR-4)。
3. **Layer 3（外部相互交換形式）**: **`tsume.cert.v1`**（`CERTIFICATE_SPEC.md` / `tsume.cert.v1.schema.json`）。Phase 2F 以降の外部アダプタで入出力し、未対応拡張・未証明変換は必ず `UNKNOWN` を返す。

---

## 2. 証明書種別ごとの互換性・変換可能性マトリクス

| 証明主張（Claim） | Kagero (`kagero.cert.v1`) | RT 内部形式 (`c3ead9d`) | `tsume.cert.v1` (`core.v1`) | 双方向変換性 & 状態 | 非互換・制約条件 |
| --- | --- | --- | --- | --- | --- |
| **強制詰み / 手数上界**（`Mate` / `UpperBound`） | `MateCertificate` / `ValueUpperBoundCertificate`（非巡回 DAG） | `ProofDag`（`proof.rs`: 位置） / `HistoryVerdict`（`proof_history.rs`） | `certificate_kind: "mate"` / `"value_upper_bound"` | **高互換 `[PROVEN]`**（位置 DAG のみ履歴検査要） | RT の位置 `ProofDag` で迂回ループを含むもの（`CE-01`）は履歴検証で `INVALID (HISTORY_REVISIT)`。`initial_history_moves != []` 時は `strict_mate_exact` 昇格禁止（`BLK-01`）。 |
| **無制限不詰み**（`NoMate`） | `NoMateCertificate`（閉じた位置不変戦略グラフ、葉は `no_checks` のみ） | `DisproofCertificate`（`tt_dfpn.rs`） | `certificate_kind: "no_mate"` | **相互変換可 `[PROVEN]`**（`THM-08`） | 双方とも `ExactBoardKey`（`remaining`）上の閉じた位置不変グラフであり線形変換可能。`BOUND_EXHAUSTED`・`REPETITION` 葉は絶対禁止（`AD-04`）。`initial_history_moves == []` 前提（`BLK-01`）。 |
| **手数下界**（`LowerBound`: $\text{NoMate}_{\le d}$） | `ValueLowerBoundCertificate`（非巡回 DAG + `REPETITION` / `BOUND_EXHAUSTED` 葉） | `LengthBounds.lower` + `PositionalDefenderStrategy`（持駒包絡） | `certificate_kind: "value_lower_bound"`（DAG） / `payload.positional_envelope.v1`（拡張予定） | **未証明・非対称 `[UNPROVEN]`** | **RT → Kagero**: 持駒包絡の位置展開は最悪**指数増大**。<br>**Kagero → RT**: `REPETITION` 葉を含む履歴依存 DAG は位置的不変包絡へ**変換不能**。<br>Kagero 抽出器が `hand_ge` カットに依存した場合も `UNKNOWN`（`BLK-04`）。 |
| **最短強制詰み手数**（`ExactShortest`: $L^*$） | `ShortestMateBundle`（$n=1$ または $\text{UB}(n) \land \text{LB}(n-2)$） | `LengthBounds`（`lower == upper`） | `mate` + `value_lower_bound` 束または `shortest_mate_bundle` | **理論同値 `[PROVEN]`**（`THM-12`）／下界変換部に制約残存 | 攻方番 $n \ge 3$ で $n-2$ 下界が十分である条件（`THM-12`）は両系共通。ただし外部下界変換未対応時は `UNKNOWN` とする。 |

---

## 3. 非対応プロファイル・規則の扱い（Fail-Closed 原則）

| 要素 | `core.v1`（Phase 2 本体） | 未対応時の検証器出力 | 根拠（ブロッカー / テスト） |
| --- | --- | --- | --- |
| `king_mode: "dual_king"` | **対象外**（`single_king` のみ） | `UNKNOWN (UNSUPPORTED_PROFILE)` | `BLK-03`, `TV-06` |
| `defender_hand_mode: "explicit"` | **対象外**（`remaining` のみ） | `UNKNOWN (UNSUPPORTED_PROFILE)` | `BLK-03`, `TV-08` |
| `history_contract: "contract_a"` | **対象外**（`contract_b` のみ） | `UNKNOWN (UNSUPPORTED_PROFILE)` | `BLK-02`, `TV-09` |
| `mudaai_mode != "none_base_model"` | **対象外**（Phase 3 以降） | `UNKNOWN (UNSUPPORTED_PROFILE)` | `CORE_PROFILE.md` |
| `payload.positional_envelope.v1` / 未知規則 | **対象外** | `UNKNOWN (UNSUPPORTED_PROOF_RULE)` | `BLK-06`, `TV-13` |

---

## 4. 検証結果の 3 値厳格分離契約

1. **`VALID`**: 証明書が形式・意味論・履歴・下界/上界・最短性の全不変条件を予算内で完全通過した状態。`claim` が数学的に保証される。
2. **`INVALID`**: 証明書自体に構造的または数学的欠陥がある状態（`ILLEGAL_MOVE`, `MISSING_BRANCH`, `STATE_MISMATCH`, `CYCLE_DETECTED`, `HISTORY_REVISIT`, `PATH_DEPENDENT_SHARING`, `INSUFFICIENT_BOUND`, `UNREACHABLE_NODE` 等）。探索器・抽出器のバグまたは改ざんを意味し、**探索結果 `NO_MATE` と混同してはならない**。
3. **`UNKNOWN`**: 検証器の予算枯渇（`VERIFY_NODE_LIMIT`, `VERIFY_TIME_LIMIT`, `VERIFY_ABORTED`）、未対応プロファイル・未対応規則（`UNSUPPORTED_*`）、または抽出器の不適合（劣勢持駒カット依存等）により**検証を完了できなかった状態**。`TV-14` が示す通り、正当な証明書であっても予算超過時は必ず `UNKNOWN` を返し、絶対に `INVALID` や `VALID` へ倒してはならない。
