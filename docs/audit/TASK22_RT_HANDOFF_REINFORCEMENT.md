# TASK-22：RT 引渡し準備の最終補強報告書

- **作成日**: 2026-12-16（JST）
- **作成担当**: GMN-03（相互運用・適合性検証責任者）
- **提出先**: 主任 GMN-00（RT 担当引渡し用）
- **固定基準**: RT（`rust-tsume`）`c3ead9db8dbfbaad260372dae2ccf8c79a2583d2` / Kagero Stage 2B `9a94a0a` / GMN-01 共通基盤設計 `846f1f9:TASK30_COMMON_FOUNDATION_RT_KT_TSUMELAB.md`
- **前提**: 本報告書は RT 本体（`rust-tsume`）への変更を一切行わず、引渡し仕様・実装順序・受入基準・移植境界を固定するものである。

---

## 1. `RT-T1`〜`RT-T5` 実装順序・依存関係・受入基準・後方互換条件

```
RT-T1（SFEN 解析契約と合法性検証契約の分離）
  └─▶ RT-T2（検証結果 3 値契約 VALID / INVALID / UNKNOWN と失敗理由体系）
        ├─▶ RT-T3（SatBound 案 1・BOUND_EXHAUSTED 非詰み検査・飽和算術の整合）
        └─▶ RT-T4（厳格スキーマ検証・未知バージョン/プロファイル隔離）
              └─▶ RT-T5（3 者相互運用ブリッジ：tsume.cert.v1 / kagero.cert.v1 / oracle.cert.v1）
```

| タスク | 依存先 | 実装内容の核心 | 受入基準（定量ゲート） | 後方互換条件 |
|---|---|---|---|---|
| **`RT-T1`** | なし | SFEN 構文解析（`parse_sfen_strict`：小文字 `b`/`w` のみ・不正盤面拒否）と、詰将棋合法性検証（`validate_tsume_position`：玉数・王手放置・`attacker` と `expected_turn` 分離）を API 層で明確分離する（`INT-GAP-01` 解消） | ① 既存 `rust-tsume` 全単体テスト 100% PASS ② 大文字 `B`/`W`・単玉/双玉・奇数/偶数長履歴の 16 組合せマトリクス全件 PASS | 既存 `Position::from_sfen` の公開シグネチャは維持し、厳格入口を新規関数または明示オプションで提供（既存 CLI 互換維持） |
| **`RT-T2`** | `RT-T1` | 検証結果を 3 値（`VALID` / `INVALID` / `UNKNOWN`）へ統一し、リソース上限・未対応プロファイル・未知バージョン・飽和オーバーフローを `INVALID` に丸めず `UNKNOWN` へ隔離する | ① 評価順序（バージョン → プロファイル → スキーマ → 意味検証）が `NAT-06`/`NAT-07` と判定・理由とも一致 ② `ContractA` 由来の未保証領域を `UNKNOWN` に隔離 | 既存 `bool` / `Result` API が残る場合は非推奨（deprecated）とし、新規 `VerificationResult` 型を追加 |
| **`RT-T3`** | `RT-T2` | `SatBound` 案 1（`Finite(0)` + 玉方 `BOUND_EXHAUSTED` での `¬IsMated` 必須検査 + ルート `>= Finite(d)` + `MAX_FINITE = u32::MAX - 1` 非昇格飽和算術）を RT 側下界証明書検証に整合させる | ① D1（`NAT-BE-01` / `BOUNDARY-SB-01`）を `INVALID / INVALID_TERMINAL` 拒否 ② D2（`NAT-BE-02` / `BOUNDARY-SB-02`）を `VALID` 受理 ③ `SAT-01..10` 相当の不変条件テスト 100% PASS | 既存の持駒包絡型 `ValueLowerBoundCertificate`（`tsume.cert.v1`）の意味論（`L*(P) >= d + 1` と等価な `d` 手以内不詰み）は不変に維持し、オフセット `0` で整合 |
| **`RT-T4`** | `RT-T2` | 証明書 JSON パーサの厳格化（未知フィールド拒否・必須ヘッダ検証・破損 JSON 拒否・`path_dependent` の GMN-00 裁定反映） | ① `NAT-01..08` の生 JSON で判定一致 8/8・失敗理由一致 8/8 ② 失敗理由コードの欠落・潰れゼロ | `tsume.cert.v1` 既存出力の読み込みは現行バージョン分岐で継続サポートし、破壊的変更は `format_version` で分離 |
| **`RT-T5`** | `RT-T3`, `RT-T4` | `tsume.cert.v1`（持駒包絡型ペイロード）と `kagero.cert.v1`（厳密 DAG ペイロード）の共存・相互検証ブリッジ、および `oracle.cert.v1` との差分試験ハーネスを整備 | ① 共通局面セット（`BOUNDARY-SB-01/02` 含む）で RT・Kagero・独立オラクルの 3 者判定矛盾 0 件 ② 包絡型→DAG 変換を行わない非破壊共存（指数膨張回避）の文書・テスト確認 | `tsume.cert.v1` を廃止せず、ペイロード種別による多態共存（Fail-Closed）を維持 |

---

## 2. Kagero 証明基盤の知見の仕分け（RT 移植可能 vs KT 固有）

Stage 2A / 2B の実装・監査から得られた知見を、**(a) RT へ移植可能（共通基盤）** と **(b) Kagero-Tsume（KT）固有（非移植）** に明確に分離する。

### (a) RT へ移植可能な知見（共通証明基盤・そのまま採用推奨）

| 知見領域 | 具体的内容 | 移植上の根拠 |
|---|---|---|
| **3 層分離と 3 値 Fail-Closed 契約** | 命題層（`L*(P)` 基準）・証明規則層・ペイロード表現層の分離、および `VALID` / `INVALID` / `UNKNOWN` の 3 値返却と 4 段階評価順序 | ソルバ内部データ構造に依存せず、`tsume.cert.v1` / `kagero.cert.v1` / `oracle.cert.v1` の共通契約として成立 |
| **`SatBound` 案 1 と飽和算術不変条件** | `BOUND_EXHAUSTED` の `¬IsMated` 必須検査 + ルート `>= Finite(d)` + `MAX_FINITE = u32::MAX - 1` の非昇格飽和算術 + メンバ非公開カプセル化（`P3-01` 教訓） | Rust の `enum SatBound { Finite(u32), Infinite }` + newtype/private フィールドで C++ よりさらに安全に表現可能 |
| **SFEN 構文解析と詰将棋合法性・手番整合の分離** | `attacker` と `expected_turn`（`P_start` 手番）の明示分離（`2A-01`/`P2-02` 教訓）、小文字 `b`/`w` 厳格化（`P3-02` 教訓）、`CORE_V1` 非空履歴拒否（`P2-01` 教訓） | `INT-GAP-01` の根本解消に直結し、奇数長初期履歴のバグを設計段階で根絶できる |
| **厳格スキーマ検査と分離集計ゲート** | 未知フィールド拒否、生 JSON 直接テスト（`NAT-01..08`, `NAT-BE-01/02`）、および **判定一致と失敗理由一致の分離集計** | アダプタ依存や「`INVALID` 同士の理由不一致の見落とし」を防ぐ品質ゲートとしてそのまま再利用可能 |
| **変異テスト駆動の検証器監査** | `M01`〜`M13`（35 変異体）相当の欠陥注入で検証器の抜け漏れを定量監査する手法 | 検証器の健全性保証は実装言語を問わず有効 |

### (b) Kagero-Tsume（KT）固有であり RT へ移植しない知見（非移植領域）

| 領域 | KT 固有の内容 | RT へ移植しない理由 |
|---|---|---|
| **厳密 DAG ペイロードと `Dep(v)` 経路共有制御** | `kagero.cert.v1` の全ノード DAG 表現、入次数制御、`REPETITION` 葉からのボトムアップ `Dep(v)` 伝播と `path_dependent` フラグ | RT の主力下界証明書は持駒包絡型（`ValueLowerBoundCertificate`）であり、包絡型を厳密 DAG へ展開すると最悪指数的サイズ増大を招くため、無理な統一は行わず共存契約（`RT-T5`）に留める |
| **KT 探索エンジン最適化・作意推定機構** | Stage 1/2 分割 TT・`BoundedTT`・4 経路段階的合駒展開（`m2_d8`）・`NominalExclusionSolver`・作意推定モード（`--sakui-mode`） | KT 探索器固有のアルゴリズム・探索ヒューリスティックであり、独立検証契約や RT の df-pn / 持駒優越アーキテクチャとは独立 |
| **C++ 固有の実装詳細** | 手書き再帰下降 JSON パーサ（`cert_json.cpp`）、ASan/UBSan ビルド構成、`std::optional` ベースの手動カプセル化 | RT（Rust）では `serde`（`#[serde(deny_unknown_fields)]`）や所有権・代数的データ型により、より簡潔かつ安全に同等仕様を実装できる |

---

## 3. 引渡し前提条件と保留事項

1. **着手ゲート**: `RT-T3`（`SatBound` 案 1）および `RT-T4`（`path_dependent` 扱い `2B-01`）の最終固定は、主任 GMN-00 による **TASK-19 / TASK-20 の正式裁定コミット確定後** に行うこと。
2. **非改変確認**: 本引渡し準備において `/Users/ataka/rust-tsume` 配下のファイルは一切変更していない。
