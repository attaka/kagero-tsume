# Kagero-Tsume Phase 2 要件トレーサビリティ表（PHASE2_REQUIREMENTS_TRACEABILITY — 改訂反映版）

本書は、Phase 2 仕様要件（`REQ-P2-*`）、ブロッカー（`BLK-01`〜`06`）、GMN-01 数学定理・契約、GMN-04 敵対的データセット（全 47 件＋`SOL-01`〜`12`）、GMN-02 オラクルテスト（`O01`〜`O14`）、GMN-03 相互運用ベクトル（`TV-01`〜`TV-14`）、および実装段階（`2A`〜`2G`）の対応関係を追跡する。

---

## 1. 要件・ブロッカー・仕様・段階トレーサビリティ

| 要件ID | 要件概要 | 関連ブロッカー / 根拠 | 改訂後仕様箇所 | 段階 |
| --- | --- | --- | --- | :---: |
| `REQ-P2-01` | 局面同値性完全一致（`ExactBoardKey`、Zobrist のみ禁止） | `DEF-01`, `CNT-06` | `PROOF_MODEL.md` §1.1 | 2A / 2B |
| `REQ-P2-02` | 初期正当性・`initial_history_moves` 合法再生・終端不在・4 種千日手規則分離 | `BLK-01`, `BLK-02`, `PRE-01` | `PROOF_MODEL.md` §1.2, `CERTIFICATE_FORMAT.md` §2 | 2A / 2B |
| `REQ-P2-03` | プロファイル分離（`core.v1`=`single_king`+`remaining`、Kagero 内部 `dual_king` `PRE-03a`、矛盾検出） | `BLK-03`, `PRE-03a`, `CNT-04` | `PROOF_MODEL.md` §1.1, `CERTIFICATE_FORMAT.md` §2 | 2A / 2B |
| `REQ-P2-04` | 詰み・上界 DAG 検証（`AncUnion`/`Reach`、正規化保存性、計算量上界明記） | `BLK-05`, `THM-03`, `THM-09` | `PROOF_MODEL.md` §3, §5.1-5.3 | 2B / 2C |
| `REQ-P2-05` | 有界下界 DAG 検証（`SatBound`, `ATTACK_ALL` `edges.size()>=1`, `Dep(v)`, 偽装拒否） | `BLK-05`, `THM-10`, `THM-11` | `PROOF_MODEL.md` §4, §5.4, `CERTIFICATE_FORMAT.md` §3 | 2B / 2D |
| `REQ-P2-06` | 最短手数確定契約（$n=1$ または $\text{Mate}_{\le n} \land \text{NoMate}_{\le n-2}$、`claim_scope` 区別） | `BLK-01`, `THM-02`, `THM-12` | `PROOF_MODEL.md` §3, `PHASE2_SPEC.md` §1 | 2D |
| `REQ-P2-07` | 無制限 `NoMateCertificate`（閉じた位置不変戦略、`BOUND_EXHAUSTED`/`REPETITION` 禁止、空初期履歴） | `BLK-01`, `THM-08`, `ALG-01` | `PROOF_MODEL.md` §3, `CERTIFICATE_FORMAT.md` §3.2 | 2B / 2E |
| `REQ-P2-08` | 検証予算超過・未対応規格/プロファイルの `UNKNOWN` 分離（`INVALID` と厳格分離） | `BLK-06`, `CNT-08` | `PROOF_MODEL.md` §6, `CERTIFICATE_FORMAT.md` §4 | 2A / 2B |
| `REQ-P2-09` | 探索と証明の分離・`hand_ge` カット非変換（再構築または `UNKNOWN` 降格） | `BLK-04`, `COR-02`, `CNT-01` | `PHASE2_SPEC.md` §1, `PHASE2_TEST_PLAN.md` §1 | 2C / 2D / 2E |
| `REQ-P2-10` | 共有 TCB を含むエンドツーエンド TCB 境界の定義・独立検証・凍結ゲート分離 | `ASM-01`, `GMN-03 P0-1` | `PHASE2_TCB.md`, `PHASE2_SPEC.md` §2.2, §3 | 2B / 2G |
| `REQ-P2-11` | `kagero.cert.v1` 永続化と `tsume.cert.v1` 3 層分離（未証明変換の隔離） | `BLK-06` | `CERTIFICATE_FORMAT.md` §1, §5 | 2F |

---

## 2. GMN-04 47 件証明書データセット × 仕様・ブロッカー対応

| ケースID | 期待 `Status` (`FailureKind`) | 要件ID / ブロッカー | 数学根拠 / GMN-01 `REJ` | 相互運用テスト対応 |
| --- | --- | --- | --- | --- |
| `BASE-01`〜`04` | `VALID` (`NONE`) | `REQ-P2-04..07` | `THM-08`, `09`, `10` | `TV-01`, `02`, `04`, `05` |
| `ADV-01A`, `01B`, `01C` | `INVALID` (`MISSING_BRANCH`) | `REQ-P2-04`, `07` | `REJ-10`, `12` | `TV-12`, `O01`〜`O14` |
| `ADV-01D` | `INVALID` (`EXTRA_OR_DUPLICATE_BRANCH`) | `REQ-P2-04` | `DEF-08` | — |
| `ADV-02A`〜`02D` | `INVALID` (`ILLEGAL_MOVE`) | `REQ-P2-02`, `10` | `PRE-01`, `REJ-03`, `16` | `TV-07`, `O02`, `O12` |
| `ADV-02E` | `INVALID` (`INVALID_TERMINAL`) | `REQ-P2-04` | `DEF-03`, `THM-09` | — |
| `ADV-03A`, `03B` | `INVALID` (`FORBIDDEN_NODE_KIND`) | `REQ-P2-07` | `REJ-07`, `08`, `THM-08` | — |
| `ADV-03C` | `INVALID` (`INVALID_TERMINAL`) | `REQ-P2-05`, `07` | 偽 `NO_CHECKS` 拒否 | — |
| `ADV-03D` | `INVALID` (`MISSING_BRANCH`) | `REQ-P2-05` / **`BLK-05`** | `DEF-07`, `G-4`（空 `ATTACK_ALL`） | — |
| `ADV-04A`, `04B` | `INVALID` (`STATE_MISMATCH`) | `REQ-P2-01`, `07` | `DEF-01`, `REJ-04`, `09` | — |
| `ADV-04C` | `INVALID` (`BOUND_VIOLATION`) | `REQ-P2-04` | `REJ-13`, `THM-09` | — |
| `ADV-05A` | `INVALID` (`HISTORY_REVISIT`) | `REQ-P2-02` / **`BLK-02`** | `THM-03`(1), `COR-01` | `TV-09` |
| `ADV-05B`, `05C` | `INVALID` (`PATH_DEPENDENT_SHARING`) | `REQ-P2-05` / **`BLK-05`** | `REJ-15`, `THM-11` | `TV-11` |
| `ADV-05D` | `INVALID` (`HISTORY_REVISIT`) | `REQ-P2-02`, `06` / **`BLK-01`** | `REJ-05`, `THM-01` | `TV-10`（違反版） |
| `ADV-06A`, `06B` | `INVALID` (`INVALID_TERMINAL`) | `REQ-P2-02`, `05` / **`BLK-02`** | `ASM-02`, `THM-11` | `TV-09`（下界版） |
| **`ADV-06C`** | `INVALID` (`INVALID_TERMINAL`) / 抽出時 `UNKNOWN` | `REQ-P2-09` / **`BLK-04`** | `COR-02`, `CNT-01`, `G-1` | `O09` |
| `ADV-07A`, `07B` | `INVALID` (`INVALID_TERMINAL` / `ILLEGAL_MOVE`) | `REQ-P2-03`, `09` / **`BLK-03`** | `LEM-02`, `THM-05`, `G-2` | `PH_MATE`/`PH_NOMATE` |
| `ADV-08A`, `08C` | `INVALID` (`BOUND_VIOLATION`) | `REQ-P2-04`, `05` / **`BLK-05`** | `REJ-13`, `14`, `G-4` | — |
| `ADV-08B` | `INVALID` (`MALFORMED_HEADER_OR_SFEN`) | `REQ-P2-06` | `LEM-03`, `THM-12` | — |
| `ADV-08D` | `UNKNOWN` (`VERIFY_BOUND_OVERFLOW`) | `REQ-P2-05`, `08` / **`BLK-05`** | `SatBound` 飽和上限超過 | — |
| `ADV-08E` | `INVALID` (`MALFORMED_HEADER_OR_SFEN`) | `REQ-P2-05` / **`BLK-05`** | ヘッダ `bound_plies = UINT32_MAX` 超過 | — |
| `ADV-09A`, `09B` | `INVALID` (`CYCLE_DETECTED`) | `REQ-P2-04`, `05` | `REJ-11`, `THM-09`, `10` | — |
| `ADV-09C` | `INVALID` (`UNREACHABLE_NODE`) | `REQ-P2-04`, `07` | `REJ-16`, `ALG-01` | — |
| `ADV-10A`〜`10D` | `UNKNOWN` (`VERIFY_*_LIMIT` / `EXTERNAL_STOP`) | `REQ-P2-08` / **`BLK-06`** | `CNT-08` | `TV-14`, `O11` |
| `ADV-11A` | `UNKNOWN` (`UNSUPPORTED_FORMAT_VERSION`) | `REQ-P2-08`, `11` / **`BLK-06`** | `TSUME_CERT_PROTOCOL` §2.1 | `TV-13` |
| `ADV-11B`, `11C`, `11F` | `INVALID` (`MALFORMED_HEADER_OR_SFEN`) | `REQ-P2-02`, `03`, `06` / **`BLK-01`, `03`** | `REJ-01`, `PRE-01`, `PRE-02a`, `claim_scope` 矛盾 | — |
| `ADV-11D` | `INVALID` (`NODE_ID_OUT_OF_RANGE`) | `REQ-P2-04` | `ALG-01` | — |
| `ADV-11E` | `INVALID` (`FORBIDDEN_NODE_KIND`) | `REQ-P2-04` | `DEF-08` | — |
