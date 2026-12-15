# TASK-31〜35 自動受入ゲート・無駄合アルゴリズム検証・作意試作検証・三者適合性最終補強報告書

- **作成日**: 2026-12-16
- **作成担当**: GMN-04（Phase 2 実装 独立受入監査責任者）
- **突合固定コミット**:
  - KT Stage 2B 本体: `9a94a0a1f67290c8f9051804ecf70bd788f19854`（`a53d178` と `src/proof/` 差分 0 であることを `git diff` 確認済み）
  - GMN-01 理論・Lean 4: `5e477e7`（`TASK46`〜`TASK50`）
  - GMN-02 独立オラクル: `2bdd1b1`（`TASK13`〜`TASK18`, `STAGE2B_CONFORMANCE_REPORT.md`, `MUDAAI_SAKUI_ORACLE_REPORT.md`）
  - GMN-03 相互運用監査: `a53d178`（`TASK19`〜`TASK22`）
  - RT (`rust-tsume`): `c3ead9d`
- **用語・認識論的分離規約**: 本書では **作意** のみを使用し、全項目を **`[実測済み]` / `[証明済み（抽象）]` / `[設計段階（未実測）]` / `[未発見・未証明]` / `[比較不能]`** に厳密分離する。最終裁定権は主任 GMN-00 に留保する。

---

## 1. TASK-31：5 受入ゲートの単一コマンド完全自動化 `[実測済み]`

### 1.1 実行コマンドおよび再現手順
`tests/adversarial/run_acceptance_gates.py` により、任意の固定コミット SHA を `git archive` で隔離展開し、作業ツリーの未コミット変更を一切混入させずに TASK-24 の全 5 受入ゲートを一括実行する。

```bash
python3 tests/adversarial/run_acceptance_gates.py \
  --repo /Users/ataka/kagero-tsume \
  --commit 9a94a0a \
  --out-dir /tmp/task31_gates_9a94a0a
```

- **出力成果物**: 各ゲートの生ログ（`gate_g_2a.log`, `gate_g_2b_nat.log`, `gate_g_2b_json.log`, `gate_g_2b_adv.log`, `gate_g_2b_mut.log`）、機械可読 JSON（`acceptance_report.json`）、終了コード（全 5 ゲート通過時のみ `0`、それ以外は `1`）。
- **既存欠陥修正後の 35 変異体再注入**: 修正コミットで `P2-01`・`2B-P2-01` が解消された際、`M12_SKIP_CORE_V1_EMPTY_HIST` と `M13_ALLOW_MISSING_HEADER_FIELDS` を再注入して 35/35 KILLED を判定する枠組みを `G-2B-MUT` へ組み込み済み。

### 1.2 固定コミット `9a94a0a` 上での単一コマンド一括実測結果

| ゲート | 判定 | 実測サマリー（判定一致 / 失敗理由一致を分離） | ブロッカー |
| --- | :---: | --- | --- |
| **`G-2A`** | **FAIL** | 独立 33 件：**PASS 18 / FAIL 15**（ASan/UBSan クリーン、`exit_code=1`） | `P2-01`, `P2-02`（3引数API）, `P3-01`, `P3-02` |
| **`G-2B-NAT`** | **FAIL** | 生 JSON 11 件（`NAT-01..09`, `NAT-BE-01/02`）：**判定一致 10/11・理由一致 10/11** | `NAT-03`（`2B-P2-01`: `VALID` 誤受理） |
| **`G-2B-JSON`** | **FAIL** | 厳格 JSON 69 件（ASan/UBSan クリーン）：**判定一致 68/69・理由一致 67/69** | `SJ-MISS-RS-defender_hand_mode`（`2B-P2-01`） |
| **`G-2B-ADV`** | **PASS** | 61 件（Confirmed 60 + Open 1）：**判定一致 61/61・理由一致 60/61**（Confirmed 60/60, Open 1/1） | `ADV-08D` のみ Step 3 先行理由差 |
| **`G-2B-MUT`** | **FAIL** | 35 変異体：**KILLED 33 / SURVIVED 0 / PREEXISTING 2 / UNVERIFIABLE 0** | 既存欠陥 2 件（`P2-01`, `2B-P2-01`） |
| **総合勧告** | **`REJECT`** | **`exit_code = 1`**（Stage 2A・2B とも REJECT 維持） | — |

---

## 2. TASK-32：真の無駄合非合流性の系統探索（GMN-01 `5e477e7`・GMN-02 `2bdd1b1` 突合）

GMN-01 `5e477e7`（`TASK46`：`thm_46_order_indep_futility_preservation`）および GMN-02 `2bdd1b1`（`MUDAAI_SAKUI_ORACLE_REPORT.md`）と突合し、9×9 実将棋における重点 5 類型の探索結果を整理する：

| 探索対象類型 | 実測・検証済み実例 | 非合流性 / 順序依存性の観測 | 認識論的分類 |
| --- | --- | --- | --- |
| **打合（複数同手数合駒）** | `CE-SHOGI-01` (`7bk/8p/9/7B1/7R1/9/9/9/9 b pl 1`, `explicit`)、`CE-SHOGI-02` (`remaining`) | 同時縮約で $3 \to 2$ 崩壊、逐次縮約で `{L*2b}` vs `{P*2b}` の順序依存（非合流）を確認。ただし非合駒保護兄弟が存在せず**真の無駄合ではない** | **`[実測済み]`**（ナイーブ局所保存の反例） |
| **移動合（Moving）** | `CE-MOVING-INTERP-03` (`7bk/6s1p/4B3s/9/6RR1/9/9/9/9 b - 1`, `5c4d`) | 保護兄弟（4手抵抗）が存在するため、`thm_46_order_indep_futility_preservation` により順序独立・唯一最大安全集合（`greatest=True`）を確認 | **`[実測済み]`**（順序独立領域の確認） |
| **中合（Intermediate）** | 遠隔王手筋上の非隣接合駒 | 単独で保護兄弟に支配される場合は順序独立；複数中合が互いに保護兄弟となる構図は `CE-SHOGI-01` と同型（真の無駄合ではない） | **`[未発見・未証明]`**（真の無駄合相互依存） |
| **連続合（Chained）** | 2 段以上合駒（1 段目縮約が 2 段目の兄弟抵抗 $B^{(p_1)}$ を変化させる構図） | 抽象モデル `ABS-02` では 2 段構造での貪欲極大 $\neq$ 最大要素数を実証済み。9×9 実将棋での真の無駄合連続合非合流実例は探索範囲内で未発見 | **`[未発見・未証明]`**（不存在の証明ではない） |
| **持駒枯渇・打ち歩詰め** | 攻方持駒増加による単調性（`thm_40_bridge_hand_dominance_pos`）は位置ゲームで逆転なし | 非単調逆転には玉方持駒枯渇・打ち歩詰め誘発・移動合利き変化のいずれかの結合が必須。9×9 実将棋での最小相互依存反例は有界探索で未発見 | **`[未発見・未証明]`**（不存在の証明ではない） |

> **厳格宣言**: 上記の「未発見」は有界探索の範囲内で構成に至っていないことを意味し、**9×9 実将棋における真の無駄合非合流反例の不存在証明ではない**。

---

## 3. TASK-33：無駄合縮約 4 アルゴリズムの敵対的検証・反例探索器 `[実測済み（抽象＋実将棋誘導グラフ）]`

`tests/adversarial/run_mudaai_algo_audit.py` により 4 アルゴリズムを比較し、GMN-01 `5e477e7`（`TASK46`）の数学契約に対する反例探索器を実測した。

### 3.1 4 アルゴリズム比較マトリクス

| アルゴリズム | 健全性（値保存） | 停止性 | 順序依存性（集合） | 極大性 | 最大要素数性 | 実測反例 |
| --- | :---: | :---: | :---: | :---: | :---: | --- |
| **1. 一括縮約（Batch）** | **不健全（破綻）** | 常に停止 | 順序非依存 | — | — | `ABS-01` (`simGame`), `SHOGI-CE-01`, `SHOGI-CE-02`（値 $2 \to 1$ / $3 \to 2$ 崩壊） |
| **2. 逐次再評価（Sequential）** | **健全（値保存）** | 常に停止（$\le |C|$ 回） | **順序依存** | **極大安全集合に到達** | **不成立（準最適あり）** | **`ABS-02`**（順方向でサイズ 1 の極大集合 `{eA}`、逆方向でサイズ 2 の最大要素数集合 `{eB, eC}`） |
| **3. 極大安全縮約（Maximal）** | **健全** | 有限空間で停止 | 複数極大元あり（一意でない） | 定義により成立 | **一般には不成立** | `ABS-02`（極大集合 `{eA}` サイズ 1 vs `{eB, eC}` サイズ 2） |
| **4. 最大要素数安全縮約（Max-Card）** | **健全** | 有限空間で停止（探索コスト大） | 複数最大要素数集合あり（一意でない） | 成立 | 定義により成立 | `ABS-01` / `SHOGI-CE-01`（サイズ 1 の解が 2 つ存在し非一意） |

### 3.2 新規構成反例 `ABS-02`（貪欲逐次再評価 vs 最大要素数安全縮約）
- **構造**: 玉方ルート `0 -> [1, 2]`、`1(atk) -> [10(mated)]`、`2(atk) -> [3(mated), 4(mated)]`、候補辺 $C = [(0,1), (2,3), (2,4)]$（基本値 `base = 2`）。
- **実測結果**: 順方向逐次再評価は `{(0,1)}`（サイズ **1**、極大安全集合だが最大要素数ではない）で停止する一方、逆方向は `{(2,3), (2,4)}`（サイズ **2**、最大要素数安全集合）へ到達する。これにより、**「逐次再評価は常に極大安全集合を与えるが、最大要素数安全集合とは一致しない」** ことが具体的に反証・実証された。

---

## 4. TASK-34：作意・完全性証明の独立試作検証（`F3-01..10`・`MF-01..10`）`[試作実測済み]`

`tests/adversarial/run_sakui_prototype_audit.py` により、独立試作検証器 `verify_sakui_bundle()` を実装し、全 10 ケース（`F3-01..10`）および全 10 変異体（`MF-01..10`）を実行した。

- **試作検証器実測結果**: **`F3 Prototype REF-PASS = 10 / 10` / `MF Mutants KILLED = 10 / 10 (100%)`**。
- **抽象モデルと実将棋モデルの厳密区別**:
  - **抽象モデル検証**: `F3-04`（GMN-01 `5e477e7` の 6 節点 `varCookGame`：`LEVEL_A_MAINLINE` は `VALID`、`LEVEL_B_FULL_WORK` は `INVALID / VARIATION_DEFECT` を再現）、`F3-09`（Layer 0 最短性のみで Layer 2 完全性主張）。
  - **実将棋構造モデル検証**: `F3-02`（`z206` 型の攻方同手数非限定）、`F3-03`（`CE-SHOGI-01` 型の最終手非限定）、`F3-05`（`SAKUI-LEFTOVER-01` 型の駒余り偽装）、`F3-06`（変同における `SelectRep` と $|\mathcal{S}(P_0)| = 1$ の混同 → `MF-06` KILLED）、`F3-07`（$\mathcal{S}(P_0) = \emptyset$ での代表捏造 → `MF-07` KILLED）、`F3-08`（`z038`/`CE-SHOGI-01` 型の無駄合除去前後手数差 $M^*$ vs $V_{p_k}$ 混同 → `MF-08` KILLED）、`F3-10`（Layer 2 欠陥の Layer 0 逆汚染防止 → `MF-10` KILLED）。
- **注記**: 本結果は GMN-04 独立試作検証器上での **`[試作実測済み（REF-PASS）]`** であり、KT 本体の Phase 3 実装に対する `IUT-PASS` ではない。

---

## 5. TASK-35：三者適合性体系の最終補強（GMN-01 `5e477e7`・GMN-02 `2bdd1b1`・GMN-03 `a53d178` 突合）

### 5.1 先行拒否による欠陥隠蔽（Early-Rejection Masking）の全ケース監査 `[実測済み]`

`NAT-03`（`2B-P2-01`）と同様の「別レイヤーの先行拒否によって本体欠陥が隠蔽される事象」を全データセット（`NAT` 11件 + `manifest.json` 61件 + 厳格 JSON 69件）および他エージェント報告と突合して全件監査した：

| 事象 ID | 発生箇所・対象ケース | 先行拒否した層 | 隠蔽された（または観測が歪んだ）欠陥・現象 | 対策（実施済み／推奨） |
| --- | --- | --- | --- | --- |
| **MASK-01** | **`NAT-03`**（GMN-03 `a53d178` 報告） | ノード層（`path_dependent` 欠落） | **`2B-P2-01`（`ruleset.defender_hand_mode` 暗黙補完）が完全隠蔽**され、`9a94a0a` が `NAT-03` を正当拒否しているように見えた | GMN-04 `9d7c354` で全 `NAT-01..07` に `path_dependent: false` を明示付与し、**単一欠陥隔離**を完了（`2B-P2-01` を露呈） |
| **MASK-02** | **`manifest.json` 49〜52 件**（旧スキーマ無加工投入時） | ヘッダ層（`claim_scope` / `defender_hand_mode` 欠落） | 下流の DAG・履歴・合法手検証に一切到達せず、見かけの判定一致（51/61）だけが高く出る（GMN-03 `a53d178` でも理由一致 9/61 と確認） | `G-2B-ADV` で最小ヘッダ射影（欠陥修復ゼロ）を行い、かつ `verdict_match` と `reason_match` を分離集計 |
| **MASK-03** | **`ADV-08D`**（`bound_plies = UINT32_MAX`） | ヘッダ Step 3（`d <= UINT32_MAX - 1`） | DAG 層の下界検証（`BOUND_VIOLATION`）に到達前に `MALFORMED_HEADER_OR_SFEN` で拒否され、`M08_SKIP_LB_CHECK` への検出寄与が消失（GMN-02 `2bdd1b1` でも確認） | `M08_SKIP_LB_CHECK` は `ADV-08C`（ヘッダ通過・DAG 層到達）で確実に KILLED 実証済み |
| **MASK-04** | **`ADV-11I`**（`bound_plies = -1`） | `MAX_FINITE` 上限検査 | `M07_ALLOW_NEGATIVE_BOUND` で `-1` が `UINT32_MAX` にラップされても `MAX_FINITE` 超過で別経路拒否され変異体が生存 | TASK-25 で **`ADV-11K`（`bound_plies: -3`）** を構築し、`INVALID -> VALID` の直接反転で KILLED 実証済み |
| **MASK-05** | **作業ツリー混入（GMN-02 `2bdd1b1` vs 固定コミット `a53d178`）** | 作業ツリー未コミット修正 | `git diff 9a94a0a a53d178 -- src/proof/` は空であるにもかかわらず、`2bdd1b1` が作業ツリーを参照したため `NAT-03` 8/8・`CORE_V1` 1/1 と報告され、固定コミット `a53d178` 上の `P2-01`・`2B-P2-01` が観測されなかった | TASK-31 の **`git archive <SHA>` 完全隔離ビルド**を全監査の必須標準とする |

### 5.2 比較不能（`INCOMPARABLE`）ケースの解消条件

| 比較不能カテゴリ | 現在の件数 | 比較不能の理由 | 明確な解消条件 |
| --- | ---: | --- | --- |
| **RT 側 `value_lower_bound` / `no_mate`** | 16 件（`common_semantics` 内） | RT 単体は `mate` 専用であり、下界・無界不詰みの DAG 検証器を持たない（GMN-01 `G-05`） | RT が `RT-T3`（`SatBound` 案 1 下界検証）および `no_mate` 閉戦略検証を実装するか、`tsume.cert.v1` 包絡型と `kagero.cert.v1` の共存ブリッジ（`RT-T5`）を完成させること |
| **Oracle 側 循環 DAG / 到達不能 / 不正 bound** | 6 件（`common_semantics` 内） | `oracle.cert.v1` は木形式であり循環・孤立島をスキーマ上表現不能 | 解消不要（表現上の構造差）。`oracle` 側の変換前拒否分類を維持し、合格率の分母には絶対に含めない |
| **`SatBound` 境界（`NAT-BE-01/02`）の GMN-02 隔離** | 2 件 | GMN-02 `2bdd1b1` は GMN-00 による正式裁定コミット未完了を理由に隔離 | GMN-00 が `SatBound` 案 1 を正本仕様へ正式凍結した時点で `INCOMPARABLE` を解除し適合集計へ編入 |

### 5.3 RT（`rust-tsume`）への改善提案：具体的回帰テスト・受入条件

GMN-03 `a53d178` の `RT-T1`〜`RT-T5` を、GMN-04 実測知見に基づく具体的回帰テストと定量受入条件へ落とし込む（RT 本体への改変は一切行わない）：

| RT タスク | 追加・具体化する回帰テスト群 | 定量受入条件 |
| --- | --- | --- |
| **`RT-T1`** | 16 組合せマトリクス（先後×単双玉×偶奇履歴、`NAT-09` 相当）＋ 大文字 `"B"`/`"W"` 拒否（`REG-P3-02` 相当） | 16/16 PASS、大文字手番 2/2 拒否、既存 `rust-tsume` テスト 100% PASS |
| **`RT-T2`** | `NAT-06`（未対応プロファイル → `UNKNOWN/UNSUPPORTED_PROFILE`）・`NAT-07`（未知バージョン最優先 → `UNKNOWN/UNSUPPORTED_FORMAT_VERSION`）・`CORE_V1` 非空履歴（`REG-P2-01`） | 判定一致 100% かつ失敗理由一致 100%（`UNKNOWN` を `INVALID` へ潰さないこと） |
| **`RT-T3`** | `NAT-BE-01`（`INVALID/INVALID_TERMINAL`）・`NAT-BE-02`（`VALID/NONE`）・`SAT-01..10`・`ADV-11K`（負数 bound 拒否） | 全件 100% PASS、飽和算術で `u32::MAX` が `Infinite` へ誤昇格しないこと |
| **`RT-T4`** | TASK-26 厳格 JSON 69 ケース相当（全必須 23 項目個別欠落・`null` 16件・型不一致 10件・重複キー 5階層・未知フィールド 5階層・暗黙補完禁止 `NAT-03`） | **判定一致 69/69・理由一致 69/69**（`#[serde(default)]` による `defender_hand_mode` 等の暗黙補完ゼロ） |
| **`RT-T5`** | `common_semantics` 35 件三者差分 ＋ `ADV-05A`（2 回再訪 vs `PathAudit` 4 回千日手）および `ADV-09C`（到達不能島）の契約明示テスト | KT / RT / Oracle 間の**数学的矛盾 0 件**、`INCOMPARABLE` の厳密分離、責務境界の文書・コード契約一致 |
