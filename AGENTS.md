# Kagero-Tsume 開発規約（pstack 準拠）

開発の進め方は [pstack](https://github.com/cursor/plugins/tree/main/pstack) に従う。この文書は、pstack にない kagero 固有の規則だけを定める。食い違う場合はこの文書を優先する。

## 進め方
- pstack は `.claude/settings.json` で有効になる。小さな修正を除き、`/pstack:poteto-mode` で始め、作業に合う playbook（bug-fix / perf-issue / refactoring / feature など）に従う。
- pstack のスキルの多くは Skill ツールから呼べない。エージェントが自分で使うときは、プラグイン内の `skills/<name>/SKILL.md` を読んで従う。Cursor 用の名前は `docs/harness/claude-code.md` の表で読み替える。
- `cursor-team-kit`（`/deslop`、`control-cli`）は導入していない。`/deslop` の代わりに差分を自分で見直し、`control-cli` の代わりに `./kagero_tsume` を実際に動かして検証する。

## PR（opening-a-pr）
- `main` へ直接コミット・push しない。`main` から切った worktree で作業し、小さなコミットに整理して最新 `main` に rebase する。force push は自分のブランチに `--force-with-lease` でのみ行う。
- 1 PR = 1 目的。Draft にせず、レビュー待ちで作成する。
- タイトルは `type(scope): subject`。本文は 40 行以内で、`## Why` / `## What changed` / `## Scope` / `## Tradeoffs` / `## Blast Radius` / `## Verification` の順に書き、空の見出しは省く。
- `## Blast Radius` に「探索4系統の横串チェック」の結果を書く。探索に触れない変更は「探索: 変更なし」とする。
- 非公開の KIF・SFEN や生成物（`web/`、バイナリ等）はコミットしない。回帰テストには合成局面だけを使う。

## 検証
PR を作成する前に確認し、結果を `## Verification` に書く。

1. `make` が `-Wall -Wextra -Werror` で警告ゼロ。
2. `./kagero_tsume --self-test` が全件 PASS。
3. 既知の難問と過去バグの再現局面で、`verified=NO`（誤詰み・証明木不整合）が 0 件。
4. 探索に触れる変更では、1T と 4T の差分比較結果（判定の矛盾件数など）を載せる。
5. 新しい探索経路や TT 最適化には、通常探索・`--shortest`・1T / 4T を通る合成回帰テストを同じ PR に含める。
6. 性能の数値は `benchmark-checklist` で点検してから載せる。

### 探索4系統の横串チェック
証明駒（`proof_hand`）・反証駒（`disproof_hand`）・TT / BoundedTT（`bdom_`）の優越判定・合駒判定・並列同期に触れる変更では、次の4系統に漏れや非対称がないか確認する。

| | 1スレッド | 並列 |
|---|---|---|
| 通常探索 | `mid()` | `mid_worker()` |
| `--shortest` | `mid_bounded()` | `mid_bounded_worker()` |

1T と並列は `mid_impl<PAR>` / `mid_bounded_impl<PAR>` を共有する。本体の修正は両方に入るが、`if constexpr (PAR)` / `PAR &&` で分岐するワーカー専用部分（停止フラグ・ノード集計・TT 再読込・ポートフォリオ選択）は個別に確認する。

## マージ（shipping）
次をすべて満たせば、エージェントがマージしてよい。欠けていればマージせず、理由を報告してユーザーの判断を待つ。

1. コードを書いていない検証エージェントが実バイナリを動かし、PR に `PASS` または `PASS+NOTES` を付けている。以後に head が変わったら `git patch-id` で差分の同一性を確かめ、変わっていれば再検証する。
2. マージ直前の head SHA で必須 CI がすべて success（skipped は除く）、かつ `mergeable_state` が `clean`。
3. 上記「検証」の該当項目が PR 本文にそろっている。
4. 未解決のレビュー指摘（changes requested、未対応のスレッド、妥当な bot 指摘）がない。
5. ユーザーが「待って」「マージしないで」と指示していない。

常にユーザーの承認が要る変更: `AGENTS.md`、CI 設定（`.github/workflows/`）、`--no-nominal` 等の既定値・終了コード・出力契約。ゲートの緩和をエージェントが自分で決めない。

マージは squash で、確認した head SHA を指定する（`gh api -X PUT repos/{owner}/{repo}/pulls/{n}/merge -f merge_method=squash -f sha=<head>`）。スタックは下から1件ずつマージし、次の PR の base を `main` に付け替える。マージ後は SHA をユーザーに報告する。

## 用語
作品の意図手順・データベース基準手順を指す語は「作意」で統一する。
