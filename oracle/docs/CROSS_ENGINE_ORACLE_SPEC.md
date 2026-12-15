# RT・Kagero 共通中立オラクル検証インターフェース設計書 (`CROSS_ENGINE_ORACLE_SPEC.md`)

- **対象システム**: `rust-tsume` (RT) および `kagero-tsume` (Kagero)、ならびに独立参照オラクル (`tsume_oracle`)
- **設計方針**: いずれの既存エンジン固有の意味論（`kagero-tsume` の `BoundedTT` / 段階的合駒展開 / 作意推定モード、あるいは `rust-tsume` 固有の内部表現や探索戦略）も無条件に採用しない。すべての意味論的差分を明示的な `RuleProfile` に外出しし、共通の最小中立スキーマ（`tsume.oracle.v1`）で交換可能とする。
- **位置付け**: 本設計書は中立インターフェースの**設計提案（ドラフト）**であり、Phase 2 正式仕様を独断で凍結するものではない（`PROVEN` / `CONJECTURE` / `UNPROVEN` を明記）。

---

## 1. 全体アーキテクチャと検証契約

```
  [Kagero Adapter] ──┐                                ┌──> [Independent Reference Oracle]
                     ├──> (tsume.oracle.v1 Request) ──┤
  [RT Adapter]     ──┘                                └──> [Zero-Trust Cert Checker]
```

各エンジンは内部データ構造を公開する必要はなく、以下の 2 方向の標準 JSON（または JSONL）プロトコルを介してオラクルおよび独立証明書検査器と接続する：
1. **Query / Verdict 交換**: 同一の `(position, history, rule_profile, search_bounds)` を両エンジンおよびオラクルへ投入し、判定値の整合性（差分テスト）を自動検証する。
2. **Certificate / PV 交換**: エンジンまたはオラクルが生成した証明木（または閉位置戦略証明書）を中立形式へ変換し、ゼロトラスト検査器で独立検証する。

---

## 2. 中立交換スキーマ (`tsume.oracle.v1`)

### 2.1 入力：検証リクエスト (`OracleQuery`)

```json
{
  "schema": "tsume.oracle.query.v1",
  "case_id": "optional-string",
  "position": {
    "sfen": "3lkl3/3p1p3/9/4G4/4R4/9/9/9/9 b - 1",
    "strict_validation": true
  },
  "history": {
    "prefix_moves_usi": [],
    "explicit_ancestor_sfens": null
  },
  "rule_profile": {
    "profile_id": "core.v1 | custom",
    "king_mode": "single_king | dual_king",
    "white_hand_policy": "remaining | explicit",
    "mudaai_mode": "none_base_model | engine_defined_excluded",
    "uchifuzume": "forbid_attacker_only | forbid_both",
    "history_contract": "contract_b | contract_a",
    "rep_threshold": 2,
    "rep_key": "exact | inferior_hand",
    "terminal_order": "rep_first | bound_first"
  },
  "search_bounds": {
    "max_plies": 7,
    "max_nodes": 2000000,
    "max_time_ms": 0,
    "require_exact_shortest": true,
    "emit_certificate": true
  }
}
```

#### 設計上の非依存原則 `[PROVEN]`
- **SFEN**: 盤面・手番・持駒・手数の 4 トークン標準形式。厳格検査（駒総数保存・初期二歩禁止・行き所のない駒禁止・非手番玉王手放置禁止）を前提とする。
- **履歴 (`history`)**: `prefix_moves_usi` を第一級入力とする（初期 SFEN から合法手列を辿ることで、到達可能性が保証された履歴のみを構築できる）。
- **規則プロファイル (`rule_profile`)**:
  - `core.v1`（`docs/interop/CORE_PROFILE.md` 整合の共通部分集合）をプリセットとして指定可能にしつつ、`dual_king` / `explicit` / `contract_a` / `rep_threshold=4` / `inferior_hand` 等の差分軸をすべて明示フィールドとして保持する。
  - どちらかのエンジンがサポートしない `rule_profile` を受け取った場合、黙って別規則で解くことを禁止し、必ず `UNSUPPORTED_PROFILE` を返す契約とする。

### 2.2 出力：検証レスポンス (`OracleResponse`)

```json
{
  "schema": "tsume.oracle.response.v1",
  "case_id": "optional-string",
  "status": "OK | INVALID_INPUT | UNSUPPORTED_PROFILE",
  "verdict": "MATE | BOUNDED_NO_MATE | UNBOUNDED_NO_MATE | UNKNOWN",
  "abort_reason": "none | node_limit | time_limit | internal_limit",
  "mate_info": {
    "plies": 3,
    "shortest_guaranteed": true,
    "surplus_count": 0,
    "pv_usi": ["G*5b", "6b5b", "5c5b"]
  },
  "path_dependent": false,
  "certificate": {
    "format": "oracle.cert.v1 | positional.nomate.v1 | none",
    "payload": null
  },
  "diagnostics": {
    "engine_id": "tsume_oracle | kagero_tsume | rust_tsume",
    "engine_version": "git-sha",
    "nodes": 124,
    "elapsed_ms": 0.42
  }
}
```

---

## 3. 判定値の互換性・差分判定マトリクス `[PROVEN]`

2 つの実装（例：オラクル $O$ と対象エンジン $E$）が同一の `OracleQuery` に対して返した判定 $(V_O, V_E)$ の整合性規則を以下で厳密に定義する：

| オラクル $O$ | エンジン $E$ | 整合性判定 | 理由 |
|---|---|---|---|
| `MATE(p, exact=true)` | `MATE(p', exact=true)` | $p = p'$ なら **MATCH**、$p \neq p'$ なら **CRITICAL_MISMATCH** | 最短手数不一致 |
| `MATE(p, exact=true)` | `MATE(p', exact=false)` | $p' \ge p$ かつ $p' \le \text{max\_plies}$ なら **COMPATIBLE**、$p' < p$ なら **CRITICAL_MISMATCH** | 真の最短手数より短い詰みは不可能 |
| `MATE` | `BOUNDED_NO_MATE` / `UNBOUNDED_NO_MATE` | **CRITICAL_MISMATCH** | 偽不詰み（詰み見落とし） |
| `UNBOUNDED_NO_MATE` | `MATE` | **CRITICAL_MISMATCH** | 偽詰み |
| `UNBOUNDED_NO_MATE` | `BOUNDED_NO_MATE` | **WEAKER_SOUND**（許容可能だが精度低下を記録） | 無界不詰みは有界不詰みを論理的に含意するため健全 |
| `BOUNDED_NO_MATE` | `UNBOUNDED_NO_MATE` | **CRITICAL_MISMATCH** | 不正昇格（有界反駁を無界と誤主張） |
| `BOUNDED_NO_MATE` | `MATE` | **CRITICAL_MISMATCH** | 偽詰み（境界内詰み誤主張） |
| 任意 | `UNKNOWN` | **INCOMPLETE_SOUND** | 資源制限等による未確定（健全性は毀損しない） |

---

## 4. 証明木と閉位置戦略証明書（`AD-04`）の橋渡し

| 証明書形式 | 用途 | 強み | 限界 |
|---|---|---|---|
| `oracle.cert.v1`（全幅 AND/OR 木） | 小規模局面・非空履歴部分局面・有界不詰み証明 | 経路依存（`REPETITION`）および `BOUNDED_NO_MATE` をそのまま表現可能 | 探索木サイズが大規模局面で指数増大 |
| `positional.nomate.v1`（閉位置戦略、`AD-04` 相当） | 大規模局面の空履歴 `UNBOUNDED_NO_MATE` 証明 | 状態数に対して線形サイズ・DAG 圧縮可能 | 非空履歴の部分局面（G1/G4）や有界不詰みを直接表現できない |

- 両形式は `certificate.format` により共存させ、共通のゼロトラスト検査器が `format` に応じた検査規則を適用する設計とする。
- **注意（`CONJECTURE` / `UNPROVEN`）**: `oracle.cert.v1` の `UNBOUNDED_NO_MATE_PROOF`（空履歴・`exact`）を `positional.nomate.v1` へ自動変換する正規化器（AND 節点の複数選択を閉トラップへ圧縮）は理論上存在が保証される（`GHI_COUNTEREXAMPLES.md` §3.1 `PROVEN`）が、実装・検証は次フェーズの課題（`UNPROVEN`）である。

---

## 5. 既存エンジンとの接続マッピング（現状分析）

| 軸 | `tsume_oracle`（本オラクル） | `kagero-tsume`（参考・未改変） | `rust-tsume`（参考・未改変） |
|---|---|---|---|
| `white_hand_policy` | `remaining` / `explicit` 両対応 | `remaining`（標準詰将棋） | `explicit`（`Board::from_sfen` は SFEN 明示持駒のみを玉方持駒として保持） |
| `king_mode` | `single_king` / `dual_king` 両対応 | 両対応（`core.v1` は `single_king`） | 単玉・双玉対応（プロファイル明示必須） |
| `mudaai_mode` | `none_base_model`（厳密全幅） | 段階的合駒展開あり（`core.v1` 比較時は結果整合を検証） | 遅延合駒展開あり（`TtSolver::solve_verified` で証明書検証済み判定を出力） |
| `verdict` | 4 値厳密分離 | `MATE` / `NO_MATE` / `UNKNOWN`（有界・無界の分離はアダプタで明示マッピング） | `TtVerifiedVerdict::{Mate, NoMate, Unknown}`（外部アダプタで正規化） |
| **作意**推定モード | 非対象（純粋数学的詰み判定のみ） | `--sakui-mode` は検証対象外（数学的詰み判定モードのみで突合） | 非対象 |

---

## 6. 外部アダプタ方式による三者差分検証ハーネス（TASK-12）

`oracle/interop/three_way_harness.py`（結果保存先：`oracle/results/three_way_diff.json`）を構築し、`kagero-tsume` 本体（`src/`）および `rust-tsume` 本体（`rust-tsume/src/`）を一切改変せずに三者差分検証を実現した。

- **外部アダプタ構成**:
  - `/tmp/rt_oracle_adapter` に独立 Rust クレートを自動生成し、`/Users/ataka/rust-tsume/rust-tsume`（`c3ead9d`）を `path` 依存（読み取り専用、`CARGO_TARGET_DIR=/tmp/rt_oracle_adapter_target`、`--offline` ビルド）として呼び出す。
  - `rt_oracle_adapter` は `--list-checks`（`checking_moves`）、`--list-evasions`（`evasion_moves`）、`--solve`（`TtSolver::solve_verified` + `verify_proof_dag_strict`）を JSON で出力する。
- **実測結果（`EMPIRICALLY_VERIFIED`）**:
  - **Suite A（ポリシー不変 14 局面での三者判定一致: KT / RT / Oracle）**: **14/14 PASS**（1〜11 手詰み・単玉・双玉・打ち歩詰め・王手なし・成り詰みすべてで三者判定完全一致、KT とオラクルの最短手数完全一致、RT の `upper_bound` 完全一致）。
  - **Suite B（`remaining` vs `explicit` 意味論境界の分離検証）**: **4/4 PASS**（遠距離飛・香打ち合駒局面および打ち歩詰め回避 3 手/1 手分岐局面において、**KT == Oracle(`remaining`)** かつ **RT == Oracle(`explicit`)** を確認。エンジンバグと規則プロファイル差異を明確に分離できることを実証）。
  - **Suite C（独立三者合法手生成突合: C++ Oracle / Python `independent_shogi` / Rust `rust-tsume`, seed=`20261217`）**: **100/100 完全一致**（OR 王手生成 50 局面＋AND 応手生成 50 局面、打ち歩詰め・双玉含む、不一致 **0 件**）。

---

## 7. 残存課題（未凍結事項）

1. `kagero.cert.v1` / `tsume.cert.v1` の正式スキーマが凍結された後、共通証明書フォーマットの相互変換アダプタを `oracle/interop/` へ追加する（凍結前の独断固定は禁止）。
2. `mudaai_mode`（無駄合の数学的定義）が正式仕様で確定した場合、`RuleProfile` へ新バージョン `core.v2` を追加し、オラクルと独立検査器の双方に同一ポリシーを追加する構成とする。
