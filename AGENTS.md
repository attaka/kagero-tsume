# Kagero-Tsume 開発・マージ前レビュー規約

## Git 運用（ローカル完結）
- `main` への直接コミット禁止。必ず作業ブランチを作成し、`git merge --no-ff` でローカル `main` に統合する。
- `git push` や GitHub PR 作成は行わない（ローカルリポジトリ完結）。
- 並列作業時は `git worktree` を使用し、他セッションの作業ツリーを汚さない。
- 非公開の KIF・SFEN や生成物（`web/` やバイナリ等）はコミットしない。回帰テストには合成局面のみ使用する。

## マージ前レビュー・ゲート（`main` 統合前の必須チェック）
`git merge --no-ff` を実行する前に、以下を必ず確認する。

1. **最新 `main` との差分確認**
   - 他ブランチが先に `main` へ入っている場合は最新 `main` を取り込んだうえで、`git diff main...HEAD` を確認する（可能なら実装セッションとは別視点でレビューする）。
2. **探索4系統の横串チェック**
   - 証明駒（`proof_hand`）・反証駒（`disproof_hand`）・TT / BoundedTT（`bdom_`）の優越判定・合駒判定・並列同期に触れる変更では、以下の4系統すべてに漏れや非対称がないか確認する。
     - `mid()`（1スレッド通常探索）
     - `mid_worker()`（並列通常探索）
     - `mid_bounded()`（1スレッド `--shortest` 探索）
     - `mid_bounded_worker()`（並列 `--shortest` 探索）
   - 1T と並列は同じテンプレート本体を共有している（`mid()` / `mid_worker()` → `mid_impl<PAR>`、`mid_bounded()` / `mid_bounded_worker()` → `mid_bounded_impl<PAR>`）。本体を直せば両方に入るが、`if constexpr (PAR)` / `PAR &&` で分岐しているワーカー専用部分（停止フラグ・ノード集計・TT 再読込・ポートフォリオ選択）は個別に確認する。
3. **ビルド・回帰テスト**
   - `make` が `-Wall -Wextra -Werror` で警告ゼロであること。
   - `./kagero_tsume --self-test` が全件 PASS すること。
   - 新しい探索経路や TT 最適化を追加した場合は、通常探索・`--shortest`・1T / 4T を通る合成回帰テストを同じブランチに同梱すること。
4. **証明健全性の確認**
   - 既知の難問や過去バグ再現局面において、`verified=NO`（誤詰み・証明木不整合）が 0 件であることを確認する。

## 用語規約
- 作品の意図手順・データベース基準手順を指す語は「作意」で統一する。
