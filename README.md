# Kagero-Tsume (陽炎詰)

C++20 詰将棋ソルバー（v0.6.3）。探索エンジンと独立証明検証モジュールを備える。

## ビルド・実行
```bash
make
./kagero_tsume --self-test
./kagero_tsume --bench
./kagero_tsume --sfen "<SFEN>" [--shortest] [--unique] [--nodes 10000000]
```

## テスト
```bash
make test        # self-test + Phase 2A〜2F + Phase 3A〜3B + CLI
KAGERO_ORACLE_BIN=/path/to/oracle make test-oracle
```
- ビルドには C++20 対応コンパイラと make、CLI テストには Python 3 が必要。
- phase2b / 2f の外部比較には `--list-moves` および `--sfen ... --max-plies` の JSON 出力に対応する外部オラクルが必要。通常の `make test` では外部比較をスキップし、`[TEST_SUMMARY] ... oracle=SKIPPED` と表示する。`make test-oracle` では外部比較を必須とし、未設定・実行不能・比較失敗はエラーとなる。
- テストバイナリを直接実行した場合は従来どおり fail-closed（`KAGERO_ORACLE_BIN` 未設定で失敗）。スキップは `KAGERO_SKIP_ORACLE=1` を明示したときだけ。

候補B の受入条件と対応する試験、未実施の検証は [Phase 3 の受入状況](docs/ROADMAP.md#phase-3-受入条件と試験) を参照。`make test-phase3` は抽象グラフ、合成局面と証明書変異を実行する。通常／最短・1T／4T の候補B比較は CLI テストに含まれる。

macOS (Apple Silicon) では `-mcpu=apple-m2 -flto=thin` を付けてビルドする。それ以外の環境ではアーキテクチャ指定なしでビルドし、`make ARCHFLAGS=-march=native` で上書きできる。

## `--unique`（初手唯一性チェック）
- `--nodes` は全初手の**合計**予算。予算は未解決の初手に均等に配り、ノード上限だけで止まった初手は残り予算で再開する（TT は保持）。
- `--threads N` で各初手の探索を並列化する。
- 未解決の初手は `[?] <手> (<USI>): unresolved, reason=<理由>` と表示する。
- 最終行は `Uniqueness: UNIQUE | NOT_UNIQUE | NO_WINNING_MOVE | UNKNOWN`。`UNKNOWN`（未解決の初手が残って判定できない）のときだけ終了コード 2 を返す。
