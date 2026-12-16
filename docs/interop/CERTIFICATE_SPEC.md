# 共通外部証明書仕様候補 `tsume.cert.v1`（CERTIFICATE_SPEC）

本書は、RT と Kagero-Tsume の間で交換・相互検証するための共通外部証明書フォーマット **`tsume.cert.v1`** の仕様候補を定義する。

> **重要（未証明の仮説の明記）**: 本仕様は共通外部交換フォーマットの**設計候補**である。既存の RT 内部形式（`ProofDag`, `DisproofCertificate`, `LengthBounds`）および Kagero 内部表現との**完全な双方向変換可能性は現時点で未証明の仮説**であり、特に `value_lower_bound` の抽出・変換と経路依存ノードの圧縮表現については実装検証が必要である。

---

## 1. 共通エンベロープ（`tsume.cert.v1` JSON スキーマ）

```json
{
  "format_version": "tsume.cert.v1",
  "profile": "core.v1",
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
  "producer": {
    "engine": "kagero-tsume",
    "version": "phase2-draft"
  },
  "dag": {
    "root": 1,
    "nodes": [
      { "id": 0, "kind": "mated", "path_dependent": false, "edges": [] },
      { "id": 1, "kind": "attack_or", "path_dependent": false, "edges": [ { "move": "G*2b", "child": 0 } ] }
    ]
  }
}
```

### フィールド定義
- `format_version`（必須）: `"tsume.cert.v1"` 固定。
- `profile`（必須）: `"core.v1"`（未知プロファイルは相互運用拒否）。
- `certificate_kind`（必須）: `"mate"` | `"value_upper_bound"` | `"value_lower_bound"` | `"no_mate"`。
- `ruleset`（必須）: `core.v1` 規定の 4 項目を明示。
- `initial_sfen`（必須）: 履歴起点局面 $P_{\text{start}}$ の正規 SFEN。
- `initial_history_moves`（必須）: $P_{\text{start}}$ からルート局面 $P_0$ へ至る順方向 USI 着手列（通常 `[]`）。
- `attacker`（必須）: `"black"`（`core.v1` 既定）または `"white"`。$P_0$ の手番と一致必須。
- `bound_plies`（条件必須）: `value_upper_bound` では奇数 $U \ge 1$、`value_lower_bound` では非負整数 $d \ge 0$（$\text{NoMate}_{\le d}$）。`mate` / `no_mate` では `null`。
- `claim`（必須）: `"forced_mate"` | `"mate_upper_bound"` | `"mate_lower_bound"` | `"unbounded_no_mate"`。
- `producer`（任意・情報用）: 生成元エンジン識別子（**検証器はこれを正当性の根拠に使用してはならない**）。

---

## 2. ノード種別と各証明書型の制約

| `kind` | 許可対象証明書 | 辺の条件 | 意味論 |
| --- | --- | --- | --- |
| `"mated"` | `mate`, `value_upper_bound` | 0 本 | 玉方手番・王手状態・合法応手なし |
| `"attack_or"` | `mate`, `value_upper_bound` | 1 本（合法王手） | 攻方の詰み選択手 |
| `"defend_and"` | `mate`, `value_upper_bound` | 全合法応手（重複なし） | 玉方の全応手網羅 |
| `"attack_all"` | `value_lower_bound`, `no_mate` | 全合法王手（重複なし） | 攻方の全王手網羅 |
| `"defend_choice"` | `value_lower_bound`, `no_mate` | 1 本（合法応手） | 玉方の逃れ手選択 |
| `"no_checks"` | `value_lower_bound`, `no_mate` | 0 本 | 攻方手番・合法王手なし |
| `"repetition"` | `value_lower_bound` のみ | 0 本 | 履歴契約下の既出局面再到達 |
| `"bound_exhausted"` | `value_lower_bound` のみ | 0 本 | 残り許容手数 0 到達（詰み状態不可） |

---

## 3. ゼロトラスト検証不変条件（`Valid` / `Invalid` / `Unknown`）

1. **全ノード到達可能性**: `0..N-1` の全ノードが `root` から到達可能であること（孤立ノードは `Invalid: UNREACHABLE_NODE`）。
2. **状態一致**: 各ノード初回到達時の `ExactBoardKey` を束縛し、全流入エッジの遷移後局面が一致すること（`Invalid: STATE_MISMATCH`）。
3. **非循環性（`no_mate` 以外）**: `mate`, `value_upper_bound`, `value_lower_bound` は非循環必須（`Invalid: CYCLE_DETECTED`）。
4. **経路履歴検査（`mate`, `value_upper_bound`）**: ボトムアップ `Reach(v)` とトップダウン `AncUnion(v)`（または同等の厳密経路検査）により、全根葉経路で履歴再到達がないこと（`Invalid: HISTORY_REVISIT`）。
5. **経路依存共有禁止（`value_lower_bound`）**: 検証器自身がボトムアップで `Dep(v)` と `proven_lb(v)` を算出し、`path_dependent: false` 偽装や `Dep(v) ≠ ∅` ノードの入次数 $> 1$ 共有を `Invalid: PATH_DEPENDENT_SHARING` として拒否する。
6. **予算超過の分離**: ノード数・時間・メモリ・外部停止の上限到達時は `Invalid` ではなく **`Unknown`** を返す。

---

## 4. 既存内部形式との対応状況と未確認・未証明事項

| 概念 | RT 内部形式（確認済み） | Kagero Phase 2（計画中） | `tsume.cert.v1` 変換状態 |
| --- | --- | --- | --- |
| 詰み DAG | `ProofDag` (`proof.rs`) | `ProofDag` (`kagero.cert.v1`) | **高互換候補**（ただし RT 位置 DAG は履歴検査通過が必須） |
| 無制限不詰み | `DisproofCertificate` (`tt_dfpn.rs`) | `NoMateCertificate` | **高互換候補**（`ExactBoardKey` ↔ `NodeId` グラフ変換） |
| 手数上界 | `HistoryVerdict::Accepted { upper_bound }` | `ValueUpperBoundCertificate` | **互換候補** |
| 手数下界 | `LengthBounds.lower` のみ（DAG なし） | `ValueLowerBoundCertificate` | **未証明・未実装**（RT 側からの DAG 抽出が未確認） |
| `kagero.cert.v1` との差分 | — | `kagero.cert.v1` は `profile`/`producer` 省略可 | **設計判断**: Phase 2F 以降で `tsume.cert.v1` 出力オプションを追加 |
