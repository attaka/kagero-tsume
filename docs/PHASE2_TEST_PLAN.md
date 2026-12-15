# Kagero-Tsume Phase 2 検証・テスト計画（PHASE2_TEST_PLAN）

本書は、Phase 2（`2A`〜`2G`）における独立検証器・証明書生成器・シリアライズ・外部検証 API・TCB 単体検証のテスト戦略と必須テストケースを定義する。

---

## 1. テストカテゴリと網羅方針

### カテゴリ A：独立検証器の正常系テスト（2B）
TT・探索器を一切インスタンス化せず、手組み証明書から直接 `IndependentVerifier` を呼び出す。
1. **1 手〜5 手詰 `MateCertificate`**: `MATED`, `ATTACK_OR`, `DEFEND_AND` の正常通過と `derived_plies`・`extracted_pv` 一致。
2. **`ValueUpperBoundCertificate`**: `bound_plies == h(root)` および `bound_plies > h(root)` で `VALID`、`bound_plies < h(root)` で `INVALID (BOUND_VIOLATION)`。
3. **`ValueLowerBoundCertificate`**: 残り手数 0 の `BOUND_EXHAUSTED`、王手なし `NO_CHECKS`、履歴再到達 `REPETITION` の正常通過とボトムアップ `proven_lb(root)` の算出。
4. **`NoMateCertificate`**: 閉じた位置不変・玉方不変戦略グラフ（王手なし終端型・連続王手千日手バックエッジ循環型・逃れ循環型）の正常通過。
5. **履歴契約 A / B と `initial_history_moves` の差異**: $P_{\text{start}}$ から `initial_history_moves` を順方向適用して $P_0$ を構築し、$P_{\text{start}}$ への再到達が `contract_b` で `INVALID (HISTORY_REVISIT)`、`contract_a` での挙動が仕様どおりであることを検証。

### カテゴリ B：攻撃的改ざん・不正証明書拒否テスト（2B / 2G、全 22 パターン）
以下の全改ざんパターンについて、独立検証器が例外なく `VerificationStatus::INVALID`（および正確な `VerificationFailureKind`）を返すことを検証する。

| # | 改ざんパターン | 期待される失敗種別 |
| :---: | --- | --- |
| 1 | 未知の `format_version`（例: `"kagero.cert.v99"`） | `UNSUPPORTED_FORMAT_VERSION` |
| 2 | 不正 SFEN / `attacker` と $P_0$ 手番の不一致 / 初期正当性違反 | `MALFORMED_HEADER_OR_SFEN` |
| 3 | `initial_history_moves` に非合法手または千日手誘発プレフィックスを混入 | `MALFORMED_HEADER_OR_SFEN` / `HISTORY_REVISIT` |
| 4 | `ATTACK_OR` に非王手・打ち歩詰め・二歩・駒不足・自玉王手放置の着手を混入 | `ILLEGAL_MOVE` |
| 5 | `DEFEND_AND` で合法応手を 1 手欠落させる（玉移動・王手駒捕獲・合駒の各パターン） | `MISSING_BRANCH` |
| 6 | `DEFEND_AND` / `ATTACK_ALL` に同一着手の重複辺または非合法な余剰辺を追加 | `EXTRA_OR_DUPLICATE_BRANCH` / `ILLEGAL_MOVE` |
| 7 | 応手が残っている局面または非王手局面を `MATED` と偽装 | `INVALID_TERMINAL` |
| 8 | 合法王手が残っている局面を `NO_CHECKS` と偽装 | `INVALID_TERMINAL` |
| 9 | 履歴 $\text{Rec}(\pi)$ に存在しない局面を `REPETITION` と偽装 | `INVALID_TERMINAL` |
| 10 | 詰み局面を `BOUND_EXHAUSTED` と偽装 | `INVALID_TERMINAL` |
| 11 | 無制限 `NoMateCertificate` に `BOUND_EXHAUSTED` または `REPETITION` 葉を混入 | `FORBIDDEN_NODE_KIND` |
| 12 | `MateCertificate` / `ValueUpperBoundCertificate` / `ValueLowerBoundCertificate` にサイクルを混入 | `CYCLE_DETECTED` |
| 13 | 詰み DAG の合流ノードが経路 A では無反復だが経路 B では祖先局面と交差（`Reach(v) ∩ Rec(π) ≠ ∅`） | `HISTORY_REVISIT` |
| 14 | `history_contract` ヘッダのすり替え（`contract_a` ⇔ `contract_b`）による履歴契約違反 | `HISTORY_REVISIT` / `INVALID_TERMINAL` |
| 15 | `path_dependent == true` のノードを複数経路から共有参照する構成 | `PATH_DEPENDENT_SHARING` |
| 16 | **`path_dependent: false` 偽装**＋入次数 $\ge 2$ 共有（`ValueLowerBoundCertificate` で子孫に `REPETITION` を含む） | `PATH_DEPENDENT_SHARING` |
| 17 | `ValueLowerBoundCertificate` で異なる残り手数 $d_{\text{req}}$（例: $d=3$ と $d=5$）から `proven_lb = 3` のノードを共有 | `BOUND_VIOLATION` |
| 18 | `ValueUpperBoundCertificate` の宣言上界より長い合法応手パスを内包 | `BOUND_VIOLATION` |
| 19 | `bound_plies` の偶奇不整合（例: `value_upper_bound` に偶数や 0）・`UINT32_MAX` 境界 | `MALFORMED_HEADER_OR_SFEN` / `BOUND_VIOLATION` |
| 20 | 範囲外 `NodeId`（`child >= nodes.size()`）または JSON の `id` 欠番・順序不一致 | `NODE_ID_OUT_OF_RANGE` / `MALFORMED_HEADER_OR_SFEN` |
| 21 | `NoMateCertificate` で持駒 1 枚だけ異なる別局面へのバックエッジ（局面不一致） | `STATE_MISMATCH` |
| 22 | `root` から未到達の孤立ノード内にサイクル・禁止ノード種別・範囲外 `child` を隠蔽 | `UNREACHABLE_NODE` |

### カテゴリ C：検証中断と証明不成立の分離テスト（2B）
- 正常な大型証明書に対し、`VerifyBudget` の以下を意図的に発動させ、いずれも `INVALID` ではなく **`VerificationStatus::UNKNOWN`** が返ることを確認する：
  - `max_verify_nodes` 枯渇 → `UNKNOWN (VERIFY_NODE_LIMIT)`
  - `force_deadline_expired = true`（決定的期限切れ）→ `UNKNOWN (VERIFY_TIME_LIMIT)`
  - `max_verify_bytes` 超過（`Reach(v)` / `Dep(v)` 構築時を含む）→ `UNKNOWN (VERIFY_MEMORY_LIMIT)`
  - `external_stop = true` → `UNKNOWN (VERIFY_EXTERNAL_STOP)`

### カテゴリ D：生成器・探索器統合テスト（2C / 2D / 2E / 2F）
1. **詰み証明書統合（2C）**: 既存 52 件の全詰みケース（1T/4T）で `MateCertificate` / `ValueUpperBoundCertificate` が生成・独立検証 `VALID` となり、出力 PV と整合すること。
2. **最短手数上下界統合（2D）**: `find_shortest = true` で最短手数 $n$（奇数）を確定する局面について、上界証明書（$\text{Mate}_{\le n}$）と下界証明書（$n=1$ または `bound_plies = n - 2` の $\text{NoMate}_{\le n-2}$）の双方が独立 `VALID` となること。下界証明書生成を予算切れで中断させた場合、`strict_mate_upper_bound`（`shortest_proven = false`）に留まること。
3. **無制限不詰み統合（2E）**: `T02`, `T12`, `T13`, `T16`, `T17/T18` 不詰み側等で `NoMateCertificate` が生成・独立検証 `VALID` となること。探索打ち切り時は決して `NoMateCertificate` を生成しないこと。
4. **JSON 永続化・別プロセス検証（2F）**: `--export-cert <file>` で出力した証明書を、完全に独立した新規プロセス `--verify-cert <file>`（TT 未初期化状態）で検証し `VALID` となること。JSON を 1 バイト／1 着手改ざんすると非ゼロ終了コード＋`INVALID` となること。

### カテゴリ E：共有 TCB 単体検証・独立オラクル検証・RT 相互検証（2B / 2G）
役割を明確に 3 分離して実施する：
1. **TCB 単体差分テスト（2B 必須）**: `Position` の `generate_checks` / `generate_evasions` を、独立した素朴な全疑似合法手生成＋王手・合法性フィルタとランダム局面・エッジケース局面（打歩詰・二歩・ピン・両王手・遠隔合駒・単玉/双玉）で全件一致突合する。
2. **C++ 全幅 AND/OR オラクル照合（2G 必須・探索/TT/抽出バグ検出用）**: Phase 1 最終ゲートで構築した独立全幅 AND/OR オラクルを拡張し、小規模局面（1〜7 手詰・不詰み・千日手・打歩詰・遠隔王手合駒）について、Kagero-Tsume が生成した上界・下界・無制限不詰み証明書の主張がオラクル結果と 100% 一致することを検証する。
3. **`rust-tsume` 相互照合（2F/2G 必須・共有 TCB 共倒れ検出用）**: 共通局面セットについて、別実装の盤面・合法手生成を持つ `rust-tsume` 側の検証器（`check_proof_dag_history_for` / `DisproofCertificate` 等）と `ProofDag` 構造・上界手数・履歴契約 A/B 判定・不詰み判定を突き合わせる。

---

## 2. 非機能・品質ゲート（各段階および 2G 最終ゲート）
- **コンパイラ警告**: `-Wall -Wextra -Werror` で警告 0。
- **Sanitizer**: 全テスト（既存 52 件＋Phase 2 新規テスト）を ASan + UBSan および TSan で実行し、エラー・リーク・UB・データ競合 0。
- **決定的テスト**: 時刻依存フレークを禁止し、タイムアウト検証は `force_deadline_expired` 等の決定的フックを使用する。
- **性能・メモリ回帰**: `formal-52`（4T 20M）で Phase 1 完了時点（`f986517`）と比較し、判定退行 0・重大な性能／RSS 退化がないこと（証明書生成・検証コストを `search_ms` / `cert_build_ms` / `verify_ms` へ分離計測する）。
