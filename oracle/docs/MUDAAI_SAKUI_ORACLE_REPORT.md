# TASK-17：無駄合・作意手順の独立参照判定器研究報告書

- **作成日**: 2026-12-16
- **担当**: GMN-02（独立参照オラクル・監査トラック）
- **参照数学研究**: GMN-01 `TASK-31..35`（`TASK32_SHOGI_NONCONFLUENCE_COUNTEREXAMPLES.md`, `TASK33_SAFE_MUDAAI_ALGORITHM_FOUNDATION.md`, `TASK34_SAKUI_CERTIFICATION_THEOREMS.md` @ `f185d529`）
- **実装**: `oracle/verifier/mudaai_sakui_oracle.py`
- **実測データ**: `oracle/results/mudaai_sakui_report.json`

---

## 1. Layer 1（基本ゲーム）と Layer 2（無駄合・作意ゲーム）の厳格な分離

本参照判定器は、GMN-01 の二層分離原則に基づき、以下の2層を厳密に分離して実装した：

1. **Layer 1（基本ゲーム $M^*$）**: 独立全幅オラクル `tsume_oracle` および `oracle.cert.v1` により、無駄合縮約や作品規範を一切交えない純粋な最短強制詰み手数 $M^*(P_0) = U$ とその双対証明書を確定する。
2. **Layer 2（無駄合分類・作意認証ゲーム）**:
   - **安全な逐次無駄合分類器（`eval_defender_node_evasions`）**: 玉方節点 $u$ における全合法応手を Layer 1 で厳密評価した上で、GMN-01 `TASK-33` の逐次再評価条件（各縮約ステップで $u$ の `ExactPrice` を保存すること）を検証し、単独縮約の安全性・同時縮約の崩壊有無・適用順序依存性（非合流性）を判定する。
   - **作意本線認証器 & ゼロトラスト検証器（`certify_sakui_mainline` / `verify_sakui_cert`）**: GMN-01 `TASK-34` の `sakui.cert.v1` 構造を試作し、(a) ルート最短詰み証明書（`shortest_guaranteed=true`）、(b) 作意本線上の全攻方節点 $P_{2i}$ における全代替王手 $m' \neq m^*_{2i+1}$ の反証証明書（`CookFreeAt`）、(c) 末端駒余り検査（`leftover_pieces_check`）を束ね、独立検証する。

---

## 2. 無駄合非合流反例コーパスの実測結果（KT・RT 共通移植テスト）

| 反例 ID | SFEN / `white_hand` | 対象局面（`prefix`） | 玉方応手数 | 基本手数 $M^*$ | 単独安全辺数 | 同時縮約安全性 | 同時縮約後値 | 非合流（極大集合非一意） |
| --- | --- | --- | ---: | ---: | ---: | --- | ---: | --- |
| `CE-SHOGI-01` | `7bk/8p/9/7B1/7R1/9/9/9/9 b pl 1` (`explicit`) | `2d3c+` | 2 (`L*2b`, `P*2b`) | 3 | 2 | **UNSAFE (`False`)** | **2（3→2崩壊）** | **あり (`True`)** |
| `CE-SHOGI-02` | `7bk/8p/9/7B1/7R1/9/9/9/9 b - 1` (`remaining`) | `2d3c+` | 6 | 3 | 6 | **UNSAFE (`False`)** | **2（3→2崩壊）** | **あり (`True`)** |
| `CE-MOVING-INTERP-03` | `7bk/6s1p/4B3s/9/6RR1/9/9/9/9 b - 1` (`explicit`) | `5c4d` | 2 | 5 | 1 | `SAFE (True)` | 5（保存） | なし (`False`) |

**重要な実測確認 (`EMPIRICALLY_VERIFIED`)**:
- `CE-SHOGI-01` では `L*2b` のみ 0 コスト化しても `P*2b` のみ 0 コスト化しても $M^* = 3$ が保存されるが、**両者を同時 0 コスト化すると $3 \to 2$ へ崩壊する**。逐次再評価方式（順方向・逆方向）はいずれも安全に 1 辺のみを縮約して $M^* = 3$ を保存する一方、得られる極大安全縮約集合は `{L*2b}` と `{P*2b}` に分裂（非合流）する。
- `CE-SHOGI-02` でも同様に 6 応手のうち 5 応手までの逐次縮約は安全だが全 6 応手の同時縮約は $3 \to 2$ へ崩壊する。
- これにより、KT・RT の並列探索や段階的合駒展開で「保護兄弟枝 $w_0$ のない複数合駒辺の同時 0 コスト化」を禁止すべきことが実局面で再確認された。

---

## 3. 作意本線認証（`sakui.cert.v1`）および敵対的検証結果

| ケース ID | 期待ステータス | 実測ステータス | 手数 | 代替王手反証数 | 余詰検出数 | ゼロトラスト検証 |
| --- | --- | --- | ---: | ---: | ---: | --- |
| `SAKUI-CLEAN-01` | `CERTIFIED_SAKUI_CLEAN` | `CERTIFIED_SAKUI_CLEAN` | 1 | 6 | 0 | `PASS` |
| `SAKUI-CLEAN-02` | `CERTIFIED_SAKUI_CLEAN` | `CERTIFIED_SAKUI_CLEAN` | 5 | 0 | 0 | `PASS` |
| `SAKUI-COOKED-01` | `COOKED` | `COOKED` | 1 | 4 | 1 (`R*5b`/`G*5b`) | —（余詰により却下） |
| `SAKUI-LEFTOVER-01` | `COOK_FREE_WITH_LEFTOVER` | `COOK_FREE_WITH_LEFTOVER` | 1 | 9 | 0 | `PASS`（`mainline_clean=false` 検証済） |
| `SAKUI-CORRIDOR-09` | `CERTIFIED_SAKUI_CLEAN` | `CERTIFIED_SAKUI_CLEAN` | 9 | 0 | 0 | `PASS` |

**敵対的 `sakui.cert.v1` 検証テスト（4/4 PASS）**:
- `SAKUI_ADV_01_valid_clean`: 正常な `sakui.cert.v1` を受理（`PASS`）。
- `SAKUI_ADV_02_missing_alt_refutation`: 代替王手反証を 1 件削除した偽造 `CookFreeAt` を拒否（`PASS`）。
- `SAKUI_ADV_03_forged_leftover_flag`: 末端駒余りフラグ `mainline_clean` を改ざんした証明書を拒否（`PASS`）。
- `SAKUI_ADV_04_underbudget_alt_cert`: 代替王手反証の `max_plies` を 1 手縮小した不足予算証明書を拒否（`PASS`）。

---

## 4. 証明可能範囲と判定不能範囲の明確な境界

| 範囲 | 対象事項 | 根拠・扱い |
| --- | --- | --- |
| **証明可能範囲（本オラクルで機械検証可能）** | Layer 1 最短手数 $M^*(P_0) = U$、有界節点での逐次 `ExactPrice` 保存無駄合判定、作意本線上の全代替王手に対する `CookFreeAt` 認証、末端駒余り判定 | `oracle.cert.v1` + `sakui.cert.v1` によるゼロトラスト検証 |
| **判定不能・範囲外（保守的に隔離）** | (1) 縮約後 DAG の一意正規化（非合流性が証明済み）、(2) ノード予算超過部分木（`UNKNOWN` → `UNDECIDABLE_BUDGET` として決して `COOK_FREE` と断定しない）、(3) 同手数最長抵抗間の美的・慣習的タイブレーク（`SelectRep`）、(4) 高分岐局面における変化手順全域の無余詰検証 | 仕様外の独断判定を禁止し、集合値意味論 $\mathcal{S}(P_0)$ と代表選択を分離 |

---

## 5. 認識論的分類

- **証明済み (`PROVEN`)**: 逐次再評価による `ExactPrice` 保存・非合流性・`CookFreeAt` による一意性（GMN-01 `TASK-33/34` Lean 4 定理群に依拠）。
- **実測済み (`EMPIRICALLY_VERIFIED`)**: `CE-SHOGI-01` / `CE-SHOGI-02` / `CE-MOVING-INTERP-03` の 3/3 再現、作意認証コーパス 5/5 一致、敵対的 `sakui.cert.v1` テスト 4/4 拒否/受理一致。
- **未証明 (`UNPROVEN`)**: 任意の長手数実戦詰将棋における変化別詰全域の自動認証スケーラビリティ。
- **比較不能 (`INCOMPARABLE`)**: 詰将棋作家・慣習ごとの美的作意選択基準（`SelectRep` の優劣は数学的真偽の比較対象外）。
