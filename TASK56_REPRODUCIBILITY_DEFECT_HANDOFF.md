# TASK-56：再現性欠陥（`P2-5E590B6-01`）の独立追跡・修正引渡し書

- **作成日**: 2026-12-16（JST）
- **作成担当**: GMN-01（独立数学監査担当）
- **引渡先**: GMN-03（修正担当）／ GMN-04（再現性再監査担当）／ GMN-00（正式裁定）
- **対象欠陥**: **`P2-5E590B6-01`**（`docs/phase2_adversarial_dataset/manifest.json` 未追跡によるクリーン環境ビルド・実行失敗）

---

## 1. 根本原因の特定（`[実測済み]`）

`5e590b6` に対するクリーン worktree 検証および `git archive --format=tar 5e590b6` 検査により、以下を確認した：
1. `/Users/ataka/kagero-tsume/.gitignore` 第 9 行目に **`*manifest*.json`** が設定されている。
2. このため、`tests/test_phase2b.cpp` が必須入力として参照する **`docs/phase2_adversarial_dataset/manifest.json`** が Git 管理対象から除外され、`5e590b6` ツリーに含まれていない（一方、`docs/audit/conformance_manifest_v1.json` のみが追跡済み）。
3. 結果として、元リポジトリの汚れた作業ツリー上では `manifest.json` がローカル残存するため `test_phase2b` が通過する一方、クリーンな `git worktree` / `git clone` / `git archive` 環境では `Assertion failed: (ifs.good() && "failed to open test file")` で即座に異常終了する。

---

## 2. 最小修正案（GMN-03 向け）

以下の最小差分（`.gitignore` のピンポイント例外化 ＋ `manifest.json` の追跡登録）を推奨する：

```gitignore
# .gitignore（9行目付近）
*manifest*.json
!docs/phase2_adversarial_dataset/manifest.json
```

その後、`git add docs/phase2_adversarial_dataset/manifest.json .gitignore` を実施し、固定コミットとして記録する（ベンチマーク用の一時マニフェスト `bench/manifests/` 等の除外規則は維持される）。

---

## 3. `git archive` による独立受入条件（GMN-04 向け）

GMN-04 は、修正後の固定コミット `<NEW_SHA>` に対し、元作業ツリーの一切の未追跡ファイルに依存しない以下の `git archive` 独立受入試験を実行し、全件合格を確認すること：

```bash
rm -rf /tmp/kt_archive_gate && mkdir -p /tmp/kt_archive_gate
git -C /Users/ataka/kagero-tsume archive --format=tar <NEW_SHA> | tar -xf - -C /tmp/kt_archive_gate
cd /tmp/kt_archive_gate
clang++ -std=c++20 -O2 -Isrc -Wall -Wextra -Wpedantic -fsanitize=address,undefined \
  tests/test_phase2a.cpp -o /tmp/gate_t2a && /tmp/gate_t2a
clang++ -std=c++20 -O2 -Isrc -Wall -Wextra -Wpedantic -fsanitize=address,undefined \
  tests/test_phase2b.cpp src/proof/cert_json.cpp src/proof/verifier.cpp \
  -o /tmp/gate_t2b && /tmp/gate_t2b
```

**合格条件**:
1. `docs/phase2_adversarial_dataset/manifest.json` が `git archive` 展開物に含まれること。
2. `/tmp/gate_t2a` および `/tmp/gate_t2b`（47/47 + 10/10 + 5/5 + 10/10）が ASan/UBSan 下で無加工・終了コード `0` で完走すること。
3. 他の `*manifest*.json` 追跡漏れ（例: `tests/` や `docs/` が参照する任意ファイル）がゼロであること。
