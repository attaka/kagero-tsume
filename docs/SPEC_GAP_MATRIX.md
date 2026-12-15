# SPEC_GAP_MATRIX — GMN-01 / GMN-00 / GMN-02 / GMN-04 仕様対応・未解決課題マトリクス

- **担当**: GMN-04（独立反例探索・敵対的テスト設計）
- **目的**: Phase 2 正式仕様の凍結に先立ち、GMN-01 の数学研究（`PHASE2_THEORY_REPORT.md` v2）、GMN-00 の仕様候補（`PROOF_MODEL.md`, `PHASE2_SPEC.md`, `CERTIFICATE_FORMAT.md`, `PHASE2_DECISIONS.md`, `PHASE2_CONTRACTS.md`）、GMN-02 の独立オラクル（`tsume_oracle`）、および GMN-04 の敵対的テスト群（全 58 証明書 + 12 ソルバーシナリオ）の対応関係を網羅し、**不一致を独断で解消せず仕様課題として記録する**。

---

## 1. 仕様成熟度（`spec_maturity`）の分類基準

本監査の全 58 証明書ケースおよび 12 ソルバーシナリオは、以下の 3 段階に分類して管理する。

| 分類 | 件数（証明書 / シナリオ） | 定義 | 受入ゲートでの扱い |
|---|---|---|---|
| **`confirmed`（確定済み）** | 49 / 11 | GMN-00 仕様候補・GMN-01 数学証明・GMN-02 オラクルの 3 者で完全に一致している健全性中核条件（合法手、全称分岐完備性、循環禁止、厳密状態一致、上界/下界算術、予算停止、破損入力、並列無矛盾など） | **必須 PASS**（1件でも FAIL なら仕様・実装の重大欠陥） |
| **`provisional`（暫定）** | 8 / 1 | GMN-00 の現行仕様案に基づく期待値だが、GMN-01 が仕様ギャップ（`GAP-02`, `GAP-05`, `GAP-07`）を指摘しており、正式凍結時に調整される可能性がある項目 | **警告付き監視**（`--strict-all` で検証可能、仕様凍結時に `confirmed` へ昇格または改訂） |
| **`open`（仕様未決）** | 1 / 0 | GMN-00（`ContractA` index 0 除外）と GMN-01（`THM-02` / `GAP-02`）が本質的に対立しており、GMN-00 側の正式裁定を待つ項目（`ADV-05F`） | **裁定待ち隔離**（独断で固定化せず、裁定結果に応じて `VALID`/`INVALID` を確定） |

---

## 2. 履歴意味論・証明体系 4 者対応表（GMN-01 × GMN-00 × GMN-02 × GMN-04）

| 論点 ID | 項目 | GMN-01 数学研究 (`PHASE2_THEORY_REPORT.md`) | GMN-00 仕様候補 (`PROOF_MODEL` / `SPEC` / `DECISIONS`) | GMN-02 独立オラクル (`tsume_oracle`) | GMN-04 敵対的テスト (`ADV-*` / `SOL-*`) | 成熟度 | 状態・仕様課題 |
|---|---|---|---|---|---|---|---|
| **GAP-01** | 最短性証明（`strict_mate_exact`）と初期履歴 | `THM-02`, `THM-12`: `strict_mate_exact` は **空の `initial_history_moves`** を必須前提とする（非空履歴下では `ValueLowerBound` が位置下界へ持ち上がらない） | `PHASE2_CONTRACTS.md` で `strict_mate_exact` を `U=k & d=k-2` と定義するが、非空初期履歴の禁止明記が弱い | `shortest_guaranteed` は空履歴・全幅探索時に付与 | `BASE-02`, `BASE-03`, `ADV-08A`, `ADV-08C`, `SOL-08` | `confirmed`（空履歴） / `open`（非空履歴） | **未決（High）**: 非空 `initial_history_moves` 下での `strict_mate_exact` 発行禁止を仕様明文化要 |
| **GAP-02** | `ContractA`（index 0 除外） vs `ContractB`（全履歴含む） & 千日手閾値（`r=2` vs `r=4`） | `THM-02`, `ASM-02`, `GAP-02`: `ContractA` は RT 互換の `[SOLVER-ASSUMPTION]` であり、本将棋 4 回千日手（`r=4`）と**非等価**。`THM-02` の厳密等価性は `ContractB` ＋ 空初期履歴でのみ成立 | `PROOF_MODEL.md` §1.2 は `ContractA` / `ContractB` を並置。`AD-04` で `NoMate` は位置不変戦略へ統一 | `ca_r2`, `ca_r4`, `cb_r2`, `cb_r4` の 4 モード全実装。`H-02`, `H-03` で `ca_r4` と `cb_r4` の乖離を実証 | `ADV-05A`, `ADV-05D`, `ADV-05E`, **`ADV-05F` (open)**, `ADV-06A`, `ADV-06F`, `H-01`〜`H-04` | `provisional` / **`open`** (`ADV-05F`) | **未決（High）**: `ContractA` を公式契約として残すか、`ContractB` のみに一本化するか裁定要 |
| **GAP-03** | 双玉ルールにおける盤外駒・駒総数保存則 | `PRE-03a`（40枚厳密保存） vs `PRE-03b`（盤外駒許容）が `PROOF_MODEL.md` §1.1 で未特定 | `PROOF_MODEL.md` §1.1 は単玉の残余持駒を定義するが、双玉時の盤外駒扱いが曖昧 | 単玉・双玉モード対応（`PRE-03a` 準拠で検証） | `ADV-02D`, `ADV-07D`, `ADV-11C`, `SOL-06` | `confirmed`（基本合法性） / `open`（盤外駒） | **未決（High）**: 双玉時の玉方持駒計算（40枚残余か、SFEN 明示持駒か）を仕様凍結前に確定要 |
| **GAP-04** | `MateCertificate` の `Reach(v)` 検証計算量 | `THM-09`, `GAP-04`: 素朴な全経路走査は $O(\|V\|^2)$ だが、前処理 `Anc(π_0)` テーブルにより $O(\|V\|)$ へ削減可能 | `PROOF_MODEL.md` §5.2 は概念仕様のみ記載 | 全幅参照オラクル（検証器ではない） | `ADV-05A`, `ADV-05D`, `ADV-09A`, `ADV-10A` | `confirmed` | **改善推奨（High）**: 実装仕様として $O(\|V\|)$ 検証アルゴリズムと `max_verify_nodes` 計上規則を確定要 |
| **GAP-05** | `ValueLowerBound` の `REPETITION` 葉許容と `path_dependent` 共有条件 | `DEF-09a`（純有界） vs `DEF-09b`（`REPETITION` 許容）、`THM-03(4)`, `THM-11`: `Dep(v)≠∅ ⇒ in_degree(v)≤1` は**十分条件**であり必要条件ではない。非空履歴下では位置下界へ昇格不可 | `PROOF_MODEL.md` §3.3 / §5.3 は `REPETITION` 葉を許容し `path_dependent` 伝播＋`in_degree≤1` を採用 | `H-01`〜`H-05` で `rep_leaves` を計上 | `ADV-05B`, `ADV-05C`, `ADV-05G`, `ADV-06A`, `ADV-06B`, `ADV-06F` | `provisional` | **未決（Medium）**: `DEF-09b`（現行）を維持するか、`DEF-09a`（`REPETITION` 禁止）へ単純化するか確定要 |
| **GAP-06** | 非空初期履歴下での `NoMateCertificate` の不完全性 | `THM-01`, `GAP-06`: 非空 `initial_history_moves` では位置不変戦略グラフだけでは完全でない（初期履歴依存の不詰みを表現不能） | `AD-04` で `NoMate` は閉じた位置不変戦略に限定（健全性は保持、表現不能時は `UNKNOWN`） | 非空履歴付き `UNBOUNDED_NO_MATE` を返却可能 | `BASE-04`, `ADV-03B`, `SOL-05` | `confirmed`（健全性） | **仕様確認（Medium）**: 非空履歴での不完全性（`UNKNOWN` 降格許容）を公式仕様へ明記要 |
| **GAP-07** | ルート局面の手番・`bound_plies` 偶奇制限 | `PRE-04a`, `GAP-07`: ルートは攻方手番 (`turn == ATK`)、上限/下限手数は奇数に限定するか否か | `CERTIFICATE_FORMAT.md` §2.3 は攻方手番ルートで奇数 `bound_plies` を要求 | 攻方手番ルート前提 | `ADV-08B` | `provisional` | **未決（Medium）**: 玉方手番ルート（偶数手数）を将来拡張するか、`v1` で明示禁止するか確定要 |
| **G-1** | 劣勢持駒ループカットの意味論分離 | `COR-02`, `DEF-01`: 持駒厳密減少は厳密局面一致ではなく、証明グラフ上の `REPETITION` / 後退辺として正当化不可 | `AD-04` は厳密 `ExactBoardKey` 一致のみ許容 | `H-05` で `cb_r2_exact` (`BOUNDED_NO_MATE`) vs `cb_r2_inferior_hand` (`UNBOUNDED_NO_MATE`) の差異を実証 | `ADV-06C`, `ADV-06D`, `ADV-06E`, `SOL-04`, `H-05` | `confirmed`（証明書拒否） / `provisional`（ソルバー降格） | **仕様確認（High）**: ソルバー内部の劣勢持駒カットを証明書出力時に `REPETITION` へ変換せず、`UNKNOWN` 降格または位置不変戦略へ還元する規約を明文化要 |
| **G-2** | 証明駒・反証駒（使用駒集合 vs 証明依存駒集合） | `LEM-02`, `THM-05`, `CNT-04`: 駒総数保存則下では「不使用持駒」も玉方合駒集合を制約するため証明依存駒集合に属する | 証明書自体は具体持駒固定の `ExactBoardKey` で検証（健全性担保）。ソルバー内部の一般化規則は仕様外 | `SFEN_PH_MATE` (`MATE(1)`) vs `SFEN_PH_NOMATE` (`BOUNDED_NO_MATE`) で実証 | `ADV-07A`, `ADV-07B`, `ADV-07C`, `ADV-07D`, `SOL-01`, `SOL-02`, `SOL-03` | `confirmed` | **仕様確認（High）**: ソルバーの証明駒/反証駒一般化に「玉方合駒残余の依存性」を必須制約として明記要 |
| **G-4** | `bound_plies` の整数オーバーフロー・負数・`UINT32_MAX` 飽和算術 | 形式理論は $\mathbb{N} \cup \{\infty\}$ 上で定義（有限ビット幅は実装契約） | `CERTIFICATE_FORMAT.md` §2.3 は `uint32_t` を指定（飽和加算の境界明記が薄い） | `int` 範囲内で動作 | `ADV-08D`, `ADV-11H`, `ADV-11I` | `confirmed` | **仕様確認（Medium）**: `bound_plies` の許容上限（例: `<= 1000000` または飽和算術定義）と負数/64bit 超過時の `MALFORMED_HEADER_OR_SFEN` を明文化要 |
| **G-5** | 並列探索の受入基準（PV・駒余り・未最短手数の非決定性） | 並列探索は意味論的同値クラス内の任意証人（witness）を返し得る | `PHASE2_SPEC` 初期案では並列一致条件が曖昧だった | 決定論的単一スレッド | `SOL-11`, `SOL-12`（Phase 1 `T06` で 1T `surplus=YES` vs 4T `surplus=NO` を実測） | `confirmed`（要件 5 改訂済） | **確定（Phase 2-ADV-v2 要件 5 反映済）**: `ADVERSARIAL_ACCEPTANCE_CRITERIA.md` §3 に正式定義 |

---

## 3. 全 `provisional`（8件）および `open`（1件）ケース一覧

| Case ID | 成熟度 | 関連ギャップ | 現行期待値 | 仕様凍結時の確定条件 |
|---|---|---|---|---|
| `ADV-04C` | `provisional` | `GAP-02` | `INVALID / BOUND_VIOLATION` | ContractA が存続しても `h(root)=5 > bound_plies=3` で INVALID。ContractA 廃止時は `MALFORMED_HEADER_OR_SFEN` へ変更可。 |
| `ADV-05B` | `provisional` | `GAP-05` | `INVALID / PATH_DEPENDENT_SHARING` | `DEF-09b` 維持なら `PATH_DEPENDENT_SHARING`、`DEF-09a`（LB 内 `REPETITION` 禁止）採用なら `FORBIDDEN_NODE_KIND`。 |
| `ADV-05C` | `provisional` | `GAP-05` | `INVALID / PATH_DEPENDENT_SHARING` | 同上（`DEF-09a` 採用時は `FORBIDDEN_NODE_KIND`）。 |
| `ADV-05E` | `provisional` | `GAP-02` | `INVALID / HISTORY_REVISIT` | ContractA 維持なら `HISTORY_REVISIT`、廃止時は `MALFORMED_HEADER_OR_SFEN`。 |
| **`ADV-05F`** | **`open`** | **`GAP-02`** | `VALID (derived_plies=3)`（ContractA 準拠） | **最重要裁定項目**: ContractA の index 0 除外を維持するなら `VALID`、ContractB 一本化なら `INVALID / HISTORY_REVISIT`（または ContractA 拒否）。 |
| `ADV-05G` | `provisional` | `GAP-05` | `INVALID / PATH_DEPENDENT_SHARING` | `DEF-09b` 維持なら `PATH_DEPENDENT_SHARING`、`DEF-09a` 採用なら `FORBIDDEN_NODE_KIND`。 |
| `ADV-06A` | `provisional` | `GAP-02`, `GAP-05` | `INVALID / INVALID_TERMINAL` | ContractA 維持なら `INVALID_TERMINAL`、ContractB 一本化なら `MALFORMED_HEADER_OR_SFEN`。 |
| `ADV-06F` | `provisional` | `GAP-02`, `GAP-05` | `VALID (derived_plies=1)` | `r=2` + `DEF-09b` 維持なら `VALID`。`r=4` 統一または `DEF-09a` 採用時は再設計。 |
| `ADV-08B` | `provisional` | `GAP-07` | `INVALID / MALFORMED_HEADER_OR_SFEN` | 攻方番ルート奇数限定を維持するなら `confirmed` へ昇格。 |

---

## 4. 仕様凍結前に GMN-00 へ返却する未解決裁定リスト

1. **`OPEN-01`（`GAP-02` / `ADV-05F`）**: `ContractA`（index 0 除外）を `kagero.cert.v1` の正式契約に残すか、`ContractB` のみへ統一するか。
2. **`OPEN-02`（`GAP-01`）**: 非空 `initial_history_moves` 下で `strict_mate_exact`（最短性証明）の発行を仕様上明示禁止するか。
3. **`OPEN-03`（`GAP-03`）**: 双玉モード（`dual_king`）における玉方持駒の定義を `PRE-03a`（40枚保存則からの残余）とするか `PRE-03b`（SFEN 明示持駒・盤外駒許容）とするか。
4. **`OPEN-04`（`GAP-05`）**: `ValueLowerBoundCertificate` 内の `REPETITION` 葉を許容する現行案（`DEF-09b` + `path_dependent`）を維持するか、純有界（`DEF-09a`）へ簡素化するか。
5. **`OPEN-05`（`GAP-07`）**: `kagero.cert.v1` のルート局面を攻方手番・奇数 `bound_plies` のみに正式限定するか。
6. **`OPEN-06`（`G-4`）**: `bound_plies` の `uint32_t` 上限と飽和算術（`ADV-08D`, `ADV-11H`, `ADV-11I`）の公式エラーコードを確定する。
