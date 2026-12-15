# Kagero-Tsume Phase 2 証明書設計・シリアライズ仕様（CERTIFICATE_FORMAT）

本書は、Phase 2 で導入する証明書型・検証結果型・シリアライズ形式・および `rust-tsume` との相互運用契約を定義する。

---

## 1. 共通メタデータ契約（CertificateHeader）

すべての外部出力証明書は、自己完結した再検証を可能にするため以下の共通ヘッダを必須で保持する。

| フィールド | 型 | 必須 | 説明 |
| --- | --- | :---: | --- |
| `format_version` | `string` | 必須 | フォーマットバージョン（現行 `"kagero.cert.v1"`）。未知のバージョンは検証器が `UNSUPPORTED_FORMAT_VERSION` で即拒否。 |
| `certificate_kind` | `enum` | 必須 | `"mate"` / `"no_mate"` / `"value_upper_bound"` / `"value_lower_bound"` |
| `ruleset` | `object` | 必須 | 適用規則の明示：`{ "king_mode": "single_king" \| "dual_king", "history_contract": "contract_a" \| "contract_b", "mudaai_mode": "none_base_model", "uchifuzume": "forbidden" }` |
| `initial_sfen` | `string` | 必須 | 履歴の**起点局面 $P_{\text{start}}$** の正規 SFEN（Phase 1 厳格 SFEN 契約準拠）。 |
| `initial_history_moves` | `string[]` | 必須 | $P_{\text{start}}$ から証明ルート局面 $P_0$ へ至る**順方向**の USI 着手列（通常は `[]`、この場合 $P_0 = P_{\text{start}}$）。全手が合法であり、適用結果の $P_0$ が攻方手番かつ初期正当性条件を満たすこと。 |
| `attacker` | `enum` | 必須 | 攻方手番（`"black"` / `"white"`、標準詰将棋では `"black"`）。$P_0$ の手番と一致必須。 |
| `bound_plies` | `uint32 \| null` | 条件必須 | `value_upper_bound` では奇数 $U \ge 1$、`value_lower_bound` では非負整数 $d \ge 0$（`NoMate_<=d`）。`mate` / `no_mate` では `null`。 |
| `claim` | `string` | 必須 | 主張識別子（`certificate_kind` と 1 対 1 対応：`"forced_mate"` / `"unbounded_no_mate"` / `"mate_upper_bound"` / `"mate_lower_bound"`）。 |

---

## 2. 証明書型と意味論・生成条件・検証条件

### 2.1 `ProofDag`（共有有向非巡回グラフ／戦略グラフ基盤）
アリーナ配列ベースのコンパクト表現（`rust-tsume` の `ProofId(u32)` + `ProofDag { nodes, root }` と構造互換）。C++ 構造体と JSON スキーマは 1 対 1 で一致させる。

```cpp
using NodeId = uint32_t;

enum class DagNodeKind : uint8_t {
    MATED = 0,           // 玉方手番・王手状態・合法応手なし（詰み終端）
    ATTACK_OR = 1,       // 攻方手番: 単一選択手 (mv, child)
    DEFEND_AND = 2,      // 玉方手番: 全合法応手の網羅 edges[(mv, child)]
    NO_CHECKS = 3,       // 攻方手番: 合法王手なし（不詰み終端）
    REPETITION = 4,      // 履歴契約下の既出局面再到達（有界不詰み専用。無制限不詰みでは禁止）
    BOUND_EXHAUSTED = 5, // 残り手数 0 到達（有界不詰み専用。無制限不詰みでは禁止）
    ATTACK_ALL = 6,      // 攻方手番（不詰み側）: 全合法王手の網羅 edges[(mv, child)]
    DEFEND_CHOICE = 7    // 玉方手番（不詰み側）: 単一逃れ手選択 (mv, child)
};

struct DagEdge {
    Move move;       // 外部 JSON では標準 USI 文字列
    NodeId child;
};

struct DagNode {
    DagNodeKind kind;
    bool path_dependent = false; // 宣言フラグ（検証器はこれを信頼せず Dep(v) と突合検証する）
    std::vector<DagEdge> edges;  // 葉は空、ATTACK_OR/DEFEND_CHOICE は要素1、DEFEND_AND/ATTACK_ALL は全合法手
};

struct ProofDag {
    NodeId root = 0;
    std::vector<DagNode> nodes; // 配列インデックス 0..N-1 が NodeId
};
```

#### `ProofDag` 共通不変条件
1. **インデックス妥当性**: `nodes` は非空、`root < nodes.size()`、すべての `edge.child < nodes.size()`（違反は `NODE_ID_OUT_OF_RANGE`）。
2. **全ノード到達可能性**: `0..nodes.size()-1` のすべてのノードが `root` から到達可能であること（未到達孤立ノードは `UNREACHABLE_NODE`）。
3. **盤面状態一致**: 各ノード $v$ に初回到達した際の `ExactBoardKey` を `node_state[v]` として記録し、2 回目以降の全流入エッジの遷移後局面と完全一致することを検証する（不一致は `STATE_MISMATCH`）。
4. **経路依存ノードの共有禁止（ゼロトラスト検証）**: 検証器自身がボトムアップで `Dep(v)` を算出し、`Dep(v) != ∅` なのに `path_dependent == false` と宣言された偽装、および `Dep(v) != ∅` または `path_dependent == true` のノードの入次数 $> 1$ をすべて `PATH_DEPENDENT_SHARING` で拒否する。
5. **非循環性**: `MateCertificate` / `ValueUpperBoundCertificate` / `ValueLowerBoundCertificate` ではサイクルを全面禁止（違反は `CYCLE_DETECTED`）。

---

### 2.2 `MateCertificate`（強制詰み証明書）
- **意味論**: 初期局面 $P_0$ に対し、基本モデルで有限手数の強制詰みが成立することを証明する。
- **許可ノード種別**: `MATED`, `ATTACK_OR`, `DEFEND_AND` のみ（他は `FORBIDDEN_NODE_KIND`）。
- **生成条件**: 探索器が詰みを発見した後に、探索 TT から候補 DAG を抽出し、独立検証器で `VALID` を確認できた場合のみ生成する。
- **検証条件**:
  1. ヘッダ・`initial_sfen`・`initial_history_moves`・$P_0$ 初期正当性が合法かつ $P_0 \notin \text{Rec}(\pi_0)$。
  2. `MATED` は玉方手番・王手状態・$\text{Legal}_{\text{def}}(P)=\emptyset$。
  3. `ATTACK_OR` は 1 本の辺 $(m, c)$ を持ち、$m \in \text{Legal}_{\text{atk}}(P)$。
  4. `DEFEND_AND` は玉方手番・王手状態・$\text{Legal}_{\text{def}}(P) \neq \emptyset$ であり、重複なく**全合法応手と 1 対 1 一致**する辺集合を持つ。
  5. 非循環（サイクルなし）、全流入エッジの `STATE_MISMATCH` なし、かつボトムアップ $\text{Reach}(v)$ に対して全経路で $\text{Rec}(\pi) \cap \text{Reach}(v) = \emptyset$（履歴再到達なし）。
  6. 検証器がボトムアップで導出した最長根葉パス長 $h(\text{root})$ を `derived_plies` に設定し、独立抽出したミニマックス PV を `extracted_pv` として返す。

---

### 2.3 `ValueUpperBoundCertificate`（手数上界証明書）
- **意味論**: 初期局面 $P_0$ において高々 $U$ 手以内（$\text{Mate}_{\le U}(P_0, \pi_0)$、$L^*(P_0) \le U$）で強制詰みが成立することを証明する。
- **構造**: `CertificateHeader`（`bound_plies = U`、奇数 $U \ge 1$） + `ProofDag`（`MateCertificate` と同一許可ノード集合）。
- **検証条件**: `MateCertificate` の全条件に加え、$h(\text{root}) \le U$ であること（超過は `BOUND_VIOLATION`）。`derived_plies` には検証器が実測した $h(\text{root})$ を返す。

---

### 2.4 `ValueLowerBoundCertificate`（有界不詰み・手数下界証明書）
- **意味論**: 初期局面 $P_0$ において $d$ 手以内には強制詰みが成立しない（$\text{NoMate}_{\le d}(P_0, \pi_0)$；攻方手番で奇数 $d$ なら $L^*(P_0) \ge d + 2$）ことを証明する。
- **構造**: `CertificateHeader`（`bound_plies = d`、非負整数 $d \ge 0$） + `ProofDag`。
- **許可ノード種別**: `ATTACK_ALL`, `DEFEND_CHOICE`, `NO_CHECKS`, `REPETITION`, `BOUND_EXHAUSTED` のみ。
- **検証条件**:
  1. 非循環、全ノード到達可能、全流入エッジ `STATE_MISMATCH` なし。
  2. `BOUND_EXHAUSTED` は攻方手番、または（玉方手番・王手状態・$\text{Legal}_{\text{def}}(P) \neq \emptyset$）の局面でのみ受理（詰み局面の偽装は `INVALID_TERMINAL`）。ボトムアップ下界 `proven_lb = 0`。
  3. `NO_CHECKS` は攻方手番かつ $\text{Legal}_{\text{atk}}(P) = \emptyset$（`proven_lb = INF`）。
  4. `REPETITION` は履歴契約 $\mathcal{C}_{\text{hist}}$ 下で $P \in \text{Rec}(\pi)$（違反は `INVALID_TERMINAL`、`proven_lb = INF`、`Dep = {P}`）。
  5. `ATTACK_ALL` は攻方手番であり、$\text{Legal}_{\text{atk}}(P)$ の**全合法王手と重複なく 1 対 1 一致**する辺集合を持つ（`proven_lb = 1 + min child`）。
  6. `DEFEND_CHOICE` は玉方手番・王手状態であり、1 本の辺 $(m, c)$ を持ち $m \in \text{Legal}_{\text{def}}(P)$（`proven_lb = 1 + child`）。
  7. ゼロトラスト `Dep(v)` 検査（偽装 `path_dependent: false` および $\text{Dep}(v) \neq \emptyset$ の共有禁止）およびルートで `proven_lb(root) >= d`（不足は `BOUND_VIOLATION`）。`derived_plies` には `min(proven_lb(root), bound_plies)`（または有限値）を返す。

---

### 2.5 `NoMateCertificate`（無制限不詰み証明書）
- **意味論**: 初期局面 $P_0$ において、手数上限なしに強制詰みが存在しない（$\text{NoMate}(P_0)$）ことを閉じた位置不変・玉方不変戦略グラフとして証明する。
- **構造**: `CertificateHeader`（`bound_plies = null`） + `ProofDag`。
- **許可ノード種別**: `ATTACK_ALL`, `DEFEND_CHOICE`, `NO_CHECKS` のみ。**`MATED`, `BOUND_EXHAUSTED`, `REPETITION` は全面禁止（`FORBIDDEN_NODE_KIND`）**。
- **検証条件**:
  1. 全ノード到達可能であり、初回到達時の `ExactBoardKey` を `node_state[v]` として束縛し、バックエッジ・合流エッジを含む**すべての流入エッジ**の遷移先局面が `node_state[v]` と完全一致すること（不一致は `STATE_MISMATCH`）。
  2. 各 `ATTACK_ALL` ノードは攻方手番であり、$\text{Legal}_{\text{atk}}(P) \neq \emptyset$ かつ全合法王手と 1 対 1 一致する辺を持つこと。
  3. 各 `NO_CHECKS` ノードは攻方手番であり、$\text{Legal}_{\text{atk}}(P) = \emptyset$ であること。
  4. 各 `DEFEND_CHOICE` ノードは玉方手番・王手状態であり、1 本の辺 $(m, c)$ を持ち $m \in \text{Legal}_{\text{def}}(P)$ であること。
  5. サイクル（バックエッジ）は閉じた玉方不変戦略の正当な逃れ遷移として受理される。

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
    UNREACHABLE_NODE,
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
    uint32_t derived_plies = 0;   // VALID 時: 上界証明書は h(root)、下界証明書は検証済み下界 d（bound_plies と同スケール）
    uint64_t visited_nodes = 0;   // 検証ノード数
    double elapsed_ms = 0.0;      // 検証時間
    std::vector<Move> extracted_pv; // VALID 時に証明書から独立抽出した代表 PV
};
```

---

## 3. シリアライズ形式（正準 JSON `kagero.cert.v1`）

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
- `dag.nodes` は配列インデックス `0..N-1` と各要素の `"id"` が厳密に昇順一致すること（欠番・重複・順序不一致は `MALFORMED_HEADER_OR_SFEN`）。
- C++ `DagNode` と JSON ノードオブジェクトは `{ id (=index), kind, path_dependent, edges }` で 1 対 1 対応し、未知の必須フィールド欠落・型不一致は `MALFORMED_HEADER_OR_SFEN` とする。
- すべての着手は標準 USI 表記（例: `"G*2b"`, `"2c2b+"`）とし、デシリアライズ後に盤面上の合法手集合と照合する。
- `NoMateCertificate` を含む全証明書で、期待局面は JSON に重複格納せず「初回到達時の `ExactBoardKey` 束縛＋全流入エッジ一致検証（`STATE_MISMATCH`）」で検証する。

---

## 4. `rust-tsume` との相互運用マッピング

ローカルの `rust-tsume` 実装（`src/proof.rs`, `src/proof_history.rs`, `src/tt_dfpn.rs`, `src/convention.rs`）を実コード調査した結果との対応は以下のとおり。

| 概念 | `rust-tsume`（実コード確認済み） | `Kagero-Tsume` Phase 2 | 相互運用方針 |
| --- | --- | --- | --- |
| 詰み証明 DAG | `ProofDag { nodes: Vec<ProofDagNode>, root: ProofId }`（`MATED_ID = 0`, `Mated / Attack / Defend`） | `ProofDag`（`MATED = 0`, `ATTACK_OR`, `DEFEND_AND`） | 1対1構造対応。JSON アダプタで相互変換・相互検証可能。 |
| 履歴契約 | `HistoryContract::{ContractA, ContractB}`, `HistoryVerdict::{Accepted, PositionallyInvalid, Revisit}` | `ruleset.history_contract` (`contract_a` / `contract_b`) | 同一の意味論を採用し、履歴再到達違反を独立検出。 |
| 無制限不詰み証明 | `DisproofCertificate { attacker, choices: HashMap<ExactBoardKey, Move>, or_nodes, and_nodes }` | `NoMateCertificate`（閉じた位置不変・玉方不変戦略グラフ、`REPETITION` / `BOUND_EXHAUSTED` 禁止） | 同一の玉方不変戦略モデル。局面キー＋選択手集合で相互変換可能。 |
| 手数上下界・最短確定 | `LengthBounds { lower, upper }`, `CertificationStatus::{CertifiedExact, CertifiedUpperBound, Uncertified, Unknown}` | `ValueUpperBoundCertificate` ($\text{Mate}_{\le n}$) + `ValueLowerBoundCertificate` ($\text{NoMate}_{\le n-2}$ または $n=1$) → `strict_mate_exact` | 下界証明＋上界証明の双方検証で最短確定する契約を共通化。 |
| 有界不詰み外部証明書形式 | `rust-tsume` 側では `ValueLowerBoundCertificate` 相当の独立シリアライズ形式は未確認（探索・`LengthBounds` レベルで確認済み） | `ValueLowerBoundCertificate`（`BOUND_EXHAUSTED` 付き非循環 DAG）を明示定義 | 将来 RT 側と共通 JSON スキーマをすり合わせ可能な形で設計。 |
| 検証中断の扱い | `Control` / `StopReason` による `Result<..., StopReason>` 返却 | `VerificationStatus::UNKNOWN` + `VERIFY_*_LIMIT` | 中断を `INVALID` と混同しない原則を両エンジンで統一。 |
