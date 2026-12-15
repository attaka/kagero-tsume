# Kagero-Tsume Phase 2 仕様凍結ブロッカーおよびゲート評価（PHASE2_BLOCKERS）

本書は、Phase 2 仕様候補（`fd196e2`）を正式凍結して Stage `2A` 実装へ進む前に解消すべき **凍結阻害要因（Blockers）** と、健全性に影響しないため後続研究へ隔離する **非阻害オープン課題（Non-Blocking）** を整理する。

---

## 1. 仕様凍結ブロッカー一覧（解消必須）

| ブロッカーID | 根拠（Gap / 反例 / テスト） | 問題の本質 | 仕様改訂での解消方針 |
| --- | --- | --- | --- |
| **`BLK-01`** | `GAP-01`, `GAP-06`, `THM-01`, `THM-02`, `THM-12`, `ADV-05D` | `initial_history_moves` が非空の場合に得られる最短手数・不詰みは「履歴 $\pi_0$ 条件付き」であり、位置的最短手数 $L_{\mathrm{pos}}^*(P_0)$・位置的 $\text{NoMate}_{\mathrm{pos}}(P_0)$ と一致しない。 | `PROOF_MODEL.md` §4・§5.4 および `CERTIFICATE_FORMAT.md` に「`strict_mate_exact` および位置的 `NoMateCertificate` は `initial_history_moves == []` を前提とし、非空時は履歴条件付き主張として分離する」旨を明記する。 |
| **`BLK-02`** | `GAP-02`, `ASM-02`, `ADV-05A`, `ADV-06A`, `TV-09` | `PROOF_MODEL.md` §1.2 が「初回再到達 $\iff$ 4回千日手」を `ContractA` にも適用しているかのように読める。 | 4 回千日手（`PerpetualCheck(4)`）への健全帰着が成立するのは **`ContractB` かつ空初期履歴（かつ連続王手環境）** のみであり、`ContractA` は RT 互換のための別規約（`[SOLVER-ASSUMPTION]`）として明示分離する。 |
| **`BLK-03`** | `GAP-03`, `PRE-03a/b`, `S4`, `S5`, `TV-06`, `TV-08` | 双玉（`dual_king`）における残余駒の扱い（`remaining` vs `explicit`）および玉方打ち歩詰め合駒（`S5`）が Phase 2 仕様で一意に確定していない。 | **Core Interop (`core.v1`) は `single_king` + `remaining` のみに確定**し、`dual_king` および `explicit` は `core.v1` から明示的に隔離する。Kagero 内部での `dual_king` 扱い（`PRE-03a` 統一か `PRE-03b` + `CNT-04` 双方向不等式か）を `PROOF_MODEL.md` §1.1 に一意規定する。 |
| **`BLK-04`** | `G-1`, `S3`, `COR-02`, `CNT-01`, `ADV-06C`, `SOL-04` | 現行 `DfPnSolver` は `hand_ge(anc.black_hand, pos.hand[BLACK])` による劣勢持駒ループカットを行うが、`PROOF_MODEL.md` の `REPETITION` は `ExactBoardKey` 完全一致のみ。無検査で抽出すると不健全証明書 `ADV-06C` を生成する。 | `PHASE2_SPEC.md` §1 および `PHASE2_CONTRACTS.md` §3 に「`CertificateExtractor` は劣勢持駒カットを `REPETITION` / 後退辺へ変換してはならず、該当時は抽出失敗として `UNKNOWN` へ降格する（`CNT-01`）」ことを明記する。 |
| **`BLK-05`** | `GAP-04`, `G-4`, `ADV-08D`, `ADV-03C` | (a) `PROOF_MODEL.md` §5.2 の `Reach(v)` 構築が最悪 $O(|V|^2)$。(b) `proven_lb` の `UINT32_MAX` 飽和算術および `ATTACK_ALL` の非空前提（`edges.size() >= 1`）が仕様本文で未明記。 | (a) §5.2 に `AncUnion(v) ∩ Reach(v) = ∅`（および $\mathrm{Anc}(\pi_0)$ 固定集合＋単一局面正規化による $O(|V|)$ 検証）を明記。(b) `CERTIFICATE_FORMAT.md` §2.4 に飽和加算と `Legal_atk(P) ≠ ∅` を明記する。 |
| **`BLK-06`** | `CERTIFICATE_SPEC.md`, `TSUME_CERT_CONVERSION.md` | `kagero.cert.v1`（Phase 2 内部検証用）と `tsume.cert.v1`（外部相互運用用）の役割、および RT 持駒包絡下界との未証明変換の扱いが混同されるリスク。 | Phase 2 本体では `kagero.cert.v1` を検証対象とし、`tsume.cert.v1` 対応は `2F` 以降の外部アダプタとする。未対応形式・未証明変換は必ず `UNKNOWN (UNSUPPORTED_*)` とする契約を明記する。 |

---

## 2. 非阻害オープン課題（凍結を妨げない研究事項）

以下の事項は、`core.v1` および Phase 2 基本モデル $\mathcal{M}_0$ の**健全性に影響しない**形で隔離されているため、仕様凍結を妨げない：
1. **`OPEN-01`**: 9×9 実詰将棋盤面における `THM-01`（途中節点 `MATE` の経路依存）の具体 SFEN 構成（検証器は既に一般反例を前提として履歴検査を強制するため健全性は影響を受けない）。
2. **`OPEN-02`**: RT `PositionalDefenderStrategy`（持駒包絡）と Kagero `ValueLowerBoundCertificate`（DAG）間の効率的変換（未対応時は `UNKNOWN` を返すため健全性は維持される）。
3. **`OPEN-03`**: `dual_king` / `explicit` 持駒 / `PerpetualCheck(4)` / 無駄合除外（Phase 3）/ 完全性（Phase 4）の統合（`core.v1` から明示的に除外済み）。

---

## 3. 仕様凍結ゲート 7 条件の現在評価

| # | 凍結ゲート条件 | 現在状態 | 備考 |
| :---: | --- | :---: | --- |
| 1 | 健全性に関する未解決の重大欠陥がゼロ | **条件付（`BLK-01`〜`05` 改訂要）** | 理論基盤は健全。仕様文言の精密化のみ残存。 |
| 2 | `core.v1` の対応範囲と非対応範囲が明確 | **充足**（`CORE_PROFILE.md`） | `dual_king` / `explicit` / `mudaai` を隔離済み。 |
| 3 | 合法手集合の差異が解消、または対応範囲から明示的に隔離 | **一部保留（`INTEROP-01` RT 直接差分待ち）** | Kagero vs GMN-02 オラクルは 396 実行 0 差異。RT `c3ead9d` 直接差分は未実施（`dual_king` 等は隔離済み）。 |
| 4 | 履歴依存性と DAG 共有の安全条件が確定 | **条件付（`BLK-01`, `BLK-05` 反映要）** | `AncUnion`・`Dep(v)` 理論確定。 |
| 5 | 上界・下界・不詰み証明の契約が明確 | **条件付（`BLK-04`, `BLK-06` 反映要）** | 4 種証明書と `UNKNOWN` 降格契約確定。 |
| 6 | 敵対的テストと仕様の対応関係が確立 | **充足** | GMN-04 44 件＋`SOL-01`〜`12` を `PHASE2_REQUIREMENTS_TRACEABILITY.md` で全件対応付け済み。 |
| 7 | 未証明事項が実装上の保証に混入していない | **充足** | `tsume.cert.v1` 双方向変換等を `[UNPROVEN]` / `UNKNOWN` として隔離済み。 |
