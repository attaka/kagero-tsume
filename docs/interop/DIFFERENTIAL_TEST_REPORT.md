# 三者間差分検証レポート（DIFFERENTIAL_TEST_REPORT）

- **作成担当**: GMN-00（主任開発・仕様管理・統合管理）
- **比較対象（三者）**:
  1. **Kagero-Tsume**: `/Users/ataka/kagero-tsume`（`main` @ `f986517`、探索器 `kagero_tsume`）
  2. **GMN-02 独立参照オラクル**: `/Users/ataka/kagero-tsume-oracle/oracle/`（`feat/independent-oracle` @ `225e241`、`tsume_oracle`）
  3. **RT（rust-tsume）**: `/Users/ataka/rust-tsume/rust-tsume`（`c3ead9d`、GMN-03 調査・実コード突合）
- **制約遵守**: 両リポジトリの `src/` は一切変更せず、RT（`c3ead9d`）にはビルド済み CLI バイナリが存在しないため、**Kagero vs GMN-02 は実機実行済み**、**対 RT は実コード・GMN-03 テストベクタ（`TV-01`〜`TV-14`）による静的・仕様突合済み（自動 3 者 CLI 実行 `INTEROP-01` 本番は未実施）**として厳格に区別する。

---

## 1. 実行サマリと認識論的区分

| 検証スイート | 対象系 | 実行規模・件数 | 結果 | 認識論的区分 |
| --- | --- | --- | --- | --- |
| GMN-02 単体・サニタイザ | `tsume_oracle` (`225e241`) | `O01`〜`O14`（Release & ASan+UBSan） | **14/14 PASS**（警告・エラー 0） | `[IMPL-VERIFIED]` |
| GMN-02 キュレーション | `tsume_oracle` (`225e241`) | 32 局面 | **32/32 PASS** | `[TEST-BOUNDED]` |
| GMN-02 3×3 隅網羅探索 | `tsume_oracle` (`225e241`) | 250 原候補 → **242** 有効 SFEN（`d=1`: 18.27ms, `d=3`: 264.46ms） | `MATE_1=75, MATE_3=9, BOUNDED_NO_MATE=132, UNBOUNDED_NO_MATE=26, UNKNOWN=0`, PV 84/84 PASS, 境界違反 0 | `[TEST-BOUNDED]` |
| **Kagero vs GMN-02 既設差分** | `f986517` vs `225e241` | **99 局面 × 4 モード ＝ 396 実行**（`1T_default`, `1T_shortest`, `4T_shortest`, `1T_no_staged_inter`） | **396/396 判定一致**（`184` MATE / `212` NO_MATE）、PV 184/184 検証済、誤詰み 0、誤不詰み 0、最短手数不一致 0 | `[TEST-BOUNDED]` |
| **Kagero vs GMN-02 監査実測** | `f986517` vs `225e241` | **12 境界・敵対ケース**（`BASE-01/02`, `ADV-01A`, `ADV-02A..D`, `PH_MATE`, `PH_NOMATE`, `TV-02`, `TV-05`, `TV-06_dual`, `ADV-06C`） | 12 核心ケースで判定 100% 一致；`ADV-06C` で Kagero 劣勢持駒カット（`NO_MATE`, `loop_cuts=50`）と純粋 `ExactBoardKey`（`UNKNOWN` at `2,000,000` nodes）の機構差を実測確認 | `[IMPL-VERIFIED]` |
| **対 RT 三者自動 CLI 差分（`INTEROP-01`）** | `f986517` vs `225e241` vs `c3ead9d` | `TV-01`〜`TV-14`＋境界局面 | **未実施**（RT `c3ead9d` に CLI バイナリ未生成、`src/` 変更禁止制約下のためコード・仕様突合のみ実施） | `[UNPROVEN]` |

---

## 2. 7 項目の段階的三者比較結果

### 2.1 局面正規化と持駒補完
- **Kagero (`f986517`) & GMN-02 (`225e241`)**: 標準 40 枚構成に対し残余駒を自動補完する `remaining` 方式で一致（396 実行で不一致 0）。ただし `dual_king` 時（例: `TV-06`）の残余駒分配については、Kagero 実装上は `remaining`（玉方へ残余付与）だが、`PROOF_MODEL.md` §1.1 では `PRE-03a` / `PRE-03b` の明文化が未確定（`BLK-03`）。
- **RT (`c3ead9d`)**: `explicit`（SFEN 明記駒のみ）と `remaining` をプロファイル設定で切り替え可能。`TV-08`（`6lkl/9/9/9/9/9/9/9/7R1 b - 1`）では、`explicit` なら 1 手詰み `VALID`、`remaining` なら合駒可能で `INVALID` となるため、`core.v1` は **`single_king` + `remaining` のみ**に限定し、`explicit` は `UNKNOWN (UNSUPPORTED_PROFILE)` と裁定（`BLK-03`）。

### 2.2 攻方・玉方の合法手集合
- **Kagero vs GMN-02**: 396 実行および `PH_MATE`（`6lkl/9/6P1P/6R2/9/llnnnnsss/+p+p+p+p+p+p+p+p+p/+p+p+p+p+p+p3/rbbggggs1 b P 1`）の実測で完全一致。`PH_MATE` に対し `tsume_oracle --list-moves` は `["1c1b+","3c3b+","3d2d","P*2b"]`（王手 4 手）を返し、Kagero も `MATE 1`（`3d2d`）を返却。
- **RT (`c3ead9d`)**: 一般合法手・ピン・打ち歩詰め・遠隔合駒の境界（`ADV-01A`〜`ADV-01E`, `TV-07`）を含む自動 CLI 差分は未実行（`[UNPROVEN]`、`H-2`）。GMN-03 調査では、`core.v1` の `single_king`・`none_base_model`（無駄合なし）・`uchifuzume: forbidden` 上で数学モデル $\mathcal{M}_0$ と同一と分析されている。

### 2.3 着手後の局面および持駒
- **Kagero vs GMN-02**: 成り・不成、駒取りによる持駒加算（成駒の生駒還元）を含め 396 実行および 3×3 隅網羅 242 局面で不一致 0。
- **不使用持駒の扱い（`G-2` / `ADV-07A` / `ADV-07B`）**: `PH_MATE`（`b P 1`）と `PH_NOMATE`（`b - 1`）は盤面同一だが先手歩 1 枚の有無が後手合駒 `P*2b` の可否を反転させる（GMN-02・Kagero 双方で確認：`PH_MATE`=`MATE 1`、`PH_NOMATE`=`NO_MATE`）。証明駒・反証駒で不使用持駒を勝手に省略してはならない。

### 2.4 王手・詰み・打ち歩詰め判定
- **Kagero vs GMN-02**: `TV-07`（`7kl/9/7G1/9/9/9/9/9/9 b P 1`）および `ADV-01A`〜`ADV-01D` において、打ち歩詰め（`P*2b`）を非合法手として除外し、1 回目の「突き歩詰め」やピンによる自玉王手放置回避不能を正しく識別。
- **RT (`c3ead9d`)**: `TV-07` で `INVALID (ILLEGAL_MOVE)` を返す設計が一致。ただし双玉時の玉方打ち歩詰め（`S5`）は `core.v1` 範囲外として隔離済み。

### 2.5 履歴付き状態遷移
- **Kagero (`f986517`)**: `DfPnSolver` は連続王手千日手チェックに加え、`hand_ge(anc.black_hand, pos.hand[BLACK])` による**劣勢持駒ループカット**を実行する。`ADV-06C`（`7k1/9/9/8R/9/9/9/9/9 b G 1`）実測では Kagero が `NO_MATE`（`nodes=1079, loop_cuts=50`）を返した一方、純粋 `ExactBoardKey` 判定の `tsume_oracle --max-plies 9` は 2,000,000 ノード上限で `UNKNOWN`（`rep_leaves=570`）となった。これは `CNT-01`（ルート不詰みの健全性は保たれるが、`PROOF_MODEL.md` の `REPETITION` 葉としては表現不能）を裏付けるため、`BLK-04` として抽出時 `UNKNOWN` 降格を義務化した。
- **RT (`c3ead9d`)**: `proof.rs`（位置ゲーム：迂回ループ許容）と `proof_history.rs`（`ContractA`: ply 0 除外 vs `ContractB`: 全先祖再訪問禁止）の 2 系統を実装済み（`[IMPL-VERIFIED]`）。`TV-09` で両契約の境界が逆転することを確認済み（`BLK-02`）。

### 2.6 有界詰み・有界不詰み
- **Kagero vs GMN-02**: 396 実行および `ADV-02A`〜`ADV-02D`・`TV-02`・`TV-05` で境界矛盾 0（`BOUNDED_NO_MATE` 132 件、`UNBOUNDED_NO_MATE` 26 件）。
- **飽和算術と空 `ATTACK_ALL`（`G-4` / `BLK-05`）**: `ADV-08D`（`proven_lb` オーバーフロー）および `ADV-03C`（空 `ATTACK_ALL` と `no_checks` 混同）は仕様文言の精密化により検証器側で拒否する方針を確定。

### 2.7 最短強制詰み手数
- **Kagero vs GMN-02**: `1T_shortest` / `4T_shortest` 間で最短手数不一致 0 件。`TV-02` / `TV-03`（`6lkl/r8/6GP1/9/9/9/9/9/9 b G 1`）で `MATE 3`（$L^*=3$）一致。
- **1T / 4T での別証人選択（`G-5` / `SOL-11`）**: `T06`（`6skl/9/7S1/9/7R1/9/9/9/9 b G 1`）において Kagero 1T は `surplus=YES (r=1)`、4T は `surplus=NO (r=0)` の別証人 DAG を出力。どちらも手数上界・最短性には違反しないが、証明書検証器は探索器がどの証人を選んでも個別に `VALID` 判定できる必要がある。

---

## 3. 残存差分検証計画（`INTEROP-01` 次期ステップ）

`src/` 変更および RT バイナリビルド解禁後、以下を優先順で実行する：
1. RT 側（`c3ead9d` 基準の検証ハーネス）で `TV-01`〜`TV-14` および `ADV-01A`〜`01E`（合法手集合・ピン・打ち歩詰め・遠隔合駒）を CLI 出力化し、Kagero `f986517` および GMN-02 `225e241` との **三者自動合法手差分** を完了する（`H-2` の解消）。
2. `2G` 統合ゲートにて、`CertificateExtractor` による `ADV-06C`（劣勢持駒カット）の `UNKNOWN` 降格および `T06` 1T/4T 両証人の独立検証通過を実測確認する。
