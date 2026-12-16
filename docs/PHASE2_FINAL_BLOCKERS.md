# Kagero-Tsume Phase 2 最終ブロッカー管理表（PHASE2_FINAL_BLOCKERS）

本書は、基準候補 `e94c9fe` に対する `GMN-01`〜`GMN-04` の独立再監査（Round 1）で検出された全 P0 / P1 / P2 指摘事項、修正内容、および凍結対象契約外へ隔離された項目の最終状態を記録する。

---

## 1. Round 1 検出事項（P0 / P1 / P2）の解消一覧

| 監査者 | 重要度 | 対象箇所 | 指摘概要 | 修正内容と反映先 | 状態 |
| --- | :---: | --- | --- | --- | :---: |
| **GMN-01** | **P0** | `PROOF_MODEL.md` §1.2 | `PerpetualCheck(4)` 帰着定理が玉方戦略 $\sigma$ のみ固定しており、攻方の履歴依存的反例を許していた | 玉方が位置不変逃れ戦略 $\sigma$ に従う場合（Case 1：鳩の巣原理により $\le 3|S|+1$ プライで 4 回出現強制）と双方位置不変戦略の場合（Case 2）へ明確化（`PROOF_MODEL.md` §1.2） | **解消済** |
| **GMN-01** | **P1** | `PROOF_MODEL.md` §5.1–5.2 | `AncUnion` と単一局面正規化の線形チェックが `ContractA`（$Q_0$ 除外）と衝突 | 線形最適化を **`ContractB` かつ `initial_history_moves == []`** のみに限定し、`ContractA` では $v_0$ を `AncUnion` から除外（`PROOF_MODEL.md` §5.1–5.2） | **解消済** |
| **GMN-01** | **P1** | `PROOF_MODEL.md` §1.2 | 初期履歴条件 3 の `ContractA` 接頭辞重複（$1 \le i < j < r$）と終端重複の区別が不明確 | 条件 3–5 に分離し、接頭辞重複は LB 含め `INVALID: HISTORY_REVISIT`、$Q_r = P_0$ での初回重複のみ LB ルート `REPETITION` 葉として許容（`PROOF_MODEL.md` §1.2） | **解消済** |
| **GMN-01** | **P2** | `PROOF_MODEL.md` §1.1, §2, §5.4 | `Dep(v)` 帰納定義、玉の `remaining` 補完除外、$L_{\text{shogi}}(P; R)$ への `uchifuzume` 反映 | すべて `PROOF_MODEL.md` §1.1, §2, §5.4 に追記 | **解消済** |
| **GMN-02** | **P1** | `PROOF_MODEL.md` / `TEST_PLAN.md` | `dual_king` (`PRE-03a`) 時のオラクル S3/S5 固定、S2=4 vs `contract_a`、$d=0$ 優先順位、初期履歴 5 条件、Stage 2G オラクル `UNKNOWN` 時扱い | `PROOF_MODEL.md` §1.1, §1.2, §2 および `PHASE2_TEST_PLAN.md` §1 カテゴリ E に明記 | **解消済** |
| **GMN-02** | **P2** | `PROOF_MODEL.md` §4.2 | オラクル S7=`check_only` と `SatBound` の対応 | `BOUNDED_NO_MATE(d)` $\leftrightarrow$ `Finite(d)` 以上、`UNBOUNDED_NO_MATE` $\leftrightarrow$ `Infinite` の対応を追記 | **解消済** |
| **GMN-03** | **P0** | `PHASE2_SPEC.md` / `PHASE2_TCB.md` | `Position` のみを TCB とする記述の是正（エンドツーエンド TCB 定義） | `PHASE2_SPEC.md` §2.2 更新および `docs/PHASE2_TCB.md` 新設（3 層 TCB と TCB 外の完全分離） | **解消済** |
| **GMN-03** | **P0** | `CERTIFICATE_FORMAT.md` §2, §4 | 未知 JSON フィールドの扱い明文化 | 厳格スキーマ採用：未知フィールドは **`INVALID (MALFORMED_HEADER_OR_SFEN)`** として拒否（`CERTIFICATE_FORMAT.md` §2, §4） | **解消済** |
| **GMN-03** | **P1/P2** | `CERTIFICATE_FORMAT.md` §2–§4 | 4 段階評価順、`claim_scope` 矛盾統一、`value_upper_bound` 上限 `UINT32_MAX - 2`、`null` 規定、`UNSUPPORTED_PROFILE` vs `RULE`、`SatBound` 飽和時 `UNKNOWN` | すべて `CERTIFICATE_FORMAT.md` §2, §3, §4 に反映済 | **解消済** |
| **GMN-04** | **P0** | `CERTIFICATE_FORMAT.md` / `manifest.json` | `claim_scope` 曖昧性、`ADV-11A`（`INVALID` vs `UNKNOWN`）、`ADV-08D`（`UINT32_MAX` vs `SatBound`）、`ADV-03C`（偽 `NO_CHECKS` vs 空 `ATTACK_ALL`） | `ADV-11A` を `UNKNOWN (exit 2)` へ統一、`ADV-03C` / `ADV-03D` 分離、`ADV-08D` / `ADV-08E` 分離（`manifest.json`, `PHASE2_TEST_PLAN.md`, `TRACEABILITY.md`, `ADVERSARIAL_TESTS.md`） | **解消済** |
| **GMN-04** | **P1/P2** | `manifest.json` / `cases/*.json` | `ADV-05D` の `claim_scope`、`ADV-11F`（非空履歴＋`positional_and_history` 矛盾）追加、`REPETITION` の `Mate`/`LB`/`NoMate` 整理、全ケース `claim_scope` 付与 | `ADV-11F` 追加、全 47 ケースへ `claim_scope` 付与、`CERTIFICATE_FORMAT.md` §3 整理完了 | **解消済** |

---

## 2. 未解決ブロッカー集計（Round 2 完了後最終確認）

- **未解決 P0**: **0 件**
- **未解決 P1**: **0 件**
- **未解決 P2**: **0 件**（Round 2 で GMN-04 が付記した 2 点の実装留意事項も `CERTIFICATE_FORMAT.md` §3.2 への `MISSING_BRANCH` 優先順追記および `PROOF_MODEL.md` §1.2 記載確認により解消済）

---

## 3. 凍結対象契約の外へ明示隔離された項目（凍結を阻害しない）

1. **RT（`c3ead9d`）との完全相互運用（ゲート B）**: RT 側の `remaining` プロファイル統一・`ValueLowerBound` 出力・`tsume.cert.v1` ラウンドトリップ検証は Phase 2F 以降の別ゲートとする。
2. **未証明の同値性・変換**: `ContractA ⇔ PerpetualCheck(4)`、`hand_ge ⇔ REPETITION`、攻方履歴依存時の単一閉路勝敗確定、および RT 持駒包絡変換は仕様・実装契約から除外・隔離済。
3. **Phase 3 責務**: 無駄合排除および作意導出は基本モデル $\mathcal{M}_0$（Phase 2）に含めない。
