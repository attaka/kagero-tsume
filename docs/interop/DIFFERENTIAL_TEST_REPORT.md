# 三者間差分検証レポート（DIFFERENTIAL_TEST_REPORT — RT 実測補強版）

- **作成担当**: GMN-00（主任開発・仕様管理・統合管理）
- **比較対象（三者）**:
  1. **Kagero-Tsume**: `/Users/ataka/kagero-tsume`（`main` @ `f986517`、探索器 `kagero_tsume`）
  2. **GMN-02 独立参照オラクル**: `/Users/ataka/kagero-tsume-oracle/oracle/`（`feat/independent-oracle` @ `225e241`、`tsume_oracle`）
  3. **RT（rust-tsume）**: `/Users/ataka/rust-tsume/rust-tsume`（`c3ead9d`）
- **制約遵守と RT 実測方式**: 両リポジトリの `src/` は一切変更せず、RT（`c3ead9d`）に対しては `/tmp/rt_diff_probe` 上に一時 Rust クレートを作成し（`CARGO_TARGET_DIR=/tmp/rt_target`）、既存公開 API（`Board::from_sfen`, `checking_moves`, `evasion_moves`, `is_uchifuzume`, `TtSolver::solve_verified`, `minimize_strict_mate_controlled`, `check_proof_dag_history_for`）を無変更でビルド・実行した。
- **重要な認識論的注意**: **三者一致は一般的健全性の証明ではない**（共有される将棋規則の誤りや未網羅の境界局面を否定できない）。また、RT との完全な相互運用実証は **Kagero Phase 2 単独仕様の凍結ゲートとは分離**して扱う。

---

## 1. 実行サマリ

| 検証スイート | 対象系 | 実行規模・件数 | 結果 | 認識論的区分 |
| --- | --- | --- | --- | --- |
| GMN-02 単体・サニタイザ | `tsume_oracle` (`225e241`) | `O01`〜`O14`（Release & ASan+UBSan） | **14/14 PASS**（警告・エラー 0） | `[IMPL-VERIFIED]` |
| GMN-02 3×3 隅網羅探索 | `tsume_oracle` (`225e241`) | 250 原候補 → **242** 有効 SFEN（`d=1, 3`） | PV 84/84 PASS、境界違反 0 | `[TEST-BOUNDED]` |
| Kagero vs GMN-02 既設差分 | `f986517` vs `225e241` | **99 局面 × 4 モード ＝ 396 実行** | **396/396 判定一致**（184 MATE / 212 NO_MATE） | `[TEST-BOUNDED]` |
| **Kagero vs GMN-02 vs RT (`c3ead9d`) 実測** | `f986517` vs `225e241` vs `c3ead9d` | **主要境界 11 局面＋`TRUE_UCHIFUZUME`＋`BASE-02` 応手** | `remaining`/`explicit` 差異（`PH_NOMATE`, `TV-08`）を実測確認；`remaining` 非依存局面では三者一致 | `[IMPL-VERIFIED]` |

---

## 2. 三者実測比較結果（RT `c3ead9d` 補強済み）

### 2.1 局面別実測対照表

| ケース ID / SFEN | Kagero (`f986517`) | GMN-02 (`225e241`) | RT (`c3ead9d` `/tmp` 実測) | 裁定・差異原因 |
| --- | --- | --- | --- | --- |
| **`BASE-01`** (`7kl/9/7P1/... b G 1`) | `MATE 1` | `MATE 1` | `MATE(ub=1, EXACT(1), histA=true, histB=true)`, checks=6 | **三者一致** |
| **`BASE-02`** (`6lkl/r8/6GP1/... b G 1`) | `MATE 3` | `MATE 3` | `MATE(ub=3, EXACT(3), histA=true, histB=true)`, checks=7, `G*2b`後応手=`["9b2b"]` | **三者一致** |
| **`ADV-01A`** (`7kl/9/7G1/... b P 1`) | `NO_MATE` | `NO_MATE` | `NO_MATE(nodes=43)`, checks=4 (`2c1b,2c2b,2c3b,P*2b`; `3a`空きのため非打歩詰) | **三者一致** |
| **`TRUE_UCHIFUZUME`** (`6lkl/9/7G1/... b P 1`) | `NO_MATE`（`P*2b` 除外） | `NO_MATE`（`P*2b` 除外） | `is_uchifuzume(P*2b)=true`, checks=`["2c2b","2c3b","2c1b"]` | **三者一致**（`P*2b` 正しく除外） |
| **`PH_MATE`** (`6lkl/.../+p+p+p... b P 1`) | `MATE 1` (`3d2d`) | `MATE 1`, checks=4 | `MATE(ub=1, EXACT(1))`, checks=4 (`1c1b+,3c3b+,3d2d,P*2b`) | **三者一致** |
| **`PH_NOMATE`** (`6lkl/.../+p+p+p... b - 1`) | **`NO_MATE`** | **`NO_MATE`** | **`MATE(ub=1, EXACT(1))`**（`def_hand=[0;7]`） | **持駒解釈差異（`BLK-03` 実証）**: RT `Board::from_sfen` は `explicit`、Kagero/GMN-02 は `remaining` |
| **`TV-08`** (`6lkl/9/9/9/9/9/9/9/7R1 b - 1`) | **`NO_MATE`** | **`NO_MATE`** | **`MATE(ub=1, EXACT(1))`**（`def_hand=[0;7]`） | **持駒解釈差異（`BLK-03` / `CE-08` 実証）**: `explicit` vs `remaining` |
| **`TV-05`** (`8k/9/... b - 1`) | `NO_MATE` | `NO_MATE` | `NO_MATE(nodes=1)`, checks=0 | **三者一致** |
| **`TV-06_dual`** (`7kl/9/7P1/.../K8 b G 1`) | `MATE 1` | `MATE 1` | `MATE(ub=1, EXACT(1))`, checks=6 | **三者一致**（双玉 1 手詰） |
| **`SOL-11_T06`** (`6skl/9/7S1/9/7R1/... b G 1`) | `MATE 3` (1T/4T 異証人) | `MATE 3` | `MATE(ub=3, EXACT(3), histA=true, histB=true)`, checks=13 | **三者一致** |
| **`ADV-06C`** (`7k1/9/9/8R/... b G 1`) | **`NO_MATE`** (`loop_cuts=50`) | **`UNKNOWN`** (2M node 上限) | **`UNKNOWN`** (500k visit 上限) | **機構差実証（`BLK-04` / `CE-05`）**: Kagero のみ `hand_ge` 劣勢持駒カットが発火 |

---

## 3. 指定 7 項目の比較結果と「未実測」項目の明示

1. **合法王手集合**: `BASE-01`, `BASE-02`, `ADV-01A`, `TRUE_UCHIFUZUME`, `PH_MATE`, `TV-05`, `TV-06_dual`, `SOL-11_T06` すべてで Kagero / GMN-02 / RT（`checking_moves`）が完全一致。
2. **合法応手集合**: `BASE-02`（`G*2b` 後 `["9b2b"]`）で三者一致。大規模ランダム局面での三者自動 `evasion_moves` 差分は **未実施**（Phase 2G 相互照合で拡張）。
3. **打ち歩詰め**: `TRUE_UCHIFUZUME`（`6lkl/9/7G1/... b P 1`）で RT `is_uchifuzume(P*2b) == true` および `checking_moves` からの除外を確認し、Kagero / GMN-02 と一致。
4. **持駒解釈**: **差異を実測確認**。RT `Board::from_sfen` は `explicit`（`def_hand=[0;7]`）であり、`remaining` 補完を行う Kagero / GMN-02 と `PH_NOMATE`・`TV-08` で判定が反転する。よって `core.v1` を `single_king` + `remaining` に限定し、`explicit` は `UNKNOWN (UNSUPPORTED_PROFILE)` とする（`BLK-03`）。
5. **詰み・不詰み・UNKNOWN**: 持駒補完に依存しないケースでは三者一致。`ADV-06C` で Kagero は `hand_ge` カットにより `NO_MATE`、GMN-02 と RT は予算上限で `UNKNOWN` となった（`BLK-04`）。
6. **証明された手数上界・下界**:
   - **上界・最短確定**: `BASE-01` (`1`), `BASE-02` (`3`), `PH_MATE` (`1`), `TV-06_dual` (`1`), `SOL-11_T06` (`3`) で三者一致。
   - **独立下界証明書ファイル**: RT 既存公開 API は `ValueLowerBoundCertificate` 相当の独立外部証明書ファイルを出力しないため、**「未実測（既存インターフェースで取得不能）」**。
7. **履歴条件付き判定**:
   - 空初期履歴下での `ProofDag` に対する `ContractA` / `ContractB` 判定は RT `check_proof_dag_history_for` で実測確認済み。
   - **非空 `initial_history_moves` 付き判定**: RT `proof_history.rs` の既存公開 API に非空初期履歴を直接渡す引数が存在しないため、**「未実測（既存インターフェースで取得不能）」**。

---

## 4. 結論とゲート分離

- **Kagero Phase 2 単独仕様凍結への影響**: 上記の未実測項目（RT の独立下界外部出力・非空初期履歴 API）および RT 側の `explicit` パーサ仕様は、**Kagero Phase 2 単独仕様の健全性を阻害しない**。両者の凍結ゲートは分離し、RT 相互運用拡張は `tsume.cert.v1` アダプタフェーズ（`2F` 以降／別ゲート）で管理する。
