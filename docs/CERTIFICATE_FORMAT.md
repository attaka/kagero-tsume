# Kagero-Tsume Phase 2 証明書設計・シリアライズ仕様（CERTIFICATE_FORMAT）

本書は、Phase 2 で導入する証明書型・検証結果型・シリアライズ形式・および `rust-tsume` との相互運用契約を定義する。

---

## 1. 共通メタデータ契約（CertificateHeader）

すべての外部出力証明書は、自己完結した再検証を可能にするため以下の共通ヘッダを必須で保持する。

| フィールド | 型 | 必須 | 説明 |
| --- | --- | :---: | --- |
| `format_version` | `string` | 必須 | フォーマットバージョン（例: `"kagero.cert.v1"`）。未知のメジャーバージョンは検証器が即拒否。 |
| `certificate_kind` | `enum` | 必須 | `"mate"` / `"no_mate"` / `"value_upper_bound"` / `"value_lower_bound"` |
| `ruleset` | `object` | 必須 | 適用規則の明示：`{ "king_mode": "single_king" \| "dual_king", "history_contract": "contract_a" \| "contract_b", "mudaai_mode": "none_base_model", "uchifuzume": "forbidden" }` |
| `initial_sfen` | `string` | 必須 | 初期局面 $P_0$ の正規 SFEN（Phase 1 厳格 SFEN 契約準拠）。 |
| `initial_history_moves` | `string[]` | 必須 | $P_0$ 以前の前提履歴がある場合の USI 着手列（通常は `[]`）。 |
| `attacker` | `enum` | 必須 | 攻方手番（`"black"` / `"white"`、標準詰将棋では `"black"`）。 |
| `bound_plies` | `uint32 \| null` | 条件必須 | 上界・下界証明書では必須の非負整数。無制限 `no_mate` では `null`。 |
| `claim` | `string` | 必須 | 主張識別子（例: `"forced_mate"`, `"unbounded_no_mate"`, `"mate_upper_bound"`, `"mate_lower_bound"`）。 |

---

## 2. 証明書型と意味論・生成条件・検証条件

### 2.1 `ProofDag`（共有有向非巡回グラフ／戦略グラフ基盤）
アリーナ配列ベースのコンパクト表現（`rust-tsume` の `ProofId(u32)` + `ProofDag { nodes, root }` と構造互換）。

```cpp
using NodeId = uint32_t;

enum class DagNodeKind : uint8_t {
    MATED = 0,           // 玉方手番・王手状態・合法応手なし（詰み終端）
    ATTACK_OR = 1,       // 攻方手番: 単一選択手 (mv, child)
    DEFEND_AND = 2,      // 玉方手番: 全合法応手の網羅 replies[(mv, child)]
    NO_CHECKS = 3,       // 攻方手番: 合法王手なし（不詰み終端）
    REPETITION = 4,      // 履歴契約下の既出局面再到達（千日手終端）
    BOUND_EXHAUSTED = 5, // 残り手数 0 到達（有界不詰み専用。無制限不詰みでは禁止）
    ATTACK_ALL = 6,      // 攻方手番（不詰み側）: 全合法王手の網羅 replies[(mv, child)]
    DEFEND_CHOICE = 7    // 玉方手番（不詰み側）: 単一逃れ手選択 (mv, child)
};

struct DagEdge {
    Move move;       // USI 文字列として外部シリアライズ
    NodeId child;
};

struct DagNode {
    DagNodeKind kind;
    uint32_t declared_bound = 0; // 上界/下界証明書での宣言手数（任意・整合検査用）
    bool path_dependent = false; // 経路履歴（REPETITION）に依存する場合 true（共有禁止対象）
    std::vector<DagEdge> edges;  // MATED/NO_CHECKS/REPETITION/BOUND_EXHAUSTED は空、OR/DEFEND_CHOICE は要素1、AND/ATTACK_ALL は全合法手
};

struct ProofDag {
    NodeId root = 0;
    std::vector<DagNode> nodes;
};
```

#### `ProofDag` 共有の不変条件
1. **インデックス妥当性**: `root < nodes.size()` かつすべての `edge.child < nodes.size()`。
2. **経路依存ノードの共有禁止**: `path_dependent == true` のノードは入次数 $\le 1$ でなければならず、局面一致だけを根拠に複数経路から参照してはならない（違反時は `INVALID: PATH_DEPENDENT_SHARING`）。
3. **詰み／有界系での非循環性**: `MateCertificate` / `ValueUpperBoundCertificate` / `ValueLowerBoundCertificate` では DAG にサイクルが存在してはならない（違反時は `INVALID: CYCLE_DETECTED`）。

---

### 2.2 `MateCertificate`（強制詰み証明書）
- **意味論**: 初期局面 $P_0$ に対し、基本モデルで有限手数の強制詰みが成立することを証明する。
- **許可ノード種別**: `MATED`, `ATTACK_OR`, `DEFEND_AND` のみ。
- **生成条件**: 探索器が詰みを発見した後に、探索 TT から**候補手順木／DAG を抽出**し、独立検証器で `VALID` を確認できた場合のみ生成する。
- **検証条件**:
  1. ヘッダ・SFEN・初期履歴が合法。
  2. `MATED` は玉方手番・王手状態・$\text{Legal}_{\text{def}}(P)=\emptyset$。
  3. `ATTACK_OR` は 1 本の辺 $(m, c)$ を持ち、$m \in \text{Legal}_{\text{atk}}(P)$。
  4. `DEFEND_AND` は $\text{Legal}_{\text{def}}(P) \neq \emptyset$ であり、重複なく**全合法応手と 1 対 1 一致**する辺集合を持つ。
  5. 非循環（サイクルなし）かつ履歴契約 $\mathcal{C}_{\text{hist}}$ 下で全根葉経路に反復なし。
  6. 検証器が導出した最長根葉パス長 $U$ と、出力 PV（攻方最短・玉方最長ミニマックス手順）の整合が取れること。

---

### 2.3 `ValueUpperBoundCertificate`（手数上界証明書）
- **意味論**: 初期局面 $P_0$ において高々 $U$ 手以内（$L^*(P_0) \le U$）で強制詰みが成立することを証明する。
- **構造**: `CertificateHeader`（`bound_plies = U`） + `ProofDag`（`MateCertificate` と同一ノード集合）。
- **生成条件**: 詰み証明 DAG の最長根葉パス長 $h(\text{root}) \le U$ であること。
- **検証条件**: `MateCertificate` の全条件に加え、すべての根葉パスの長さが $U$ 以下であること（$h(\text{root}) \le U$）。

---

### 2.4 `ValueLowerBoundCertificate`（有界不詰み・手数下界証明書）
- **意味論**: 初期局面 $P_0$ において $d$ 手以内には強制詰みが成立しない（$\text{NoMate}_{\le d}(P_0)$、すなわち攻方手番で $d$ 奇数なら $L^*(P_0) \ge d + 2$）ことを証明する。
- **許可ノード種別**: `ATTACK_ALL`, `DEFEND_CHOICE`, `NO_CHECKS`, `REPETITION`, `BOUND_EXHAUSTED`。
- **生成条件**: 有界探索が予算切れ・外部停止・深度打ち切りなしで `dn == 0` を返した際、玉方反証戦略を抽出して独立検証器で `VALID` を確認した場合のみ生成する。
- **検証条件**:
  1. 根の残り手数を $d$ として再帰検証する。
  2. `BOUND_EXHAUSTED` は残り手数 $r = 0$ かつ（攻方手番、または玉方手番で $\text{Legal}_{\text{def}}(P) \neq \emptyset$）のときのみ受理。$r > 0$ での出現は即 `INVALID`。
  3. `NO_CHECKS` は攻方手番かつ $\text{Legal}_{\text{atk}}(P) = \emptyset$。
  4. `REPETITION` は履歴契約 $\mathcal{C}_{\text{hist}}$ 下で現局面が記録済み経路履歴に含まれること。
  5. `ATTACK_ALL` は $r \ge 1$ の攻方手番であり、$\text{Legal}_{\text{atk}}(P)$ の**全合法王手と重複なく 1 対 1 一致**する辺集合を持つ。
  6. `DEFEND_CHOICE` は $r \ge 1$ の玉方手番であり、1 本の辺 $(m, c)$ を持ち $m \in \text{Legal}_{\text{def}}(P)$。
  7. 経路依存ノードの共有禁止および非循環性。

---

### 2.5 `NoMateCertificate`（無制限不詰み証明書）
- **意味論**: 初期局面 $P_0$ において、手数上限なしに強制詰みが存在しない（$\text{NoMate}(P_0)$）ことを玉方不変戦略グラフとして証明する。
- **構造**: `CertificateHeader`（`bound_plies = null`） + 戦略テーブル／`ProofDag`（許可ノード種別: `ATTACK_ALL`, `DEFEND_CHOICE`, `NO_CHECKS`, `REPETITION` のみ。**`BOUND_EXHAUSTED` は全面禁止**）。
- **生成条件**: 無制限探索が打ち切り・予算超過なしで `dn == 0` を確定した際、閉じた玉方不変戦略を抽出し独立検証器で `VALID` を確認した場合のみ生成する。
- **検証条件**:
  1. 根状態が戦略グラフに存在すること。
  2. 各 `ATTACK_ALL` 状態の局面 $P$ に対し、全 $m \in \text{Legal}_{\text{atk}}(P)$ の遷移先が戦略グラフ内の妥当な `DEFEND_CHOICE` 状態（または `REPETITION`）へ接続され、エッジの遷移先局面が実際の $P \cdot m$ と完全一致すること。
  3. 各 `DEFEND_CHOICE` 状態の局面 $P$ に対し、選択手 $m \in \text{Legal}_{\text{def}}(P)$ が合法であり、遷移先が妥当な `ATTACK_ALL` / `NO_CHECKS` / `REPETITION` 状態へ接続され、遷移先局面が $P \cdot m$ と完全一致すること。
  4. どの到達可能状態も詰み終端（`MATED`）ではなく、`BOUND_EXHAUSTED` を含まないこと。
  5. サイクルは「全 OR 分岐が閉じた玉方不変戦略内の反復」としてのみ許容される。

---

### 2.6 `VerificationResult`（独立検証結果）
```cpp
enum class VerificationStatus : uint8_t {
    VALID = 0,
    INVALID = 1,
    UNKNOWN = 2 // リソース上限・外部停止による検証中断（INVALID と厳格分離）
};

enum class VerificationFailureKind : uint8_t {
    NONE = 0,
    UNSUPPORTED_FORMAT_VERSION,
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
    STATE_MISMATCH,
    FORBIDDEN_NODE_KIND,
    // UNKNOWN 系理由
    VERIFY_NODE_LIMIT,
    VERIFY_TIME_LIMIT,
    VERIFY_MEMORY_LIMIT,
    VERIFY_EXTERNAL_STOP
};

struct VerificationResult {
    VerificationStatus status = VerificationStatus::UNKNOWN;
    VerificationFailureKind failure_kind = VerificationFailureKind::NONE;
    std::string detail;           // 失敗箇所の NodeId / 経路手数 / USI 手などの診断情報
    uint32_t derived_plies = 0;   // VALID 時に検証器自身が導出した上界または下界手数
    uint64_t visited_nodes = 0;   // 検証ノード数
    double elapsed_ms = 0.0;      // 検証時間
    std::vector<Move> extracted_pv; // VALID 時に証明書から独立抽出した代表 PV
};
```

---

## 3. シリアライズ形式（JSON 正準形式＋将来バイナリ拡張）

Phase 2 では可読性・外部検証ツール連携・`rust-tsume` 相互変換性を優先し、**正準 JSON（UTF-8）** を一次フォーマット（`kagero.cert.v1`）として採用する。大規模 DAG 向けのコンパクトバイナリ形式（`kagero.cert.bin.v1`）は同一スキーマのバイナリ符号化として Phase 2F 以降で任意追加可能とする。

### JSON スキーマ例（`value_upper_bound`）
```json
{
  "format_version": "kagero.cert.v1",
  "certificate_kind": "value_upper_bound",
  "ruleset": {
    "king_mode": "single_king",
    "history_contract": "contract_b",
    "mudaai_mode": "none_base_model",
    "uchifuzume": "forbidden"
  },
  "initial_sfen": "7kl/9/7P1/9/9/9/9/9/9 b G 1",
  "initial_history_moves": [],
  "attacker": "black",
  "bound_plies": 1,
  "claim": "mate_upper_bound",
  "dag": {
    "root": 1,
    "nodes": [
      { "id": 0, "kind": "mated", "path_dependent": false, "edges": [] },
      { "id": 1, "kind": "attack_or", "path_dependent": false, "edges": [ { "move": "G*2b", "child": 0 } ] }
    ]
  }
}
```

### シリアライズ検証規約
- `nodes` のインデックス `0..N-1` と `id` は厳密一致すること（重複・欠番は `INVALID`）。
- すべての着手は標準 USI 表記（例: `"G*2b"`, `"2c2b+"`）とし、デシリアライズ後に盤面上の合法手集合と照合する。
- `NoMateCertificate` では戦略グラフの各ノードに期待局面識別子（または初期局面からの到達検証）を対応付け、エッジ遷移時の局面不一致を `STATE_MISMATCH` として拒否する。

---

## 4. `rust-tsume` との相互運用マッピング

ローカルの `rust-tsume` 実装（`src/proof.rs`, `src/proof_history.rs`, `src/tt_dfpn.rs`, `src/convention.rs`）を実コード調査した結果との対応は以下のとおり。

| 概念 | `rust-tsume`（実コード確認済み） | `Kagero-Tsume` Phase 2 | 相互運用方針 |
| --- | --- | --- | --- |
| 詰み証明 DAG | `ProofDag { nodes: Vec<ProofDagNode>, root: ProofId }`（`MATED_ID = 0`, `Mated / Attack / Defend`） | `ProofDag`（`MATED = 0`, `ATTACK_OR`, `DEFEND_AND`） | 1対1構造対応。JSON アダプタで相互変換・相互検証可能。 |
| 履歴契約 | `HistoryContract::{ContractA, ContractB}`, `HistoryVerdict::{Accepted, PositionallyInvalid, Revisit}` | `ruleset.history_contract` (`contract_a` / `contract_b`) | 同一の意味論を採用し、履歴再到達違反を独立検出。 |
| 無制限不詰み証明 | `DisproofCertificate { attacker, choices: HashMap<ExactBoardKey, Move>, or_nodes, and_nodes }` | `NoMateCertificate`（玉方不変戦略グラフ） | 同一の玉方不変戦略モデル。局面キー＋選択手集合で相互変換可能。 |
| 手数上下界・最短確定 | `LengthBounds { lower, upper }`, `CertificationStatus::{CertifiedExact, CertifiedUpperBound, Uncertified, Unknown}` | `ValueUpperBoundCertificate` + `ValueLowerBoundCertificate` → `UB == LB` で `strict_mate_exact` | 下界証明＋上界証明の双方検証で最短確定する契約を共通化。 |
| 有界不詰み外部証明書形式 | `rust-tsume` 側では `ValueLowerBoundCertificate` 相当の独立シリアライズ形式は未確認（探索・`LengthBounds` レベルで確認済み） | `ValueLowerBoundCertificate`（`BOUND_EXHAUSTED` 付き DAG）を明示定義 | 将来 RT 側と共通 JSON スキーマをすり合わせ可能な形で設計。 |
| 検証中断の扱い | `Control` / `StopReason` による `Result<..., StopReason>` 返却 | `VerificationStatus::UNKNOWN` + `VERIFY_*_LIMIT` | 中断を `INVALID` と混同しない原則を両エンジンで統一。 |
