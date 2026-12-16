# Kagero-Tsume Phase 2 実装計画書（PHASE2_IMPLEMENTATION_PLAN）

本書は、Phase 2 仕様凍結後に実施する **Stage `2A`〜`2G`** の段階的実装計画、依存関係、対象ファイル、受入基準（AC）、必須回帰テスト、および各段階の独立レビュア担当を定義する。
※本計画は仕様凍結承認後の実行計画であり、現時点では `src/` の変更は一切実施していない。

---

## 1. 段階依存関係

```
2A (ExactBoardKey / Profile / 初期履歴 / SatBound / VerifyBudget 型基盤)
 └─▶ 2B (IndependentVerifier コア + JSON厳格パーサ + TCB素朴差分テスト)
       ├─▶ 2C (Mate / ValueUpperBound 抽出器 + hand_ge 非変換分離)
       ├─▶ 2D (ValueLowerBound 抽出器 + 最短性上下界統合)
       ├─▶ 2E (NoMate 位置不変戦略抽出器)
       └─▶ 2F (kagero.cert.v1 CLI --export-cert / --verify-cert + tsume.cert.v1 アダプタ)
             └─▶ 2G (三者差分・formal-52 退行ゼロ・サニタイザ・最終凍結後受入)
```

---

## 2. 段階別詳細（対象ファイル・AC・回帰テスト・独立レビュア）

| Stage | 概要・対象ファイル（予定） | 受入基準（AC） | 必須テスト・回帰 | 独立レビュア |
| --- | --- | --- | --- | --- |
| **2A** | **型・基盤整備**<br>`src/proof/types.hpp`, `src/proof/board_key.hpp`, `src/proof/sat_bound.hpp` | ・`ExactBoardKey`（盤面+持駒+手番完全一致）実装<br>・`SatBound`（`Infinite \| Finite(0..UINT32_MAX-1)`）実装<br>・`VerifyBudget` 構造体と `core.v1` / 内部プロファイル定義 | 単体テスト：`ExactBoardKey` 衝突ゼロ、`SatBound` オーバーフロー検知（`ADV-08D` 基礎）、`PRE-03a` 補完・超過拒否 | **GMN-01 / GMN-03** |
| **2B** | **独立検証器・厳格パーサ**<br>`src/proof/verifier.hpp`, `src/proof/verifier.cpp`, `src/proof/cert_json.cpp` | ・`DfPnSolver` / TT 非参照（ビルド分離）<br>・未知 JSON フィールド拒否、4 段階評価順厳守<br>・`AncUnion`/`Reach`・`Dep(v)`・履歴 5 条件・`ContractA`/`B` 実装 | ・敵対データセット **47 件全一致**（偽受入 0）<br>・素朴疑似合法手差分テスト（単玉/双玉/打歩詰/二歩/ピン）<br>・`THM-DAG-01`, `ADV-06C` 拒否 | **GMN-03 / GMN-04** |
| **2C** | **詰み・上界抽出器統合**<br>`src/proof/extractor_mate.cpp`, `src/kagero_tsume.cpp`（境界接続） | ・探索結果と証明結果の独立管理<br>・`hand_ge` カット依存時は `REPETITION` 変換禁止（再構築または `UNKNOWN`） | `SOL-01`〜`SOL-04`, `SOL-11`（1T/4T 別証人全 `VALID`）, `T42` 100 回連続実行 | **GMN-01 / GMN-04** |
| **2D** | **有界下界・最短性統合**<br>`src/proof/extractor_lb.cpp`, `src/kagero_tsume.cpp` | ・`initial_history_moves == []` 時のみ $n=1$ または $\text{Mate}_{\le n} \land \text{NoMate}_{\le n-2}$ で `strict_mate_exact`<br>・抽出失敗時は `strict_mate_upper_bound` へ安全降格 | `SOL-08`（`T08` 5 手詰の上下界統合）、`ADV-03D`, `ADV-05B/C`, `ADV-06C / CNT-01` | **GMN-01 / GMN-02** |
| **2E** | **無制限不詰み抽出器**<br>`src/proof/extractor_nomate.cpp` | ・閉じた位置不変戦略のみ出力（`BOUND_EXHAUSTED`/`REPETITION` 禁止）<br>・`hand_ge` / 非空履歴時は `UNKNOWN` 降格 | `BASE-04`, `ADV-03A/B/C`, `ADV-04B`, `ADV-06C`（`UNKNOWN` 降格確認） | **GMN-01 / GMN-04** |
| **2F** | **永続化 CLI・外部相互運用境界**<br>`src/cli_cert.cpp`, `src/proof/interop_core_v1.cpp` | ・`--export-cert` / `--verify-cert` 別プロセス（TT ゼロ）検証一致<br>・終了コード `0=VALID / 1=INVALID / 2=UNKNOWN`<br>・`tsume.cert.v1` 3 層変換（`UNKNOWN` 隔離） | `TV-01`〜`TV-14`、`ADV-11A`〜`11F`、1 バイト／1 手改ざん拒否テスト | **GMN-03** |
| **2G** | **統合検証・退行ゼロ確認**<br>`tests/phase2_*`, ベンチマーク・サニタイザ | ・`-Wall -Wextra -Werror` 警告 0<br>・ASan + UBSan + TSan エラー 0<br>・`formal-52`（4T 20M）で Phase 1 (`f986517`) 比退行 0<br>・`search_ms` / `cert_build_ms` / `verify_ms` 分離計測 | ・`tsume_oracle`（`225e241`）小規模差分（オラクル `UNKNOWN` 時は `IndependentVerifier` で確認）<br>・RT（`c3ead9d`）`core.v1` ゲート A/B 分離確認 | **GMN-02 / 全員** |
