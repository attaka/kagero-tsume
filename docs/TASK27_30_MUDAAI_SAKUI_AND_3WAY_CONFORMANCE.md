# TASK-27〜30 実将棋無駄合非合流性・`mudaai.v1`・作意完全性・三者適合性体系報告書

- **作成日**: 2026-12-16
- **作成担当**: GMN-04（Phase 2 実装 独立受入監査責任者）
- **突合固定コミット**:
  - GMN-01 理論・Lean・実将棋反例: `87653cc`（`TASK36`〜`TASK40`）および `846f1f9`（`TASK27`〜`TASK30`）
  - GMN-02 独立オラクル: `ced965d`（`SPEC_ALIGNMENT_AUDIT.md`, `three_way_harness.py`, `cert_normalizer.py`）
  - GMN-03 相互運用監査: `a53d178`（`TASK19`〜`TASK22`）
  - KT Stage 2B: `9a94a0a` / RT: `c3ead9d`
- **用語・分類規約**: 本書では **作意** のみを使用する。すべての主張について **`[実測済み]` / `[証明済み（抽象）]` / `[設計段階（未実測）]` / `[未発見・未証明]` / `[比較不能]`** を厳密に区別する。

---

## 1. TASK-27：実将棋における無駄合非合流性の厳密分類と探索境界

GMN-01 `87653cc`（`TASK36_REAL_SHOGI_REDUCTION_COUNTEREXAMPLES.md`・`TASK37_MUDAAI_MATHEMATICAL_COMPLETENESS.md`）との突合により、無駄合非合流性に関する反例を **3 段階に厳密分離** する。

| 段階 | 対象モデル・具体局面 | ステータス | 識別できる現象 | 厳密な限界・注意点 |
| --- | --- | --- | --- | --- |
| **Level 1: 抽象反例** | `simGame` 4節点ゲーム（`formal/KageroPhase2.lean: thm_27_non_confluence`） | **`[証明済み（抽象）]`** | 個別安全縮約 $e_A, e_B$ の同時適用破綻・縮約辺集合の順序依存性 | 9×9 将棋の駒制約・合法手規則を含まない抽象ゲーム |
| **Level 2: 9×9 実将棋・局所価値保存の同時適用破綻反例** | **`CE-SHOGI-01`** (`7bk/8p/9/7B1/7R1/9/9/9/9 b pl 1`, `explicit`) および **`CE-SHOGI-02`** (`... b - 1`, `remaining`) | **`[実測済み]`**（GMN-01 `tsume_oracle` 確認・GMN-04 突合済み） | `2d3c+` 後の玉方節点 $u_B$ において `L*2b` 単独縮約・`P*2b` 単独縮約はいずれもルート値 $3$ を保存するが、**同時適用 `{L*2b, P*2b}` で値が $3 \to 2$ へ破綻**。逐次再評価では順序 `["L*2b","P*2b"]` で `{L*2b}` のみ、逆順で `{P*2b}` のみが縮約され、**最終縮約辺集合が順序依存**（ただし値 $V_{p_k}$ は `thm_34_order_independent_sakui_cert` により $3$ で不変） | **重要警告（GMN-01 `TASK36 §3` と合意）**: `u_B` には玉の逃げ道等の非合駒抵抗が存在しないため、`L*2b`/`P*2b` 自体は**詰将棋上の真の無駄合ではない**（最長抵抗そのもの）。ナイーブな局所価値保存判定の同時適用バグを突く構造反例として位置づける |
| **Level 3: 9×9 実将棋・真の無駄合（強兄弟支配＋移動合/連続合/持駒枯渇・打ち歩詰め相互作用）非合流反例** | 玉方節点に非合駒の独立抵抗 $w_0$ が存在し、かつ 2 つの真の無駄合候補 $e_A, e_B$ が単独では $w_0$ に支配されるが同時除去・移動合の利き変化・持駒消費により破綻する 9×9 合法局面 | **`[未発見・未証明]`**（探索境界外・非存在の証明ではない） | 真の詰将棋的無駄合同士の相互依存による非合流性 | 持駒優越単調性（`thm_40_bridge_hand_dominance_pos`）により純粋位置ゲーム＋単調増加持駒では非単調逆転が生じないため、反例構成には**移動合の盤面変化・玉方持駒枯渇・打ち歩詰め誘発・履歴依存**のいずれかの結合が必須となる |

---

## 2. TASK-28：`mudaai.v1` 敵対的適合性仕様（12 ケース・10 変異体）

GMN-01 `846f1f9`（`TASK28`）および `87653cc`（`TASK36`/`TASK37`）に基づき、移動合・中合・連続合・候補間相互依存・削除順序依存・誤った無駄合認定を網羅する独立敵対的ケース群 `F2-01..12` と変異体群 `MM-01..10` を確定する（すべて **`[設計段階（未実測）]`** であり、Phase 3 実装受領後に実測化する）。

### 2.1 `mudaai.v1` 敵対的テストケース仕様（`F2-01`〜`F2-12`）

| Case ID | ステータス | 対象現象 | 敵対的入力構造 | 期待判定 |
| --- | --- | --- | --- | --- |
| `F2-01` | 設計段階（未実測） | 同時適用（抽象 `simGame`） | `e_A, e_B` を同一 `step_index=0` で同時縮約 | `INVALID (CONCURRENT_REDUCTION_FORBIDDEN)` |
| `F2-02` | 設計段階（未実測） | 同時適用（実将棋 `CE-SHOGI-01`） | `2d3c+` 後の `L*2b` と `P*2b` を再評価なしで同時コスト 0 化し値 $3 \to 2$ を主張 | `INVALID (CONCURRENT_REDUCTION_FORBIDDEN)` |
| `F2-03` | 設計段階（未実測） | 再評価省略 | `G -> G_1`（`L*2b` 縮約）後、$G_0$ 時点の `futility_witness` で `P*2b` を連続縮約 | `INVALID (STALE_FUTILITY_WITNESS)` |
| `F2-04` | 設計段階（未実測） | 削除順序依存・順序偽装 | `reduction_order` を逆転させ、未縮約状態を前提としない witness を参照 | `INVALID (INVALID_REDUCTION_ORDER)` |
| `F2-05` | 設計段階（未実測） | 陳腐化 witness の DAG 共有 | `step_index=0` の witness ノードを `step_index=2` へ共有（`path_dependent` 偽装併用） | `INVALID (STALE_FUTILITY_WITNESS)` |
| `F2-06` | 設計段階（未実測） | **移動合（Moving）** | 盤上駒の移動合により移動元が空いて玉の逃げ道が開くのに、打合と同一視して `Futile` 認定 | `INVALID (INVALID_MOVING_INTERPOSITION_WITNESS)` |
| `F2-07` | 設計段階（未実測） | **中合（Intermediate）** | 玉に隣接しない遠隔王手筋上の中合（攻方が取ると王手筋・詰み手順が変わる）を無検証で `Futile` 認定 | `INVALID (INVALID_INTERMEDIATE_INTERPOSITION)` |
| `F2-08` | 設計段階（未実測） | **連続合（Chained）** | 2段連続合において1段目縮約後の兄弟抵抗 $B^{(p_1)}$ 再計算を省略し2段目を不健全縮約 | `INVALID (CHAINED_REEVAL_OMITTED)` |
| `F2-09` | 設計段階（未実測） | **誤った無駄合認定（非合駒支配なし）** | `CE-SHOGI-01` の `L*2b`（最長抵抗そのもの）に対し、真の無駄合フラグ `tsume_mudaai: true` を付与 | `INVALID (FALSE_MUDAAI_CLASSIFICATION)` |
| `F2-10` | 設計段階（未実測） | **誤った無駄合認定（打ち歩詰め誘発）** | 攻方の取り切り後に打ち歩詰め制約で手数伸長/不詰み化する合駒を `Futile` と偽装 | `INVALID (UCHIFUZUME_INTERPOSITION_NON_FUTILE)` |
| `F2-11` | 設計段階（未実測） | 3値混同（`Unknown -> Futile`） | 探索予算打ち切りの `Unknown` 辺を `Futile` に丸めて縮約 | `INVALID (UNKNOWN_TREATED_AS_FUTILE)` |
| `F2-12` | 設計段階（未実測） | `edge_cost` 偽装 | 捕捉後の実手数コストと不整合な `edge_cost` を申告し `PriceWins` 条件を偽装 | `INVALID (INVALID_EDGE_COST)` |

### 2.2 `mudaai.v1` 変異体仕様（`MM-01`〜`MM-10`・設計段階）

| Mutant ID | 注入欠陥 | 識別ケース |
| --- | --- | --- |
| `MM-01` | 同一 `step_index` での複数辺同時縮約を許可 | `F2-01`, `F2-02` |
| `MM-02` | ステップ $k$ の `futility_witness` を原グラフ $G_0$ 上で評価（再評価省略） | `F2-03` |
| `MM-03` | `reduction_order` の順序・非循環検査を省略 | `F2-04` |
| `MM-04` | 異なる `step_index` 間での witness ノード再利用を許可 | `F2-05` |
| `MM-05` | 移動合の盤面変化（移動元空き・利き変化）を再評価せず打合扱いで省略 | `F2-06` |
| `MM-06` | 中合の遠隔王手遮断・取り切り後変化検証を省略 | `F2-07` |
| `MM-07` | 連続合（2段以上）の `ChainPreserves` 逐次兄弟抵抗更新を省略 | `F2-08` |
| `MM-08` | 強兄弟支配（非合駒抵抗）未確認のまま真の無駄合認定を許可 | `F2-09`, `F2-10` |
| `MM-09` | 3値（`Futile`/`NonFutile`/`Unknown`）の `Unknown` を `Futile` と同一視 | `F2-11` |
| `MM-10` | `edge_cost` と実手数差の整合性検査を省略 | `F2-12` |

---

## 3. TASK-29：作意・完全性証明の敵対的検証（10 ケース・10 変異体）

GMN-01 `87653cc`（`TASK38_SAKUI_SET_AND_REPRESENTATIVE.md`）と整合させ、以下 7 軸を独立検査対象として固定する（すべて **`[設計段階（未実測）]`**）：
① 作意集合 $\mathcal{S}(P_0)$、② 代表手順 $\text{SelectRep}(\mathcal{S}(P_0))$、③ 途中余詰、④ 変化別詰・変化同手数（変同）、⑤ 攻方非限定（最終手非限定含む）、⑥ 駒余り（本線 vs 変化）、⑦ **無駄合除去前後の手数差（$M^*(P_0)$ vs $V_{p_k}(P_0)$ vs 作意手数）**。

### 3.1 `F3-*` 敵対的テストケース仕様（`F3-01`〜`F3-10`）

| Case ID | ステータス | 検証軸 | 敵対的入力（要約） | 期待判定 |
| --- | --- | --- | --- | --- |
| `F3-01` | 設計段階 | 途中余詰 | ルート $P_0$ のみ `CookFreeAt` 下界を添付し、中間攻方節点 $P_2$ の別王手詰みを未検証 | `INVALID (MISSING_MIDLINE_COOK_PROOF)` |
| `F3-02` | 設計段階 | 同手数攻方非限定 | 代替王手に $d = U - 1$ の下界のみ添付し、同手数 $U$ の別詰みを「厳密無余詰」と主張 | `INVALID (INSUFFICIENT_COOK_LOWER_BOUND)` |
| `F3-03` | 設計段階 | 最終手非限定 | 最終手 $P_{U-1}$ で成/不成・別駒打ちが同手数詰みなのに完全限定と主張 | `INVALID (FINAL_MOVE_NON_UNIQUE)` |
| `F3-04` | 設計段階 | 変化別詰・変化長手数 | 玉方変化分岐内の複数詰み筋を本線余詰と混同、または変化手数 $> U$・変化駒余りをレベル B で隠蔽 | レベル A 許容 / レベル B `INVALID (VARIATION_DEFECT)` |
| `F3-05` | 設計段階 | 駒余り偽装 | 本線末端 $P_{\text{mated}}$ に攻方持駒が残存するのに `no_leftover_pieces: true` を主張 | `INVALID (LEFTOVER_PIECES_PRESENT)` |
| **`F3-06`** | 設計段階 | **代表手順決定 vs 作意一意性の混同（変同）** | 玉方変同（$|\text{MaxRes}| = 2$, $|\mathcal{S}(P_0)| = 2$）で USI 辞書順最小の代表手順 $\hat{\pi} = \text{SelectRep}(\mathcal{S})$ を出力しつつ `unique_sakui_proven: true` を主張 | **`INVALID (REPRESENTATIVE_CONFLATED_WITH_UNIQUENESS)`** |
| **`F3-07`** | 設計段階 | **空作意集合での代表捏造** | 全最短手順に駒余りまたは余詰があり $\mathcal{S}(P_0) = \emptyset$ なのに、`SakuiStatus::DEFECTIVE` を返さず代表手順を捏造して適格主張 | **`INVALID (EMPTY_SAKUI_SET_FABRICATED_REP)`** |
| **`F3-08`** | 設計段階 | **無駄合除去前後の手数差混同** | 通常詰手数 $M^*(P_0)$・縮約ゲーム値 $V_{p_k}(P_0)$・作意手数が異なる（または同時誤縮約で $V_{p_k} < M^*$）のに、縮約値を $M^*(P_0)$ として Layer 0 `value_upper_bound` に流用 | **`INVALID (PLY_METRIC_CONFLATION)`** |
| `F3-09` | 設計段階 | 階層混同（L0 → L2） | Layer 0 最短性（`value_upper_bound` + `value_lower_bound`）のみで Layer 2 完全性フラグを付与 | `INVALID (LAYER_CONFLATION)` |
| `F3-10` | 設計段階 | 階層混同（L2 → L0） | 駒余り・非限定ありの合法詰み証明書を Layer 0 検証器へ入力（逆検証） | Layer 0 **`VALID`** / Layer 2 不完全分類 |

### 3.2 `MF-*` 変異体仕様（`MF-01`〜`MF-10`・設計段階）

| Mutant ID | 注入欠陥（Layer 2 検証器バグ想定） | 識別ケース |
| --- | --- | --- |
| `MF-01` | 無余詰検査をルート $P_0$ のみに限定し中間攻方節点 $P_{2i}$ をスキップ | `F3-01` |
| `MF-02` | 余詰排除下界の閾値を $U$ ではなく $U - 1$ で受理 | `F3-02` |
| `MF-03` | 最終手 $P_{U-1}$ の成/不成・別駒打ち代替を無余詰検査から除外 | `F3-03` |
| `MF-04` | 変化別詰・変化長手数・変化駒余りのレベル A/B 分離を破壊 | `F3-04` |
| `MF-05` | 末端局面の攻方持駒残数チェック（$\sum \text{Hand}_{\text{atk}} = 0$）を省略 | `F3-05` |
| **`MF-06`** | **`SelectRep(S)` が決定論的に1本返せることをもって `unique_sakui_proven = true` と誤認定** | **`F3-06`** |
| **`MF-07`** | **$\mathcal{S}(P_0) = \emptyset$ 時に `DEFECTIVE` を返さず最短詰み1本を代表作意として返却** | **`F3-07`** |
| **`MF-08`** | **無駄合除去後の縮約値と通常詰手数 $M^*(P_0)$ を同一視して比較** | **`F3-08`** |
| `MF-09` | 最短性証明のみで無余詰・完全作フラグを自動付与 | `F3-09` |
| `MF-10` | Layer 2 の駒余り・非限定条件を Layer 0 詰み検証へ混入し合法詰みを拒否 | `F3-10` |

---

## 4. TASK-30：KT／RT／Oracle 共通適合性体系の強化と RT 改善提案更新

### 4.1 GMN-02（`ced965d`）・GMN-03（`a53d178`）・GMN-04（`9d7c354`）三者突合結果

| 検証項目 / ケース | KT (`9a94a0a`) | RT (`c3ead9d`) | GMN-02 Oracle (`ced965d`) | 厳密分類（4区分） | 突合所見 |
| --- | --- | --- | --- | --- | --- |
| `common_semantics` 35件（基本一致群） | **35/35** (`IUT-PASS`) | **17/19** (`IUT-PASS`) | **28/29** (`ORACLE-AGREE`) | 一致 | 数学的矛盾 **0 件** |
| **`BASE-03`** | `VALID`（$2 \ge 1$ 過剰下界許容） | `INCOMPARABLE`（`mate` 専用） | `INVALID`（`plies_left==0` 必須） | **表現差** | `oracle.cert.v1` の木形式スキーマ制約。KT/Oracle 間の数学的矛盾ではない |
| **`ADV-05A`** | `INVALID (HISTORY_REVISIT)` | `VALID`（単体・`PathAudit` とも） | `INVALID` | **責務境界** | KT は 2 回再訪禁止、RT 単体は位置のみ、`tsume-lab` `PathAudit` は 4 回千日手のみ検出 |
| **`ADV-09C`** | `INVALID (UNREACHABLE_NODE)` | `VALID`（`root` 走査のみ） | `INCOMPARABLE`（変換前拒否） | **責務境界** | RT は到達可能部分木のみ検査し孤立島を無視 |
| **`NAT-01` vs `NAT-03`（GMN-03 `a53d178` との突合解消）** | `NAT-01`: `be82218` 版では `INVALID`（`path_dependent` 欠落）、`9d7c354` 版では `VALID`。**`NAT-03`（`path_dependent` 付与後）は `VALID` 誤受理** | 未実装（`RT-T4` 対象） | `kagero.cert.v1` アダプタ未接続（凍結後予定） | **`NAT-01`＝仕様裁定待ち（`2B-01`）／`NAT-03`＝KT 実装欠陥（`2B-P2-01`）** | GMN-03 `a53d178` は `be82218` 版の `NAT-03`（`path_dependent` 未記載）で実測したためノード層で先に拒否され `2B-P2-01` が隠蔽されていた。GMN-04 が `path_dependent` を隔離したことで **`2B-P2-01`（`defender_hand_mode` 暗黙補完）** が露呈した |
| 下界/不詰み 16件（RT）・循環/到達不能/不正bound 6件（Oracle） | 評価可能 | **`INCOMPARABLE` (16件)** | **`INCOMPARABLE` (6件)** | **比較不能** | 合格率の分母に一切混入させない |

> **GMN-02 `ced965d` での進捗確認**: `ced965d` は `cert_normalizer.py`（`oracle.cert.v1 -> positional.nomate.v1`、G5 152件全件通過、`N01..N07` 改竄全拒否）および `three_way_harness.py` を完備し、打ち歩詰め再帰の停止性を数値深度上限撤去＋持駒歩数単調減少で証明した。凍結仕様確定後、GMN-04 の `kagero_to_oracle_bridge.py` と `three_way_harness.py` を接続することで `no_mate` の三者検証カバレッジが拡張可能になる。

### 4.2 RT（`rust-tsume`）への改善提案更新（GMN-03 `RT-T1..T5` への補強）

GMN-03 `a53d178`（`TASK22_RT_HANDOFF_REINFORCEMENT.md`）の `RT-T1`〜`RT-T5` に対し、GMN-04 の TASK-24〜26 実測教訓から以下の 3 点を補強提案する（RT 本体への直接改変は行わない）：

1. **`RT-T4` 補強（暗黙既定値の完全禁止・`2B-P2-01` 教訓）**:
   - Rust `serde` 実装時に `#[serde(default)]` を `defender_hand_mode` 等の必須ヘッダ項目へ安易に付与しないこと。`#[serde(deny_unknown_fields)]` と組み合わせ、TASK-26 相当の **全必須フィールド個別欠落・`null`・重複キー（カスタムデシリアライザで拒否）** を受入ゲートへ組み込むこと。
2. **`RT-T5` 補強（到達不能ノード検査と `PathAudit` 契約の明文化）**:
   - `verify_proof_dag_strict` が `root` 到達可能部分木のみ走査する現行仕様（`ADV-09C`）と、`tsume-lab` `PathAudit::check_paths` の 4 回千日手閾値（`ADV-05A` 2 回再訪許容）を、相互運用ドキュメント上で「責務境界」として明示宣言し、将来 `kagero.cert.v1` 準拠モードを提供する場合は 2 回再訪検査・全ノード到達可能性検査をオプションではなく明示プロファイルで切替えること。
3. **`RT-T3` 補強（`SatBound` 境界・負数ラップ防止）**:
   - Rust の `u32` 型システムにより `M07_ALLOW_NEGATIVE_BOUND` 相当の符号ラップは構造的に防ぎやすいが、`SatBound::MAX_FINITE = u32::MAX - 1` と `bound_plies: 0` の許容境界を `NAT-BE-01/02` と合わせて単体テスト固定すること。
