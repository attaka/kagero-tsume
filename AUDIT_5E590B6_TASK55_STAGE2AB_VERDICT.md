# TASK-55：固定コミット `5e590b6` に対する Stage 2A／2B 独立数学受入判定

- **監査対象**: `/Users/ataka/kagero-tsume` コミット `5e590b683ff50397d46227723490590c643604e2`
- **監査担当**: GMN-01（独立数学監査担当）
- **作成日**: 2026-12-16（JST）

---

## 1. 独立受入判定（STAGE 2A / STAGE 2B）

| 対象段階 | 独立受入判定 | 指摘内訳（P0 / P1 / P2 / P3） | 判定根拠 |
|---|---|---|---|
| **Stage 2A** | **APPROVE** | **P0: 0 / P1: 0 / P2: 0 / P3: 0** | `P2-01`（`CORE_V1` 非空履歴拒否）、`P2-02`（`parse_sfen_checked` 手番分離）、`P3-01`（`SatBound` private カプセル化）、`P3-02`（小文字 SFEN 手番厳格化）のすべてが `5e590b6` 上で解消済み。`test_phase2a` ALL PASS および GMN-04 `test_phase2a_independent_audit` **33/33 PASS**（ASan/UBSan）を独立実測確認。 |
| **Stage 2B** | **APPROVE** | **P0: 0 / P1: 0 / P2: 1 / P3: 0** | 数学的健全性（`SatBound` 案 1、`2B-01` 案 A Fail-Closed、`ATTACK_ALL` 非空検査、`Dep(v)` 共有禁止、`AncUnion` 伝播、飽和算術非昇格）のすべてが Lean 4.36.0（47 定理・0 `sorry`・0 カスタム公理）および C++ ASan/UBSan 独立実行（`test_phase2b` 47/47 + 10/10 + 5/5 + 10/10、`audit_probe_5e590b6` 19/19、`tsume_oracle --self-test` 15/15）で確認済み。 |

---

## 2. P2 指摘事項（非阻害・再現性改善）

- **P2-5E590B6-01（再現性：`docs/phase2_adversarial_dataset/manifest.json` の `.gitignore` 除外、`[実測済み]`）**:
  - クリーンな `git worktree` で `5e590b6` をチェックアウトした場合、`.gitignore`（`*manifest*.json`）により `docs/phase2_adversarial_dataset/manifest.json` が含まれないため `tests/test_phase2b.cpp` がファイルオープン失敗でアボートする。
  - 検証器本体の健全性・適合性には影響しないため Stage 2B 受入は **APPROVE** とするが、次段階以降でのクリーン CI／再現テストに向けて `manifest.json` の追跡除外解除を推奨する。

---

## 3. 未証明事項の隔離確認および GMN-00 への引継事項

1. **`SatBound` 案 1 の最終正式裁定**: 裁定権は **GMN-00** に留保されている。GMN-01 は `5e590b6` の案 1 実装および 4 系統整合が数学的に完全健全であることを確認したため、GMN-00 による正式裁定の追認を推奨する。
2. **未証明事項の隔離維持**: 9×9 実将棋 C++ 合法手生成と `ShogiRulesetBridge` の完全双模倣証明（`ASM-BRIDGE-01..04`）、単一共通起点 9×9 GHI 構成（`OPEN-01`）、RT `explicit` 持駒包絡変換（`UNKNOWN` 隔離）は未証明・対象外として厳格に隔離されている。
3. **非改変確認**: 本監査では `/Users/ataka/kagero-tsume` 本体・`docs/`・`main`・RT 本体を一切変更せず、一時 worktree 上で独立ビルド・実測後にクリーン削除を完了した。
