# 独立参照オラクル 総合検証報告書 (`VERIFICATION_REPORT.md`)

- **担当トラック**: `GMN-02`（独立参照オラクル設計・実装・健全性監査・GHI 研究・独立証明検査）
- **作業ブランチ / worktree**: `feat/independent-oracle`（`/Users/ataka/kagero-tsume-oracle`）
- **基準コミット**: `225e241`（条件付き受入済み基準点）
- **本体・`main` 非改変確認**: `src/kagero_tsume.cpp`、`rust-tsume` 本体、`main` ブランチへの変更は **0 件**。Phase 2 正式仕様の独断凍結は行っていない。

---

## 1. 一括検証実行サマリ (`bash oracle/scripts/run_all.sh`)

すべてのスイートが終了コード `0` で一括通過した（`EMPIRICALLY_VERIFIED`）。

| Step | 検証スイート | 実測結果 | 失敗・違反 | 分類 |
|---:|---|---|---:|---|
| 1–2 | C++20 ビルド（`-Wall -Wextra -Werror -pedantic`）＋組込単体テスト（Release / ASan+UBSan） | 警告 0、Release **14/14 PASS**、ASan/UBSan **14/14 PASS** | 0 | `EMPIRICALLY_VERIFIED` |
| 3 | ゼロトラスト独立証明木検査器 敵対的改ざんテスト（`cert_checker.py --test-adversarial`） | 正常受理 4/4 ＋ 偽造拒否 7/7 ＝ **11/11 PASS** | 0 | `EMPIRICALLY_VERIFIED` |
| 4–5a | 厳選テストケース（`test_cases.json`） | **32/32 PASS** | 0 | `EMPIRICALLY_VERIFIED` |
| 4–5b | 小規模局面網羅検証（`run_oracle_suite.py`） | 有効 **242/250** 局面（`MATE_1`: 75, `MATE_3`: 9, `BOUNDED_NO_MATE`: 132, `UNBOUNDED_NO_MATE`: 26）、PV 検証 84/84、深度境界違反 0 | 0 | `EMPIRICALLY_VERIFIED` |
| 4–5c | Kagero 本体差分テスト（99 局面 × 4 深度 = 396 実行） | PV 独立検証 184/184、重大不一致 **0 件** | 0 | `EMPIRICALLY_VERIFIED` |
| 6 | GHI・反復意味論研究（`ghi_research.py` G1–G5） | G1–G4 反例全件 PASS ＋ G5 227 局面探索（`UNBOUNDED_NO_MATE_PROOF` 152/152 独立検証 PASS） | 0 | `PROVEN` / `EMPIRICALLY_VERIFIED` |
| 7 | 拡張性質ベース検証（`property_tests.py` P1–P7, `seed=20261215`） | P1: 500 局面、P2: 700 局面合法手突合（不一致 0）、P3: 9/9、P4: 360 遷移（違反 0）、P5: 102 ペア（違反 0）、P6: 320 資源制限実行（偽判定 0）、P7: 150 証明書（失敗 0） | 0 | `EMPIRICALLY_VERIFIED` |

---

## 2. 各タスクの達成内容と成果物一覧

### Task 1：オラクルの数学的健全性監査（`oracle/docs/ORACLE_SOUNDNESS.md`）
- 4 値判定（`MATE`, `BOUNDED_NO_MATE`, `UNBOUNDED_NO_MATE`, `UNKNOWN`）の必要十分条件を形式化（`PROVEN`）。
- `BOUNDED_NO_MATE` $\to$ `UNBOUNDED_NO_MATE` の不正昇格不在を構造帰納法で証明（`PROVEN`）。
- AND/OR 節点の判定値および `path_dependent` 伝播規則を形式化し、AND 節点の `BOUNDED_NO_MATE` における `path_dependent` が保守的上界であることを明文化（`PROVEN`）。
- 打ち歩詰め相互再帰の上限を `4` から `18` へ引き上げ、歩 18 枚保存則による停止性・健全性・完全性を確立（`PROVEN`）。
- PV 合法性検証（必要条件）と全幅 AND/OR 強制詰み証明（必要十分条件）を厳密に分離（`PROVEN`）。

### Task 2：GHI・反復判定研究（`oracle/docs/GHI_COUNTEREXAMPLES.md`, `oracle/tests/ghi_research.py`）
- **G1**: 同一 9×9 合法局面 `9/9/9/3lll3/4kn3/3R5/4G4/9/9 b G 1` が空履歴で `MATE(1)`、合法 4 手サイクル `6f5f 5e6e 5f6f 6e5e` 後に `UNBOUNDED_NO_MATE` へ反転することを構成・独立検証（`PROVEN` / `EMPIRICALLY_VERIFIED`）。
- **G2**: 9×9 合法局面 `3nkn3/3g5/4+P4/9/9/9/9/9/9 b 3G 1` ＋合法 4 手手順 `G*5b 6b5b G*6b 5b6b` により、到達局面 $P_4$（盤面・手番同一、持駒 `1G < 3G`）で `exact` は `MATE(1)`、`inferior_hand` は `UNBOUNDED_NO_MATE` と分岐することを実証（`PROVEN` / `EMPIRICALLY_VERIFIED`）。
- **G3**: 単一局面・単一サイクル上で `ContractB/A`、`rep_threshold=2/4`、`rep_first/bound_first` の全差異を実測分離（`PROVEN` / `EMPIRICALLY_VERIFIED`）。
- **G4**: 単一ルート `9/9/9/3lll3/4kn3/2R6/4G4/9/9 b G 1` から二経路で同一部分局面 $Q$ へ到達し、経路 1 で `MATE(1)`、経路 2 で `UNBOUNDED_NO_MATE` となる単一ルート GHI を実証（`PROVEN` / `EMPIRICALLY_VERIFIED`）。
- **G5 (`OPEN-01`)**:
  - 空履歴ルート・`exact` 反復の下では有限安全性ゲームの位置決定性により位置戦略へ還元不能な反例は存在しない（`PROVEN`）。
  - 非空履歴部分局面（`ContractB`）では反例が存在する（G1・G4 により `PROVEN`）。
  - 227 局面探索で DFS 証明木が同一 AND 局面で複数応手を選ぶ 23 事例を観測し、`AD-04` 閉位置証明書への変換には正規化後処理が必要であることを実測確認（`EMPIRICALLY_VERIFIED`）。

### Task 3：独立証明木証明書とゼロトラスト検査器（`oracle/docs/ORACLE_CERTIFICATE_SPEC.md`, `oracle/verifier/`）
- `tsume_oracle --emit-cert`（スキーマ `oracle.cert.v1`）を実装し、`MATE_PROOF` / `UNBOUNDED_NO_MATE_PROOF` / `BOUNDED_NO_MATE_PROOF` / `NONE` を厳密区別。
- C++ オラクルおよび Kagero 本体と構造的に完全独立した純 Python 規則エンジン（`independent_shogi.py`）とゼロトラスト検査器（`cert_checker.py`）を構築。
- 敵対的改ざんテスト 11/11 PASS、合計 430 件以上の実生成証明書（G1–G5 ＋ P3・P6・P7）で失敗 0 件（`EMPIRICALLY_VERIFIED`）。

### Task 4：テスト空間の拡張（`oracle/docs/PROPERTY_TEST_REPORT.md`, `oracle/tests/property_tests.py`）
- 固定シード `20261215` で単玉・双玉・成駒・持駒混在の 500 合法局面を生成し、7 つの数学的性質（P1–P7）をすべて違反 0 件で検証（`EMPIRICALLY_VERIFIED`）。
- 特に P6 の資源制限スイープにより、資源枯渇時の `MATE` 存在健全性と `shortest_guaranteed`（最短手数保証）の分離の重要性を実測確認し、証明書スキーマへ `claimed_shortest_guaranteed` を反映した。

### Task 5：RT・Kagero 共通中立オラクル設計（`oracle/docs/CROSS_ENGINE_ORACLE_SPEC.md`）
- 既存エンジン固有の意味論に依存しない中立交換スキーマ `tsume.oracle.v1`（SFEN・履歴・`RuleProfile`・探索境界・4 値判定・証明書・PV）と、オラクル vs エンジン間の厳密な差分判定マトリクスを定義（`PROVEN`）。

### 最終健全性確立（TASK-06〜TASK-12）
- **TASK-06（打ち歩詰め再帰の整礎停止性）**: 数値深度上限を完全撤去し、双方の持駒歩合計 `total_hand_pawns(pos)` の厳密減少（$\mathbb{N}$ 上の整礎順序）で停止性を保証。Release / ASan+UBSan とも自己テスト **15/15 PASS**（`PROVEN` / `EMPIRICALLY_VERIFIED`）。
- **TASK-07（最短手数保証のゼロトラスト独立検証）**: `MATE_PROOF`（$h \ge 2$）に随伴 `shorter_refutation`（`BOUNDED_NO_MATE_PROOF`）を必須化し、`cert_checker.py` の敵対的テスト **15/15 PASS**（虚偽 `shortest_guaranteed` 拒否 `T12`–`T15` 含む）（`PROVEN` / `EMPIRICALLY_VERIFIED`）。
- **TASK-08（`positional.nomate.v1` 正規化変換器＋G5 23 事例回帰）**: `oracle/verifier/cert_normalizer.py` を実装。敵対的テスト **7/7 PASS**、G5 全 **152/152**（複数選択 AND 23 事例すべてを含む）で正規化＋ゼロトラスト検証 **失敗 0 件**（`PROVEN` / `EMPIRICALLY_VERIFIED`）。
- **TASK-09（`inferior_hand` 空履歴ルート健全性監査）**: `oracle/tests/inferior_hand_audit.py` にて打ち歩詰め持駒独立性 **200/200**、王手集合単調性 **200/200**、空履歴ルート比較（単玉 **135/135**・双玉 **142/142**）で違反 0 件を確認し、非空履歴での反転（`G2`）および双玉一般証明未完了を厳格隔離（`EMPIRICALLY_VERIFIED` / 一般証明は `UNPROVEN`）。
- **TASK-10（GMN-00 `b4d88dc`・GMN-01 `169b25a` 突合）**: `oracle/docs/SPEC_ALIGNMENT_AUDIT.md` にて `core.v1`・双玉 PRE-03a・反復 4 レジーム・`ADV-06C`・Lean 4 定理群との突合および正式仕様凍結後の再検証手順を確立（`PROVEN` / `EMPIRICALLY_VERIFIED`）。
- **TASK-11（除外 8 局面明文化＋9〜15 手検証拡充）**: `oracle/tests/deep_ply_suite.py` にて除外 8 局面（インデックス `32..35, 104..107`、全 8 件が Family 1・3c 角の初期王手）を特定し、9〜15 手強制詰み **10/10 PASS**（厳密境界 `k-2`・ゼロトラスト最短証明書・Kagero 1T/4T 手数完全一致）（`PROVEN` / `EMPIRICALLY_VERIFIED`）。
- **TASK-12（KT・RT・独立オラクル三者差分検証ハーネス）**: `oracle/interop/three_way_harness.py`（`/tmp/rt_oracle_adapter` 外部アダプタ方式、両本体未改変）を構築・実行し、Suite A **14/14 PASS**、Suite B（`remaining` vs `explicit` 境界分離）**4/4 PASS**、Suite C（独立三者合法手生成突合）**100/100 PASS（不一致 0 件）**（`EMPIRICALLY_VERIFIED`）。

### 追加研究・Stage 2B 適合性・25 手拡張・無駄合/作意・Lean 4 形式検証（TASK-13〜TASK-18、基準コミット `ced965d` 以降）
- **TASK-13（Stage 2B 独立適合性検証：`oracle/docs/STAGE2B_CONFORMANCE_REPORT.md`）**:
  - KT Stage 2B（`a53d178`）・GMN-03/04 敵対スイート（`9d7c354`）・RT（`c3ead9d`）と接続。`NAT-01..08` **8/8 PASS**、GMN-03 61 件ヘッダ射影 **60/61 一致**（`ADV-08D` は双方 `INVALID` で拒否コードのみ差異）、共通意味論ゼロ修復ブリッジ **23/23 一致・矛盾 0 件**、35 変異体 **30/35 殺害**（`SatBound` 依存 `M10_*` 2 件・`NAT-BE-01/02` 2 件は正式裁定待ちとして `INCOMPARABLE` 隔離）、三者意味論プローブ **10/10 一致**（`EMPIRICALLY_VERIFIED` / `INCOMPARABLE`）。
- **TASK-14（最短手数証明の健全性強化：`ORACLE_SOUNDNESS.md` §8.1・`ORACLE_CERTIFICATE_SPEC.md` §8.1）**:
  - `h-2` / `h-1` 偶奇・開始手番・終端条件・随伴 `shorter_refutation` の全ポリシー/SFEN/履歴一致を厳格化。`tsume_oracle --self-test` Release & ASan/UBSan **15/15 PASS**、`cert_checker.py --test-adversarial` **21/21 PASS**（`T16..T21` 追加）（`PROVEN` / `EMPIRICALLY_VERIFIED`）。
- **TASK-15（`inferior_hand` 一般健全性研究：`GHI_COUNTEREXAMPLES.md` §6）**:
  - 1 手単調性 **806/806 違反 0**、空履歴ルート比較 **120/120 一致**、非空履歴反例 `C01..C04` **4/4 構成**（単玉・双玉 × `remaining`/`explicit`）、`exact` 証明書への密輸拒否確認。空履歴ルート一般証明（9×9 実規則）は `UNPROVEN` として隔離。
- **TASK-16（17〜25 手・高分岐適用範囲拡大：`oracle/docs/DEEP_PLY_SCALING_REPORT.md`）**:
  - 不健全な枝刈り 0 件で 17〜25 手強制詰み **7/7 PASS**（全 7 件 `shortest_guaranteed=True`、ゼロトラスト証明書検証 PASS、Kagero 1T/4T と 7/7 完全一致、最深 25 手 `D25_dk_Lwall_G4SP` は 2,076,072 ノード / 17.48 秒 / ピーク RSS 2,240 KB）。高分岐 4 系統 × 3 予算 = 12 実行で資源枯渇時の偽不詰み・偽最短保証 **0/12**（`EMPIRICALLY_VERIFIED`）。
- **TASK-17（無駄合・作意手順の独立参照判定器：`oracle/docs/MUDAAI_SAKUI_ORACLE_REPORT.md`）**:
  - GMN-01 `TASK-31..35`（`f185d52`）に基づき基本ゲームと作意ゲームを分離し、安全無駄合判定（非合流反例 `CE-SHOGI-01/02`・移動合 `CE-MOVING-INTERP-03` **3/3 PASS**）、`sakui.cert.v1` 作意認証 **5/5 PASS**、敵対的改竄テスト **4/4 PASS** を達成（`PROVEN` / `EMPIRICALLY_VERIFIED` / `UNPROVEN` 境界を明示）。
- **TASK-18（独立検査器自身の Lean 4 形式検証：`oracle/docs/FORMAL_VERIFICATION_REPORT.md`）**:
  - `oracle/formal/OracleVerifierSoundness.lean`（Lean `v4.36.0`、エラー 0・警告 0・`sorry` 0・カスタム公理 0）にて最短手数二重証明・位置的不詰み縮約（Collapse Lemma）・DAG 詰み健全性・抽象持駒単調性下の `inferior_hand` 空履歴ルート健全性の全 **9 定理**を機械証明し、Python TCB との境界を明文化（`PROVEN` / 実装層は `UNPROVEN`）。

---

## 3. 残存課題（未証明・凍結待ち・比較不能事項の厳格隔離）

| 課題 | 状態 | 分類 |
|---|---|---|
| `SatBound` 境界条件（`NAT-BE-01/02`, `M10_*`）および Phase 2 正式仕様の最終凍結 | 正式裁定待ち。独断凍結せず `STAGE2B_CONFORMANCE_REPORT.md` にて隔離済み | `INCOMPARABLE` / `UNPROVEN` |
| `inferior_hand` 反復判定の双玉・`remaining`・打ち歩詰めを含む 9×9 全合法局面での空履歴ルート一般証明 | 抽象定理は Lean 4 で `PROVEN`、実測 806 補題＋120+277 局面で違反 0 だが、9×9 実規則全体の形式証明は未完了（証明書根拠として不採用を維持） | `UNPROVEN` |
| 27 手超・高分岐大規模局面での全幅探索および作意判定の計算限界 | 25 手まで全幅実証済み。資源超過時は `UNKNOWN` に安全隔離 | `EMPIRICALLY_VERIFIED`（範囲限定） / `UNPROVEN`（範囲外） |
| 同時複数無駄合の一般合流条件・非詰み局面での無駄合意味論 | 逐次安全判定および基本ゲームへの分離で安全側に限定。一般合流性は未証明 | `UNPROVEN` |
| Python 検査器実装層（SFEN パーサ・9×9 合法手生成器・JSON 走査）の機械形式検証 | 中核 9 定理は Lean 4 で `PROVEN` 済みだが、Python 実装層自体は TCB として残存 | `UNPROVEN`（TCB 隔離） |
