# TASK-13：Stage 2B 独立適合性検証報告書

- **作成日**: 2026-12-16
- **担当**: GMN-02（独立参照オラクル・監査トラック）
- **実行スクリプト**: `oracle/interop/stage2b_conformance.py`
- **実測データ**: `oracle/results/stage2b_conformance.json`
- **参照コミット SHA（読取専用接続）**:
  - KT Stage 2B 本体 (`/Users/ataka/kagero-tsume`): `a53d178faca03b8f34ea7a1f29538fae0831e950`
  - GMN-03/04 敵対的データセット (`/Users/ataka/kagero-tsume-adv`): `9d7c354ce29231cfc742811bc555dfd05555ac67`
  - RT (`/Users/ataka/rust-tsume/rust-tsume`): `c3ead9db8dbfbaad260372dae2ccf8c79a2583d2`

---

## 1. 検証構成と隔離原則

本体ソースコード（`src/`、`rust-tsume/src/`、`main`）への変更を一切行わず、KT Stage 2B の検証器（`src/proof/verifier.cpp`, `src/proof/cert_json.cpp`）を `/tmp/kt_stage2b_adapter` として読取専用にビルドし、独立オラクル（`tsume_oracle` + `cert_checker.py`）および RT 外部アダプタ（`/tmp/rt_oracle_adapter_target/release/rt_oracle_adapter`）と三者差分検証を実施した。

また、正式裁定待ちの `SatBound` 境界仕様（`NAT-BE-01`, `NAT-BE-02`：Option 1 の `lb >= Finite(d) ∧ ¬IsMated` と旧仕様 `d+1` の差異）については、独断で仕様を確定せず **比較不能 (`INCOMPARABLE`)** として明示的に隔離した。

---

## 2. 実測結果サマリ

| 検証カテゴリ | 対象件数 | 実測結果 | 認識論的分類 | 備考 |
| --- | ---: | --- | --- | --- |
| ネイティブ直接入力試験 (`NAT-01..08`) | 8 | **8/8 一致**（Status & FailureKind） | `EMPIRICALLY_VERIFIED` | `NAT-03` 含め全件一致 |
| `SatBound` 境界試験 (`NAT-BE-01`, `NAT-BE-02`) | 2 | **2/2 Option 1 期待値一致**（正式裁定待ち隔離） | `INCOMPARABLE` | 独断凍結禁止により隔離 |
| GMN-03 敵対的証明書（Raw JSON） | 61 | **12/61 一致**（49件は Stage 2B 必須ヘッダ欠落で早期拒否） | `EMPIRICALLY_VERIFIED` | 旧フォーマットの `claim_scope` / `defender_hand_mode` 欠落 |
| GMN-03 敵対的証明書（ヘッダ射影のみ・DAG無改変） | 61 | **60/61 完全一致**（1件 `ADV-08D` のみ失敗種別が早期化） | `EMPIRICALLY_VERIFIED` | `ADV-08D`: 双方 `INVALID`（後述） |
| ゼロ修復オラクル橋渡し (`common_semantics`, 非LB) | 23 | **23/23 一致・0 矛盾**（他38件は比較不能） | `EMPIRICALLY_VERIFIED` | 非LB共通意味論で完全一致 |
| 35変異体レジストリ (`stage2b_mutant_registry.json`) | 35 | **30/35 検出**、2件 SatBound隔離、2件 C++限定、1件部分検出 | `EMPIRICALLY_VERIFIED` | `M08_SKIP_LB_CHECK` は `ADV-08D` の早期拒否が影響 |
| `CORE_V1` プロファイル強制（`ADV-05D` 非空履歴） | 1 | **1/1 `UNKNOWN/UNSUPPORTED_PROFILE`** | `EMPIRICALLY_VERIFIED` | 履歴あり証明書をプロファイル違反として隔離 |
| 三者意味論プローブ（Oracle `explicit` vs RT `explicit` + Oracle `remaining`） | 10 | **10/10 一致・0 齟齬** | `EMPIRICALLY_VERIFIED` | 手数・勝敗ともに完全一致 |

---

## 3. 個別差異・隔離事項の厳密な記録

1. **`ADV-08D`（`bound_plies = 4294967295 = UINT32_MAX`）の失敗種別差異** (`EMPIRICALLY_VERIFIED`)
   - 独立オラクル・マニフェスト・KT Stage 2B のいずれも **`INVALID`** と判定しており、健全性上の矛盾はない。
   - マニフェスト期待値は `BOUND_VIOLATION` であるのに対し、KT Stage 2B はヘッダ検証段階で `MALFORMED_HEADER_OR_SFEN ("value_lower_bound requires 0 <= d <= UINT32_MAX - 1")` としてより早期に拒否する。
   - この結果、35変異体レジストリのうち `M08_SKIP_LB_CHECK`（`ADV-08C` は `BOUND_VIOLATION` 一致、`ADV-08D` がヘッダ段階拒否）が部分検出扱いとなる。
2. **`SatBound` 境界試験 (`NAT-BE-01`, `NAT-BE-02`, `M10_*`)** (`INCOMPARABLE`)
   - KT Stage 2B は Option 1（`lb >= Finite(d)` かつ `¬IsMated`）に整合する挙動を示したが、正本仕様の正式裁定が完了するまで適合・不適合の最終断定は保留し、`INCOMPARABLE` として隔離を維持する。
3. **非共通意味論38件（LB専用・DAG独自拡張等）** (`INCOMPARABLE`)
   - 独立オラクル（`oracle.cert.v1`）と Stage 2B（`kagero.cert.v1`）の間でスキーマまたは意味論が非共通の38件は無理に変換せず `INCOMPARABLE` と分類した。

---

## 4. 認識論的分類まとめ

- **証明済み (`PROVEN`)**: なし（本タスクは実装間適合性の実証検証であり、抽象 DAG 検証の健全性証明は TASK-18 で実施）。
- **実測済み (`EMPIRICALLY_VERIFIED`)**: `NAT-01..08`（8/8）、ヘッダ射影61件中60件完全一致・`ADV-08D` の早期 `INVALID` 拒否、ゼロ修復オラクル橋渡し 23/23 一致（0 矛盾）、三者差分 10/10 一致、変異体 30/35 検出。
- **未証明 (`UNPROVEN`)**: 61件・10件のテスト外における KT Stage 2B 実装全体の無欠陥性。
- **比較不能 (`INCOMPARABLE`)**: `SatBound` 正式裁定待ちの `NAT-BE-01`, `NAT-BE-02`, `M10_*` および非共通意味論の38件。
