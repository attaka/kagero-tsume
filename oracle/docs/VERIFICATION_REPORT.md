# Kagero詰将棋エンジン 独立検証用オラクル 検証報告書

- **作成日**: 2026-12-15
- **対象リポジトリ / ベースコミット**: `kagero-tsume` ローカル `main` (`f986517c68f9a5089cdf40c1bc4143fe39a44e6e`, Phase 1 `70e47bd` + T42決定論的タイムアウト修正を含む)
- **作業ブランチ / worktree**: `feat/independent-oracle`（`/Users/ataka/kagero-tsume-oracle`）
- **本体ソースコードへの変更**: なし（`src/kagero_tsume.cpp` およびルート `Makefile` 等は一切無変更）
- **検証環境**: Apple clang 21.0.0 (`arm64-apple-darwin`, C++20 `-O2 -Wall -Wextra -Werror -pedantic` / ASan+UBSan), Python 3.9.6

---

## 1. 設計方針と独立性保証

本オラクル（`oracle/src/tsume_oracle.cpp`）は、本体探索器 `kagero_tsume` の探索アルゴリズムおよびルール実装の双方から完全に独立した参照実装として設計・実装した。

1. **完全独立の盤面表現・合法手生成器**:
   - ビットボード、ピンテーブル、利きテーブル等の高速化データ構造を一切共有せず、単純な $9 \times 9$ 配列盤面（`board[9][9]`, `hand[2][8]`）と「全擬似合法手生成＋適用後の王手・自玉王手放置・打ち歩詰め再帰検査（generate-and-test）」のみで実装。
   - SFEN厳格パーサ（二歩・行き所のない駒・持ち駒枚数超過・初期非手番王手・余剰トークンの拒否）も独自実装。
2. **純粋な全幅AND/OR木探索（`FullWidthOracle`）**:
   - **置換表（TT / BoundedTT）不使用**
   - **優越関係（`proof_hand` / `disproof_hand`）不使用**
   - **df-pn / pn-dn ヒューリスティック不使用**
   - **段階的合駒展開（staged interposition）および無駄合い省略不使用**
3. **4値判定と明示的な経路依存性管理**:
   - `MATE` / `BOUNDED_NO_MATE` / `UNBOUNDED_NO_MATE` / `UNKNOWN`（`node_limit` / `time_limit`）を厳密に区別。
   - 探索経路スタック `std::vector<Position> path_` により局面履歴を明示管理し、反復検出への依存有無を `path_dependent` フラグとして追跡。
4. **暫定仕様のパラメータ化**:
   - 未確定の数学的意味論（S1〜S8）をすべてCLIフラグで切替可能とし、`oracle/docs/PROVISIONAL_SEMANTICS.md` に整理。

---

## 2. 成果物一覧

| カテゴリ | パス（`oracle/` 配下） | 役割 |
|---|---|---|
| オラクル実装 | `src/tsume_oracle.cpp` | 独立ルールエンジン・全幅AND/OR探索・PV検証器・境界スイープ・内蔵14自己テスト |
| ビルド設定 | `Makefile`, `.gitignore` | Releaseビルド・ASan/UBSanビルド・テスト実行ターゲット |
| テストケース | `tests/test_cases.json` | 合成キュレーション32局面（基本詰み・ルール境界・合駒・双玉・経路依存・暫定仕様差分・予算中断・不正SFEN） |
| 検証ハーネス | `tests/run_oracle_suite.py` | キュレーション検証・小規模局面網羅検証・Kagero本体4モード差分テスト・JSON結果出力 |
| 一括実行スクリプト | `scripts/run_all.sh` | Release/ASanビルド → 自己テスト → 全検証スイートの一括実行 |
| 仕様・報告書 | `docs/PROVISIONAL_SEMANTICS.md`, `docs/VERIFICATION_REPORT.md`, `README.md` | 暫定仕様管理表・検証報告書・利用ガイド |

---

## 3. 検証結果サマリー

`./scripts/run_all.sh` の実行結果（総実行時間 **7.53秒**、全スイート終了コード `0`）は以下の通り。

### 3.1 ビルドおよび内蔵セルフテスト（Release / ASan+UBSan）

| ビルド構成 | コンパイルフラグ | 警告・エラー | 内蔵テスト（`O01`〜`O14`） |
|---|---|---|---|
| Release (`tsume_oracle`) | `-std=c++20 -O2 -Wall -Wextra -Werror -pedantic` | 0件 | **14 / 14 PASS** |
| ASan+UBSan (`tsume_oracle_asan`) | `-std=c++20 -O1 -g -fsanitize=address,undefined` | 0件（Sanitizerエラー 0件） | **14 / 14 PASS** |

内蔵テスト検証項目: 1手頭金詰（`O01`）、打ち歩詰め禁止による `UNBOUNDED_NO_MATE`（`O02`）、打ち歩詰め回避3手詰（`O03`）、手数境界 $d=1,2,3$ 遷移（`O04`）、王手不能 `UNBOUNDED_NO_MATE`（`O05`）、4手循環による初期局面再訪（`O06`）、履歴契約 ContractB vs ContractA（`O07`）、反復閾値 2 vs 4（`O08`）、反復キー `exact` vs `inferior_hand`（`O09`）、玉方持駒 `remaining` vs `explicit`（`O10`）、ノード上限 `UNKNOWN`（`O11`）、双玉自玉ピン保護（`O12`）、双玉玉方打ち歩合駒 `forbid` vs `allow`（`O13`）、不正SFEN厳格拒否（`O14`）。

### 3.2 キュレーション合成テストスイート（`tests/test_cases.json`）

- **結果**: **32 / 32 PASS**
- 内訳:
  - 基本詰み（1手・3手・5手、桂打ち、銀打ち、両王手・開き王手、捨て駒）: 9件 PASS（全件で `--check-bounds` 単調性スイープおよび独立PV検証に合格）
  - ルール境界（打ち歩詰め・二歩・行き所のない駒・ピンされた玉方駒）: 5件 PASS
  - 手数境界（`UNBOUNDED_NO_MATE` vs `BOUNDED_NO_MATE`）: 2件 PASS
  - 合駒・玉方持駒補完（`remaining` vs `explicit`）: 2件 PASS
  - 双玉（ピン・逆王手解除不能・玉方打ち歩合駒 `forbid`/`allow`）: 4件 PASS
  - 経路依存・終端順序（ContractB/A, `rep_threshold` 2/4, `rep_first`/`bound_first`）: 5件 PASS
  - 計算資源上限（`UNKNOWN` + `node_limit`）: 1件 PASS
  - 不正SFEN拒否（`0G`、初期二歩、行き所のない駒、初期非手番王手）: 4件 PASS

### 3.3 小規模局面の網羅的検証（Exhaustive Small-Position Verification）

玉方玉を $1\text{a}$ または $2\text{a}$ に配置した $3 \times 3$ 隅領域の合成局面ファミリー（4ファミリー、攻方1〜2枚＋玉方遮蔽駒＋持駒組合せ）を体系的に列挙し、オラクル単体で $d=1$ と $d=3$ の全幅探索・手数境界整合性・独立PV検証を実施した。

| 指標 | 実測値 |
|---|---|
| 生成候補局面数 | 250局面 |
| 厳格SFEN通過（有効局面数） | **242局面**（不正8局面を自動除外） |
| $d=3$ 判定内訳 | `MATE(1)`: 75 / `MATE(3)`: 9 / `BOUNDED_NO_MATE`: 132 / `UNBOUNDED_NO_MATE`: 26 / `UNKNOWN`: 0 |
| 実行時間 | $d=1$: 18.27 ms / $d=3$: 264.46 ms |
| 独立PV検証（`--verify-pv`） | **84 / 84 PASS**（失敗 0件） |
| 手数境界不変条件違反 | **0件**（`MATE(1)` 一致、`MATE(3)` の $d=1$ 有界不詰、`UNBOUNDED_NO_MATE` 保存すべて成立） |

### 3.4 既存探索器（`kagero_tsume` @ `f986517`）との差分テスト

キュレーション標準局面と網羅的検証から層別抽出した計 **99局面** に対し、`kagero_tsume` を4構成（計 **396回**）で実行し、オラクルの判定・厳密最短手数・独立合法手生成器によるPV検証と突合した。

| `kagero_tsume` 実行モード | 検証局面数 | MATE | NO_MATE | UNKNOWN | 独立PV検証済 | 不一致・異常 |
|---|---:|---:|---:|---:|---:|---:|
| `1T_default` (`--no-nominal --threads 1`) | 99 | 46 | 53 | 0 | 46 / 46 | **0** |
| `1T_shortest` (`--shortest --no-nominal --threads 1`) | 99 | 46 | 53 | 0 | 46 / 46 | **0** |
| `4T_shortest` (`--shortest --no-nominal --threads 4`) | 99 | 46 | 53 | 0 | 46 / 46 | **0** |
| `1T_no_staged_inter` (`--shortest --no-nominal --no-staged-inter --threads 1`) | 99 | 46 | 53 | 0 | 46 / 46 | **0** |
| **合計** | **396 runs** | **184** | **212** | **0** | **184 / 184** | **0** |

**健全性メトリクス（全396実行合算）**:
- 偽の詰み（`false_mates`）: **0件**
- 偽の不詰（`false_no_mates`）: **0件**
- 最短手数不一致（`shortest_ply_mismatches`）: **0件**
- 有界不詰との矛盾（`bound_contradictions`、`d <= 3` で有界不詰の局面に対し本体が3手以下の詰みを返す事象）: **0件**
- 独立合法手生成器でのPV違法手（`illegal_pvs`）: **0件**

---

## 4. 検証から得られた技術的知見・注意点

1. **ContractA（$P_{\text{start}}$ 除外）での1手先再訪の挙動**:
   - 4手循環で初期局面 $P_0$ に戻った局面を ContractA で評価すると、ルート（$P_4 = P_0$）自体は反復にならないが、さらに1手進めると $P_5 = P_1 \in \text{Rec}_A$ となり子ノードで反復が発生する。オラクルの `path_dependent` 伝播がこの挙動を正確に捕捉した（`C23`〜`C24` で検証済）。
2. **S3（反復キー `exact` vs `inferior_hand`）の構造差**:
   - 今回の小規模局面コーパス（396実行）では本体との差分は0件だったが、既存本体 `kagero_tsume` は `mid()` で劣位持駒を含むループカット（`inferior_hand` 相当）を採用している。Phase 2正式仕様で `exact` が採用された場合は、持駒消費を伴う循環局面をテストコーパスに追加し、`--rep-key exact` と `--rep-key inferior_hand` の双方で差分検証を行うことが有効である。
3. **計算量と適用範囲**:
   - 本オラクルは TT・優越関係・段階的合駒展開を意図的に排除しているため、1〜5手詰（および分岐の狭い7手詰）の小規模局面・網羅的境界テスト・ルール検証に最適化されている。長手数局面では `--max-nodes` / `--max-ms` により健全に `UNKNOWN` へ停止する。
