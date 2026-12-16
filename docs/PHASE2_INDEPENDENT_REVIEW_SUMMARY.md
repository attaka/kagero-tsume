# Kagero-Tsume Phase 2 独立再監査統合サマリー（PHASE2_INDEPENDENT_REVIEW_SUMMARY）

本書は、`docs/phase2-proof-spec @ e94c9fe` に対して実施した `GMN-01`〜`GMN-04` による 2 ラウンドの独立再監査結果、検出された P0/P1/P2 の解消状況、および最終判定を統合記録するものである。

---

## 1. 監査体制と固定基準点

- **固定基準点（変更なし）**:
  - Kagero `main`: `f986517`
  - Phase 2 仕様凍結候補ベース: `e94c9fe`（作業ブランチ `docs/phase2-proof-spec`）
  - RT (`rust-tsume`): `c3ead9d`
  - 独立参照オラクル (`feat/independent-oracle`): `225e241`
- **独立性担保**: Round 1 では `GMN-01`〜`GMN-04` が他担当者の結論を参照せずに独立した一次判定を実施し、自己作成箇所の自己監査を明示した上で交差検証を実施した。

---

## 2. 監査者別 判定推移と最終結果

| 監査者 | 担当領域 | Round 1 判定 | Round 1 検出件数 | Round 2 最終判定 | 残存 P0/P1/P2 |
| --- | --- | :---: | :---: | :---: | :---: |
| **GMN-01** | 数学的健全性（`BLK-01`, `02`, `05`） | `REQUEST_CHANGES` | P0:1 / P1:2 / P2:1 | **`APPROVE`** | **0 / 0 / 0** |
| **GMN-02** | 独立オラクル整合（`225e241` / `c3ead9d`） | `CONDITIONAL_APPROVE` | P0:0 / P1:5 / P2:1 | **`APPROVE`** | **0 / 0 / 0** |
| **GMN-03** | 証明書契約・相互運用・TCB（`BLK-03`, `06`） | `REQUEST_CHANGES` | P0:2 / P1:4 / P2:1 | **`APPROVE`** | **0 / 0 / 0** |
| **GMN-04** | 敵対的独立監査・47件データセット | `REQUEST_CHANGES` | P0:4 / P1:3 / P2:1 | **`APPROVE`** | **0 / 0 / 0**（※） |

※ Round 2 で GMN-04 が実装時の留意点として挙げた 2 件の P2（`ATTACK_ALL` 空辺時の `MISSING_BRANCH` 評価優先順、および非空 `initial_history_moves` の違法手・非連続拒否）についても、`CERTIFICATE_FORMAT.md` §3.2 への追記および `PROOF_MODEL.md` §1.2 の既存規定確認をもって仕様反映済み（未解決 P0/P1/P2 = 0 件）。

---

## 3. 主な改訂成果（Round 1 → Round 2）

1. **数学的健全性（`PROOF_MODEL.md`）**:
   - `PerpetualCheck(4)` 帰着定理における攻方履歴依存性の反例を排除し、玉方の閉じた位置不変戦略 $\sigma$（Case 1：鳩の巣原理 $\le 3|S|+1$ プライ）と双方位置不変戦略（Case 2）へ明確化。
   - `ContractA` における $Q_0$ 除外と `AncUnion` / 単一局面正規化線形最適化の適用範囲（`ContractB` かつ空初期履歴のみ）を整合。
   - 初期履歴 5 条件（接頭辞重複の全面 `INVALID: HISTORY_REVISIT` と終端 $Q_r = P_0$ 重複の限定許容）、`Dep(v)` 帰納定義、玉の `remaining` 除外、$L_{\text{shogi}}(P; R)$ を確定。
2. **独立オラクル整合（`PROOF_MODEL.md`, `PHASE2_TEST_PLAN.md`）**:
   - `dual_king`（`PRE-03a`）比較時のオラクル `S3=exact` / `S5=forbid` 固定、$d=0$ 終端優先順位（`MATED -> REPETITION -> NO_CHECKS -> BOUND_EXHAUSTED`）、`S7=check_only` と `SatBound` の対応、Stage 2G オラクル `UNKNOWN` 時の `IndependentVerifier` 依拠を明記。
3. **証明書仕様・エンドツーエンド TCB（`CERTIFICATE_FORMAT.md`, `PHASE2_TCB.md`, `PHASE2_SPEC.md`）**:
   - 「`Position` のみ TCB」記述を廃し、第 1 層（`Position` 基盤）・第 2 層（`IndependentVerifier`）・第 3 層（厳格 JSON パーサ・4 段階評価順・`VerifyBudget`・命題等価性ゲート）のエンドツーエンド 3 層 TCB を定義。
   - 未知 JSON フィールド全面禁止（`INVALID: MALFORMED_HEADER_OR_SFEN`）、4 段階評価順、`claim_scope` 矛盾の `INVALID` 統一、`value_upper_bound` 上限 `UINT32_MAX - 2`、`SatBound` 飽和時即 `UNKNOWN (VERIFY_BOUND_OVERFLOW)` を確定。
4. **敵対的テストデータセット（44 件 → 47 件）**:
   - `ADV-11A` を `UNKNOWN (UNSUPPORTED_FORMAT_VERSION, exit 2)` へ修正。
   - `ADV-03C`（偽 `NO_CHECKS`）と `ADV-03D`（空 `ATTACK_ALL`）、`ADV-08D`（`SatBound` 飽和 `UNKNOWN`）と `ADV-08E`（ヘッダ `UINT32_MAX` 超過 `INVALID`）を分離。
   - `ADV-05D` の `claim_scope` 明記、`ADV-11F` 追加、全 47 件への `claim_scope` 付与を完了。
