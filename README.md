# Kagero-Tsume (陽炎詰)

ゼロ依存・単一ファイル C++20 詰将棋ソルバー（v0.6.3）。

## ビルド・実行
```bash
make
./kagero_tsume --self-test
./kagero_tsume --bench
./kagero_tsume --sfen "<SFEN>" [--shortest] [--unique] [--nodes 10000000]
```

## テスト
```bash
make test        # self-test + tests/test_phase2{a..f} + tests/test_cli_args.py
```
- phase2b / 2f のオラクル差分チェックは外部オラクル（`--list-moves` 対応）が必要。`KAGERO_ORACLE_BIN=<path> make test` で実行し、未設定ならスキップして `[TEST_SUMMARY] ... oracle=SKIPPED` と表示する。
- テストバイナリを直接実行した場合は従来どおり fail-closed（`KAGERO_ORACLE_BIN` 未設定で失敗）。スキップは `KAGERO_SKIP_ORACLE=1` を明示したときだけ。

macOS (Apple Silicon) では `-mcpu=apple-m2 -flto=thin` を付けてビルドする。それ以外の環境ではアーキテクチャ指定なしでビルドし、`make ARCHFLAGS=-march=native` で上書きできる。

## `--unique`（初手唯一性チェック）
- `--nodes` は全初手の**合計**予算。予算は未解決の初手に均等に配り、ノード上限だけで止まった初手は残り予算で再開する（TT は保持）。
- `--threads N` で各初手の探索を並列化する。
- 未解決の初手は `[?] <手> (<USI>): unresolved, reason=<理由>` と表示する。
- 最終行は `Uniqueness: UNIQUE | NOT_UNIQUE | NO_WINNING_MOVE | UNKNOWN`。`UNKNOWN`（未解決の初手が残って判定できない）のときだけ終了コード 2 を返す。
