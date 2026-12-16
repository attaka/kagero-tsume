# GMN-00 裁定待ち台帳（Stage C 独立監査 `fe3c4ca` 起因：`C-01`〜`C-03`）

- **作成日**: 2026-12-16
- **基準 RC**: `9c5b6bf6d669b761684af6de2a9eb8b6aee5f8b1`
- **Stage C 独立監査コミット**: `fe3c4cab02776cfa9f91ca4d368b688d4f8da548`
- **方針**: 正式裁定権は GMN-00 に留保されており、AGY は裁定代行および期待値・凍結仕様の独断変更を行わない。2026-12-16 の GMN-00 正式裁定（[STAGE_C_FINAL_RULINGS.md](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/STAGE_C_FINAL_RULINGS.md)）により、全論点の裁定が確定した（`RULED`）。

---

## C-01：敵対的データセットの Stage D 必須範囲および期待値差異の確定（`R1`）

- **状態**: **`RULED`**（[STAGE_C_FINAL_RULINGS.md](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/STAGE_C_FINAL_RULINGS.md) `R1`）
- **正式裁定**:
  - 47件版（初期回帰）と61件版（拡張キラー・35変異用）の**和集合 63 ケース**＋`ADV-08D`/`ADV-11F` 非破壊分離 2 件＋`native_direct` 10 件の**計 75 ケース**を最終受入対象とする。
  - `ADV-08D` は意味論が異なるため分離し、`ADV-08D`（`4294967294` + `simulate_sat_bound_overflow: true` → `UNKNOWN / VERIFY_BOUND_OVERFLOW`）と `ADV-08D_UINT32_MAX`（`4294967295` → `AD-08` 定義域外のため `INVALID / MALFORMED_HEADER_OR_SFEN`）の両方を必須化する。
- **関連コミット SHA**: Base RC `9c5b6bf6d669b761684af6de2a9eb8b6aee5f8b1`、61件版固定 `409d58efa74bbc1add999fde2584ae417834ca6a`、差分台帳 `0463da548c92d36601751ae0f3f45e86b7a51e4c`。

---

## C-02：`--verify-cert` / `--export-cert` CLI 本実装の Stage D スコープ裁定（`R2`）

- **状態**: **`RULED`**（[STAGE_C_FINAL_RULINGS.md](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/STAGE_C_FINAL_RULINGS.md) `R2`）
- **正式裁定**:
  - **Stage D 移行前に `src/kagero_tsume.cpp` `main()` へ正式実装する**。
  - `--verify-cert <path>`: `DfPnSolver`/TT 非初期化で `verify_certificate_json` を呼び、STDOUT へ構造化 JSON 診断出力、終了コード `0=VALID / 1=INVALID・JSON破損・入力読込失敗 / 2=UNKNOWN・引数不正`。
  - `--export-cert <path>`: `--sfen` 必須、`IndependentVerifier == VALID` の場合のみ出力し、**既定上書き禁止（`--force` 指定時のみ `save_json_atomic`）**。
- **関連コミット SHA**: Base RC `9c5b6bf6d669b761684af6de2a9eb8b6aee5f8b1`、CLI fail-closed 修正 `94489d8eabb14258ec47af786107b4dce911b806`。

---

## C-03：TT `MATE` 再利用 GHI ギャップ・`verify_proof=false` 契約・Lean⇔C++ 対応範囲（`R3`）

- **状態**: **`RULED`**（重大度再分類：**`P1`**、[STAGE_C_FINAL_RULINGS.md](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/STAGE_C_FINAL_RULINGS.md) `R3`）
- **正式裁定**:
  - 公開入口は `verify_proof = true` 固定・`IndependentVerifier`（TCB）により防御済みのため、探索 TT の $\mathrm{Rec}(\rho') \cap \mathrm{Reach}(\Pi_p) = \emptyset$ 直接強制および `Lean ⇔ C++` refinement 証明は残存証明義務（`PO-01`〜`PO-03`）として後続フェーズへ分離する。
  - **`c03_minimal_safe_guard.patch` を採用し拡張適用**する（`verify_proof=false` 時の `"unverified_search_only"` 明示、UB 無界値遮断、および `verify_proof=false` + `generate_proof_cert`/`generate_shortest_proof` 併用の入口 fail-closed 禁止）。
- **関連コミット SHA**: Base RC `9c5b6bf6d669b761684af6de2a9eb8b6aee5f8b1`、C-03 調査・パッチ `3dc8107eb44de1dcf27a4e4ee78a9624489a5316`。

---

## D59：超長手数局面の `UNKNOWN` 受入基準（`R4`）

- **状態**: **`RULED`**（[STAGE_C_FINAL_RULINGS.md](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/STAGE_C_FINAL_RULINGS.md) `R4`）
- **正式裁定**:
  - `D59`（3,000,000 ノード到達 `UNKNOWN (reason=node_limit)`）は **探索性能上の未達** であり、証明健全性上の欠陥ではない。
  - Stage C の完詰必須条件からは分離して後続性能改善フェーズ（`PO-06`）へ送り、Stage C では `UNKNOWN (node_limit)` として誤昇格なく正常終了（`exit=0`）することを健全性確認項目とする。

---

## CDX-01〜CDX-05：検証基盤 P2/P3 欠陥および D27・C-03 補足（`R5`）

- **状態**: **`RULED`**（[STAGE_C_FINAL_RULINGS.md](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/STAGE_C_FINAL_RULINGS.md) `R5`）
- **正式裁定**:
  - `CDX-01`〜`CDX-04`（P2：ロック完全性検証欠落、0件実行 PASS、assertion マーカー欠落偽 PASS、変異異常終了の `KILLED` 混同）を Stage D 前必須修正とし、各負試験が確実に失敗することを再監査条件とする。
  - `CDX-05`（P3：`D27` 手数・証明検証範囲の明示）および `C-03` 補足（証明期限超過・`NO_MATE` 時の非認証表示保証、履歴対プローブ追加）を AGY 実装指示へ組み込む。
- **関連監査報告**: CDX 独立監査（対象 SHA `85f158c0a1f5d593ca344a463c9c4ed47a330366`、`REJECT` / `HOLD`）。

---

## D35：最短性下界未証明（`shortest_status=UNKNOWN`）の受入基準（`R6`）

- **状態**: **`RULED`**（[STAGE_C_FINAL_RULINGS.md](file:///Users/ataka/kagero-tsume-stage-c-fix/docs/stage_c_remediation/STAGE_C_FINAL_RULINGS.md) `R6`）
- **正式裁定**:
  - `D35` は `solve`（`plies=33`）・`shortest`（`plies=31`）ともに `MATE` および独立証明書 `VALID`（`cert_binding=OK`）を達成しており、31 手未満の否定のみが 300 万ノード上限で未証明（`shortest=NO`, `claim=strict_mate_upper_bound`）となっている。
  - `D59` と同様に探索性能課題（`PO-06`）へ分離し、Stage C では `mate_status=PASS`＋`shortest_status=UNKNOWN`（非誤昇格 fail-closed、`summary.json` 上 `UNKNOWN` 維持）を受入条件として許容する。

