# Kagero-Tsume Independent Reference Oracle

`kagero-tsume` 本体探索器（`src/kagero_tsume.cpp`）およびその合法手生成器から完全に独立した、小規模局面向けの参照オラクル実装です。

## 特徴

- 単純な9×9配列盤面と generate-and-test による**完全独立のルール・合法手生成器**
- **TT・優越関係・df-pn・段階的合駒展開を一切使用しない**純粋な全幅AND/OR木探索
- `MATE` / `BOUNDED_NO_MATE` / `UNBOUNDED_NO_MATE` / `UNKNOWN` の4値判定
- 明示的な経路履歴スタック（`path_`）による経路依存性管理
- 未確定の数学的意味論（S1〜S8）をCLIフラグとしてパラメータ化（詳細: `docs/PROVISIONAL_SEMANTICS.md`）

## クイックスタート

```bash
cd oracle
./scripts/run_all.sh
```

`run_all.sh` は以下を一括実行します。
1. Releaseビルド（`tsume_oracle`）と ASan/UBSanビルド（`tsume_oracle_asan`）
2. 両バイナリでの内蔵セルフテスト（`O01`〜`O14`）
3. キュレーション32局面テスト（`tests/test_cases.json`）
4. 小規模242局面の網羅的検証と手数境界不変条件チェック
5. `kagero_tsume` 4モードとの差分テスト（計396実行）および独立PV検証

## 主なCLIコマンド例

```bash
# 単一局面の厳密最短探索（JSON出力）
./tsume_oracle --sfen "7kl/9/7G1/9/9/9/9/9/9 b RP 1" --max-plies 5

# 手数境界 d=0..5 の単調性スイープ検証
./tsume_oracle --sfen "7kl/9/7G1/9/9/9/9/9/9 b RP 1" --max-plies 5 --check-bounds

# 外部探索器が出力したPVの独立検証
./tsume_oracle --verify-pv --sfen "7kl/9/7G1/9/9/9/9/9/9 b RP 1" --pv "R*2b 2a3a 2b3b+"

# 暫定仕様ポリシーを切り替えて実行
./tsume_oracle --sfen "9/9/9/9/4k4/3R5/9/9/9 b - 1" \
  --prefix-moves "6f5f 5e6e 5f6f 6e5e" --max-plies 0 \
  --history-contract a --rep-threshold 4 --rep-key inferior_hand
```

## ドキュメント

- [暫定仕様と適合性チェックリスト](docs/PROVISIONAL_SEMANTICS.md)
- [検証報告書](docs/VERIFICATION_REPORT.md)
