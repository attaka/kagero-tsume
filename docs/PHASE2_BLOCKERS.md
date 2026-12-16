# Kagero-Tsume Phase 2 仕様凍結ブロッカーおよびゲート評価（PHASE2_BLOCKERS — 仕様改訂反映版）

本書は、Phase 2 仕様候補（`fd196e2`）に対して特定された **6 件の凍結阻害要因（`BLK-01`〜`BLK-06`）** について、改訂仕様での解消根拠・追跡先・必須受入テスト・および Kagero Phase 2 単独仕様凍結ゲートの最新評価を記録する。

> **注記**: 仕様上の解消（`SPEC_REVISED_PENDING_FREEZE`）は独立再監査（`PHASE2_INDEPENDENT_REVIEW_REQUEST.md`）および研究責任者の凍結承認をもって確定する。形式的に「CLOSED」とするだけでなく、数学的根拠と受入テストを明記する。

---

## 1. 仕様凍結ブロッカー解消マトリクス（`BLK-01`〜`BLK-06`）

| ブロッカーID | 状態 | 改訂反映箇所 | 数学的・仕様的解消根拠 | 必須受入／回帰テスト |
| --- | --- | --- | --- | --- |
| **`BLK-01`** | `SPEC_REVISED_PENDING_FREEZE` | `PROOF_MODEL.md` §1.2, §3<br>`CERTIFICATE_FORMAT.md` §2<br>`PHASE2_SPEC.md` §1 | 6 種命題を数学的に分離し、`THM-02`（空初期履歴ルート同値）と非空初期履歴の非同値存在（$\exists (P_0,\pi_0)$、`THM-01`）を区別。`initial_history_moves` の $L_{\text{shogi}}$ 合法性・再生可能性・終端不在・$P_0$ 一致・接頭辞千日手禁止を規定し、`claim_scope` で `strict_mate_exact`／位置 `NoMate` への誤昇格を阻止。 | `ADV-05D`, `TV-10`, `BASE-01`〜`04` |
| **`BLK-02`** | `SPEC_REVISED_PENDING_FREEZE` | `PROOF_MODEL.md` §1.2 | `ContractA`, `ContractB`, `PerpetualCheck(4)`, `hand_ge` 探索カットの 4 者の状態空間・終端条件・適用範囲を分離。連続王手＋`ContractB`＋空初期履歴＋固定/履歴戦略下での `PerpetualCheck(4)` への健全帰着条件を再証明し、`ContractA` 同値等の未証明事項を契約から除外。 | `TV-09`, `ADV-05A`, `ADV-06A` |
| **`BLK-03`** | `SPEC_REVISED_PENDING_FREEZE` | `PROOF_MODEL.md` §1.1<br>`CERTIFICATE_FORMAT.md` §2, §4 | `core.v1` を `single_king` + `remaining` に限定し、Kagero 内部（`dual_king` は `PRE-03a` 駒保存則＋優越無効）と明確に分離。`remaining` / `explicit` 解釈、総駒数超過の矛盾検出（`INVALID: MALFORMED_HEADER_OR_SFEN`）、非対応プロファイル（`UNKNOWN: UNSUPPORTED_PROFILE`）、既存 Phase 1 後方互換性を明文化。 | `TV-06`, `TV-08`, `PH_MATE`/`PH_NOMATE`, `ADV-11B`/`11C` |
| **`BLK-04`** | `SPEC_REVISED_PENDING_FREEZE` | `PROOF_MODEL.md` §1.2<br>`PHASE2_SPEC.md` §1<br>`PHASE2_TEST_PLAN.md` §1 | `DfPnSolver` の `hand_ge` カットを `REPETITION` 葉へ変換することを禁止し、探索結果と証明結果を独立管理。`hand_ge` 依存候補は (1) 独立健全規則、(2) 厳密再構築、(3) `UNKNOWN` 降格のみ許可し、既存 `hand_ge` 探索最適化の健全性非侵害を保証。 | **`ADV-06C / CNT-01`（必須回帰）**, `SOL-04` |
| **`BLK-05`** | `SPEC_REVISED_PENDING_FREEZE` | `PROOF_MODEL.md` §4, §5<br>`CERTIFICATE_FORMAT.md` §3 | `AncUnion(v) ∩ Reach(v) = ∅` の必要十分性・初期履歴・複数履歴・単一局面正規化保存性を明記。一般 DAG 上界 $O((\|V\|+\|E\|)(\|V\|+r)\|K\|)$ と正規化＋空初期履歴時 $O((\|V\|+\|E\|)\|K\|)$ を区別。`SatBound`（`Infinite \| Finite(0..UINT32_MAX-1)`）で飽和算術を安全化し、`ATTACK_ALL` に `edges.size() >= 1` を強制して空虚真を排除。 | `ADV-03C`, `ADV-05B`, `ADV-05C`, `ADV-08D`, `TV-11` |
| **`BLK-06`** | `SPEC_REVISED_PENDING_FREEZE` | `CERTIFICATE_FORMAT.md` §1, §4, §5<br>`PHASE2_SPEC.md` §3 | `kagero.cert.v1` と `tsume.cert.v1` を別規格として分離し、3 層分離を採用。同一命題証明・構造保存変換・再探索なし変換・多項式サイズ変換の 4 概念を区別し、RT 包絡 $\iff$ Kagero DAG の相互変換を必須契約から除外。未知規格・予算枯渇をすべて `UNKNOWN` へ分離。 | `TV-13`, `TV-14`, `ADV-10A`〜`10D`, `ADV-11A` |

---

## 2. 非阻害オープン課題（`OPEN-01`〜`OPEN-03`）

1. **`OPEN-01`**: 9×9 実盤面での `THM-01` 具体 SFEN 構成（一般グラフ反例に基づき検証器が履歴検査を強制するため健全性に影響せず）。
2. **`OPEN-02`**: RT `PositionalDefenderStrategy` $\iff$ Kagero `ValueLowerBoundCertificate` 間の効率的変換（未対応時は `UNKNOWN` 返却のため健全性維持）。
3. **`OPEN-03`**: `dual_king` / `explicit` / `PerpetualCheck(4)` / 無駄合除外（Phase 3） / 完全性（Phase 4）の統合。

---

## 3. Kagero Phase 2 単独仕様凍結ゲート 7 条件と RT 相互運用ゲートの分離

| # | Kagero Phase 2 単独仕様凍結ゲート条件 | 改訂後状態 | 根拠 |
| :---: | --- | :---: | --- |
| 1 | 健全性に関する未解決の重大欠陥がゼロ | **充足候補（再監査待ち）** | `BLK-01`〜`05` 改訂反映完了 |
| 2 | 共通 `core.v1` と Kagero 内部対応範囲が分離・明確 | **充足** | `PROOF_MODEL.md` §1.1, `CORE_PROFILE.md` |
| 3 | 合法手集合の差異が解消、または非対応範囲へ隔離 | **充足** | Kagero vs GMN-02 396 実行 0 差異、RT `c3ead9d` 実測確認（`explicit` 差は隔離済み） |
| 4 | 履歴依存性と DAG 共有の安全条件・計算量上界が確定 | **充足候補（再監査待ち）** | `PROOF_MODEL.md` §5（`AncUnion`/`Reach`・計算量明記） |
| 5 | 上界・下界・不詰み証明の契約と `SatBound` が確定 | **充足候補（再監査待ち）** | `PROOF_MODEL.md` §3-4, `CERTIFICATE_FORMAT.md` §3-4 |
| 6 | 全敵対的テストと仕様要件の追跡可能性が確立 | **充足** | `PHASE2_REQUIREMENTS_TRACEABILITY.md` |
| 7 | 未証明事項が実装上の保証に混入していない | **充足** | `ContractA`・`tsume.cert.v1` 変換等を隔離済み |

※ **RT 完全相互運用ゲート**（`tsume.cert.v1` 外部アダプタ・RT 側 `remaining` 統一・RT 独立下界出力）は別ゲートとして管理し、Kagero Phase 2 単独仕様の凍結を阻害しない。
