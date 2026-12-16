# RT / Kagero-Tsume 相互運用研究タスク計画（RESEARCH_TASKS）

本書は、両リポジトリ本体（`kagero-tsume` `f986517`/`fd196e2`、`rust-tsume` `c3ead9d`）への変更を行わない研究フェーズとして、相互運用実現に向けた段階的研究タスクを定義する。

---

## 1. タスク一覧と依存関係

| タスクID | 名称 | 主担当候補 | 依存 | 内容・検証対象 | 完了条件（AC） |
| --- | --- | --- | --- | --- | --- |
| **INTEROP-01** | 合法手集合の直接差分検証 | GMN-02, GMN-03 | なし（最優先） | 単玉 `core.v1` 条件下で RT と Kagero の `Legal_atk(P)` / `Legal_def(P)` を USI 集合比較（境界・ランダム局面） | 差分 0 件。不一致があれば最小再現 SFEN を記録し仕様/実装課題を確定 |
| **INTEROP-02** | 数学的仕様の反例・境界監査 | GMN-01 | なし | `MATHEMATICAL_MODEL.md` の定理 1〜4・反例 1〜4、`ContractA/B`、初回再到達 vs `PerpetualCheck(4)` の厳密査読 | 未証明事項への見解と反例有無の確定報告 |
| **INTEROP-03** | `tsume.cert.v1` スキーマ・変換仮説検証 | GMN-03, GMN-00 | INTEROP-01 | RT `ProofDag`/`DisproofCertificate` ⇔ `tsume.cert.v1` のプロトタイプ変換（外部スクリプト）と双方向変換可能性の検証 | `mate` / `value_upper_bound` / `no_mate` の変換成功率と制約の確定 |
| **INTEROP-04** | 下界証明（`value_lower_bound`）互換性調査 | GMN-03, GMN-01 | INTEROP-02 | RT 側の `LengthBounds.lower` から `ValueLowerBoundCertificate` 相当を抽出可能か、あるいは RT 側拡張要否の調査 | 変換可能性の可否判定と必要拡張コストの報告 |
| **INTEROP-05** | 敵対的証明書スイート相互投入 | GMN-04 | INTEROP-03 | `PHASE2_TEST_PLAN.md` 22 パターン＋相互運用特有の攻撃（位置ゲーム迂回・Contract すり替え）を双方へ投入 | 双方の検証器が `Invalid` / `Unknown` を仕様通り分離返却すること |
| **INTEROP-06** | TsumeLab 接続契約 PoC 設計 | GMN-00, GMN-03 | INTEROP-03 | `VERIFICATION_PROTOCOL.md` §4 の共通 JSON レスポンス契約と不一致アーティファクト保存形式の詳細化 | TsumeLab 側で追加改修すべき項目リストの確定 |

---

## 2. 外部研究からの受入・記録ルール

1. 各タスクの成果物は `docs/intake/` または `tools/rt_interop/` 等へ独立配置し、`src/kagero_tsume.cpp` および `rust-tsume/src/**` を直接編集しない。
2. 提出された成果物は `docs/PHASE2_DECISIONS.md` の受入ログへ記録し、仕様正本（`docs/interop/*.md` および凍結前 Phase 2 仕様）との整合性を照合する。
3. 本研究タスク群から得られた知見は、Phase 2 仕様凍結の判断材料として統合する。
