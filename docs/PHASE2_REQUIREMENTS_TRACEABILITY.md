# Kagero-Tsume Phase 2 要件トレーサビリティ表（PHASE2_REQUIREMENTS_TRACEABILITY）

本書は、Phase 2 仕様要件（`REQ-P2-*`）、GMN-01 数学定理・契約（`THM-*`, `LEM-*`, `COR-*`, `CNT-*`）、GMN-04 敵対的データセット（全 44 件＋探索器 12 シナリオ）、GMN-02 オラクルテスト（`O01`〜`O14`）、GMN-03 相互運用ベクトル（`TV-01`〜`TV-14`）、および実装段階（`2A`〜`2G`）の対応関係を追跡する。

---

## 1. 要件・定理・仕様・段階トレーサビリティ

| 要件ID | 要件概要 | 数学的根拠（GMN-01 / Interop） | 仕様文書箇所 | 段階 |
| --- | --- | --- | --- | :---: |
| `REQ-P2-01` | 局面同値性の完全一致（`ExactBoardKey`、Zobrist のみ禁止） | `DEF-01`, `CNT-06` | `PROOF_MODEL.md` §1.1, `CORE_PROFILE.md` §1 | 2A / 2B |
| `REQ-P2-02` | 初期正当性・`initial_history_moves` 順方向適用・`ContractA/B` | `PRE-01`, `DEF-02`, `DEF-03`, `GAP-02` | `PROOF_MODEL.md` §1.2, `CERTIFICATE_FORMAT.md` §1 | 2A / 2B |
| `REQ-P2-03` | 詰み・上界 DAG 検証（合法手網羅・非循環・`Reach(v)`/`AncUnion`） | `DEF-08`, `THM-03`(1), `THM-09`, `GAP-04` | `PROOF_MODEL.md` §3.1-3.2, §5.2 | 2B / 2C |
| `REQ-P2-04` | 有界下界 DAG 検証（`proven_lb`, `Dep(v)`, `path_dependent` 偽装拒否） | `DEF-09`, `THM-03`(3-4), `THM-10`, `THM-11`, `CNT-03` | `PROOF_MODEL.md` §3.3, §5.3 | 2B / 2D |
| `REQ-P2-05` | 最短手数確定契約（$n=1$ または $\text{Mate}_{\le n} \land \text{NoMate}_{\le n-2}$、空初期履歴） | `DEF-10`, `THM-02`, `THM-12`, `CNT-07`, `GAP-01` | `PROOF_MODEL.md` §4, `PHASE2_SPEC.md` §1 | 2D |
| `REQ-P2-06` | 無制限 `NoMateCertificate`（閉じた位置不変戦略、`BOUND_EXHAUSTED`/`REPETITION` 禁止） | `DEF-07`, `THM-08`, `ALG-01`, `GAP-06` | `PROOF_MODEL.md` §3.4, §5.4 | 2B / 2E |
| `REQ-P2-07` | 検証予算超過の `UNKNOWN` 分離（`INVALID` と混同しない） | `CNT-08`, `DEF-05` | `PROOF_MODEL.md` §6, `CERTIFICATE_FORMAT.md` §2.6 | 2B |
| `REQ-P2-08` | TT 汚染・劣勢持駒カット混入防止（抽出不能時は `UNKNOWN` 降格） | `THM-01`, `THM-06`, `COR-02`, `CNT-01` | `PHASE2_SPEC.md` §1, `PHASE2_ADVERSARIAL_TESTS.md` G-1/G-5 | 2C / 2D / 2E |
| `REQ-P2-09` | 共有 TCB の独立検証（素朴合法手差分＋全幅オラクル＋RT 照合） | `ASM-01`, `MATHEMATICAL_MODEL` 定理 1 | `PHASE2_SPEC.md` §2.2, `VERIFICATION_PROTOCOL.md` §2 | 2B / 2G |
| `REQ-P2-10` | 外部 JSON 永続化・CLI（`--export-cert`, `--verify-cert`）および `tsume.cert.v1` 境界 | `MATHEMATICAL_MODEL` 定理 4 | `CERTIFICATE_FORMAT.md` §3, `CERTIFICATE_SPEC.md` | 2F |

---

## 2. GMN-04 44 件証明書データセット × 仕様・定理完全マッピング

| ケースID | 期待 `Status` (`FailureKind`) | 要件ID | 数学根拠 / GMN-01 `REJ` | 相互運用テスト対応 |
| --- | --- | --- | --- | --- |
| `BASE-01` | `VALID` (`NONE`) | `REQ-P2-03` | `THM-09` | `TV-01` |
| `BASE-02` | `VALID` (`NONE`) | `REQ-P2-03` | `THM-09` | `TV-02` |
| `BASE-03` | `VALID` (`NONE`) | `REQ-P2-04` | `THM-10` | `TV-04` |
| `BASE-04` | `VALID` (`NONE`) | `REQ-P2-06` | `THM-08` | `TV-05`（サイクル版） |
| `ADV-01A`, `ADV-01B` | `INVALID` (`MISSING_BRANCH`) | `REQ-P2-03` | `REJ-12`, `THM-09` | `TV-12` |
| `ADV-01C` | `INVALID` (`MISSING_BRANCH`) | `REQ-P2-06` | `REJ-10`, `THM-08` | `O01`〜`O14` 補完 |
| `ADV-01D` | `INVALID` (`EXTRA_OR_DUPLICATE_BRANCH`) | `REQ-P2-03` | `DEF-08` | — |
| `ADV-02A`, `02B`, `02C`, `02D` | `INVALID` (`ILLEGAL_MOVE`) | `REQ-P2-02`, `09` | `PRE-01`, `PRE-02b`, `REJ-03`, `REJ-16` | `TV-07`, `O02`, `O12` |
| `ADV-02E` | `INVALID` (`INVALID_TERMINAL`) | `REQ-P2-03` | `DEF-03`, `THM-09` | — |
| `ADV-03A`, `ADV-03B` | `INVALID` (`FORBIDDEN_NODE_KIND`) | `REQ-P2-06` | `REJ-07`, `REJ-08`, `THM-08` | — |
| `ADV-03C` | `INVALID` (`INVALID_TERMINAL`) | `REQ-P2-06` | `DEF-07`, `G-4` | — |
| `ADV-04A` | `INVALID` (`STATE_MISMATCH`) | `REQ-P2-01` | `DEF-01`, `REJ-04`, `CNT-06` | — |
| `ADV-04B` | `INVALID` (`STATE_MISMATCH`) | `REQ-P2-06` | `REJ-09`, `ALG-01` | — |
| `ADV-04C` | `INVALID` (`BOUND_VIOLATION`) | `REQ-P2-03` | `REJ-13`, `THM-09` | — |
| `ADV-05A` | `INVALID` (`HISTORY_REVISIT`) | `REQ-P2-02`, `03` | `THM-03`(1), `COR-01` | `TV-09` |
| `ADV-05B`, `ADV-05C` | `INVALID` (`PATH_DEPENDENT_SHARING`) | `REQ-P2-04` | `REJ-15`, `THM-11`, `CNT-03` | `TV-11` |
| `ADV-05D` | `INVALID` (`HISTORY_REVISIT`) | `REQ-P2-02`, `03` | `REJ-05`, `THM-01` | `TV-10`（違反版） |
| `ADV-06A` | `INVALID` (`INVALID_TERMINAL`) | `REQ-P2-02` | `ASM-02`, `GAP-02` | `TV-09`（下界版） |
| `ADV-06B` | `INVALID` (`INVALID_TERMINAL`) | `REQ-P2-04` | `DEF-03`, `THM-11` | — |
| `ADV-06C` | `INVALID` (`INVALID_TERMINAL`) | `REQ-P2-08` | `COR-02`, `G-1`, `S3` | `O09` |
| `ADV-07A`, `ADV-07B` | `INVALID` (`INVALID_TERMINAL` / `ILLEGAL_MOVE`) | `REQ-P2-08` | `LEM-02`, `THM-05`, `G-2` | — |
| `ADV-08A`, `08C`, `08D` | `INVALID` (`BOUND_VIOLATION`) | `REQ-P2-03`, `04` | `REJ-13`, `REJ-14`, `G-4` | — |
| `ADV-08B` | `INVALID` (`MALFORMED_HEADER_OR_SFEN`) | `REQ-P2-05` | `LEM-03`, `THM-12` | — |
| `ADV-09A`, `ADV-09B` | `INVALID` (`CYCLE_DETECTED`) | `REQ-P2-03`, `04` | `REJ-11`, `THM-09`, `THM-10` | — |
| `ADV-09C` | `INVALID` (`UNREACHABLE_NODE`) | `REQ-P2-03`, `06` | `REJ-16`, `ALG-01` | — |
| `ADV-10A`, `10B`, `10C`, `10D` | `UNKNOWN` (`VERIFY_*_LIMIT` / `EXTERNAL_STOP`) | `REQ-P2-07` | `CNT-08` | `TV-14`, `O11` |
| `ADV-11A` | `INVALID` (`UNSUPPORTED_FORMAT_VERSION`) | `REQ-P2-10` | `TSUME_CERT_PROTOCOL` §2.1 | — |
| `ADV-11B`, `ADV-11C` | `INVALID` (`MALFORMED_HEADER_OR_SFEN`) | `REQ-P2-02` | `REJ-01`, `PRE-01`, `PRE-02a` | — |
| `ADV-11D` | `INVALID` (`NODE_ID_OUT_OF_RANGE`) | `REQ-P2-03` | `ALG-01` | — |
| `ADV-11E` | `INVALID` (`FORBIDDEN_NODE_KIND`) | `REQ-P2-03` | `DEF-08` | — |

※ 探索器シナリオ `SOL-01`〜`SOL-12` は Stage `2C`〜`2F`（統合テスト カテゴリ D）および `2G`（1T/4T 並列証人検証）へ直接対応付けられる。
