# Kagero-Tsume Phase 2 検証・テスト計画（PHASE2_TEST_PLAN — 改訂候補）

本書は、Phase 2（`2A`〜`2G`）における独立検証器・証明書生成器・シリアライズ・外部検証 API・TCB 単体検証のテスト戦略、必須回帰テスト、および実装前後の検証ゲートを定義する。

---

## 1. テストカテゴリと必須テストケース

### カテゴリ A：独立検証器の正常系テスト（2B）
1. **1 手〜5 手詰 `MateCertificate` (`BASE-01`, `BASE-02`)**: `MATED`, `ATTACK_OR`, `DEFEND_AND` 通過と `derived_plies`・`extracted_pv` 一致。
2. **`ValueUpperBoundCertificate`**: `bound_plies >= h(root)`（奇数 `1 <= bound_plies <= UINT32_MAX - 2`）で `VALID`、`< h(root)` で `INVALID (BOUND_VIOLATION)`。
3. **`ValueLowerBoundCertificate` (`BASE-03`)**: `BOUND_EXHAUSTED`, `NO_CHECKS`, `REPETITION` の通過と `SatBound` によるボトムアップ `proven_lb(root)` 算出。
4. **`NoMateCertificate` (`BASE-04`, `TV-05`)**: 閉じた位置不変戦略グラフ（`NO_CHECKS` / 循環逃れ）の通過。
5. **履歴契約 A / B と `initial_history_moves` (`TV-09`, `TV-10`)**: `initial_history_moves` の合法性・再生可能性・接頭辞非終端・$P_0$ 一致・接頭辞無重複（5 条件）を検証し、`ContractB` で起点再到達が `INVALID (HISTORY_REVISIT)` となることを確認。

### カテゴリ B：攻撃的改ざん・不正証明書拒否・必須回帰テスト（2B / 2D / 2G）
GMN-04 敵対データセット全 47 件（`BASE-01`〜`04` + `ADV-01A`〜`11F`、全件 `claim_scope` 明記）＋ `TV-07`〜`TV-14` を必須スイートとし、以下の重要回帰を義務付ける：

| 必須テスト ID | 対象要件 / ブロッカー | 検証内容と期待結果 |
| --- | --- | --- |
| **`ADV-06C / CNT-01`**（必須回帰） | `BLK-04`（探索と証明の分離） | `7k1/9/9/8R/9/9/9/9/9 b G 1` において、`DfPnSolver` が `hand_ge` 劣勢持駒カットで `NO_MATE`（`loop_cuts=50`）を返しても、`CertificateExtractor` は **`REPETITION` 葉へ変換せず**（変換した場合は `IndependentVerifier` が `INVALID: INVALID_TERMINAL` で拒否）、再構築不能時は **`UNKNOWN`** へ降格すること。 |
| **`ADV-05D` / `ADV-11F` / `THM-01`** | `BLK-01`（非空初期履歴・`claim_scope`） | 非空 `initial_history_moves` 下で `claim_scope: "positional_and_history"` を主張した場合（`ADV-11F`）に `INVALID (MALFORMED_HEADER_OR_SFEN)`、接頭辞内先頭局面への再到達（`ADV-05D`, `claim_scope: "conditional_on_initial_history"`）に `INVALID (HISTORY_REVISIT)` を返し、位置的最短 `strict_mate_exact` への誤昇格を阻止すること。 |
| **`TV-09` / `ADV-05A` / `ADV-06A`** | `BLK-02`（千日手規則分離） | 起点局面への初回帰還を含む DAG で `contract_b` が `INVALID (HISTORY_REVISIT)` となること。 |
| **`TV-08` / `ADV-07A` / `ADV-07B`** | `BLK-03`（プロファイル・持駒） | `defender_hand_mode: "explicit"` が **`UNKNOWN (UNSUPPORTED_PROFILE)`**（`INVALID` ではない）となること、総駒数超過 SFEN が **`INVALID (MALFORMED_HEADER_OR_SFEN)`** となること、不使用持駒差異（`PH_MATE` vs `PH_NOMATE`）で誤流用しないこと。 |
| **`ADV-08D` / `ADV-08E`** | `BLK-05`（`SatBound` 飽和算術・上限） | `SatBound` が `UINT32_MAX - 1` で飽和加算限界に達した際（`ADV-08D`）に `Infinite` へ化けず **`UNKNOWN (VERIFY_BOUND_OVERFLOW)`**（exit 2）を返すこと。ヘッダ `bound_plies = UINT32_MAX` 超過（`ADV-08E`）は **`INVALID (MALFORMED_HEADER_OR_SFEN)`**（exit 1）で拒否すること。 |
| **`ADV-03C` / `ADV-03D`** | `BLK-05`（偽 `NO_CHECKS`・`ATTACK_ALL` 空虚真排除） | 合法王手が存在する局面を `NO_CHECKS` と偽称した場合（`ADV-03C`）に **`INVALID (INVALID_TERMINAL)`**、`Legal_atk(P) == ∅` の局面を辺 0 本の `ATTACK_ALL` で表現した場合（`ADV-03D`）に **`INVALID (MISSING_BRANCH)`** で拒否すること。 |
| **`ADV-05B` / `ADV-05C` / `TV-11`** | `BLK-05`（`AncUnion`/`Reach`・`Dep`） | DAG 合流での祖先再到達を `HISTORY_REVISIT`、`path_dependent: false` 偽装・`Dep(v) != ∅` 共有を `PATH_DEPENDENT_SHARING` で拒否すること。 |
| **`ADV-11A` / `TV-13` / `TV-14`** | `BLK-06`（`INVALID` vs `UNKNOWN`） | 未知 `format_version`（`ADV-11A`）・未知 `proof_rule`・予算枯渇（`ADV-10A`〜`10D`）がすべて **`UNKNOWN`**（exit 2）を返し、`INVALID` にならないこと（未知 JSON フィールド混入のみ `INVALID: MALFORMED_HEADER_OR_SFEN`）。 |

### カテゴリ C：検証中断と証明不成立の分離テスト（2B）
正常な証明書に対し `max_verify_nodes` 枯渇・`force_deadline_expired`・`max_verify_bytes` 超過（`AncUnion`/`Reach`/`Dep` 構築時含む）・`external_stop` を発動し、すべて **`VerificationStatus::UNKNOWN`** を返すことを確認する。

### カテゴリ D：生成器・探索器統合テスト（2C / 2D / 2E / 2F）
1. **探索結果と証明結果の独立管理確認**: `SOL-01`〜`SOL-12`（特に `SOL-04` の `ADV-06C`、`SOL-11` の `T06` 1T/4T 異証人）について、探索器が返した結論が独立検証器を通過しない限り確定公開されないこと。
2. **最短手数上下界統合（2D）**: `initial_history_moves == []` で上界（$\text{Mate}_{\le n}$）と下界（$n=1$ または $\text{NoMate}_{\le n-2}$）双方 `VALID` で `strict_mate_exact`。下界抽出失敗・予算切れ時は `strict_mate_upper_bound` に留まること。
3. **JSON 永続化・別プロセス検証（2F）**: `--export-cert` → 別プロセス `--verify-cert`（TT ゼロ状態）で 100% 一致、1 バイト／1 手改ざんで `INVALID`。

### カテゴリ E：共有 TCB 単体検証・独立オラクル照合・RT 相互照合（2B / 2G）
1. **TCB 単体差分（2B 必須）**: `Position` の `generate_checks` / `generate_evasions` を素朴全疑似合法手＋王手・合法性フィルタとランダム局面・境界局面（打歩詰・二歩・ピン・両王手・遠隔合駒・単玉/双玉）で全件一致突合。
2. **独立オラクル照合（2G 必須）**: `tsume_oracle`（`225e241`）と小規模局面の上界・下界・不詰みを照合。**注**: オラクルが探索予算・深さ制限等により `UNKNOWN` を返した場合（例：`ADV-06C` 等）、オラクルとの差分比較は正当性／誤りの証明を構成しないため、判定の根拠は Stage 2B の `IndependentVerifier`（および証明再構築）に依拠する。
3. **RT 相互照合（参考・相互運用ゲート）**: RT（`c3ead9d`）との `core.v1`（`single_king` + `remaining` 整合範囲）での相互検証。

---

## 2. 実装前・実装後の検証ゲート分離

### 実装前に判定可能な受入条件（仕様凍結ゲート）
- 全 4 種証明書の許可ノード・証明義務・`SatBound`・`AncUnion`/`Reach`・`Dep(v)`・`UNKNOWN` 条件に曖昧さがないこと。
- 全敵対テスト（47 件 + `SOL-01`〜`12` + `TV-01`〜`14`）が仕様要件へ 1 対 1 で追跡可能であること（`docs/PHASE2_REQUIREMENTS_TRACEABILITY.md`）。

### 実装後に実施すべき検証（`2A`〜`2G` マージゲート）
- `-Wall -Wextra -Werror` 警告 0、ASan + UBSan + TSan エラー 0。
- `ADV-06C / CNT-01` 必須回帰、既存 52 件、`T42` 100 回連続実行、TCB 単体差分、独立オラクル差分全 PASS（オラクル `UNKNOWN` ケースは `IndependentVerifier` 検証で代替確認）。
- `formal-52`（4T 20M）で Phase 1 基準（`f986517`）に対し判定退行 0、`search_ms` / `cert_build_ms` / `verify_ms` の分離計測報告、および別コンテキスト独立レビュー `APPROVE`。
