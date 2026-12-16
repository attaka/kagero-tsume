# GMN-00 裁定待ち台帳（Stage C 独立監査 `fe3c4ca` 起因：`C-01`〜`C-03`）

- **作成日**: 2026-12-16
- **基準 RC**: `9c5b6bf6d669b761684af6de2a9eb8b6aee5f8b1`
- **Stage C 独立監査コミット**: `fe3c4cab02776cfa9f91ca4d368b688d4f8da548`
- **方針**: 正式裁定権は GMN-00 に留保されており、AGY は裁定代行および期待値・凍結仕様の独断変更を行わない。本台帳の各項目は **すべて `PENDING_RULING`** とする。

---

## C-01：敵対的データセットの Stage D 必須範囲および期待値差異の確定

- **裁定対象**: Stage D 移行ゲートおよび `tests/test_phase2b.cpp` が必須とする敵対的データセットの範囲（RC 同梱 47 件版 `9c5b6bf` vs 外部固定 61 件版 `409d58ef`）、ならびに和集合 63 ケースにおける非共通 18 件・`ADV-08D` 期待値差異・`ADV-11F` 内容更新の正本確定（`PHASE2_RC_FINAL_RECONCILIATION.md` §7.1 `REC-02` の最終確定）。
- **現行仕様**:
  - 基準 RC `9c5b6bf` の `docs/phase2_adversarial_dataset/manifest.json` は **47 件**（`ADV-03D`, `ADV-08E` を含み、61 件版のみの 16 件を含まない）。`tests/test_phase2b.cpp:105` は `cases.size() == 47` を必須要求し、外部 `native_direct` 10 件は別関数 `test_native_direct_10()` で検証する。
  - 外部固定 `409d58ef` は **61 件**であり、47 件版にない 16 ケースを追加し、`ADV-08D` の期待値を `INVALID/BOUND_VIOLATION`（`budget_override: null`）としている一方、47 件版は `UNKNOWN/VERIFY_BOUND_OVERFLOW`（`budget_override: {"simulate_sat_bound_overflow": true}`）としている（詳細は [DATASET_47_VS_61_DIFF_LEDGER.md](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/DATASET_47_VS_61_DIFF_LEDGER.md) 参照）。
- **選択肢**:
  - **選択肢 A**: 61 件版（+ `ADV-03D` / `ADV-08E` の和集合、または `409d58ef` の 61 件）を正本として RC に統合し、`ADV-08D` の期待値を `INVALID/BOUND_VIOLATION` と `UNKNOWN/VERIFY_BOUND_OVERFLOW`（シミュレートあり）の 2 ケースに分離して `test_phase2b.cpp` を更新する。
  - **選択肢 B**: Stage D の `test_phase2b` 必須ゲートは RC 同梱 47 件 + `native_direct` 10 件と確定し、61 件版の残余 16 件は `35-mutant` キラー／外部回帰スイートとして別テストターゲットに分離する。
- **推奨案と数学的・技術的根拠**:
  - **選択肢 A（和集合ベースまたは 2 ケース分離の上で 61 件版取り込み）を推奨**。
  - 根拠: 61 件版には `ADV-01E`（空 `ATTACK_ALL`）, `ADV-02F`（非王手 `ATTACK_OR`）, `ADV-07D`（双玉逆王手合駒）, `ADV-11G/H/I/J` 等の重要な独立キラーケースが含まれており、すでに 35 変異テストの必須入力として利用されている。一方、47 件版の `ADV-08D` が検証している `simulate_sat_bound_overflow`（`VERIFY_BOUND_OVERFLOW`）と 61 件版の `ADV-08D`（`BOUND_VIOLATION`）は異なる故障モードであるため、一方を上書き消去せず別 ID（例: `ADV-08D` と `ADV-08D_SIM_OVERFLOW`）として両立させるのが数学的に妥当である。
- **影響範囲**: `docs/phase2_adversarial_dataset/`、`tests/test_phase2b.cpp`、`docs/PHASE2_TEST_PLAN.md`、`docs/PHASE2_RC_FINAL_RECONCILIATION.md`。
- **裁定後に必要な実装**:
  - GMN-00 が確定したマニフェスト構成（および `ADV-08D` / `ADV-11F` 期待値）に従ってデータセット・マニフェストを更新。
  - `tests/test_phase2b.cpp` の件数チェックおよび実行対象を確定版へ整合（別版との差分台帳も同時更新）。
- **受入条件**:
  - 確定した全件（47 件 / 61 件 / 和集合）と `native_direct` 10 件について、独立品質検証（Codex）が Plain / ASan+UBSan / TSan / `NDEBUG` の全構成で 100% 一致・exit `0` を確認すること。
- **関連コミット SHA**:
  - Base RC: `9c5b6bf6d669b761684af6de2a9eb8b6aee5f8b1`
  - 61件版固定: `409d58efa74bbc1add999fde2584ae417834ca6a`
  - 差分台帳・再現ロック: `0463da548c92d36601751ae0f3f45e86b7a51e4c`
- **状態**: `PENDING_RULING`

---

## C-02：`--verify-cert` / `--export-cert` CLI 本実装の Stage D スコープ裁定

- **裁定対象**: [PHASE2_CONTRACTS.md](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/PHASE2_CONTRACTS.md#L109-L115) および [PHASE2_SPEC.md](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/PHASE2_SPEC.md#L82)（Stage 2F）記載の CLI オプション `--verify-cert <path>`（終了コード `0=VALID / 1=INVALID / 2=UNKNOWN`）および `--export-cert <path>` を、`main` 統合（Stage D）の前に本実装するか、次期フェーズへ正式分離するか。
- **現行仕様**:
  - 本先行修正コミット `94489d8` により、未知引数・値欠落・不正値・未実装 `--verify-cert` / `--export-cert` は **終了コード `2` + stderr エラーメッセージで fail-closed 拒否**されるようになった（以前の「Usage 表示して終了コード `0`」は解消済み）。
  - ただし `--verify-cert` / `--export-cert` の証明書検証・JSON 出力機能自体は `src/kagero_tsume.cpp` `main()` に未実装のままである。
- **選択肢**:
  - **選択肢 A**: `--verify-cert <path>` および `--export-cert <path>` を Stage D 前に `src/kagero_tsume.cpp` `main()` へ実装する（TT 非初期化経路・終了コード `0/1/2`・STDOUT 診断 JSON 出力を契約どおり実装）。
  - **選択肢 B**: Stage D 段階では C++ API (`ProofStore`, `IndependentVerifier`) のみを公開対象とし、CLI `--verify-cert` / `--export-cert` は Phase 2F/CLI タスク（`main` 統合後の後続課題）として文書（`PHASE2_CONTRACTS.md` / `PHASE2_SPEC.md`）へスコープ明記し、現行の未実装明示エラー（exit `2`）のまま統合する。
- **推奨案と数学的・技術的根拠**:
  - **選択肢 A（Stage D 前実装）を推奨**（次点で選択肢 B も fail-closed 化済みのため技術的に成立）。
  - 根拠: 独立検証器・厳格 JSON パーサ・`ProofStore::certificate_to_json`・原子保存 (`save_json_atomic`) はすべて `src/proof/` 内に実装・検証済みであり、CLI 配線は `DfPnSolver` を初期化せずに `verify_certificate_json` を呼ぶ約 40 行のグルーコードのみで完了できる。一方で既存の Stage C 独立品質検証（[repro_certificate_cli.sh](file:///private/tmp/kagero-stage-c-audit/repro_certificate_cli.sh)）は `--verify-cert` を直接試験対象として期待していたため、契約との齟齬を残さない点で選択肢 A が最もクリーンである。
- **影響範囲**: `src/kagero_tsume.cpp` (`main`)、`tests/test_cli_args.py`、CLI ドキュメント（`docs/PHASE2_CONTRACTS.md`, `docs/PHASE2_SPEC.md`）。
- **裁定後に必要な実装**:
  - （選択肢 A 採択時）`--verify-cert <path>`（契約終了コード `0/1/2`、`DfPnSolver` 非初期化、構造化 JSON 診断出力）と `--sfen ... --export-cert <path>`（および `--cert-kind mate|ub|lb|nomate` 等契約引数）の実装と `test_cli_args.py` 拡張。
  - （選択肢 B 採択時）`PHASE2_CONTRACTS.md` §5 および `PHASE2_SPEC.md` Stage 2F に「Stage D 時点では CLI 未実装・exit 2 予約」を明記。
- **受入条件**:
  - （選択肢 A 時）`--verify-cert` が VALID=0 / INVALID=1 / JSON破損・欠落ファイル=1 / UNKNOWN=2 を返し、不正 JSON・巨大入力・非存在ファイルで決して 0 を返さないことを独立品質検証で再現確認すること。
  - （選択肢 B 時）仕様文書と `test_cli_args.py` の異常系 exit=2 が整合していること。
- **関連コミット SHA**:
  - Base RC: `9c5b6bf6d669b761684af6de2a9eb8b6aee5f8b1`
  - CLI 異常系 fail-closed 修正: `94489d8eabb14258ec47af786107b4dce911b806`
- **状態**: `PENDING_RULING`

---

## C-03：TT `MATE` 再利用 GHI ギャップ・`verify_proof=false` 契約・Lean⇔C++ 対応範囲

- **裁定対象**:
  1. `DfPnSolver` の TT (`ST_PROVEN`) 再利用における到達集合非交差条件 $\mathrm{Rec}(\rho') \cap \mathrm{Reach}(\Pi_p) = \emptyset$（`THEOREM_ASSUMPTION_MATRIX.md` M6）の探索器側未強制を、既存 TCB 境界（既定 `verify_proof=true` + `IndependentVerifier` + 空初期履歴前提）で Stage D 受入可とするか、追加ガード／TT 再設計を要求するか。
  2. C++ ライブラリ API で `cfg.verify_proof = false` が設定可能な点（実測で `Verdict::MATE` + `strict_claim="unknown"` + `verified_max_plies=0`、`generate_shortest_proof=true` 併用時 `MALFORMED_HEADER_OR_SFEN` / `LB_ONLY` を確認）について、未適用パッチ [c03_minimal_safe_guard.patch](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/patches/c03_minimal_safe_guard.patch) を適用するか、さらに `verify_proof=false` 時の挙動・禁止を厳格化するか。
  3. Lean 4 形式モデル（`formal/KageroPhase2.lean`）と C++ 実装間の refinement 未完了（既存 `AGY-12` 裁定の Stage C 独立監査における最終扱い）。
- **現行仕様**:
  - CLI / USI / `--self-test` はすべて `cfg.verify_proof = true` を固定しており、未検証 `MATE` を返さない（詳細は [C03_ALGORITHM_DEEP_INVESTIGATION.md](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/C03_ALGORITHM_DEEP_INVESTIGATION.md)）。
  - C++ ライブラリ API では `SolverConfig::verify_proof`（既定 `true`）を `false` に変更可能。探索中の `TT` (`mid` / `mid_worker`) 自体は `Reach(Π_p)` 非交差を検査せず、空初期履歴外の TT 汚染に対しては後段 `verify_from_tt` / `IndependentVerifier` が防御を担う（実局面での空初期履歴反例は未発見だが未発見＝健全性証明ではない）。
- **選択肢**:
  - **選択肢 A（制約明示＋最小安全パッチ適用）**:
    - 探索 TT の到達集合完全保持・全局面同型 refinement は Phase 2 以降の継続理論課題（既存 `AGY-11`/`AGY-12` 裁定と一貫）として分離維持する。
    - 同時に C++ ライブラリ API 保護として `c03_minimal_safe_guard.patch` を適用し、`verify_proof=false` 時の `strict_claim="unverified_search_only"` 明示および `VALUE_UPPER_BOUND` 無界値誤呼び出し遮断を行う（さらに進める場合は `verify_proof=false` 自体を非推奨／`generate_*_proof` との併用禁止とする）。
  - **選択肢 B（厳格探索器改修を Stage D 必須化）**:
    - `DfPnSolver::TTEntry` への Reach 要約保持または `verify_proof=false` の API 削除・強制化、および C++ 実装との機械的 refinement 証明の一部追加を Stage D 前提条件とする。
- **推奨案と数学的・技術的根拠**:
  - **選択肢 A（制約明示＋最小安全パッチ適用、可能なら `cfg.verify_proof=false` と `generate_proof_cert`/`generate_shortest_proof` の併用禁止または `verify_proof` 強制化）を推奨**。
  - 根拠: 空初期履歴かつ標準詰将棋条件（`THM-02` / `root_equiv_empty`）下では、位置的に正当な詰み部分木が存在し、既定の `verify_from_tt` および Zero-Trust TCB (`IndependentVerifier`, `PHASE2_SPEC.md` AD-01) が全合法手と非巡回性を独立再検証して `UNKNOWN`/`INVALID` で遮断するアーキテクチャが成立している。探索 TT (24B 固定長クラスタ) に任意サイズの Reach 集合を載せる変更は高速ホットパス・メモリ構造の全面再設計となり回帰リスクが大きいため、`c03_minimal_safe_guard.patch` で API の未検証境界を明確に塞いだうえで、未適用箇所・証明ギャップを制約として公開・追跡するのが合理的である。
- **影響範囲**: `src/kagero_tsume.cpp`（`SolverConfig` / `solve` / `extract_and_verify_proof_cert`）、`docs/PHASE2_SPEC.md` / `docs/PHASE2_CONTRACTS.md` の API 利用契約。
- **裁定後に必要な実装**:
  - （選択肢 A 採択時）`c03_minimal_safe_guard.patch`（または `verify_proof=false` + 証明書生成禁止の拡張）の適用と、`probe_c03_ghi_and_verify` への回帰アサーション追加。
  - （選択肢 B 採択時）TT 設計変更と対応回帰・性能再計測。
- **受入条件**:
  - 裁定後の変更 SHA に対し、`probe_c03_ghi_and_verify`・TSan/ASan+UBSan・全 Phase 2 テストが通過し、探索汚染時に `VERIFICATION_FAILED` (`UNKNOWN`) への降格が維持され、`verify_proof=false` で誤った `strict_mate_*` / `SHORTEST_CERTIFIED` が返らないこと。
- **関連コミット SHA**:
  - Base RC: `9c5b6bf6d669b761684af6de2a9eb8b6aee5f8b1`
  - C-03 調査・未適用パッチ: `3dc8107eb44de1dcf27a4e4ee78a9624489a5316`
- **状態**: `PENDING_RULING`
