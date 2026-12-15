# TASK14_18_AUDIT_REPORT — TASK-14〜18 独立受入監査統合報告書

- **作成担当**: GMN-04（Phase 2 実装独立受入監査責任者）
- **提出先**: 主任 GMN-00
- **作成日**: 2026-12-16（JST）
- **作業ブランチ / worktree**: `/Users/ataka/kagero-tsume-adv` (`feat/phase2-adversarial-v2`)
- **基準コミット**:
  - 凍結仕様: `b4d88dc`（凍結記録 `5faf988`）
  - Stage 2A 最新確認対象: `d93fdc5`（`feat/phase2a-proof-types` / `feat/phase2b-independent-verifier`）
  - GMN-01 理論裁定案・将来研究: `206e95c`（`SATBOUND_THRESHOLD_RULING.md`, `PHASE3_4_MATHEMATICAL_RESEARCH.md`）
  - GMN-02 独立オラクル: `9ad2e9f`（`/Users/ataka/kagero-tsume-oracle/oracle/verifier/cert_checker.py`）
  - RT (`rust-tsume`): `/Users/ataka/rust-tsume/rust-tsume`（無改変・読取専用参照）

---

## 0. 証拠区分の厳格定義（混同禁止）

本報告の全項目は以下の 4 区分を明示する。
- **[実測]**: 実際のバイナリ・スクリプトを実行して得た数値・出力。
- **[証明済み]**: Lean 4 (`206e95c`) または厳密な数学的導出により確認済みの命題。
- **[未検証]**: 修正コミット未受領、Stage 2B 本体未接続、または Phase 3〜4 未実装のため未実測の項目。
- **[比較不能]**: 契約範囲外（未対応証明書種別・スキーマ表現差・非空履歴・環状 DAG 等）により判定比較を行わない項目（**合格に計上禁止**）。

---

## 1. TASK-14：Stage 2A 最終再監査（`d93fdc5` → **`REJECT` 維持**）

- **状態**: **[実測]** `d93fdc5` 以降の新規 Stage 2A 修正コミットは未受領。独立 33 ケース（`tests/adversarial/test_phase2a_independent_audit.cpp`、期待値変更なし）を `-Wall -Wextra -Wpedantic -fsanitize=address,undefined` で実行した実測結果は **`PASS=18 / FAIL=15 (exit_code=1)`**（ASan/UBSan 異常なし）。
- **残存欠陥（`d93fdc5` 時点）**:
  - `P2-01`（Blocking）: `CORE_V1` + 非空履歴が `VALID`（`REG-P2-01a/b` FAIL）
  - `P2-02`（Blocking）: 奇数長履歴 $P_{\text{start}}$ が `INVALID`（`REG-P2-02a/b`, `MAT-09`〜`16` 全 10 件 FAIL）
  - `P3-01`: `SatBound::value` / `kind` が `public` 書換可能（`REG-P3-01` FAIL）
  - `P3-02`: SFEN 手番大文字 `"B"` / `"W"` を受理（`REG-P3-02a/b` FAIL）
- **判定**: Stage 2A は **`REJECT` 維持**。修正コミット受領後、同一 33 ケース（期待値無改変）を再実行し全 33/33 PASS を確認する（**[未検証：修正コミット待ち]**）。

---

## 2. TASK-15：Stage 2B 敵対的検証基盤の完成

- **成果物**:
  - 35 変異体レジストリ: [`docs/phase2_adversarial_dataset/stage2b_mutant_registry.json`](phase2_adversarial_dataset/stage2b_mutant_registry.json)（既存 `M01`〜`M09` 27 件 + Stage 2B 新規 `M10`〜`M13` 8 件 = **計 35 変異体**）
  - ネイティブ直接入力ゲート: [`docs/phase2_adversarial_dataset/native_direct/native_manifest.json`](phase2_adversarial_dataset/native_direct/native_manifest.json)（`NAT-01`〜`08` + `NAT-BE-01` + `NAT-BE-02` = **計 10 ケース**、互換アダプタ非経由・全辺キー `child` 統一済み）
- **`SatBound` 裁定変更に対する独立識別性の実証（[実測] + [証明済み]）**:
  - **`NAT-BE-01`**（1手詰み局面 `7kl/9/7P1/9/9/9/9/9/9 b G 1`、全 6 合法王手の詰み葉 `G*2b` を `BOUND_EXHAUSTED` 偽装、`d=1, lb=1`）: 案 1（`lb >= d`）でも案 2（`lb >= d+1`）でも **`INVALID (INVALID_TERMINAL)`** となり、**`¬IsMated` 検査欠落（`M10_SKIP_BE_NOT_MATED`）のみを独立識別**。GMN-02 `cert_checker.py` にて `INVALID (forged BOUND_EXHAUSTED on MATED position at depth 1)` を**[実測]**確認。
  - **`NAT-BE-02`**（非詰み 1 手先局面 `7kl/9/7P1/9/9/9/9/9/9 b S 1`、全 5 合法王手とも玉方応手 1〜4 手残存、`d=1, lb=1`）: 案 1（`lb >= d`）では **`VALID`**、案 2（`lb >= d+1`）では **`INVALID (BOUND_VIOLATION)`** となり、**閾値差（`d` vs `d+1`）のみを独立識別**。GMN-02 `cert_checker.py` にて `VALID` を**[実測]**確認。
- **IUT 状態**: Stage 2B 本体検証器への 35 変異体適用は **[未検証：Stage 2B 接続待ち]**（参照検証器での `M01`〜`M09` 27/27 殺傷のみ **[実測]**）。

---

## 3. TASK-16：独立オラクル証明書ブリッジ（`kagero.cert.v1` → `oracle.cert.v1`）

- **試作ツール**: [`tests/conformance/kagero_to_oracle_bridge.py`](../tests/conformance/kagero_to_oracle_bridge.py)（補完・欠陥修復・意味論変更を全面禁止した薄層変換器）
- **35 `common_semantics` ケースに対する GMN-02 `cert_checker.py` 直接実測結果（[実測]）**:
  - **変換・独立検証実施**: **29 / 35 件**
  - **`ORACLE-AGREE`（確定一致）**: **28 件**
  - **`ORACLE-CONTRADICTION`（仕様表現差の検出）**: **1 件（`BASE-03`）**
    - 原因分析: `BASE-03`（`bound_plies = 1`）は深さ 2 の `ATTACK_ALL -> DEFEND_CHOICE -> BOUND_EXHAUSTED`（`proven_lb = Finite(2) >= Finite(1)`）で過充足証明しているが、`oracle.cert.v1` の `BOUNDED_NO_MATE_PROOF` は全 `BOUND_EXHAUSTED` 葉が厳密に `plies_left == 0`（深さ `== max_plies`）にあることを要求するため `AND_CHOICE at plies_left==0 (depth 1)` で拒否される。Soundness 矛盾ではなく **`kagero.cert.v1`（過充足下界許容）と `oracle.cert.v1`（厳密深さ一致必須）のスキーマ表現差**である（`BASE-03` を修復せず事実のまま記録）。
  - **[比較不能]（明示的変換不能分類）**: **6 件**
    - `UNCONVERTIBLE_CYCLIC_DAG`（3 件）: `ADV-04B`, `ADV-09A`, `ADV-09B`（環状 DAG は有限木 `oracle.cert.v1` へ無修復展開不能）
    - `UNCONVERTIBLE_UNREACHABLE_NODES_UNREPRESENTABLE`（2 件）: `ADV-01C`, `ADV-09C`（木展開で非到達節点が消失し欠陥隠蔽になるため変換拒否）
    - `UNCONVERTIBLE_INVALID_BOUND_PLIES`（1 件）: `ADV-08B`（偶数 `bound_plies`）

---

## 4. TASK-17：RT 共通適合性アダプタ（`verify_proof_dag_strict` 外部呼出）

- **試作成果物**:
  - 外部 Rust アダプタ: [`tests/conformance/rt_adapter/src/main.rs`](../tests/conformance/rt_adapter/src/main.rs)（`rust-tsume` を読取専用 path 依存としてリンク、**RT 本体無変更**）
  - 実行ランナー: [`tests/conformance/rt_adapter_runner.py`](../tests/conformance/rt_adapter_runner.py)
- **35 `common_semantics` ケースに対する RT `verify_proof_dag_strict` 直接実測結果（[実測]）**:
  - **RT 検証実施（`mate` / `value_upper_bound`・単玉・空履歴）**: **19 / 35 件**
  - **`IUT-PASS (RT definite_agreement)`**: **17 / 19 件**（`BASE-01/02`, `ADV-01A/B/D`, `ADV-02A/B/C/E/F`, `ADV-04D`, `ADV-07A/C`, `ADV-08A`, `ADV-09A`, `ADV-10E`, `ADV-11J` すべて一致）
  - **`IUT-CONTRADICTION (RT 契約差の実証検出)`**: **2 / 19 件**
    1. **`ADV-05A`（経路内 2 回反復ありの詰み DAG）**: Kagero `ContractB (r=2)` は `INVALID (HISTORY_REVISIT)` だが、RT 単体の `verify_proof_dag_strict` は位置ゲーム検証のみのため **`VALID (verified_ub=5)`** を返却（`tsume-lab` が上位層 `PathAudit::check_paths` で `r=4` 経路監査を追加している契約境界を実証）。
    2. **`ADV-09C`（非到達サイクル孤島を含む詰み DAG）**: Kagero は `INVALID (UNREACHABLE_NODE)` だが、RT `verify_proof_dag_strict` は `dag.root` 到達部のみ走査するため **`VALID (verified_ub=1, visited_nodes=2)`** を返却。
  - **[比較不能]（RT 未対応契約の明示分離）**: **16 / 35 件**
    - `INCOMPARABLE_RT_MATE_ONLY (no_mate)`（7 件）: `BASE-04`, `ADV-01C`, `ADV-03A/B/C`, `ADV-04B`, `ADV-01E`
    - `INCOMPARABLE_RT_MATE_ONLY (value_lower_bound)`（7 件）: `BASE-03`, `ADV-04A`, `ADV-06B/E`, `ADV-07B`, `ADV-08C`, `ADV-09B`
    - `INCOMPARABLE_NON_EMPTY_HISTORY`（1 件）: `ADV-05D`
    - `INCOMPARABLE_BOUND_HEADER_OUT_OF_RT_SCOPE`（1 件）: `ADV-08B`

---

## 5. TASK-18：将来フェーズ敵対的検証研究

- **成果物**: [`docs/FUTURE_PHASE_ADVERSARIAL_RESEARCH.md`](FUTURE_PHASE_ADVERSARIAL_RESEARCH.md)（**[未検証：Phase 3〜4 設計]**）
- 無駄合判別・作意手順導出・最短性/余詰・持駒優越・履歴依存 TT 再利用の 5 領域について、偽陽性（FP）/ 偽陰性（FN）反例 14 種（`F3-*`）と変異テスト 12 種（`MF-01`〜`MF-12`）を設計し、GMN-01 `206e95c` との 1 対 1 対応を明示した。

---

## 6. ガバナンス確認

- 本体 `src/`・RT 本体・正本仕様への変更、自己承認、`main` マージ、`git push` は一切未実施。最終裁定権は主任 GMN-00 に留保する。
