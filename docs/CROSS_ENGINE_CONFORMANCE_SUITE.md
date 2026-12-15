# CROSS_ENGINE_CONFORMANCE_SUITE — RT / Kagero-Tsume 移植可能性評価および共通適合性テストスイート構成案

- **作成担当**: GMN-04（独立反例探索・敵対的テスト設計）
- **監査フェーズ**: Phase 2-ADV-v3（TASK-05）
- **突合参照元**: GMN-03 `docs/interop/CORE_PROFILE.md`, `CERTIFICATE_COMPATIBILITY_MATRIX.md`, `DIFFERENTIAL_TEST_REPORT.md`（RT `c3ead9d` 実測）、GMN-00 `PHASE2_DECISIONS.md` (`AD-05`, `AD-07`)

---

## 1. 全 61 敵対的ケースの 3 種類分類（移植可能性評価）

`manifest.json` v3 の全 61 証明書ケースに対し、各ケースの `portability_class` を付与し、以下の 3 種類へ厳密分類した。

| 分類 (`portability_class`) | 件数 | 定義 | 対象ケース ID |
|---|---|---|---|
| **共通意味論（`common_semantics`）** | **35 件** | `core.v1`（単玉・`remaining`・基本モデル・打歩詰禁止・`ContractB`・厳密 `ExactBoardKey`）上で Kagero-Tsume と RT (`rust-tsume`) の双方が同一の `VALID`/`INVALID` 判定を返すべき数学的健全性中核ケース | `BASE-01`〜`04`, `ADV-01A`〜`01E`, `ADV-02A`〜`02C`, `ADV-02E`〜`02F`, `ADV-03A`〜`03C`, `ADV-04A`〜`04B`, `ADV-04D`, `ADV-05A`, `ADV-05D`, `ADV-06B`, `ADV-06E`, `ADV-07A`〜`07C`, `ADV-08A`〜`08C`, `ADV-09A`〜`09C`, `ADV-10E`, `ADV-11J` |
| **Kagero 固有（`kagero_specific`）** | **23 件** | Kagero Phase 2 内部拡張・フォーマット固有仕様に依存するケース：(a) 双玉（`dual_king`）、(b) Kagero `ValueLowerBound` 内の `REPETITION` 葉＋`path_dependent` DAG 共有、(c) Kagero `DfPnSolver` の `hand_ge` 劣勢持駒ループカット、(d) `kagero.cert.v1` JSON スキーマ・`uint32_t` / `SatBound`・検証器予算 API | `ADV-02D`, `ADV-04C`, `ADV-05B`, `ADV-05C`, `ADV-05G`, `ADV-06C`, `ADV-06D`, `ADV-06F`, `ADV-07D`, `ADV-08D`, `ADV-10A`〜`10D`, `ADV-11A`〜`11I` |
| **RT 固有（`rt_specific`）** | **3 件** | RT `proof_history.rs` の `ContractA`（index 0 除外規約）互換性に由来する境界ケース | `ADV-05E`, `ADV-05F` (`open`), `ADV-06A` |
| **合計** | **61 件** | — | `confirmed=52, provisional=8, open=1` |

---

## 2. RT (`rust-tsume` @ `c3ead9d`) への移植時の既知障壁と隔離策

GMN-03 `DIFFERENTIAL_TEST_REPORT.md` の RT 実測結果に基づき、共通スイートを RT へ適用する際の 4 つの実務的障壁と対策を整理する。

| 障壁 | 実測事実（RT `c3ead9d`） | 共通適合性スイートでの対処 |
|---|---|---|
| **1. `remaining` vs `explicit` 持駒解釈** | RT `Board::from_sfen` は `explicit`（`def_hand=[0;7]`）のため、`PH_NOMATE`・`TV-08` で Kagero/GMN-02（`NO_MATE`）と判定が反転（`MATE(1)`）する。 | 共通適合性スイートの `core.v1` アダプタ層で、RT 側へ渡す前に **40 枚保存則からの残余玉方持駒を明示補完**する変換を必須とする（あるいは RT 側 `remaining` パーサ追加後に結合）。 |
| **2. 独立下界証明書フォーマットの非対称性** | RT は `PositionalDefenderStrategy`（持駒包絡）を内部保持し、Kagero の `ValueLowerBoundCertificate`（DAG）とは非対称（変換は指数増大または `REPETITION` 変換不能）。 | 共通スイートの **Tier 1（Core-Exact）** は `mate` / `value_upper_bound` / `no_mate`（閉位置不変戦略）の 3 種を直接対象とし、`value_lower_bound` DAG は **Tier 2（LowerBound-DAG 対応エンジン向け）** へ分離する。 |
| **3. 非空初期履歴 API の未露出** | RT `proof_history.rs` の既存公開 API は非空 `initial_history_moves` を直接受け取る口を持たない。 | `ADV-05D`（非空初期履歴衝突）は **Tier 1B（History-Prefix 対応後）** として明示タグ付けし、未対応段階では `UNKNOWN (UNSUPPORTED_PROFILE)` または `SKIP_UNSUPPORTED_API` として記録（誤って FAIL や PASS に数えない）。 |
| **4. 証明書フォーマットの 3 層分離（`AD-05`）** | Kagero 内部は `kagero.cert.v1`、RT 内部は Rust 構造体、両者間交換は `tsume.cert.v1`。 | 共通スイートは **`tsume.cert.v1`（Layer 3）** を正準入力とし、Kagero アダプタ・RT アダプタ・GMN-04 Python 参照検証器の 3 者が同一フィクスチャを検証する構造とする。 |

---

## 3. 両エンジン共通適合性テストスイート（`tsume-conformance-v1`）構成案

```text
conformance/tsume-conformance-v1/
├── manifest.conformance.json      # 共通意味論 35 件 + 拡張プロファイル索引
├── tier1_core_semantics/          # [必須・両エンジン共通] single_king + remaining + ContractB
│   ├── baseline/                  # BASE-01, BASE-02, BASE-04（Mate / UB / 位置不変 NoMate）
│   ├── legality_and_rules/        # ADV-02A, 02B, 02C, 02E, 02F, ADV-07C, ADV-11J（禁手・王手義務・40枚保存則）
│   ├── universal_branching/       # ADV-01A, 01B, 01C, 01D, 01E（AND/ALL 分岐完備・空虚真禁止）
│   ├── exact_state_and_cycles/    # ADV-03A, 03B, 03C, ADV-04A, 04B, 04D, ADV-06E, ADV-09A, 09C, ADV-10E
│   ├── history_contract_b/        # ADV-05A, ADV-05D (Tier 1B: 非空接頭辞)
│   └── proof_disproof_hand/       # ADV-07A, ADV-07B（SFEN_PH_MATE/NOMATE ペア＋全王手反証）
├── tier2_lower_bound_dag/         # [任意・DAG 下界対応エンジン] BASE-03, ADV-06B, ADV-08A..08C, ADV-09B
├── extensions/
│   ├── kagero_internal/           # dual_king, hand_ge, REPETITION-LB, SatBound, budget (23 件)
│   └── rt_contract_a/             # ContractA index 0 境界 (3 件: ADV-05E, 05F, 06A)
└── runner/
    ├── conformance_runner.py      # 共通ランナー（確定一致 / 確定矛盾 / 比較不能 を個別集計）
    └── adapters/
        ├── kagero_adapter.py      # kagero_tsume --verify-cert 呼び出し
        ├── rt_adapter.rs          # rust-tsume tsume.cert.v1 検証アダプタ（Phase 2F 以降）
        └── oracle_adapter.py      # GMN-02 tsume_oracle との SFEN レベル突合
```

### 共通適合性スイートの運用ゲート（`AD-07` 準拠）

1. **Kagero Phase 2 単独凍結ゲート**: `tier1_core_semantics` + `tier2_lower_bound_dag` + `extensions/kagero_internal` の全 `confirmed` ケース（52 件）を必須 PASS とする。RT 側アダプタの未実装は Kagero 単独凍結を阻害しない。
2. **RT / Kagero 相互運用ゲート（Phase 2F 以降）**: `tier1_core_semantics` の全ケースで、Kagero 検証器・RT 検証器・GMN-04 参照検証器の **三者間確定矛盾ゼロ（0 件）** を必須条件とする。非対応プロファイル（`dual_king`, `explicit`, `contract_a`）については Fail-Closed 原則に従い `UNKNOWN (UNSUPPORTED_PROFILE)` を返すことを適合条件とする。
