# TASK-10：Stage 2A／2B 独立監査報告書

- **作成担当**: GMN-03（相互運用性・仕様整合性 独立監査責任者）
- **提出先**: 主任エージェント（GMN-00）
- **監査対象**: `kagero-tsume` ブランチ `feat/phase2a-proof-types` コミット **`fd690fbd33af6566ed69b32d5eaa02f8e870cc96`**（`src/proof/board_key.hpp`, `src/proof/sat_bound.hpp`, `src/proof/types.hpp`, `tests/test_phase2a.cpp`）
- **基準仕様**: GMN-00 `b4d88dc`（`5faf988` ゲート A 凍結承認済み）、TASK-07（`SatBound` 再監査）、TASK-08（適合性テスト統合）
- **権限境界**: 本書は独立監査結果の報告であり、`src/` および正本仕様の変更は一切行っていない。

---

## 1. 監査総合判定

| 対象 | 監査判定 | 要約 |
| --- | --- | --- |
| **Stage 2A（`fd690fb`）** | **CONDITIONAL PASS（条件付き合格）** | TCB 境界分離、`ExactBoardKey`（98B ゼロパディング）、`SatBound`（`MAX_FINITE = UINT32_MAX - 1`・`>= Finite(d)`）、4 段階評価順（Stage 1〜3）、`PRE-03a` 補完・駒保存則、利きビットマスクはいずれも高品質であり、`-std=c++20 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined` で警告 0・全テスト合格を実測確認。**非空奇数長 `initial_history_moves` 時の `parse_sfen_checked` 手番制約（指摘 `2A-01`）のみ Stage 2B 接続前に解消が必要**。 |
| **Stage 2B（独立検証器・JSON パーサ）** | **NOT YET IMPLEMENTED（未着手）** | `src/proof/verifier.hpp`, `verifier.cpp`, `cert_json.cpp` は `fd690fb` に未存在。Stage 2B 着手前の必須監査ゲートを §4 に固定した。 |

---

## 2. 監査項目別評価（Stage 2A：`fd690fb`）

### 2.1 仕様整合性

- **`SatBound`（`src/proof/sat_bound.hpp`）**:
  - `Kind::FINITE` / `Kind::INFINITE` の直和型、`MAX_FINITE = UINT32_MAX - 1`、外部からの不正値生成防止（`static_assert(!std::is_aggregate_v<SatBound>)`・コンストラクタ private 化）を確認。
  - `sat_add1(Finite(MAX_FINITE))` は `overflow = true` を返し、決して `Infinite` へ昇格しない（`ADV-08D` 準拠）。
  - `meets_lower_bound(proven_lb, d)` は `proven_lb >= Finite(d)` を実装しており、TASK-07 の独立数理再監査の結果（玉方 `BOUND_EXHAUSTED` 非詰み検査前提で全 $d \ge 0$ 健全かつ完全、`oracle.cert.v1` オフセット 0）と完全一致する。
- **`ExactBoardKey`（`src/proof/board_key.hpp`）**:
  - 盤面 81 マス + 先後持駒 8×2 + 手番 1B = 98B（`static_assert(sizeof(ExactBoardKey) == 98)`）、`operator==` は全フィールド厳密一致。Zobrist ハッシュのみによる同値判定は一切なし。
- **`VerificationFailureKind` / `VerificationStatus`（`src/proof/types.hpp`）**:
  - `INVALID` 13 種・`UNKNOWN` 8 種が `CERTIFICATE_FORMAT.md` §4 と 1 対 1 一致し、`failure_status()` のマッピング漏れなし。
- **利き判定ビットマスク（`types.hpp:373-418` `is_square_attacked_naive`）**:
  - 8 方向（N=0..NW=7）と `opp_d = (d + 4) & 7`、先後すべての駒種（歩・香・桂・銀・金・角・飛・玉・成駒 6 種）の `STEP_MASK` / `SLIDE_MASK` を全ビット検算し、誤り 0 件を確認。

### 2.2 TCB 境界分離

- `board_key.hpp` / `sat_bound.hpp` / `types.hpp` の `#include` はすべて C++ 標準ライブラリのみ。
- `DfPnSolver`、`BoundedTT`、`kagero_tsume.cpp`、Zobrist テーブルへの参照は **ゼロ**。
- 独立ビルドおよびサニタイザ検証実測：
  ```
  clang++ -std=c++20 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined \
    tests/test_phase2a.cpp -o /tmp/test_phase2a_audit && /tmp/test_phase2a_audit
  => exit 0, "test_phase2a: ALL PASSED"（警告 0・ASan/UBSan エラー 0）
  ```

### 2.3 証明書互換性・予算管理・判定順序

- **証明書互換性（`ProfileScope`）**: `CORE_V1` は `single_king + remaining + contract_b + none_base_model + forbidden` のみ受理し、`dual_king` / `contract_a` / `explicit` をすべて `UNKNOWN (UNSUPPORTED_PROFILE)` で隔離。`KAGERO_INTERNAL` は `dual_king` と `contract_a` を明示オプトイン受理（TASK-08 §3 と完全一致）。
- **予算管理（`VerifyBudget`）**: `max_verify_nodes`（既定 10M）、`max_verify_bytes`（既定 512 MiB）、`max_time_ms`、`force_deadline_expired`、`std::atomic<bool>* external_stop` の全 5 フィールドを完備。実際の検査ロジック適用は Stage 2B 監査対象。
- **4 段階判定順序（`validate_header_metadata`）**:
  - Stage 1（`format_version != "kagero.cert.v1"` → `UNKNOWN: UNSUPPORTED_FORMAT_VERSION`）→ Stage 2（`check_ruleset_support` → `UNKNOWN: UNSUPPORTED_PROFILE`）→ Stage 3（`claim`/`claim_scope`/`bound_plies`/`initial_sfen` → `INVALID: MALFORMED_HEADER_OR_SFEN`）の順序が厳密に実装されている。

---

## 3. 発見事項一覧（Stage 2A 監査指摘）

| ID | 重大度 | 対象箇所 | 指摘内容 | 推奨対応（GMN-00 / 実装担当向け） |
| --- | --- | --- | --- | --- |
| **`2A-01`** | **Medium（Stage 2B 接続前必須）** | `src/proof/types.hpp:557` (`parse_sfen_checked`) | `parse_sfen_checked` が `if (key.turn != expected_attacker) return malformed(...)` を無条件に強制している。空初期履歴（$Q_0 = P_0$）では正しいが、**奇数長の `initial_history_moves`** を持つ証明書では初期 SFEN $Q_0$ の手番は `opp(attacker)`（玉方手番）であり、履歴適用後のルート $P_0$ が `attacker` 手番となるため、正当な奇数長履歴証明書を誤拒否する。 | `parse_sfen_checked` の引数で `expected_turn`（$Q_0$ の期待手番：`initial_history_moves.size() % 2 == 0 ? attacker : opp(attacker)`）と `attacker`（`PRE-03a` 補完・`single_king` 玉判定用）を分離するか、仕様側で `initial_history_moves` 偶数長限定を明文化すること。 |
| **`2A-02`** | **Low（Stage 2B 実装留意）** | `src/proof/types.hpp:290-303` (`validate_header_metadata`) | `CERTIFICATE_FORMAT.md` §2 の 4 段階評価順では「(1) JSON 構文・`format_version` → (2) 未知 JSON フィールド検査・`profile` → (3) ヘッダ構文」となっている。Stage 2B の JSON パーサ（`cert_json.cpp`）実装時、`format_version` 確認より先に未知フィールド拒否（`INVALID`）を走らせると、将来の `kagero.cert.v2` が `UNKNOWN (UNSUPPORTED_FORMAT_VERSION)` ではなく `INVALID` に誤分類される。 | `cert_json.cpp` ではトップレベル JSON オブジェクト構築後、**最優先で `format_version` を検査**し、一致確認後にのみ未知フィールド禁止（`additionalProperties: false`）を適用すること。 |
| **`2A-03`** | **Info（確認済み挙動）** | `src/proof/types.hpp:599-607` | `PRE-03a`（`remaining`）で玉方明示持駒が SFEN に含まれる場合、`sum <= TOTAL_PIECES` 検査後に玉方持駒を残余全駒で補完する実装となっている（`test_phase2a.cpp:294` で検証済み）。 | 現行仕様と整合。Stage 2B でも `initial_sfen` の玉方持駒表記差異が `ExactBoardKey` に揺らぎを生まないことを維持すること。 |

---

## 4. Stage 2B 独立監査ゲート（着手・完了確認項目）

Stage 2B（`verifier.hpp`, `verifier.cpp`, `cert_json.cpp`）実装完了後、GMN-03 独立監査で以下を全件検証する：

1. **指摘 `2A-01`・`2A-02` の解消確認**（奇数長初期履歴および `kagero.cert.v2` 未知フィールド優先順位）。
2. **玉方 `BOUND_EXHAUSTED` 非詰み検査の強制確認**（TASK-07 指摘：`Legal_def(P) != ∅` 必須、`CONF-02G-BE-MATED` 拒否、`M02_SKIP_BOUND_EXHAUSTED_MATED` 殺傷）。
3. **統合適合性テスト全 62 ケース（＋`CONF-02G-BE-MATED`）全一致・偽受入 0**、および **28/28（100%）変異体殺傷**（TASK-08）。
4. **`VerifyBudget` 全 4 種（`NODE` / `MEMORY` / `TIME` / `EXTERNAL_STOP`）の `UNKNOWN` 返却実測**（`CONF-10A..10D`）。
5. **TCB 境界維持**: `verifier.cpp` / `cert_json.cpp` が `DfPnSolver`・`TT` を一切 `#include` / リンクせず独立バイナリでビルド・サニタイザ通過すること。
