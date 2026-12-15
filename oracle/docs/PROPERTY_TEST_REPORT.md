# 拡張性質ベース検証報告書 (`PROPERTY_TEST_REPORT.md`)

- **実行スクリプト**: `oracle/tests/property_tests.py`
- **実測結果JSON**: `oracle/results/property_tests.json`
- **固定乱数シード**: `SEED = 20261215`（完全再現可能）
- **認識論的分類**: すべての性質検証結果は有限標本空間での実測確認であるため `EMPIRICALLY_VERIFIED` として分類し、一般証明との境界を明示する。

---

## 1. 数学的性質とテストスイートの対応関係

| 性質 ID | 数学的性質・検証対象 | テスト手法 | 実測件数・範囲 | 違反数 | 分類 |
|---|---|---|---|---:|---|
| **P1** | 合法局面空間の多様性被覆（単玉・双玉・成駒・持駒組合せ） | 固定シード合法局面生成器＋厳格 SFEN 検証 | 500 局面（単玉 400 / 双玉 100 / 成駒含 410 / 攻方持駒有 461） | 0 | `EMPIRICALLY_VERIFIED` |
| **P2** | 合法手生成器の第三者実装突合（規則独立性） | C++ `tsume_oracle --list-moves` vs 純 Python `independent_shogi.py` の厳密集合一致 | 計 700 局面（攻方王手 500 ＋玉方応手 200） | **0** | `EMPIRICALLY_VERIFIED` |
| **P3** | 重点難所規則の正確性（移動合・中合・打ち歩詰め・反復・双玉ピン） | 専用エッジケース 9 局面で合法手集合＋判定値＋独立証明書を三重検証 | 9/9 局面 PASS（証明書 9/9 PASS） | **0** | `EMPIRICALLY_VERIFIED` |
| **P4** | 有界探索の深度単調性および不正昇格不在 | 120 局面 × 深度 $d \in \{0, 1, 2, 3\}$（480 探索・360 隣接遷移） | 360 遷移すべて単調性充足 | **0** | `EMPIRICALLY_VERIFIED` |
| **P5** | 攻方持駒優越単調性（$H_1 \le H_2 \implies \text{Mate}(H_1, d) \Rightarrow \text{Mate}(H_2, d) \land \text{plies}(H_2) \le \text{plies}(H_1)$） | 詰み局面プール 38 局面 × 3 ポリシー組合せ（`remaining/exact`, `explicit/exact`, `remaining/inferior_hand`） | 102 ペア比較 | **0** | `EMPIRICALLY_VERIFIED`（一般証明は `CONJECTURE`/`UNPROVEN`） |
| **P6** | `UNKNOWN` および資源制限（`max_nodes`, `max_ms`）の健全性 | 40 局面 × `max_nodes` $\in \{1,2,5,10,25,100,1000\}$ ＋ `max_ms=1`（320 実行） | `UNKNOWN` 207 件（`NONE` 確認）、非 `UNKNOWN` 113 件（全件 ground truth 一致・証明書検証 PASS） | **0** | `EMPIRICALLY_VERIFIED` |
| **P7** | 大規模ゼロトラスト証明木検証（3 種別網羅） | ランダム 150 局面（`max_plies=3`）で `--emit-cert` $\to$ `cert_checker.py` | 150/150 PASS（`BOUNDED_NO_MATE_PROOF` 103 / `UNBOUNDED_NO_MATE_PROOF` 38 / `MATE_PROOF` 9） | **0** | `EMPIRICALLY_VERIFIED` |

---

## 2. 各性質の詳細実測結果

### 2.1 P1・P2：合法局面生成と独立第三者合法手生成器の突合
- **生成条件**: 玉周辺（チェビシェフ距離 $\le 3$）へ生駒・成駒（`+P..+R`）を混在配置し、20% を双玉、80% を単玉として厳格 SFEN 検証を通過した 500 局面を生成。
- **突合方法**: 構造的に完全独立した純 Python 規則エンジン（`oracle/verifier/independent_shogi.py`：1-indexed 疎辞書＋ステップ／レイ表）と C++ オラクル（0-indexed 固定配列＋`switch` 幾何判定）の生成手集合を、攻方 500 局面（王手生成）＋派生玉方 200 局面（王手回避：玉移動・駒取り・移動合・打ち合駒・両王手・ピン）の計 **700 局面** で全件比較。
- **結果**: **700/700 局面で完全一致（不一致 0 件）**。

### 2.2 P3：移動合・中合・打ち歩詰め・反復・双玉ピンの重点検証（9/9 PASS）

| ID | カテゴリ | SFEN | ポリシー／条件 | 判定値 | 証明書種別 | 独立検査 |
|---|---|---|---|---|---|---|
| `E01` | 移動合 | `3lkl3/3p1p3/3g5/9/9/9/9/9/3R5 b - 1` | `explicit`, $d=1$ | `BOUNDED_NO_MATE` | `BOUNDED_NO_MATE_PROOF` | PASS |
| `E02` | 中合（対照） | `3lkl3/3p1p3/9/9/3R5/9/9/9/9 b - 1` | `explicit`, $d=1$ | `MATE` | `MATE_PROOF` | PASS |
| `E03` | 中合（合駒あり） | `3lkl3/3p1p3/9/9/3R5/9/9/9/9 b - 1` | `remaining`, $d=1$ | `BOUNDED_NO_MATE` | `BOUNDED_NO_MATE_PROOF` | PASS |
| `E05` | 打ち歩詰め禁止 | `3nkn3/3p1p3/4G4/9/9/9/9/9/9 b P 1` | `explicit`, $d=1$, `P*5b` 除外確認 | `BOUNDED_NO_MATE` | `BOUNDED_NO_MATE_PROOF` | PASS |
| `E06` | 打ち歩合法（捕獲可） | `3nkn3/3g1p3/4G4/4L4/9/9/9/9/9 b P 1` | `explicit`, $d=3$, `P*5b` 含有確認 | `MATE` | `MATE_PROOF` | PASS |
| `E07` | ピン玉方での打ち歩詰め | `R2gkn3/3p1p3/4G4/9/9/9/9/9/9 b P 1` | `explicit`, $d=1$, `P*5b` 除外確認 | `BOUNDED_NO_MATE` | `BOUNDED_NO_MATE_PROOF` | PASS |
| `E08` | 反復（`exact`） | `9/9/9/3lll3/4kn3/3R5/4G4/9/9 b G 1` | 4 手サイクル履歴, $d=3$ | `UNBOUNDED_NO_MATE` | `UNBOUNDED_NO_MATE_PROOF` | PASS |
| `E09` | 反復（`inferior_hand`） | `3nkn3/3g5/4+P4/9/9/9/9/9/9 b 3G 1` | 4 手劣位履歴, `inferior_hand`, $d=3$ | `UNBOUNDED_NO_MATE` | `UNBOUNDED_NO_MATE_PROOF` | PASS |
| `E10` | 双玉ピン | `3lkl3/9/9/9/9/9/4r4/4G4/4K4 b - 1` | `explicit`, $d=1$ | `UNBOUNDED_NO_MATE` | `UNBOUNDED_NO_MATE_PROOF` | PASS |

### 2.3 P4：有界探索における深度単調性（120 局面 × $d \in \{0,1,2,3\}$）
観測された 360 件の隣接深度遷移（$d \to d+1$）：
- `BOUNDED_NO_MATE -> BOUNDED_NO_MATE`: 276 件
- `UNBOUNDED_NO_MATE -> UNBOUNDED_NO_MATE`: 46 件
- `BOUNDED_NO_MATE -> UNBOUNDED_NO_MATE`: 19 件
- `BOUNDED_NO_MATE -> MATE`: 7 件
- `MATE -> MATE`（最短手数一致）: 12 件
- **禁止遷移**（`MATE -> 非MATE`、`UNBOUNDED_NO_MATE -> MATE / BOUNDED_NO_MATE`、最短手数の変動）: **0 件**。

### 2.4 P5：攻方持駒優越単調性の成立条件
- **成立条件の理論的整理**:
  - `white_hand = explicit` かつ `rep_key = exact`（空履歴）：攻方持駒を $H_1 \to H_2$ へ増やすと、攻方の合法王手集合は単調増加し（既存王手は二歩・打ち歩詰めを含め一切失われない）、玉方の合法応手集合は不変であるため、`MATE(H_1, d) => MATE(H_2, d)` および `plies(H_2) <= plies(H_1)` が成り立つ（単玉では `PROVEN`、双玉では玉方応手の歩打ち打ち歩詰め再帰への影響を含め `CONJECTURE`）。
  - `white_hand = remaining` かつ `rep_key = exact`（空履歴）：攻方持駒を増やすと玉方の残り持駒が減少するため、玉方の合駒応手集合は単調減少する方向のみに変化し、やはり詰み方向へ有利に働く（単玉では `PROVEN`）。
- **実測**: 38 詰み局面 × 3 ポリシー組合せ = **102 ペア**で違反 **0 件**（`EMPIRICALLY_VERIFIED`）。

### 2.5 P6：`UNKNOWN` と資源制限の健全性 — 性質テストが検出した重要な意味論的境界
- 初期実験において、`max_nodes = 100` および `max_ms = 1` の 2 事例（`4+B4/2k6/+R8/+L2r5/2s6/9/9/9/9 b G 1`, `3b5/2k6/+RR2+l4/9/P8/9/9/9/7K1 b PG 1`）で、全資源探索では 1 手詰みの局面に対し、資源枯渇途中で先に発見された 3 手詰みが `verdict = MATE, plies = 3, shortest_guaranteed = false` として返される現象が観測された。
- これは**詰み存在の健全性**（実際に 3 手詰み強制証明木が成立し `cert_checker.py` で検証 PASS）と**最短手数保証**（`shortest_guaranteed == true` のときのみ最短一致を保証）の区別の重要性を実証する結果であり、これを受けて `oracle.cert.v1` にも `claimed_shortest_guaranteed` フィールドを追加した。
- 最終結果（320 実行）：偽判定 **0 件**、証明書エラー **0 件**。

---

## 3. 未証明事項・テスト空間の限界

- **探索深度・盤面規模**: P4–P7 は $d \le 3$〜$7$ の小規模局面を対象としており、11 手以上の長手数詰将棋や大規模双玉局面での性質成立は未検証（`UNPROVEN`）。
- **外部 C++ / Rust 将棋ライブラリとの三者突合**: 本環境には外部 Python パッケージ（`cshogi` 等）が存在しないため、独立実装した純 Python 規則エンジンとの二者突合にとどまる（Kagero 本体とは 99 局面×4 深度の差分検証を実施済み、`rust-tsume` との直接突合は Task 5 の中立交換形式を通じて将来実施予定）。
