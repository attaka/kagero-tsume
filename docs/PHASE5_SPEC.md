# Phase 5：探索予算・性能計測の標準化 — 仕様（5-1）

## 1. 範囲
ROADMAP Phase 5 のうち、5-1 は「計測値の構造化」だけ。RT との同条件比較・メモリ上限の強制・作品集合での計測は後続（§4）。

## 2. `kagero.result.v1` の `stats`（追加フィールド）
`--json` の出力に `stats` を足した（既存キーは不変）。値はすべて数値。

| キー | 意味 |
|---|---|
| `nodes`, `tt_hits`, `mate1_hits`, `mudaai_skips`, `tca_bumps`, `loop_cuts`, `inter_nodes` | 探索カウンタ（`SolveStats`） |
| `search_ms`, `verify_ms`, `elapsed_ms` | 探索・証明検証・全体の時間（ms） |
| `nps` | `nodes / search_ms`（`search_ms` が 0 なら 0） |
| `peak_rss_kb` | プロセスのピーク常駐メモリ（KB、`getrusage`）。取得できなければ -1 |
| `threads`, `tt_mb` | 実行時の設定 |
| `node_limit`, `time_limit_ms` | 予算（`time_limit_ms` が 0 なら無制限） |

- `peak_rss_kb` は起動からの最大値で、処理段階ごとの内訳ではない。段階別メモリは未計測。
- 予算の消費量（`nodes` と `node_limit` など）を同じオブジェクトに置き、予算切れの判定を外から再現できるようにした。予算切れは従来どおり `strict.reason` に出る。

## 3. ベンチマーク
`bench/run_kagero_bench.py` は標準出力の正規表現解析をやめ、`--json` の `stats` と `strict` を読む。`/usr/bin/time -l`（macOS 限定）への依存もなくなった（`peak_rss_kb` は `stats` から）。

## 4. 未実施（後続）
- ノード数・時間以外の予算（メモリ上限の強制、TT 容量との関係）の契約と強制。
- 証明検証・最短化・無駄合判定・作意列挙・完全性判定を含めた予算の一元管理（処理段階ごとの消費量）。
- RT と同一の作品集合・ハードウェア・条件での比較（解題率、最短認証率、作意一致率、完全性判定一致率、NPS）。formal-50・長編・既知の難問を含む作品集合は、公開できるものだけを `bench/` に置く。非公開データは入れない。
