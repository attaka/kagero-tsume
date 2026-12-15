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

---

## 3. 残存課題（未証明・次フェーズ事項）

| 課題 | 状態 | 分類 |
|---|---|---|
| Phase 2 正式仕様凍結後の `SemanticsPolicy` 最終適合性確認 | 正式仕様未凍結のため待機中（CLI オプションで即座に再検証可能） | `UNPROVEN` |
| `inferior_hand` 反復判定の双玉を含む全 9×9 空履歴ルートでの一般健全性証明 | 102 ペアの持駒優越単調性で違反 0 だが一般証明は未完了 | `UNPROVEN` |
| `oracle.cert.v1`（空履歴 `UNBOUNDED_NO_MATE_PROOF`）$\to$ `AD-04` 閉位置証明書（`positional.nomate.v1`）への自動正規化変換器 | 理論的存在は `PROVEN`、変換器実装は未着手 | `UNPROVEN` |
| `kagero-tsume` / `rust-tsume` 双方への `tsume.oracle.v1` アダプタ実装と三者差分テスト | 両本体改変禁止のため設計完了段階 | `UNPROVEN` |
| 11 手以上の長手数・大規模局面での性質検証 | 全幅オラクルの計算量上、小規模局面（$\le 7$ 手）に適用範囲を限定 | `UNPROVEN` |
