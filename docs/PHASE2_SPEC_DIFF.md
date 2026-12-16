# Kagero-Tsume Phase 2 仕様改訂・意味的差分一覧（PHASE2_SPEC_DIFF）

本書は、Phase 2 仕様候補の当初ベース（`fd196e2`）および統合監査基準（`5c2f0ce`）から、本改訂候補（`docs/phase2-proof-spec` 上の `BLK-01`〜`BLK-06` 解消版）への**意味的差分（Semantic Diff）**を、ブロッカー単位および文書単位で整理する。

---

## 1. ブロッカー別（`BLK-01`〜`BLK-06`）意味的差分

| ID | 改訂前（`fd196e2` / `5c2f0ce`）の課題・曖昧さ | 改訂後（本改訂候補）の確定仕様 | 反映文書 |
| --- | --- | --- | --- |
| **`BLK-01`**<br>履歴意味論と初期履歴 | ・位置ゲームの詰み／不詰み／最短性と、履歴条件付き命題の区別が曖昧。<br>・「非空初期履歴でルート同値性が常に成立しない」と誤読され得る記述が存在。<br>・`initial_history_moves` の合法性・終端不在・千日手発生済み履歴の扱いが未規定。 | ・**6 種命題**（位置強制詰み／履歴強制詰み／位置不変不詰み／履歴条件付き不詰み／有界不詰み／最短性）を数学的に分離。<br>・「一般には同値性が成立しない（$\exists$ 反例、`THM-01`）」と「常に成立しない」を峻別し、空初期履歴のルート同値性（`THM-02`）を分離。<br>・`initial_history_moves` に対し $L_{\text{shogi}}$ 合法性・再生可能性・途中終端なし・終端の $P_0$ 一致・接頭辞千日手禁止を規定。<br>・`CertificateHeader.claim_scope`（`positional_and_history` vs `conditional_on_initial_history`）を導入し、非空初期履歴から位置的主張への誤昇格を `INVALID` で阻止。 | `PROOF_MODEL.md` §1.2, §3<br>`CERTIFICATE_FORMAT.md` §2<br>`PHASE2_SPEC.md` §1 |
| **`BLK-02`**<br>千日手規則の分離 | ・`ContractA`、`ContractB`、`PerpetualCheck(4)`、`hand_ge` 探索カットの 4 者の状態空間・終端条件・適用範囲が未分離。<br>・`ContractA` 同値等の未証明な主張が契約に混入するリスクが存在。 | ・4 者の状態空間・再到達条件・終端勝敗・適用範囲を明示分離。<br>・`PerpetualCheck(4)` への健全帰着条件（**連続王手＋`ContractB`＋空初期履歴＋固定/履歴戦略**）を再証明（`THM-04`〜`THM-06`）。<br>・`ContractA` と `PerpetualCheck(4)` の同値性など未証明事項を実装契約から明確に除外。 | `PROOF_MODEL.md` §1.2 |
| **`BLK-03`**<br>共通プロファイルと駒保存則 | ・`core.v1`（`single_king + remaining`）と Kagero 内部対応範囲（`dual_king`）の境界が不明瞭。<br>・`remaining` と `explicit` の解釈差、総駒数超過時の扱い（`INVALID` vs `UNKNOWN`）、`PRE-03a` vs `PRE-03b` の採択根拠が分散。 | ・`core.v1` を `single_king + remaining` に限定し、Kagero 内部（`dual_king` は `PRE-03a` 駒保存則＋優越無効）と分離。<br>・総駒数超過（$S(pt) > T(pt)$）を **`INVALID (MALFORMED_HEADER_OR_SFEN)`**、非対応プロファイル（`explicit` 等）を **`UNKNOWN (UNSUPPORTED_PROFILE)`** として峻別。<br>・`PRE-03a`（実戦形式・`explicit` 不要）採択理由と Phase 1 既存仕様との後方互換性を明記。 | `PROOF_MODEL.md` §1.1<br>`CERTIFICATE_FORMAT.md` §2, §4 |
| **`BLK-04`**<br>`hand_ge` カットと証明書生成 | ・探索器の `hand_ge` 劣勢持駒カットを証明書抽出時にどう扱うかが未決で、`REPETITION` 葉へ誤変換する危険（`ADV-06C / CNT-01`）が残存。 | ・**`hand_ge` ループカットの `REPETITION` 葉変換を全面禁止**。<br>・`SolverOutcome` と `VerificationResult` を独立管理し、`hand_ge` 依存候補は (1) 独立健全規則認証、(2) `ExactBoardKey` のみの厳密再構築、(3) `UNKNOWN` 降格のみ許可。<br>・探索器側の `hand_ge` 最適化自体は健全性を侵害しない限り維持可能と明記。`ADV-06C / CNT-01` を必須回帰へ格上げ。 | `PROOF_MODEL.md` §1.2<br>`PHASE2_SPEC.md` §1<br>`PHASE2_TEST_PLAN.md` §1 |
| **`BLK-05`**<br>`AncUnion`・計算量・`SatBound`・非空 `ATTACK_ALL` | ・`AncUnion(v) ∩ Reach(v) == ∅` の必要十分条件、初期履歴・複数履歴・正規化との関係が未整理。<br>・検証器計算量が常に線形であるかのような誤解、飽和値 `UINT32_MAX` の誤解釈、空 `ATTACK_ALL` の空虚真リスクが残存。 | ・`AncUnion`/`Reach` の必要十分性（単一経路 vs 複数履歴マージ保守性）と単一局面正規化保存性を定式化。<br>・一般 DAG 上界 **$O((\|V\|+\|E\|)(\|V\|+r)\|K\|)$** と単一局面正規化＋空初期履歴時 **$O((\|V\|+\|E\|)\|K\|)$** を正直に区別。<br>・**`SatBound`**（`Infinite \| Finite(0..UINT32_MAX-1)`）を導入し、表現上限超過時は **`UNKNOWN (VERIFY_BOUND_OVERFLOW)`**。<br>・**`ATTACK_ALL` に `edges.size() >= 1` を強制**し、空集合は `NO_CHECKS` へ隔離して空虚真を排除。 | `PROOF_MODEL.md` §4, §5<br>`CERTIFICATE_FORMAT.md` §3, §4 |
| **`BLK-06`**<br>規格分離・3 層モデル・RT 相互運用 | ・`kagero.cert.v1` と `tsume.cert.v1` の責務境界が曖昧で、RT 持駒包絡との双方向変換が暗黙に要求され得た。<br>・未知形式や未知規則が `INVALID` 扱いになり得た。 | ・`kagero.cert.v1`（Phase 2 内部検証）と `tsume.cert.v1`（外部相互運用）を分離し、**3 層モデル**（命題／証明規則／ペイロード表現）を明文化。<br>・変換に関する 4 概念（同一命題証明・構造保存・再探索なし・多項式サイズ）を分離し、RT 持駒包絡 $\iff$ Kagero 履歴 DAG の相互変換を必須契約から除外。<br>・未知バージョン／非対応プロファイル／未知規則／予算超過／`SatBound` オーバーフローをすべて **`UNKNOWN`** へ統一。 | `CERTIFICATE_FORMAT.md` §1, §4, §5<br>`PHASE2_SPEC.md` §3 |

---

## 2. 文書別の変更サマリ

### 改訂済み文書（8 本）
1. **`docs/PROOF_MODEL.md`**: 6 種命題分離、初期履歴 5 条件、`ContractA/B`/`PerpetualCheck(4)`/`hand_ge` 分離、単玉/双玉・`remaining`/`explicit` 境界、`AncUnion`/`Reach` 必要十分性と計算量上界、`SatBound`、非空 `ATTACK_ALL` を体系的に再構成。
2. **`docs/CERTIFICATE_FORMAT.md`**: `kagero.cert.v1` と `tsume.cert.v1` 分離、3 層分離と変換 4 概念、`claim_scope` 追加、`VerificationStatus::UNKNOWN` への未知規格・予算枯渇・オーバーフロー統合。
3. **`docs/PHASE2_SPEC.md`**: Zero-Trust 責務分離表、`hand_ge` 3 択契約、TCB 境界・3 層防御、RT 凍結ゲート分離、`2A`〜`2G` の実装前/後検証条件を更新。
4. **`docs/PHASE2_TEST_PLAN.md`**: `ADV-06C / CNT-01` を必須回帰へ格上げし、`ADV-03C` (`SatBound`)・`ADV-05D` (`claim_scope`)・`ADV-08D` (空 `ATTACK_ALL`)・`TV-08`/`TV-09`・TCB 差分・予算中断 4 種の必須テスト網羅を整理。
5. **`docs/interop/DIFFERENTIAL_TEST_REPORT.md`**: RT（`c3ead9d`）に対する `/tmp` プローブ実測結果（`BASE-01`, `BASE-02`, `ADV-01A`, `TRUE_UCHIFUZUME`, `ADV-06C`, `PH_MATE`, `PH_NOMATE`, `TV-05`, `TV-06_dual`, `TV-08`, `SOL-11_T06`）を追加し、RT `explicit` 仕様差と未実測項目（「未実測（既存インターフェースで取得不能）」）を明記、三者一致 $\neq$ 一般的健全性・ゲート分離を明文化。
6. **`docs/PHASE2_BLOCKERS.md`**: `BLK-01`〜`BLK-06` の状態を `SPEC_REVISED_PENDING_FREEZE` へ更新し、解消根拠・必須回帰テスト・Kagero 単独凍結ゲート 7 条件と RT ゲートの分離表を整備。
7. **`docs/PHASE2_REQUIREMENTS_TRACEABILITY.md`**: `BLK-01`〜`BLK-06` 解消要件（`REQ-P2-*`）と対応テスト・改訂文書間の追跡表を更新。
8. **`docs/PHASE2_DECISIONS.md`**: `AD-05`〜`AD-08` の ADR 追加および基準点・受入ログを更新。

### 新規作成文書（3 本）
9. **`docs/PHASE2_SPEC_DIFF.md`**（本書）: `fd196e2` / `5c2f0ce` からの意味的差分一覧。
10. **`docs/PHASE2_FREEZE_CANDIDATE.md`**: 最終凍結候補の総括、ゲート分離表、TCB 境界、完了条件チェックリスト。
11. **`docs/PHASE2_INDEPENDENT_REVIEW_REQUEST.md`**: `GMN-01`〜`GMN-04` への独立再監査依頼書。
