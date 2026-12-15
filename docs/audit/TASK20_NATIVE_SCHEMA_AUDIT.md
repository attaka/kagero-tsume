# TASK-20：ネイティブスキーマ独立監査報告書

- **作成日**: 2026-12-16（JST）
- **作成担当**: GMN-03（相互運用・適合性検証責任者）
- **提出先**: 主任 GMN-00
- **監査対象**: `kagero-tsume` 固定コミット `9a94a0a1f67290c8f9051804ecf70bd788f19854`（`src/proof/cert_json.cpp`, `src/proof/verifier.cpp`）および GMN-04 ネイティブ直接テスト群 `be82218cc0ae57559c37eb982b5277b9a9475175`（`NAT-01`〜`08`, `NAT-BE-01`, `NAT-BE-02`）
- **監査結論**:
  - `2B-01` について、省略された `path_dependent` を `false` 補完しても **数学的健全性は一切低下しない**（`false` は厳格側 / Fail-Closed 既定値であり、`Dep(v) ≠ ∅` のノードが省略した場合は `PATH_DEPENDENT_SHARING` で確実に拒否される）。
  - ただし相互運用性と `ADV-05B`（明示フラグ偽装検出）の観点から、**`value_lower_bound` では必須、`mate` / `value_upper_bound` / `no_mate` では省略可（既定値 `false`）**とする案 A を推奨する（最終裁定権は GMN-00 に留保）。
  - 無加工の生 JSON 10 ケース実測は **判定一致 `9/10`・失敗理由一致 `9/10`**（唯一の不一致は `NAT-01`、`2B-01` に起因）。

---

## 1. `2B-01`（`path_dependent` 必須性・省略時意味論・履歴依存性検査）の独立監査

### 1.1 `9a94a0a` の実装実態（`cert_json.cpp` / `verifier.cpp`）

1. **パーサ層（`src/proof/cert_json.cpp:534-544`）**:
   - 全証明書種別（`mate`, `no_mate`, `value_upper_bound`, `value_lower_bound`）の全ノードに対して `!pd_v || !pd_v->is_bool()` を検査し、欠落時は即座に `INVALID / MALFORMED_HEADER_OR_SFEN ("missing or invalid node field")` を返す。
   - この一律必須化により、`mate` 証明書のノードで `path_dependent` を省略している `NAT-01` が拒否される。
2. **検証器層（`src/proof/verifier.cpp:874-894`）**:
   - DAG のボトムアップ走査で各ノード $u$ の実依存集合 $\mathrm{Dep}(u)$ を証明書申告値に頼らず独立再計算する（`REPETITION` 葉から祖先へ伝播）。
   - その上で以下を検査する：
     ```cpp
     if (!dep[u_idx].empty()) {
         if (!u.path_dependent) return INVALID(PATH_DEPENDENT_SHARING);
         if (in_degree[u_idx] > 1) return INVALID(PATH_DEPENDENT_SHARING);
     }
     ```
   - また、`mate` / `value_upper_bound` / `no_mate` では `REPETITION` 葉自体が禁止（`FORBIDDEN_NODE_KIND`）されているため、構造上常に $\mathrm{Dep}(u) = \emptyset$ である。

### 1.2 単純な `false` 補完による健全性低下の有無（数学的検証）

**結論: `path_dependent` 省略時に `false` を補完しても、数学的健全性（False Accept 防止）は一切低下しない。**

| ケース | 実際の依存集合 $\mathrm{Dep}(u)$ | JSON 記述 | `false` 補完後の扱い | `verifier.cpp:882-892` の判定 | 健全性への影響 |
|---|---|---|---|---|---|
| 1. `mate` / `upper_bound` / `no_mate` の任意ノード | 常に $\emptyset$（`REPETITION` 葉禁止） | 省略 | `false` | 依存なし・共有可 | **影響なし**（意味論的に無関係） |
| 2. `value_lower_bound` の非依存ノード | $\emptyset$ | 省略 | `false` | 依存なし・共有可 | **影響なし**（正当に共有可） |
| 3. `value_lower_bound` の履歴依存ノード（入次数 1 または $\ge 2$） | $\neq \emptyset$ | 省略 | `false` | **`!u.path_dependent` により `INVALID (PATH_DEPENDENT_SHARING)` で拒否** | **健全（Fail-Closed）**。誤受理（`VALID`）は構造上不可能 |
| 4. 比較対象（禁止案）：省略時に `true` 補完 | $\neq \emptyset$ | 省略 | `true` | 入次数 1 なら通過 | **不健全リスクあり**（宣言漏れを黙認するため禁止） |

- **数学的根拠**: `path_dependent = false` は「このノードは履歴非依存であり共有を許可する」という**より強い制約（$\mathrm{Dep}(u) = \emptyset$ の要求）**である。したがって、省略時の `false` 補完は常に **Fail-Closed（厳格側）** に倒れ、不健全な証明書の誤受理を一切引き起こさない。
- **唯一の副作用**: 履歴依存ノード（$\mathrm{Dep}(u) \neq \emptyset$）で誤って `path_dependent` を省略した場合、本来は構文エラー（`MALFORMED_HEADER_OR_SFEN`）とすべきところが `PATH_DEPENDENT_SHARING` に分類される（いずれも `INVALID` であり健全性は維持されるが、失敗理由の識別性がわずかに変化する）。

### 1.3 相互運用上の観点と GMN-00 への裁定案

外部ソルバ（RT / 独立オラクル / 将来の第三者検証器）との相互運用性および `ADV-05B`（`value_lower_bound` での `path_dependent: false` 偽装テスト）との両立を踏まえ、以下の 2 案を GMN-00 へ提示する。

| 案 | スキーマ仕様 | `NAT-01` | `ADV-05B` | 相互運用評価 |
|---|---|---|---|---|
| **案 A（推奨）** | `value_lower_bound` では `path_dependent`（bool）を **必須**。`mate` / `value_upper_bound` / `no_mate` では **省略可（省略時は既定値 `false`、記載時は bool 厳格検証）** | **`VALID`（一致）** | **維持（必須検査＋偽装拒否）** | 数学的に意味のないフィールドを `mate` 等に強制せず、履歴依存が存在する `value_lower_bound` のみ厳格要求。RT・オラクル側の変換負荷も最小 |
| **案 B（現行実装維持）** | 全証明書種別の全ノードで `path_dependent` を必須とし、`docs/CERTIFICATE_FORMAT.md` と `NAT-01` 側を更新する | テスト側修正が必要 | 維持 | 仕様と実装の整合は取れるが、`mate` 証明書に常に無意味な `"path_dependent": false` の出力を強要する |

---

## 2. `NAT-01`〜`08`, `NAT-BE-01`, `NAT-BE-02` 無加工生 JSON 再実測結果

固定コミット `9a94a0a` の `kagero::proof::verify_certificate_json()` に対し、変換アダプタを一切介さず **無加工の生 JSON** を直接入力した実測結果を以下に示す（判定一致と失敗理由一致を分離集計）。

| ケース ID | 検証観点 | 期待判定 | 期待失敗理由 | `9a94a0a` 実測判定 | `9a94a0a` 実測失敗理由 | 判定一致 | 失敗理由一致 |
|---|---|---|---|---|---|---|---|
| **`NAT-01`** | 正常ネイティブ `mate` 証明書（`path_dependent` 省略） | `VALID` | `NONE` | **`INVALID`** | **`MALFORMED_HEADER_OR_SFEN`** | **不一致** | **不一致** |
| **`NAT-02`** | `claim_scope` 欠落 | `INVALID` | `MALFORMED_HEADER_OR_SFEN` | `INVALID` | `MALFORMED_HEADER_OR_SFEN` | 一致 | 一致 |
| **`NAT-03`** | `defender_hand_mode` 欠落 | `INVALID` | `MALFORMED_HEADER_OR_SFEN` | `INVALID` | `MALFORMED_HEADER_OR_SFEN` | 一致 | 一致 |
| **`NAT-04`** | スキーマ外の未知フィールド混入 | `INVALID` | `MALFORMED_HEADER_OR_SFEN` | `INVALID` | `MALFORMED_HEADER_OR_SFEN` | 一致 | 一致 |
| **`NAT-05`** | `POSITIONAL` スコープ + 非空 `initial_history_moves` | `INVALID` | `MALFORMED_HEADER_OR_SFEN` | `INVALID` | `MALFORMED_HEADER_OR_SFEN` | 一致 | 一致 |
| **`NAT-06`** | `explicit` 玉方持駒モード（未対応プロファイル） | `UNKNOWN` | `UNSUPPORTED_PROFILE` | `UNKNOWN` | `UNSUPPORTED_PROFILE` | 一致 | 一致 |
| **`NAT-07`** | 評価順序（未知バージョン優先） | `UNKNOWN` | `UNSUPPORTED_FORMAT_VERSION` | `UNKNOWN` | `UNSUPPORTED_FORMAT_VERSION` | 一致 | 一致 |
| **`NAT-08`** | 途中で切れた不正生 JSON | `INVALID` | `MALFORMED_HEADER_OR_SFEN` | `INVALID` | `MALFORMED_HEADER_OR_SFEN` | 一致 | 一致 |
| **`NAT-BE-01`** | D1：詰み葉の `BOUND_EXHAUSTED` 偽装 | `INVALID` | `INVALID_TERMINAL` | `INVALID` | `INVALID_TERMINAL` | 一致 | 一致 |
| **`NAT-BE-02`** | D2：1 手不詰みの正当 `BOUND_EXHAUSTED` (`d=1`) | `VALID` | `NONE` | `VALID` | `NONE` | 一致 | 一致 |

### 2.1 分離集計サマリ（無加工生 JSON）

| 集計区分 | 対象件数 | 判定一致 (`status_match`) | 失敗理由一致 (`reason_match`) | 不一致ケース |
|---|---:|---:|---:|---|
| `NAT-01`〜`08` + `NAT-BE-01`（指示 9 件） | 9 | **8 / 9 (88.9%)** | **8 / 9 (88.9%)** | `NAT-01` (`2B-01`) |
| `NAT-01`〜`08` + `NAT-BE-01/02`（`native_manifest.json` 全 10 件） | 10 | **9 / 10 (90.0%)** | **9 / 10 (90.0%)** | `NAT-01` (`2B-01`) |

- **所見**: `NAT-02`〜`08` および `NAT-BE-01/02` は判定・失敗理由ともに **100% 完全一致（9/9）**しており、厳格 JSON パーサの未知フィールド拒否・必須ヘッダ検査・評価順序・`BOUND_EXHAUSTED` 案 1 判定はいずれも正常に機能している。残存課題は **`2B-01`（`NAT-01` の `path_dependent` 扱い）1 点のみ**である。
