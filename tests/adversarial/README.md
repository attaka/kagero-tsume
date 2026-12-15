# Kagero-Tsume Phase 2 独立敵対的受入テストハーネス（GMN-04）

本体探索器（`src/kagero_tsume.cpp`）に一切依存せず、`docs/phase2_adversarial_dataset/manifest.json`（v2、全 58 件）を検証するための独立受入テストハーネスです。

## 1. Python 独立参照ハーネス実行（仕様凍結前から即実行可能）

```bash
# 独立参照検証器で全58件を検証（confirmed=49 を必須ゲート、provisional=8・open=1 は分類報告）
python3 tests/adversarial/adversarial_harness.py \
  --manifest docs/phase2_adversarial_dataset/manifest.json \
  --mode reference

# 暫定・未決ケースも含めて全件厳密ゲートで検証する場合
python3 tests/adversarial/adversarial_harness.py \
  --manifest docs/phase2_adversarial_dataset/manifest.json \
  --mode reference --strict-all
```

## 2. Stage 2F 完了後の CLI（`--verify-cert`）受入実行

```bash
python3 tests/adversarial/adversarial_harness.py \
  --manifest docs/phase2_adversarial_dataset/manifest.json \
  --mode cli --binary ./kagero_tsume
```

`PHASE2_CONTRACTS.md` §5 の終了コード契約（`0=VALID`, `1=INVALID`, `2=UNKNOWN`）を自動検証します。

## 3. C++20 受入テストハーネス雛形（`verifier_adversarial_test_skeleton.cpp`）

```bash
# 仕様凍結前（スケルトン単体ビルド・マニフェスト＆全58ファイル実在確認）
c++ -std=c++20 -O2 -Wall -Wextra -DKAGERO_PROOF_LINKED=0 \
  tests/adversarial/verifier_adversarial_test_skeleton.cpp -o /tmp/adv_skeleton
/tmp/adv_skeleton docs/phase2_adversarial_dataset/manifest.json
```

Stage `2B`（`src/proof/independent_verifier.hpp`）確定後は `-DKAGERO_PROOF_LINKED=1` で直接リンクして使用します。
