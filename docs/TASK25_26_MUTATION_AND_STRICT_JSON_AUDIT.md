# TASK-25・26 生存変異体の完全識別および厳格 JSON 網羅敵対試験報告書

- **作成日**: 2026-12-16
- **作成担当**: GMN-04（Phase 2 実装 独立受入監査責任者）
- **監査対象固定コミット**: `kagero-tsume` `9a94a0a1f67290c8f9051804ecf70bd788f19854`（`git archive 9a94a0a src/proof` による完全隔離実測）
- **実行ハーネス**:
  - `tests/adversarial/run_task25_survivors.py`
  - `tests/adversarial/run_strict_json_audit.py`

---

## 1. TASK-25：残存 3 変異体の完全識別（35 変異体体制の完成）

TASK-20 で `SURVIVED` となった 3 変異体について、他の拒否経路に依存しない独立の識別ケースを構築し、固定コミット `9a94a0a` 上でライブ実測した。**3 変異体すべてを等価認定に逃げることなく KILLED（非等価を実証）した。**

### 1.1 残存 3 変異体の実測結果（`run_task25_survivors.py`）

| Mutant ID | 新規識別ケース | 未改変 `9a94a0a` 実測 | 変異注入 `9a94a0a` 実測 | 実測判定 | 非等価の根拠 |
| --- | --- | --- | --- | :---: | --- |
| **`M02_ALLOW_EMPTY_ATTACK_ALL`** | **`ADV-01F`**（王手 0 手の `NO_CHECKS` 局面 `8k/9/... b - 1` に対する空 `attack_all`） | `INVALID / MISSING_BRANCH` | `INVALID / INVALID_TERMINAL` | **KILLED** | `ADV-01E`（王手あり局面）では 712 行 `seen.size() != legal.size()` が同じ `MISSING_BRANCH` を返したが、王手 0 手局面では 685 行を迂回すると 694 行 `legal.empty()` に落ち失敗理由が変化する。よって**等価変異体ではない** |
| **`M07_ALLOW_NEGATIVE_BOUND`** | **`ADV-11K`**（合法 1 手詰 `7lk/9/8P/... b G 1` の `value_upper_bound`, `bound_plies: -3`） | `INVALID / MALFORMED_HEADER_OR_SFEN` | **`VALID / NONE`（偽受理）** | **KILLED** | `ADV-11I`（`-1`）はラップ後 `UINT32_MAX` が `MAX_FINITE` 超過で別経路拒否されていたが、`-3` はラップ後 `4294967293`（奇数・`<= MAX_FINITE`）となり、変異体で判定が `INVALID`→`VALID` へ完全反転する |
| **`M12_CONFLATE_PSTART_ATTACKER`** | **`NAT-09`**（奇数長初期履歴 1 手 `["2a1a"]`、`P_start.turn=w != attacker=b` の合法 `mate` JSON） | **`VALID / NONE`** | `INVALID / MALFORMED_HEADER_OR_SFEN` | **KILLED** | `ADV-05E` は偶数長履歴（2手）のため `P_start.turn == attacker` だったが、`NAT-09`（1手履歴）により Stage 2B JSON 層単体で判定反転を直接検出 |

### 1.2 35 変異体 総合ステータス（固定コミット `9a94a0a` 実測）

| 区分 | 件数 | 比率 | 内訳 |
| --- | ---: | ---: | --- |
| **KILLED（検出実証済み）** | **33** | **100.0%（対注入可能 33 件）** | TASK-20 の 30 件 ＋ TASK-25 の 3 件（`M02_ALLOW_EMPTY_ATTACK_ALL`, `M07_ALLOW_NEGATIVE_BOUND`, `M12_CONFLATE_PSTART_ATTACKER`） |
| **SURVIVED（未検出）** | **0** | **0.0%** | なし |
| **EQUIVALENT（等価）** | **0** | **0.0%** | なし（すべて非等価を実測実証） |
| **PREEXISTING_DEFECT（修正後再注入対象として固定）** | **2** | — | ① `M12_SKIP_CORE_V1_EMPTY_HIST`（`P2-01` 修正後に再注入）② `M13_ALLOW_MISSING_HEADER_FIELDS`（`2B-P2-01` 修正後に再注入） |
| **UNVERIFIABLE（検証不能）** | **0** | **0.0%** | なし |

---

## 2. TASK-26：厳格 JSON 検証の網羅的敵対試験（69 ケース・アダプタなし実測）

`tests/adversarial/run_strict_json_audit.py` により、互換アダプタ・修復を一切介さず、全必須フィールドの個別欠落・`null`・型不一致・重複キー・未知フィールド・境界値/構文破壊・暗黙補完を **69 件の生 JSON** で `9a94a0a`（ASan/UBSan 有効）へ直接投入した実測結果：

### 2.1 カテゴリ別集計（ASan/UBSan 異常 0 件）

| カテゴリ | ケース数 | 判定一致 (`verdict_match`) | 失敗理由一致 (`reason_match`) | 実測所見 |
| --- | ---: | ---: | ---: | --- |
| **基準正常系 (`baseline`)** | 1 | **1 / 1** | **1 / 1** | `7lk/9/8P/... b G 1`（`G*1b` 1手詰）`VALID/NONE` |
| **全必須フィールド個別欠落 (`missing_field`)** | 23 | **22 / 23** | **22 / 23** | root 10 + ruleset 5 + dag 2 + node 4 + edge 2 の全23項目を個別欠落。**唯一の不合格は `SJ-MISS-RS-defender_hand_mode`（`2B-P2-01`：`VALID/NONE` 誤受理）** |
| **非 nullable 項目への `null` 注入 (`null_injection`)** | 16 | **16 / 16** | **16 / 16** | 全 16 項目を `INVALID / MALFORMED_HEADER_OR_SFEN` で厳格拒否 |
| **型不一致 (`type_mismatch`)** | 10 | **10 / 10** | **10 / 10** | 文字列・小数・bool・負数・配列/文字列入替の全 10 件を `INVALID / MALFORMED_HEADER_OR_SFEN` で拒否 |
| **重複キー (`duplicate_key`)** | 5 | **5 / 5** | **5 / 5** | root / ruleset / dag / node / edge の全 5 階層で `cert_json.cpp:299-304` が `INVALID / MALFORMED_HEADER_OR_SFEN` 拒否 |
| **未知フィールド (`unknown_field`)** | 5 | **5 / 5** | **5 / 5** | root / ruleset / dag / node / edge の全 5 階層で `additionalProperties: false` を厳格強制 |
| **境界値・敵対的構文 (`boundary_syntax`)** | 9 | **9 / 9** | **8 / 9** | 先頭ゼロ `00`・末尾ゴミ・制御文字・ネスト深度 70・空入力・`u32` 超過（`4294967296`）・`MAX_FINITE` 超過（`4294967295`）・`UB bound_plies=0` を全拒否。唯一の理由差は下記注記 |
| **合計** | **69** | **68 / 69 (98.6%)** | **67 / 69 (97.1%)** | **暗黙補完欠陥は `ruleset.defender_hand_mode`（`2B-P2-01`）1 件のみと特定** |

### 2.2 検出された不整合・境界仕様の確認

1. **実欠陥 `2B-P2-01`（`SJ-MISS-RS-defender_hand_mode`）**:
   - 全 23 必須フィールドの個別欠落テストにより、暗黙補完が存在するのは `ruleset.defender_hand_mode` のみ（`claim_scope`・`initial_history_moves`・`bound_plies`・`path_dependent` 等はすべて省略時拒否）であることを網羅的に実証した。
2. **境界挙動の観測（`SJ-BND-LB-ZERO`：`value_lower_bound` における `bound_plies: 0`）**:
   - `value_upper_bound` の `bound_plies: 0` はヘッダ検証（Step 3）で `MALFORMED_HEADER_OR_SFEN` として拒否される一方、`value_lower_bound` の `bound_plies: 0` はヘッダ検証を通過し DAG 検証段階へ進む（本ケースでは `attack_or` ノードにより `INVALID / FORBIDDEN_NODE_KIND`）。`bound_plies: 0` が自明下界（$M^*(P_0) \ge 0$）として仕様上許容されるか、あるいは $\ge 1$ 必須とすべきかは、凍結仕様 `b4d88dc` の境界確認項目として GMN-00 へ明示記録する。
