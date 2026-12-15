# TASK-70：全体健全性保証の最終台帳・GMN-00 裁定パッケージ

- **監査基準コミット**: `6e742c0` + TASK-66〜69 成果（`formal/KageroPhase2.lean`: 全 87 `theorem` / 73 `#print axioms` 監査済み・循環 0 件・`sorry` 0 件）
- **対象実装基準**: `5e590b6`（KT 証明検証器 `src/proof/`）
- **監査担当**: 独立数学監査担当（`GMN-01`）
- **裁定留保**: Stage 2A/2B 全体受入（`P2-5E590B6-01` 解消待ちのため `HOLD` 継続）および `SatBound` 案1の正式裁定権は **`GMN-00` に留保**する。

---

## 1. 最終統合定理（`thm_65_*`）全仮定 ↔ 実装契約・正本仕様・検証試験 対応台帳

### 1.1 `thm_65_global_solver_soundness` の仮定台帳

| 仮定フィールド (`GlobalSolverBundle`) | 数学的意味 | 実装契約 (`5e590b6` / Stage 2C〜2G) | 正本仕様・文書根拠 | 検証試験・実測 | 認識論的水準 |
|---|---|---|---|---|---|
| `bridge` (`DecomposedBridgeObligations`) | `B_spec` と `B_impl` の手番・王手・王手生成・応手生成・遷移の双模倣 | `verifier.cpp` の `generate_legal_checks`, `generate_legal_evasions`, `apply_move`, `is_in_check` | `SEMANTICS.md`, `TASK58`, `TASK61..63`, `TASK67..68` | C++ 全有限領域網羅（181,440 利き・16,456 成り・162 二歩・29/227 駒バイト） + `tsume_oracle` 突合 | **`[仮定依存]`**（部分 `[証明済み]` + `[全有限領域網羅実測]`、C++ AST 抽出 `OBL-IMPL-01` は `[未証明]`） |
| `rel` (`R s_spec s_impl`) | ルート局面の SFEN ↔ `ExactBoardKey` 対応 | `parse_sfen` + `ExactBoardKey::is_normalized()` | `TASK62` | `sizeof(ExactBoardKey) == 98`、`thm_62_sfen_token_roundtrip` | **`[仮定依存]`**（トークン往復 `[証明済み]`、パーサ全体 `[構文対応]`） |
| `upper_mate` (`WPos B_impl.toGame U s_impl`) | 上界 `U` 手以内の詰み証明木 | `mate.cert` 検証（S5 ガード `P_now ⊆ P_proof` 遵守） | `TASK12..15`, `TASK23`, `TASK69` | `thm_23_s5_path_monotone_subset`, `thm_69_unsound_ub_sharing_cross_history` | **`[証明済み]`**（モデル上） / **`[仮定依存]`**（C++ 検証器実行結果に依存） |
| `lb_tree`, `lb_pos`, `lb_valid`, `lb_bound` | `SatBound` 案1下界木（`guardNotMated=true`、下界 `L`） | `sat_bound.hpp` + `BOUND_EXHAUSTED` 時 `¬IsMated` 強制 + `depSet ⊆ hist` | `TASK17`, `TASK26`, `TASK31`, `TASK57`, `TASK64`, `TASK69` | `thm_17_guarded_lb_root_soundness`, `thm_64_dep_subset_hist_sound`, `thm_69_unsound_lb_sharing_without_depset` | **`[証明済み]`**（モデル上） / **`[仮定依存]`**（2B-01 案A 実装・`GMN-00` 裁定待ち） |
| `mudaai_chain`, `mudaai_exact` | 逐次再評価無駄合縮約による `ExactPrice` 保存 | Stage 2C/2D 逐次無駄合縮約器（決定論的順序・再評価） | `TASK23`, `TASK27`, `TASK33`, `TASK41`, `TASK46`, `TASK52` | `thm_33_seq_exact_preservation`, `thm_27_non_confluence` | **`[証明済み]`**（モデル上） / Stage 2C/2D 実装待ち |
| `sakui_short`, `sakui_cook` | 最短手数 `v_sakui + 1` と全変化余詰なし（`CookFreeAt`） | Stage 2E/2F `sakui.cert.v1`（`L = U - 1` + 全変化検査） | `TASK34`, `TASK38`, `TASK42`, `TASK48`, `TASK54` | `thm_48_sakui_bundle_soundness`, `thm_48_mainline_only_counterexample` | **`[証明済み]`**（モデル上） / Stage 2E/2F 実装待ち |

### 1.2 `thm_65_global_nomate_soundness` の仮定台帳

| 仮定 | 数学的意味 | 実装契約 | 検証水準 |
|---|---|---|---|
| `hbridge`, `hrel` | 上記 `bridge`, `rel` と同一 | 同上 | `[仮定依存]` |
| `S_nomate`, `hclosed`, `hs` | 閉じた受方防衛戦略グラフ `IsClosedDefenderSet` | `nomate.cert` 検証（攻方全合法王手包含 + 受方非詰みかつ1応手以上） | **`[証明済み]`**（`thm_08_nomate_soundness`、履歴非依存） / **`[仮定依存]`**（実行時検証） |

---

## 2. 認識論的分類サマリ（4分類厳密分離）

| 分類 | 該当項目 |
|---|---|
| **`[証明済み]`**（Lean 4.36.0、`sorry` 0・標準公理のみ） | 全 87 定理（73 `#print axioms` 監査済み・DAG 閉路 0）：`ContractB` ルート同値、閉じた受方不詰みグラフ健全性、持駒優越単調性、`SatBound` 案1健全性・`¬IsMated` 欠落反例・`d/d+1` 境界、無駄合逐次再評価保存・非合流性・最大元非存在、本手順のみ余詰検査の反例、`sakui.cert` 健全性、`STEP_MASK`/`SLIDE_MASK`/逆方向利き対称性、`Piece`/SFEN トークン往復性、`ExactBoardKey` 正規化冪等性、2層非循環打ち歩詰めモデル、`depSet ⊆ hist` 緩和・空依存無条件共有・`depSet ⊈ hist` 反例、`P_now ⊆ P_proof` 違反反例、全体統合定理 `thm_65_*` |
| **`[全有限領域網羅実測]`** / **`[実測済み]`** | C++ `5e590b6` 実コードに対する `ExactBoardKey` 98 バイト・`Piece` 256 バイト（29 有効 / 227 無効）・`make_piece` 28 通り・利き/移動一致 181,440 件・成り/不成 16,456 件・二歩 162 盤面・桂香銀打ち禁 6 系統・既定 `z010` 等の実将棋対局/オラクル検証 |
| **`[仮定依存]`** | `thm_65_*` の「実 C++ 実行結果への適用」（`OBL-IMPL-01` および実行時証明書チェッカの正しさに依存）、SFEN 文字列パーサ全体 |
| **`[未証明]`** | 1) **`OPEN-01` / `THM-06`**（`BoundedTT` / `Split-TT` 実探索器の GHI 完全無欠性）<br>2) **`OBL-IMPL-01`**（C++ AST ↔ Lean `ShogiRulesetBridge` の機械的抽出同値証明）<br>3) **`OBL-68-DUAL-KING`**（双玉時・受方逆王手打ち歩詰めの KT / RT / Oracle 仕様統一と実装） |

---

## 3. Stage 2C〜2G 受入ゲート更新表（`TASK60` 基盤の拡張）

| Stage | 対象機能 | 必須数学ゲート（`TASK60` 継承 + TASK-66〜69 更新） | 禁止事項・`HOLD` 条件 |
|---|---|---|---|
| **Stage 2A / 2B** | 証明書基盤・`SatBound` | 案1（`BOUND_EXHAUSTED` 時 `¬IsMated` 必須 + `L < U` Fail-Closed）+ `P2-5E590B6-01`（`manifest.json` 追跡・`git archive` 再現性）解消 | **`HOLD` 維持**（`GMN-00` 正式裁定・`P2-5E590B6-01` 解消まで解除禁止） |
| **Stage 2C / 2D** | 無駄合縮約・再評価 | 1) 一括除去禁止（`thm_27_non_confluence`）・逐次再評価必須（`thm_33_seq_exact_preservation`）<br>2) 決定論的順序と極大性保証（`TASK52`）<br>3) 縮約ゲーム値と作意手数の分離 | 最大元の一意性仮定禁止（`thm_46_no_greatest_safe_set`） |
| **Stage 2E / 2F** | 作意認定・完全性認証 | 1) 全変化余詰検査必須（`thm_48_mainline_only_counterexample`）<br>2) `L = U - 1` 下界 + `CookFreeAt` による `sakui.cert` 検証（`thm_48_sakui_bundle_soundness`）<br>3) `z038` / `z123` / `z177` / `z206` 回帰試験通過 | 未解決作品への完全性主張禁止・本手順のみの余詰判定禁止 |
| **Stage 2G** | TT 緩和・双玉拡張 | 1) LB 共有は `depSet t ⊆ hist`（`depSet = []` のみ無条件）、UB 共有は `P_now ⊆ P_proof` 必須（`thm_69_*`）<br>2) 連続王手4回目ルール採用時は集合 `depSet` 単独緩和禁止<br>3) 双玉時は受方打ち歩詰め方針（`forbid` vs `allow`）の明示的仕様整合（`TASK68`） | `OPEN-01` / `THM-06` を証明済みとして扱うこと禁止 |

---

## 4. 残存義務の優先度付きランキング

| 優先度 | 義務 ID | 内容 | 理由・影響範囲 |
|---|---|---|---|
| **P0（最優先）** | `P2-5E590B6-01` | `manifest.json` 未追跡・`git archive` 再現性欠陥の修正（GMN-03/04 側） | Stage 2A/2B 正式受入の直接阻害要因 |
| **P0（最優先）** | `GMN-00-SATBOUND` | `SatBound` 案1および Stage 2A/2B の `GMN-00` 正式裁定 | 後続 Stage 2C〜2G の設計基準固定に必須 |
| **P1（高）** | `OBL-CERT-RUNTIME` | 検証器実行時の `depSet ⊆ hist`・`P_now ⊆ P_proof`・`¬IsMated` 強制の実装回帰試験 | `thm_69_*` の不健全共有を実装レベルで封じるため必須 |
| **P1（高）** | `OBL-68-DUAL-KING` | 双玉モード（`DUAL_KING`）における受方逆王手打ち歩詰めの KT / RT / Oracle 仕様統一 | 双玉問題での正当性・3者一致に直結（片玉は影響なし） |
| **P2（中）** | `OBL-62-SFEN-PARSER` | SFEN 文字列パーサ全体・盤面駒数上限（`TOTAL_PIECES`）検証の形式化 | 入口境界の強化 |
| **P3（低・長期）** | `OBL-IMPL-01` / `OPEN-01` | C++ AST 機械的検証および `Split-TT` 探索器全体の GHI 無欠性証明 | Fail-Closed 証明書検証器により健全性リスク自体は既に隔離済み |

---

## 5. `GMN-00` 裁定パッケージ（提出用サマリ）

1. **数学研究・形式監査の到達点**:
   - `formal/KageroPhase2.lean` は全 87 定理（`#print axioms` 監査済み 73 定理）・依存 DAG 閉路 0 件・`sorry` 0 件で閉包監査を完了した（TASK-66）。
   - C++ `5e590b6` 実装に対して、`ExactBoardKey`・駒コード・`STEP_MASK`/`SLIDE_MASK`・盤上移動/利き・成り・二歩/打ち禁の全有限領域網羅検証（181,440 利き検査含む）を完了した（TASK-67）。
   - 片玉打ち歩詰めの完全性を確定し、双玉の仕様差を分離した（TASK-68）。
   - GHI 緩和条件の敵対的検証により、安全再利用の境界と違反時の具体的 Lean 反例 2 件を確定した（TASK-69）。
2. **`GMN-00` へ求める正式裁定事項**:
   - **裁定1**: `SatBound` 案1（`BOUND_EXHAUSTED` 時の `¬IsMated` 強制 + `L < U` 境界）の正式採択。
   - **裁定2**: `P2-5E590B6-01` の GMN-03/04 修正および `git archive` 再現確認完了を条件とした Stage 2A/2B `HOLD` 解除判定。
   - **裁定3**: Stage 2G における双玉受方打ち歩詰め方針（`--def-uchifuzume forbid` 統一推奨）の決定。
