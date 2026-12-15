# Kagero-Tsume Phase 2 検証・テスト計画（PHASE2_TEST_PLAN）

本書は、Phase 2（`2A`〜`2G`）における独立検証器・証明書生成器・シリアライズ・外部検証 API のテスト戦略と必須テストケースを定義する。

---

## 1. テストカテゴリと網羅方針

### カテゴリ A：独立検証器の正常系テスト（2B）
TT・探索器を一切インスタンス化せず、手組み証明書から直接 `IndependentVerifier` を呼び出す。
1. **1 手〜5 手詰 `MateCertificate`**: `MATED`, `ATTACK_OR`, `DEFEND_AND` の正常通過と `derived_plies`・`extracted_pv` 一致。
2. **`ValueUpperBoundCertificate`**: `bound_plies == h(root)` および `bound_plies > h(root)` で `VALID`、`bound_plies < h(root)` で `INVALID (BOUND_VIOLATION)`。
3. **`ValueLowerBoundCertificate`**: 残り手数 0 の `BOUND_EXHAUSTED`、王手なし `NO_CHECKS`、履歴再到達 `REPETITION` の正常通過と下界手数の算出。
4. **`NoMateCertificate`**: 玉方不変戦略グラフ（王手なし終端型・連続王手千日手サイクル型・逃れ循環型）の正常通過。
5. **履歴契約 A / B の差異**: 根局面 $P_0$ に 2 手以上で再到達する証明書が `contract_b` で `INVALID (HISTORY_REVISIT)`、`contract_a` での挙動が仕様どおりであることを検証。

### カテゴリ B：攻撃的改ざん・不正証明書拒否テスト（2B / 2G）
以下の全改ざんパターンについて、独立検証器が例外なく `VerificationStatus::INVALID`（および正確な `VerificationFailureKind`）を返すことを検証する。

| # | 改ざんパターン | 期待される失敗種別 |
| :---: | --- | --- |
| 1 | 未知の `format_version`（例: `"kagero.cert.v99"`） | `UNSUPPORTED_FORMAT_VERSION` |
| 2 | 不正 SFEN / 非合法な `initial_history_moves` | `MALFORMED_HEADER_OR_SFEN` |
| 3 | `ATTACK_OR` に非王手・打ち歩詰め・二歩・駒不足・自玉王手放置の着手を混入 | `ILLEGAL_MOVE` |
| 4 | `DEFEND_AND` で合法応手を 1 手欠落させる（玉移動・王手駒捕獲・合駒の各パターン） | `MISSING_BRANCH` |
| 5 | `DEFEND_AND` / `ATTACK_ALL` に同一着手の重複辺または非合法な余剰辺を追加 | `EXTRA_OR_DUPLICATE_BRANCH` / `ILLEGAL_MOVE` |
| 6 | 応手が残っている局面または非王手局面を `MATED` と偽装 | `INVALID_TERMINAL` |
| 7 | 合法王手が残っている局面を `NO_CHECKS` と偽装 | `INVALID_TERMINAL` |
| 8 | 履歴に存在しない局面を `REPETITION` と偽装 | `INVALID_TERMINAL` |
| 9 | 残り手数 $r > 0$ で `BOUND_EXHAUSTED` を出現させる | `INVALID_TERMINAL` |
| 10 | 無制限 `NoMateCertificate` に `BOUND_EXHAUSTED` を混入 | `FORBIDDEN_NODE_KIND` |
| 11 | `MateCertificate` / `ValueUpperBoundCertificate` / `ValueLowerBoundCertificate` に循環参照（サイクル）を混入 | `CYCLE_DETECTED` |
| 12 | `ProofDag` 共有ノードが別経路では祖先再到達（千日手）を起こす構成 | `HISTORY_REVISIT` |
| 13 | `path_dependent == true` のノードを複数経路から共有参照する構成 | `PATH_DEPENDENT_SHARING` |
| 14 | 範囲外 `NodeId`（`child >= nodes.size()`） | `NODE_ID_OUT_OF_RANGE` |
| 15 | `NoMateCertificate` のエッジ遷移先局面とノードの期待局面が不一致 | `STATE_MISMATCH` |
| 16 | `ValueUpperBoundCertificate` の宣言上界より長い合法応手パスを内包 | `BOUND_VIOLATION` |

### カテゴリ C：検証中断と証明不成立の分離テスト（2B）
- 正常な大型証明書に対し、`VerifyBudget` の以下を意図的に発動させ、いずれも `INVALID` ではなく **`VerificationStatus::UNKNOWN`** が返ることを確認する：
  - `max_verify_nodes` 枯渇 → `UNKNOWN (VERIFY_NODE_LIMIT)`
  - `force_deadline_expired = true`（決定的期限切れ）→ `UNKNOWN (VERIFY_TIME_LIMIT)`
  - `max_verify_bytes` 超過 → `UNKNOWN (VERIFY_MEMORY_LIMIT)`
  - `external_stop = true` → `UNKNOWN (VERIFY_EXTERNAL_STOP)`

### カテゴリ D：生成器・探索器統合テスト（2C / 2D / 2E / 2F）
1. **詰み証明書統合（2C）**: 既存 52 件の全詰みケース（1T/4T）で `MateCertificate` / `ValueUpperBoundCertificate` が生成・独立検証 `VALID` となり、出力 PV と整合すること。
2. **最短手数上下界統合（2D）**: `find_shortest = true` で最短確定する局面について、上界証明書（$\le n$）と下界証明書（$n=1$ または $\text{NoMate}_{\le n-2}$）の双方が独立 `VALID` となること。下界証明書生成を予算切れで中断させた場合、`strict_mate_upper_bound`（`shortest_proven = false`）に留まること。
3. **無制限不詰み統合（2E）**: `T02`, `T12`, `T13`, `T16`, `T17/T18` 不詰み側等で `NoMateCertificate` が生成・独立検証 `VALID` となること。探索打ち切り時は決して `NoMateCertificate` を生成しないこと。
4. **JSON 永続化・別プロセス検証（2F）**: `--export-cert <file>` で出力した証明書を、完全に独立した新規プロセス `--verify-cert <file>`（TT 未初期化状態）で検証し `VALID` となること。JSON を 1 バイト／1 着手改ざんすると非ゼロ終了コード＋`INVALID` となること。

### カテゴリ E：共有 TCB の独立オラクル検証と RT 相互検証（2G）
- **独立全幅 AND/OR オラクル照合**: Phase 1 最終ゲートで構築した独立全幅 AND/OR オラクルを拡張し、小規模局面（1〜7 手詰・不詰み・千日手・打歩詰・遠隔王手合駒）について、Kagero-Tsume が生成した上界・下界・無制限不詰み証明書の主張がオラクル結果と 100% 一致することを検証する。
- **`rust-tsume` 相互照合（2F/2G・Phase 7 接続準備）**: 共通局面セットについて、`ProofDag` の構造・上界手数・履歴契約 A/B 判定・不詰み判定を `rust-tsume` 側の検証器（`check_proof_dag_history_for` 等）と突き合わせる。

---

## 2. 非機能・品質ゲート（各段階および 2G 最終ゲート）
- **コンパイラ警告**: `-Wall -Wextra -Werror` で警告 0。
- **Sanitizer**: 全テスト（既存 52 件＋Phase 2 新規テスト）を ASan + UBSan および TSan で実行し、エラー・リーク・UB・データ競合 0。
- **決定的テスト**: 時刻依存フレークを禁止し、タイムアウト検証は `force_deadline_expired` 等の決定的フックを使用する。
- **性能・メモリ回帰**: `formal-52`（4T 20M）で Phase 1 完了時点（`f986517`）と比較し、判定退行 0・重大な性能／RSS 退化がないこと（証明書生成・検証コストを `search_ms` / `cert_build_ms` / `verify_ms` へ分離計測する）。
