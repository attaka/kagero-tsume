# CROSS_ORACLE_COMPARISON — GMN-04 / GMN-02 / Phase 1 独立突合レポート

- **担当**: GMN-04（独立反例探索・敵対的テスト設計）
- **対象**: Kagero-Tsume Phase 2 証明基盤（Phase 2-ADV-v2 監査）
- **比較対象エンジン（独立実装 3 系統）**:
  1. **GMN-04 独立 Python 参照検証器・盤面エンジン**: `tests/adversarial/adversarial_harness.py`（ゼロ依存・Python 標準ライブラリのみ。SFEN 解析、駒総数保存則、単玉/双玉合法手生成、打ち歩詰め・二歩・行き所のない駒判定、証明書独立検証を独自実装）
  2. **GMN-02 独立参照オラクル**: `/Users/ataka/kagero-tsume-oracle/oracle/tsume_oracle`（固定コミット `225e241`、`feat/independent-oracle`。全幅 AND/OR 探索＋履歴ポリシー切替 `ca/cb × r2/r4 × exact/inferior_hand`）
  3. **Phase 1 本体ソルバー（ベースライン観測用・変更なし）**: `/Users/ataka/kagero-tsume/kagero_tsume`（1T および 4T、`--shortest --nodes 200000`）
- **機械可読データ**: `docs/phase2_adversarial_dataset/cross_oracle_results.json`

---

## 1. 共通突合スキーマ（`kagero.cross_oracle_comparison.v1`）

GMN-02 の独立参照オラクルおよび将来の Phase 2 `IndependentVerifier` / `kagero_tsume` と自動突合を行うため、以下の共通 JSON スキーマを定義した。

```json
{
  "schema_version": "kagero.cross_oracle_comparison.v1",
  "generated_by": "GMN-04",
  "engines": {
    "gmn04_python": "<path & description>",
    "gmn02_oracle": "<path & commit>",
    "kagero_phase1": "<path>"
  },
  "sfen_comparison": [
    {
      "sfen": "<SFEN string>",
      "python_gmn04": {
        "valid_sfen": true,
        "legal_checks_count": 6,
        "mate1_moves": ["G*2b"]
      },
      "oracle_gmn02": {
        "verdict": "MATE | BOUNDED_NO_MATE | UNBOUNDED_NO_MATE | UNKNOWN",
        "plies": 1,
        "shortest_guaranteed": true,
        "pv": ["G*2b"],
        "nodes": 75
      },
      "kagero_1t": { "exit_code": 0, "verdict_line": "...", "pv_usi": "..." },
      "kagero_4t": { "exit_code": 0, "verdict_line": "...", "pv_usi": "..." },
      "definite_conflict_1t_vs_4t": false,
      "oracle_vs_solver_consistent": true
    }
  ],
  "history_policy_matrix": [
    {
      "id": "H-01_...",
      "sfen": "<SFEN>",
      "prefix_moves": ["..."],
      "max_plies": 5,
      "oracle_results": {
        "<policy_key>": { "verdict": "...", "plies": -1, "rep_leaves": 1, "nodes": 25 }
      }
    }
  ],
  "sfen_ph_nomate_all_checks_refutation": [
    {
      "check_move": "3d2d",
      "defender_evasions": ["P*2b", "P*2c"],
      "chosen_refutation": "P*2b"
    }
  ]
}
```

### 共通意味論による偽陽性（Shared-Bug False Positive）排除の設計原則

同一の誤った意味論（例: 打ち歩詰め判定の誤り、王手義務の見落とし、持駒優越方向の取り違え、ContractA/B 境界の誤解）を生成器と検証器が共有すると、誤った証明書が「PASS」と誤認される危険がある。本監査では以下の 3 層分離によりこれを排除した。

1. **実装コードベースの完全独立性**: GMN-04（Python ゼロ依存）、GMN-02（独立 C++ 全幅 AND/OR オラクル）、Phase 1（df-pn + 並列探索 C++）は盤面表現・合法手生成器・探索アルゴリズムを一切共有しない。
2. **公理・定理からの期待値導出**: 全 58 ケースの期待結果（`expected_status` / `expected_failure_kind` / `expected_derived_plies`）は実装挙動ではなく GMN-01 の定理（`THM-01`〜`THM-12`, `LEM-01`〜`02`, `PRE-01`〜`06`, `DEF-01`〜`10`）および GMN-00 仕様文書（`PROOF_MODEL.md`, `CERTIFICATE_FORMAT.md`, `PHASE2_CONTRACTS.md`）から導出し、各エントリの `derivation_basis` に明記した。
3. **仕様未決事項の隔離**: GMN-00 と GMN-01 で見解が分かれる箇所（ContractA の index 0 除外規約、LB 内の `REPETITION` 許容など）を `provisional`（8件）および `open`（1件: `ADV-05F`）へ分類し、未確定仕様を「確定正解」として誤固定しない構造とした。

---

## 2. 全 17 ユニーク SFEN の 3 系統実測突合結果

全 58 証明書ケース（破損 JSON の `ADV-11F` を除く 57 件）で使用される 17 個のユニーク SFEN すべてについて、3 系統の突合を実行した。

| # | SFEN | GMN-04 Python (王手数 / 1手詰) | GMN-02 `tsume_oracle` | Phase 1 `kagero_tsume` (1T / 4T) | 整合性 |
|---|---|---|---|---|---|
| 1 | `7kl/9/7P1/9/9/9/9/9/9 b G 1` | 6 / `["G*2b"]` | `MATE(1)` (`G*2b`, 75 nodes) | `MATE(1, shortest=YES)` / 同左 | **一致** |
| 2 | `7sk/9/7PP/9/9/9/9/9/9 b R2G 1` | 6 / `[]` | `MATE(3)` (`G*1b 2a1b G*2b`, 16,276 nodes) | `MATE(3, shortest=YES, surplus=YES)` / 同左 | **一致** |
| 3 | `6l1k/6lR1/6l2/9/9/9/9/9/9 b - 1` | 4 / `[]` | `UNBOUNDED_NO_MATE` (25 nodes) | `NO_MATE` / `NO_MATE` | **一致** |
| 4 | `7k1/9/7P1/6G1G/9/9/9/9/9 b SG 1` | 10 / `["G*2b"]` | `MATE(1)` (`G*2b`, 3,538 nodes) | `MATE(1, shortest=YES, surplus=YES)` / 同左 | **一致** |
| 5 | `6lkl/9/6P1P/6R2/9/llnnnnsss/+p+p+p+p+p+p+p+p+p/+p+p+p+p+p+p3/rbbggggs1 b - 1` | 3 / `[]` | `BOUNDED_NO_MATE` (130 nodes) | `NO_MATE` / `NO_MATE` | **一致** |
| 6 | `6lkl/9/7G1/9/9/9/9/9/9 b P 1` | 3 / `[]` | `UNBOUNDED_NO_MATE` (31 nodes) | `NO_MATE` / `NO_MATE` | **一致** |
| 7 | `6lkl/9/7G1/9/9/9/9/7P1/9 b P 1` | 3 / `[]` | `UNBOUNDED_NO_MATE` (15 nodes) | `NO_MATE` / `NO_MATE` | **一致** |
| 8 | `6lkl/9/7G1/9/9/9/9/9/9 b N 1` | 5 / `[]` | `UNBOUNDED_NO_MATE` (73 nodes) | `NO_MATE` / `NO_MATE` | **一致** |
| 9 | `7kl/9/7P1/9/7G1/9/7r1/7K1/9 b - 1` | 0 / `[]` | `UNBOUNDED_NO_MATE` (1 node) | `NO_MATE` / `NO_MATE` | **一致** |
| 10 | `7kl/9/6RP1/9/9/9/9/9/9 b S 1` | 8 / `[]` | `MATE(5)` (`S*3b 2a1b 2c2b+ 1b2b 3c2c+`, 1,433 nodes) | `MATE(5, shortest=YES)` / 同左 | **一致** |
| 11 | `6l1k/6lR1/6lPP/9/9/9/9/9/9 b G 1` | 8 / 5手 (`G*1b` 等) | `MATE(1)` (`G*1b`, 124 nodes) | `MATE(1, shortest=YES)` / 同左 | **一致** |
| 12 | `8k/6lR1/6l2/9/9/9/9/9/9 b - 1` | 4 / `[]` | `UNBOUNDED_NO_MATE` (25 nodes) | `NO_MATE` / `NO_MATE` | **一致** |
| 13 | `7k1/9/9/8R/9/9/9/9/9 b G 1` | 9 / `[]` | `BOUNDED_NO_MATE` (4,830 nodes) | `NO_MATE` / `NO_MATE` | **一致** |
| 14 | `6lkl/9/6P1P/6R2/9/llnnnnsss/+p+p+p+p+p+p+p+p+p/+p+p+p+p+p+p3/rbbggggs1 b P 1` | 4 / `["3d2d"]` | `MATE(1)` (`3d2d`, 164 nodes) | `MATE(1, shortest=YES, surplus=YES)` / 同左 | **一致** |
| 15 | `6lkl/9/7G1/9/9/9/9/9/9 b PG 1` | 6 / `["G*2b"]` | `MATE(1)` (`G*2b`, 618 nodes) | `MATE(1, shortest=YES, surplus=YES)` / 同左 | **一致** |
| 16 | `7kl/9/7P1/9/9/9/9/7K1/9 b G 1` | 6 / `["G*2b"]` | `MATE(1)` (`G*2b`, 75 nodes) | `MATE(1, shortest=YES)` / 同左 | **一致** |
| 17 | `6lkl/9/9/5K3/6R2/9/9/9/9 b 18P2L4N4S4GBR 1` | 37 / `[]` | `BOUNDED_NO_MATE` (5手有界, 450,172 nodes) | `MATE(7, shortest=YES, surplus=YES)` (`3e3a+ 2a3a G*3b 3a3b G*3c 3b3a G*3b`) / 同左 | **整合**（※注1） |

- **注1（#17 双玉逆王手合駒局面）**: `tsume_oracle` は `max-plies=5` の有界探索で `BOUNDED_NO_MATE`（5手以内不詰み）を返しており、`kagero_tsume`（1T/4T とも 7手最短詰み `MATE(7)`）と数学的に完全整合する（`BOUNDED_NO_MATE(<=5)` と `MATE(7)` は矛盾しない）。
- **結論**: 全 17 SFEN において **確定判定の矛盾ゼロ（0/17）**、1T vs 4T 間の矛盾も **ゼロ（0/17）**。

---

## 3. 履歴ポリシー・千日手閾値・劣勢持駒ループ境界マトリクス（`H-01`〜`H-05`）

GMN-02 `tsume_oracle` を用いて、履歴意味論（`ContractA` vs `ContractB`）、千日手回数閾値（`r=2` 初回再訪 vs `r=4` 4回出現）、および劣勢持駒カット（`exact` vs `inferior_hand`）の差異を実測した。

| ID | 局面 & 初期履歴 (`prefix_moves`) | `max_plies` | `ca_r2_exact` | `ca_r4_exact` | `cb_r2_exact` | `cb_r4_exact` | 観測された仕様境界 |
|---|---|---|---|---|---|---|---|
| **H-01** | `6l1k/6lR1/6l2/9/9/9/9/9/9 b - 1` / `[]` | 5 | `UNBOUNDED_NO_MATE` (`nodes=36, rep=1`) | `UNBOUNDED_NO_MATE` (`nodes=36, rep=0`) | `UNBOUNDED_NO_MATE` (`nodes=25, rep=1`) | `UNBOUNDED_NO_MATE` (`nodes=36, rep=0`) | 空履歴では全ポリシーが同一判定だが、`cb_r2` は index 0 帰還を即時打ち切るため `nodes=25`（最小）。 |
| **H-02** | 同上 / `["2b2a","1a1b","2a2b","1b1a"]`（1周期・`P_start` 2回目） | 1 | `BOUNDED_NO_MATE` (`nodes=5, rep=1`) | `BOUNDED_NO_MATE` (`nodes=5, rep=0`) | **`UNBOUNDED_NO_MATE` (`nodes=1, rep=1`)** | `BOUNDED_NO_MATE` (`nodes=5, rep=0`) | **ContractA vs ContractB 分離の実証**: `cb_r2` は根（2回目出現）で即時千日手確定するが、`ca_r2` は index 0 を除外するため 1 回目扱いとなり探索続行。 |
| **H-03** | 同上 / 3周期 12手（`P_start` 4回目） | 1 | `UNBOUNDED_NO_MATE` (`nodes=1, rep=1`) | **`BOUNDED_NO_MATE` (`nodes=5, rep=1`)** | `UNBOUNDED_NO_MATE` (`nodes=1, rep=1`) | **`UNBOUNDED_NO_MATE` (`nodes=1, rep=1`)** | **`r=4` 境界の致命的差異**: `ca_r4` は index 0 を数えないため 4 回目出現を「3回目」と誤計上し、本将棋 4 回千日手（`cb_r4`）と食い違う（GMN-01 `GAP-02` の実測証拠）。 |
| **H-04** | `6l1k/6lR1/6lPP/9/9/9/9/9/9 b G 1` / `["2b1b","1a2a"]` | 5 | `MATE(1)` (`nodes=411, rep=1`) | `MATE(1)` (`nodes=421, rep=0`) | `MATE(1)` (`nodes=389, rep=1`) | `MATE(1)` (`nodes=421, rep=0`) | 非空履歴付き詰み局面での `ca`/`cb`・`r=2`/`r=4` 整合性確認（全ポリシーで `MATE(1)`）。 |
| **H-05** | `7k1/9/9/8R/9/9/9/9/9 b G 1` / 8手劣勢持駒 (`G`→空) | 1 | `BOUNDED_NO_MATE` (`nodes=5, rep=1`) | `BOUNDED_NO_MATE` (`nodes=5, rep=0`) | `BOUNDED_NO_MATE` (`nodes=5, rep=1`) | `BOUNDED_NO_MATE` (`nodes=5, rep=0`) | **劣勢持駒カットの実測分離（下表参照）**: `cb_r2_inferior_hand` のみ **`UNBOUNDED_NO_MATE` (`nodes=1, rep=1`)** へ変化。 |

### `H-05` 劣勢持駒カット（`exact` vs `inferior_hand`）詳細実測

8手初期履歴 `G*3b 2a3b 1d3d 3b2a 3d2d 2a1a 2d1d 1a2a` 適用後、盤面 81 マスと手番は `P_start` と完全一致するが、攻方持駒は `{G}` → `{}` へ厳密減少している。

| ポリシー | `exact` | `inferior_hand` | 差異の意義 |
|---|---|---|---|
| `ca_r2` | `BOUNDED_NO_MATE (nodes=5)` | `BOUNDED_NO_MATE (nodes=5)` | index 0 除外により `P_start` との優越比較自体が発火しない |
| `cb_r2` | `BOUNDED_NO_MATE (nodes=5)` | **`UNBOUNDED_NO_MATE (nodes=1, rep=1)`** | **厳密 `REPETITION` と持駒優越カットの意味論分離を実証（Gap G-1）**。`kagero.cert.v1` では `REPETITION` 葉・後退辺ともに厳密状態一致（`ExactBoardKey` 一致）を要求するため、劣勢持駒ループを `REPETITION` として出力することは禁止される（`ADV-06C`, `ADV-06D`）。 |
| `cb_r4` | `BOUNDED_NO_MATE (nodes=5)` | `BOUNDED_NO_MATE (nodes=5)` | 出現回数 2 < 4 のため未発火 |

---

## 4. `SFEN_PH_NOMATE` 全合法王手反証の独立検証

要件 3「不詰反例については、全合法王手に対する反証を提示すること」に基づき、`SFEN_PH_NOMATE`（`6lkl/9/6P1P/6R2/9/llnnnnsss/+p+p+p+p+p+p+p+p+p/+p+p+p+p+p+p3/rbbggggs1 b - 1`、攻方持駒なし、玉方持駒は残余 1 歩 `P` のみ）の全合法王手（3手のみ）と各応手反証を GMN-04 Python エンジンおよび GMN-02 オラクル双方で検証した。

| 攻方合法王手（全3手） | 玉方合法応手集合 | 選択反証応手 | 反証後の状態（不詰み成立根拠） |
|---|---|---|---|
| `1c1b+` | `["1a1b", "2a1b"]` | `1a1b` | 香でと金を取り、攻方に残余王手なし（`NO_CHECKS`） |
| `3c3b+` | `["3a3b"]` | `3a3b` | 香でと金を取り、攻方に残余王手なし（`NO_CHECKS`） |
| `3d2d` | `["P*2b", "P*2c"]` | `P*2b` | 玉方が唯一の持駒 `P` を 2二へ合駒。攻方が同飛（`2d2b`）なら `2a2b` で同玉となり `NO_CHECKS`（不詰み） |

一方、攻方へ未使用持駒 `P` を 1 枚移した `SFEN_PH_MATE`（`b P 1`）では、駒総数保存則により玉方持駒が完全に空（0 枚）となり、`3d2d` に対する合法応手集合 `["P*2b", "P*2c"]` が空集合 `[]` へ崩壊するため、**持駒 `P` を一度も打たずに 1 手詰（`3d2d`）が成立する**。この対偶が証明駒過小評価（`ADV-07A`）および反証駒過小評価（`ADV-07B`）の完全反例となっている。
