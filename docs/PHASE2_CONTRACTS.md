# Kagero-Tsume Phase 2 モジュール間インタフェース契約（PHASE2_CONTRACTS）

本書は、GMN-00〜04 が担当する独立モジュール間の入出力契約・境界制約・外部成果受入フォーマットを定義する。各担当は本契約に準拠することで、`src/kagero_tsume.cpp` を直接編集せずに独立ビルド・単体テストが可能となる。

---

## 1. 共有 TCB インタフェース契約（`src/proof/tcb_position.hpp`）

`IndependentVerifier`（2B）および `tcb_differential_test`（GMN-02）が依存する最小信頼基盤（TCB）の抽象境界。探索器（`DfPnSolver`）・TT・評価関数・ヒューリスティックへの依存を一切持たない。

```cpp
namespace kagero::proof {

struct ExactBoardKey {
    // 盤面 81 マス + 先後手持駒 + 手番の完全一致キー（Zobrist ハッシュ単体禁止）
    bool operator==(const ExactBoardKey& o) const noexcept;
    bool operator<(const ExactBoardKey& o) const noexcept;
};

enum class KingMode : uint8_t { SINGLE_KING = 0, DUAL_KING = 1 };
enum class HistoryContract : uint8_t { CONTRACT_A = 0, CONTRACT_B = 1 };
enum class AttackerSide : uint8_t { BLACK = 0, WHITE = 1 };

struct TcbMove {
    uint32_t raw = 0; // USI 文字列との双方向変換が可能
    std::string to_usi() const;
    static bool from_usi(std::string_view usi, TcbMove& out);
};

class TcbPosition {
public:
    static bool parse_sfen(std::string_view sfen, KingMode mode, TcbPosition& out);
    ExactBoardKey exact_key() const;
    AttackerSide side_to_move() const;
    bool in_check(AttackerSide side) const;
    bool is_legal_move(TcbMove mv) const;
    bool apply_move(TcbMove mv); // 非合法時は false を返し状態不変
    std::vector<TcbMove> generate_checks() const;   // 攻方: 全合法王手
    std::vector<TcbMove> generate_evasions() const; // 玉方: 全合法応手
    bool is_valid_initial_root(AttackerSide attacker, KingMode mode) const;
};

} // namespace kagero::proof
```

---

## 2. 証明書型契約（`src/proof/cert_types.hpp`）

`docs/CERTIFICATE_FORMAT.md` §1〜§2 と 1 対 1 対応する純粋データ型（外部ヘッダ・探索器非依存）。

- `CertificateHeader`: `format_version` (`"kagero.cert.v1"`), `certificate_kind`, `ruleset`, `initial_sfen`, `initial_history_moves`, `attacker`, `bound_plies` (`std::optional<uint32_t>`), `claim`。
- `DagNodeKind`: `MATED`, `ATTACK_OR`, `DEFEND_AND`, `NO_CHECKS`, `REPETITION`, `BOUND_EXHAUSTED`, `ATTACK_ALL`, `DEFEND_CHOICE`。
- `ProofDag`: `root`, `nodes`（`kind`, `path_dependent`, `edges[{move_usi, child}]`）。
- `Certificate`: `header` + `dag`。

---

## 3. 証明書抽出契約（`src/proof/cert_extractor.hpp`、GMN-00 専用）

`DfPnSolver` の探索結果（TT / BoundedTT）から証明書候補を構築する。

```cpp
struct ExtractBudget {
    uint64_t max_nodes = 2'000'000;
    uint64_t max_bytes = 256ULL * 1024 * 1024;
    double max_time_ms = 5000.0;
    const std::atomic<bool>* external_stop = nullptr;
};

struct ExtractResult {
    bool ok = false;
    Certificate cert;
    std::string fail_reason; // "TT_MISS", "BUDGET_EXHAUSTED", "PATH_DEPENDENT_UNROLL_LIMIT" 等
};
```

**抽出失敗時の契約**:
- `MateCertificate` 抽出または検証失敗 → 公開判定 `UNKNOWN (VERIFICATION_FAILED)`。
- `ValueLowerBoundCertificate` 抽出または検証失敗（Stage 1 詰みは検証済み） → `verdict = MATE`, `shortest_proven = false`, `strict_claim = "strict_mate_upper_bound"`。
- `NoMateCertificate` 抽出または検証失敗（例: 位置不変戦略へ還元不能な経路依存逃れ、または予算切れ） → 公開判定 `UNKNOWN`。

---

## 4. 独立検証器契約（`src/proof/independent_verifier.hpp`）

```cpp
struct VerifyBudget {
    uint64_t max_verify_nodes = 10'000'000;
    uint64_t max_verify_bytes = 512ULL * 1024 * 1024;
    double max_time_ms = 10000.0;
    bool force_deadline_expired = false; // 決定的タイムアウトテスト用
    const std::atomic<bool>* external_stop = nullptr;
};

VerificationResult verify_certificate(const Certificate& cert, const VerifyBudget& budget);
```

- **絶対制約**: `independent_verifier.cpp` は `DfPnSolver`・`TT`・`BoundedTT`・`pn/dn` に関するいかなるヘッダもインクルードしてはならない。
- **返却値不変条件**:
  - 構造・規則・境界・履歴違反 → `status = INVALID` + 正確な `failure_kind`。
  - `VerifyBudget` 超過（ノード・バイト・時間・`force_deadline_expired`・`external_stop`） → 必ず `status = UNKNOWN` + `VERIFY_*_LIMIT` / `VERIFY_EXTERNAL_STOP`。

---

## 5. JSON シリアライズ & CLI 外部検証 API 契約

- **関数**: `ProofStore::certificate_to_json(const ProofCertificate&)` / `parse_certificate_json(std::string_view, ProofCertificate&, ProfileScope, VerifyBudget)` / `IndependentVerifier::verify(...)`。
- **CLI オプション**（Stage 2F / GMN-00 裁定 R2）:
  - `--export-cert <path> [--cert-kind mate|ub|lb|nomate] [--cert-bound N] [--force|--overwrite]`（`--sfen` 必須、`--unique` とは併用不可）：探索後に `IndependentVerifier::verify(...) == VALID` を満たす証明書のみ JSON 出力する。既定では既存ファイルの上書きを禁止（exit `2`、原子作成 `O_CREAT | O_EXCL`）。`--force` / `--overwrite` 指定時のみ `ProofStore::save_json_atomic` による上書きを許可する。
  - `--verify-cert <path> [--scope internal|core_v1] [--max-verify-nodes N] [--max-verify-bytes N]`：TT・探索器（`DfPnSolver`）を一切初期化せず `parse_certificate_json` → `IndependentVerifier::verify` のみを実行し、診断 JSON（`status`, `failure_kind`, `certificate_kind`, `verified_nodes`, `verified_edges`, `proven_upper_bound`, `proven_lower_bound`, `message`）を stdout へ 1 行出力する。
- **終了コード契約（`--verify-cert`）**:
  - `0`: `VerificationStatus::VALID`
  - `1`: `VerificationStatus::INVALID`、JSON パース失敗、またはファイル読込／種別不正
  - `2`: `VerificationStatus::UNKNOWN`（検証ノード上限・バイト上限等の予算超過）、または CLI 引数不正（引数不正時は診断 JSON ではなくエラーメッセージを stderr へ出力）

---

## 6. 外部担当（GMN-01〜04）の成果提出・受入契約

各担当は専用ブランチまたは指定フォルダへ以下の形式で成果物を提出し、GMN-00 が `docs/PHASE2_DECISIONS.md` にて仕様正本と照合・判定記録を行う。

| 担当 | 成果物形式 | 必須記載項目 |
| --- | --- | --- |
| **GMN-01** | `docs/intake/gmn01_math_review.md` | 5 論点の定理・仮定・証明スケッチ・反例有無・仕様正本への修正提案 |
| **GMN-02** | `tests/tcb_differential_test.cpp`, `tests/independent_oracle_test.cpp` | 外部コマンド実行可能（終了コード 0=一致、非0=不一致＋最小再現 SFEN 出力） |
| **GMN-03** | `tools/rt_interop/**`, `docs/intake/gmn03_rt_compat.md` | `kagero.cert.v1` ⇔ `rust-tsume` 変換スクリプト・確認済み差分表・未確認事項 |
| **GMN-04** | `tests/verifier_adversarial_test.cpp`, `tests/fixtures/certs/**` | 各テストケースに対応する期待 `VerificationStatus` / `VerificationFailureKind` メタデータ |
