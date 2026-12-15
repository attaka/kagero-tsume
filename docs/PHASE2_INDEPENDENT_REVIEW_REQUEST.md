# Kagero-Tsume Phase 2 仕様改訂 独立再監査依頼書（PHASE2_INDEPENDENT_REVIEW_REQUEST）

`docs/phase2-proof-spec` 上で実施した `BLK-01`〜`BLK-06` 仕様改訂および RT（`c3ead9d`）差分補強について、正式凍結前に **`GMN-01`〜`GMN-04` による独立再監査** を依頼する。

> **対象コミット／ブランチ**: `docs/phase2-proof-spec` 上の最新改訂コミット（`PHASE2_FREEZE_CANDIDATE.md` 所定の 11 文書）。
> **前提制約**: 本再監査は仕様凍結の可否判定のみを目的とし、再監査完了まで `2A`〜`2G` の本体実装・`main` マージ・`git push` は行わない。

---

## 1. 各担当への監査依頼事項

### 1.1 `GMN-01`（数学・形式理論担当）への依頼事項
1. **`BLK-01`（履歴意味論）**:
   - `PROOF_MODEL.md` §1.2・§3 における 6 種命題の分離、空初期履歴ルート同値性（`THM-02`）と非空初期履歴の非同値存在（`THM-01`）の記述に論理的飛躍・混同がないか。
   - `initial_history_moves` の 5 条件（$L_{\text{shogi}}$ 合法性・再生可能性・途中終端不在・$P_0$ 一致・接頭辞千日手禁止）および `claim_scope` の強制が過不足なく健全か。
2. **`BLK-02`（千日手規則の分離）**:
   - `ContractA`, `ContractB`, `PerpetualCheck(4)`, `hand_ge` 探索カットの 4 者分離と、連続王手＋`ContractB`＋空初期履歴＋固定/履歴戦略下での `PerpetualCheck(4)` 帰着条件（`THM-04`〜`THM-06`）に漏れがないか。
3. **`BLK-05`（DAG 共有・計算量・`SatBound`・非空 `ATTACK_ALL`）**:
   - `AncUnion(v) ∩ Reach(v) == ∅` の必要十分性、一般 DAG 上界 $O((|V|+|E|)(|V|+r)|K|)$ と単一局面正規化＋空初期履歴時 $O((|V|+|E|)|K|)$ の区別が数学的に正確か。
   - `SatBound`（`Infinite | Finite(0..UINT32_MAX-1)`）および `ATTACK_ALL` の `edges.size() >= 1`（空集合の `NO_CHECKS` 分離）に抜け道がないか。
4. **`BLK-06`（変換可能性 4 概念）**:
   - 同一命題証明・構造保存・再探索なし・多項式サイズの 4 概念分離に誤りがないか。

### 1.2 `GMN-02`（独立参照オラクル担当 / `225e241`）への依頼事項
1. **`BLK-04`（`ADV-06C / CNT-01`）**:
   - `DfPnSolver` の `hand_ge` カット依存候補に対する 3 択契約（独立規則／厳密再構築／`UNKNOWN` 降格）とオラクル照合計画（Stage 2D/2G）に矛盾がないか。
2. **`BLK-03` / `BLK-05` 境界値**:
   - `dual_king`（`PRE-03a`）および `SatBound` の `UINT32_MAX - 1` 境界・オーバーフロー（`VERIFY_BOUND_OVERFLOW`）に対するオラクル／テストベクタ設計が妥当か。

### 1.3 `GMN-03`（相互運用仕様担当 / `tsume.cert.v1`）への依頼事項
1. **`BLK-06`（規格分離と 3 層モデル）**:
   - `kagero.cert.v1` と `tsume.cert.v1` の責務分離、3 層モデル（命題／証明規則／ペイロード）、および未知形式・未知規則・未対応プロファイル・予算超過の `UNKNOWN` 統一が `docs/interop/*` と整合しているか。
2. **`BLK-03` 及び RT `c3ead9d` 実測反映**:
   - `core.v1` の `single_king + remaining` 限定、RT `Board::from_sfen` の `explicit` 仕様差（`PH_NOMATE`, `TV-08`）、未実測項目（「未実測（既存インターフェースで取得不能）」）の扱い、および **Kagero 単独凍結ゲートと RT 完全相互運用ゲートの分離** が適切か。

### 1.4 `GMN-04`（敵対的テスト・検証担当）への依頼事項
1. **必須回帰・新規敵対テスト網羅性**:
   - `ADV-06C / CNT-01` の必須回帰化に加え、`ADV-03C`（`SatBound` オーバーフロー）、`ADV-05D`（非空初期履歴の `claim_scope` 偽装）、`ADV-08D`（空 `ATTACK_ALL` 空虚真）、`TV-08`（`remaining` vs `explicit`）、`TV-09`（千日手規則分離）が `PHASE2_TEST_PLAN.md` と `PHASE2_REQUIREMENTS_TRACEABILITY.md` に漏れなく紐づいているか。
2. **受入基準の検証可能性**:
   - Stage 2A〜2G の実装前・実装後受入条件が客観的に合否判定可能か。

---

## 2. 再監査回答フォーマット（各担当共通）

各担当は以下の形式で回答されたい：
1. **判定**: `APPROVE` / `CONDITIONAL_APPROVE` / `REQUEST_CHANGES`
2. **確認済み箇所**: 対象文書・セクション・定理/要件 ID
3. **残存指摘（ある場合のみ）**: ブロッカー該当有無、具体箇所、修正案
