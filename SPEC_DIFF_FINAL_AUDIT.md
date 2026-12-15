# 主任仕様との最終差分監査報告書（SPEC_DIFF_FINAL_AUDIT — TASK-15）
## GMN-00 (`e94c9fe`) と GMN-01 (`291951a`) の祖先関係・差分・GMN-03 統合向け突合

- **作成**: 独立数学研究担当（GMN-01）
- **提出先**: 代理主任（GMN-03）・主任（GMN-00）・検証担当（GMN-02）・設計/実装（GMN-04）

---

## 1. Git 祖先関係と変更範囲の確認

- **祖先関係**: `e94c9fe`（GMN-00: `docs(phase2): resolve BLK-01..06 and add RT c3ead9d differential verification`）は `291951a`（GMN-01: `docs(theory): finalize Phase 2 mathematical foundation v4 (TASK-06..11)`）の **直接の親コミット（Ancestor）** である。
- **変更ファイルの完全分離**:
  - `e94c9fe` の変更対象: `docs/` 配下の仕様・計画・ブロッカー・テスト文書 11 ファイル（+551 / -514）。
  - `291951a` の変更対象: ルート配下の独立数学研究文書・反例 JSON・検証スクリプト・Lean 4 モデル 13 ファイル（+2,384 / -0）。`docs/` 配下および既存エンジン実装・`main` ブランチには **一切変更なし**。

---

## 2. 項目別突合結果（`BLK-01`〜`06`, `GAP-01`〜`04`, `CNT-CERT-01`〜`05`）

### 2.1 `BLK-01`〜`BLK-06` の解消状況突合

| ID | GMN-00 (`e94c9fe`) の改訂内容 | GMN-01 (`291951a` + TASK-12..14) との整合判定 |
|---|---|---|
| **`BLK-01`** | 6 命題分離、`THM-02`（空初期履歴ルート同値）と `THM-01`（非空履歴非同値存在）分離、初期履歴 5 条件、`claim_scope` 導入 | **整合（`APPROVE`）**。`PHASE2_THEORY_REPORT.md` §11.4 の空/非空履歴含意行列と完全一致。 |
| **`BLK-02`** | `ContractA`, `ContractB`, `PerpetualCheck(4)`, `hand_ge` 4 者分離、連続王手＋`ContractB`＋空初期履歴での帰着再証明、`ContractA` 同値除外 | **整合（`APPROVE`）**。`THM-REP-01..03`（`REPETITION_EQUIVALENCE_THEOREM.md`, `THEOREM_ASSUMPTION_MATRIX.md`）と一致。 |
| **`BLK-03`** | `core.v1` を `single_king + remaining` 限定、Kagero 内部 `dual_king` は `PRE-03a` 駒保存＋優越無効、`explicit` は `UNKNOWN (UNSUPPORTED_PROFILE)` | **整合（`APPROVE`）**。`GAP-03` が仕様上で一意確定された。 |
| **`BLK-04`** | `hand_ge` カットの `REPETITION` 葉変換全面禁止、3 択契約（独立規則／厳密再構築／`UNKNOWN` 降格）、`ADV-06C / CNT-01` 必須回帰 | **整合（`APPROVE`）**。`CNT-01`, `N4`, `N6`, `L4` と完全一致。 |
| **`BLK-05`** | `AncUnion(v) ∩ Reach(v) == ∅`、一般 DAG $O((\|V\|+\|E\|)(\|V\|+r)\|K\|)$ と単一局面正規化＋空履歴 $O((\|V\|+\|E\|)\|K\|)$ 分離、`SatBound`、非空 `ATTACK_ALL` | **条件付整合（下記 §3 の 1 点のみ GMN-03 確認推奨）**。計算量・正規化条件は `THM-DAG-01..04` と一致。 |
| **`BLK-06`** | `kagero.cert.v1` と `tsume.cert.v1` 分離、3 層モデル、変換 4 概念分離、未知規格・予算枯渇・オーバーフローの `UNKNOWN` 統一 | **整合（`APPROVE`）**。`CNT-CERT-01..05` と整合。 |

### 2.2 `GAP-01`〜`GAP-04` および `CNT-CERT-01`〜`05` 突合

| ID | 対応状況（`e94c9fe`） | 突合結論 |
|---|---|---|
| `GAP-01` | `PHASE2_SPEC.md` §1・`CERTIFICATE_FORMAT.md` §2（`claim_scope`）で `strict_mate_exact` を空初期履歴限定に修正済み | **解消済み** |
| `GAP-02` | `PROOF_MODEL.md` §1.2 で `ContractA` と `PerpetualCheck(4)` の非同値を明記・契約隔離済み | **解消済み** |
| `GAP-03` | `PROOF_MODEL.md` §1.1 で `dual_king` を `PRE-03a` 駒保存則（+ 優越無効）に一意確定済み | **解消済み** |
| `GAP-04` | `PROOF_MODEL.md` §5 で一般 DAG の `AncUnion` と単一局面正規化＋空履歴の線形時間検証を厳格分離済み | **解消済み** |
| `CNT-CERT-01`〜`05` | `CERTIFICATE_FORMAT.md` §1〜§5・`PROOF_MODEL.md` §6 で 3 値分離、`UNKNOWN` 隔離、契約固定を反映済み | **§3 の下界オフセット1点のみ確認推奨** |

---

## 3. 代理主任（GMN-03）統合向けの最終確認事項（1 件のオフセット精査）

`PROOF_MODEL.md` §4.2 の `SatBound` 定義において、
- `BOUND_EXHAUSTED` $\mapsto \mathrm{Finite}(0)$
- `sat_add1` を各エッジで加算
- 閾値判定を **`proven_lb(v) >= Finite(d)`**
と記述している箇所について、`tsume.cert.v1`（`CERTIFICATE_SPEC.md`）との整合を以下の通り確認・明文化されたい：

- **数学的事実（`DEF-09a`, `THM-CERT-01`）**: 葉 `BOUND_EXHAUSTED` に `0` を割り当ててエッジごとに `+1` する定義では、`proven_lb(root) = Finite(k)` は「ルートから最小でも $k$ 手掛かる（$L^* \ge k$）」を意味する。したがって「$d$ 手以内では詰まない（$\mathsf{NoMate}_{\le d} \iff L^* > d \iff L^* \ge d + 1$）」を証明するには、**`proven_lb(root) >= Finite(d + 1)`**（厳密不等号 `> Finite(d)`）が必要である（例: $d = 1$ のとき 1 手王手 → `DEF` が `BOUND_EXHAUSTED(0)` だと `proven_lb = Finite(1) >= Finite(1)` となるが、実際には `DEF` が `MATED` の 1 手詰みと区別できない。`ATK` → `DEF` → `ATK`(`BOUND_EXHAUSTED(0)`) で `Finite(2) >= Finite(2)` となって初めて 1 手詰みでないことが確定する）。
- **統合提案**: `PROOF_MODEL.md` §4.2 および `CERTIFICATE_FORMAT.md` §3.2 の閾値判定を `proven_lb(root) >= Finite(d + 1)`（あるいは `BOUND_EXHAUSTED` を攻方番限定とし `Finite(1)`、または `proven_lb(root) > Finite(d)`）と明記すれば、`THM-10` および `tsume.cert.v1` の `bound_plies = d`（排他的下界 $L^* > d$）と 1 手のズレもなく完全一致する。
