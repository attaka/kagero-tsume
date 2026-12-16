# TASK-18：`rust-tsume`（RT）改善引渡し最終チェックリスト

- **作成担当**: GMN-03（相互運用・適合性検証責任者）
- **対象リポジトリ**: `attaka/rust-tsume`（基準 SHA: `c3ead9db8dbfbaad260372dae2ccf8c79a2583d2` — **本体未変更・別途承認まで変更禁止**）
- **詳細仕様参照**: [TASK09_RT_IMPROVEMENT_SPEC.md](file:///Users/ataka/kagero-tsume/docs/audit/TASK09_RT_IMPROVEMENT_SPEC.md), [TASK14_RT_HANDOFF_PACKAGE.md](file:///Users/ataka/kagero-tsume/docs/audit/TASK14_RT_HANDOFF_PACKAGE.md)

---

## 1. `RT-T1`〜`RT-T5` 依存関係グラフと実行順

```
RT-T1 (src/board.rs: from_sfen_impl 先行ゼロ・末尾孤立数字拒否) ──┐
                                                                    ├──▶ RT-T4 (src/proof.rs & core.v1 入口 2段階検証強制)
RT-T2 (Board::validate_legal_position 公開 API 新設) ──────────────┤        │
  └──▶ RT-T3 (src/counterfactual.rs 重複検査整理・互換維持) ────────┴────────┴──▶ RT-T5 (回帰 8 件 + INTEROP-01 三者差分再実測)
```

---

## 2. 後方互換性契約（破壊禁止リスト）

| 既存 RT API / テスト資産 | 保証する契約 | 検証方法 |
| --- | --- | --- |
| `Board::from_sfen(&str) -> Result<Board, String>` | 既存の関数シグネチャ不変。正当な SFEN に対して 100% 後方互換（先行ゼロ `0P`・末尾孤立数字の明確な構文バグのみ `Err` 化）。 | `cargo test` 全既存テスト無改変 PASS |
| `Board::from_sfen_unchecked(&str)` | 駒総数・合法性検査を課さない合成コーパス・ハッシュ性質テスト専用エントリとして完全温存。 | 既存ベンチマーク・ハッシュ性質テスト PASS |
| `counterfactual::validate_cf_position(&Board)` | 既存呼び出し元の期待挙動を破壊しない（非手番玉王手放置検査はオプション分離）。 | `counterfactual` 単体テスト PASS |

---

## 3. 三者差分検証手順（ゲート B 解除実行プロトコル）

RT 実装承認・`RT-T1`〜`RT-T4` 完了後、以下の手順で三者差分検証を実行する：

1. **RT 単体回帰（`RT-T5` 前半）**: `cargo test --test sfen_position_validation` で `RT-REG-01..08` 全 8 ケース PASS および `cargo test` 全体退行 0 を確認する。
2. **三者合法手差分（`INTEROP-01` 63 ケース）**:
   - 比較対象: Kagero（`f986517` および Stage 2B 独立ルール生成器）、RT（`RT-T1..T4` 適用後 SHA）、GMN-02 独立オラクル（`9ad2e9f`）。
   - 判定基準:
     - 合法 `remaining` 57 ケース：合法王手・合法応手集合 **57/57（100%）完全一致**。
     - 異常 SFEN 5 ケース（`I31`, `O32_C29..C32`）：3 者とも拒否で **5/5（100%）完全一致**（`INT-GAP-01` 解消）。
     - `explicit` 1 ケース（`I12`）：RT `explicit` と KT `UNKNOWN (UNSUPPORTED_PROFILE)` の契約分離一致。
3. **証明検証入口確認**: 異常 SFEN 5 ケースを RT の独立証明検証 API へ投入し、パニック・`UNKNOWN` ではなく **`INVALID (MALFORMED_HEADER_OR_SFEN)`** を返すことを確認する。

---

## 4. 引渡し受入条件（Gate B Readiness Sign-off）

- [ ] `RT-T1`〜`RT-T5` の各タスクが独立 PR／コミットで完了し、RT 本体変更承認後に適用されていること。
- [ ] 上記 §2（後方互換性）および §3（三者差分 62/62 一致＋`explicit` 1 件分離）が実測ログ付きで確認されていること。
- [ ] 現時点では **引渡し仕様パッケージ完成（RT 本体未変更・承認待ち）** として GMN-00 へ引き渡す。
