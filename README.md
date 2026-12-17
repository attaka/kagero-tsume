# Kagero-Tsume (陽炎詰)

ゼロ依存・単一ファイル C++20 詰将棋ソルバー（v0.4.0）。

## ビルド・実行
```bash
make
./kagero_tsume --self-test
./kagero_tsume --bench
./kagero_tsume --sfen "<SFEN>" [--shortest] [--unique] [--nodes 10000000]
```

macOS (Apple Silicon) では `-mcpu=apple-m2 -flto=thin` を付けてビルドする。それ以外の環境ではアーキテクチャ指定なしでビルドし、`make ARCHFLAGS=-march=native` で上書きできる。

## `--unique`（初手唯一性チェック）
- `--nodes` は全初手の**合計**予算。予算は未解決の初手に均等に配り、ノード上限だけで止まった初手は残り予算で再開する（TT は保持）。
- `--threads N` で各初手の探索を並列化する。
- 未解決の初手は `[?] <手> (<USI>): unresolved, reason=<理由>` と表示する。
- 最終行は `Uniqueness: UNIQUE | NOT_UNIQUE | NO_WINNING_MOVE | UNKNOWN`。`UNKNOWN`（未解決の初手が残って判定できない）のときだけ終了コード 2 を返す。
