# 反例・境界ケースカタログ（COUNTEREXAMPLE_CATALOG）

- **作成担当**: GMN-00（主任開発・仕様管理・統合管理）
- **目的**: GMN-01（数学証明）・GMN-02（独立オラクル）・GMN-03（RT 相互運用）・GMN-04（敵対的テスト）および Kagero 探索器（`f986517`）実測から得られた反例・非同値境界ケースを集約し、最小 SFEN・履歴・期待値・各実装の出力・原因・仕様上の扱いを固定する。
- **注記**: 本カタログには詰将棋作品集（看寿賞作品等）の SFEN・手順は一切含めず、すべて合成最小局面および学術・検証用テスト局面のみを記載する。

---

## 1. 反例・境界ケース総覧

| ID | 関連 ID | 主題 | 認識論的区分 | 仕様・凍結への影響 |
| --- | --- | --- | --- | --- |
| **`CE-01`** | `proof_history.rs` | 位置ゲーム `ProofDag` と履歴ゲーム `MateCertificate` の非互換 | `[DISPROVEN]` | 位置 DAG を無検査で履歴有りゲームへ流用禁止 |
| **`CE-02`** | `THM-01`, `ADV-05B`, `ADV-05C` | 途中節点 `MATE` / `UB` の経路依存性（DAG 共有による再訪問違反） | `[PROVEN]`（一般グラフ） / `[UNPROVEN]`（9×9 `OPEN-01`） | `AncUnion(v) ∩ Reach(v) = ∅` 検査必須（`BLK-05`） |
| **`CE-03`** | `GAP-02`, `ADV-05A`, `ADV-06A`, `TV-09` | `ContractA` vs `ContractB` vs `PerpetualCheck(4)` の非同値性 | `[DISPROVEN]` | `ContractA` を `PerpetualCheck(4)` 同値から分離（`BLK-02`） |
| **`CE-04`** | `GAP-01`, `THM-02`, `THM-12`, `ADV-05D` | 非空 `initial_history_moves` による位置ゲームとの乖離 | `[PROVEN]` | 非空初期履歴時は `strict_mate_exact`・位置 `NoMate` 不可（`BLK-01`） |
| **`CE-05`** | `G-1`, `CNT-01`, `ADV-06C`, `SOL-04` | 劣勢持駒ループカット（`hand_ge`）と厳密 `REPETITION` の不一致 | `[IMPL-VERIFIED]` / `[DISPROVEN]` | 抽出器は劣勢カットを `REPETITION` 化禁止→`UNKNOWN` 降格（`BLK-04`） |
| **`CE-06`** | `THM-06` | 厳密一致千日手下における持駒優越単調性の破綻 | `[DISPROVEN]` | 持駒優越を履歴あり `REPETITION` と混同しない |
| **`CE-07`** | `G-2`, `ADV-07A`, `ADV-07B` | 不使用持駒の省略による証明駒・反証駒の不健全化 | `[IMPL-VERIFIED]` / `[DISPROVEN]` | `ExactBoardKey`（全持駒一致）のみで同一性判定 |
| **`CE-08`** | `GAP-03`, `TV-08` | `explicit` vs `remaining` 残余駒補完の判定反転 | `[DISPROVEN]` | `core.v1` は `single_king` + `remaining` 限定（`BLK-03`） |
| **`CE-09`** | `TV-07`, `ADV-01A` | 打ち歩詰め（`P*2b`） vs 突き歩詰め・ピン関連反則 | `[IMPL-VERIFIED]` | 検証器 TCB での厳密合法手・打ち歩詰め検査必須 |
| **`CE-10`** | `G-4`, `ADV-08D`, `ADV-03C` | `proven_lb` 整数オーバーフローおよび空 `ATTACK_ALL` | `[DISPROVEN]` | `UINT32_MAX` 飽和加算および `edges.size() >= 1` 明記（`BLK-05`） |

---

## 2. 代表的反例の最小仕様詳細

### `CE-03`: `ContractA` vs `ContractB` 境界（`TV-09`）
- **最小 SFEN**: `7kl/9/6R1S/9/9/9/9/9/9 b G 1`
- **初期履歴**: `["3c2c", "2a3a"]`（$Q_0 \to Q_1 \to Q_2 = P_0$）
- **手順（$P_0$ より）**: 攻方 `2c3c`（王手）→ 玉方 `3a2a`（**$Q_0$ へ初回帰還**）→ 攻方 `G*2b`（1c 銀の紐付きで詰み）
- **各系の出力**:
  - `ContractA`（$\mathrm{Rec}_A = \{Q_1, Q_2\}$、$Q_0$ 除外）: **`VALID`**（`TV-09`）
  - `ContractB`（$\mathrm{Rec}_B = \{Q_0, Q_1, Q_2\}$、$Q_0$ 含む）: **`INVALID (HISTORY_REVISIT)`**（`TV-09`）
- **原因・裁定**: `ContractA` の ply 0 除外により「初回再到達 $\implies$ 4 回千日手違反」が成り立たない。`BLK-02` により `PROOF_MODEL.md` §1.2 で `ContractB`＋空初期履歴条件を明記する。

### `CE-05`: 劣勢持駒ループカットと厳密 `REPETITION` の不一致（`ADV-06C`）
- **最小 SFEN**: `7k1/9/9/8R/9/9/9/9/9 b G 1`
- **初期履歴**: `[]`
- **実測出力**:
  - **Kagero (`f986517`)**: `NO_MATE`（`nodes=1079, loop_cuts=50`、`hand_ge(anc.black_hand, pos.hand[BLACK])` による劣勢持駒カットが発火）
  - **GMN-02 (`225e241`)**: `--max-plies 9` で 2,000,000 ノード上限到達 `UNKNOWN`（`rep_leaves=570`）
- **原因・裁定**: `hand_ge` カットはルート不詰みの健全性（`COR-02`）は満たすが、局面キー完全一致を要求する `REPETITION` 葉には変換できない（`CNT-01`）。`BLK-04` により `CertificateExtractor` は該当経路を抽出不能（`UNKNOWN`）として扱う。

### `CE-07`: 不使用持駒による合駒可否の反転（`ADV-07A` / `ADV-07B`）
- **比較 SFEN**:
  - `PH_MATE`: `6lkl/9/6P1P/6R2/9/llnnnnsss/+p+p+p+p+p+p+p+p+p/+p+p+p+p+p+p3/rbbggggs1 b P 1`
  - `PH_NOMATE`: `6lkl/9/6P1P/6R2/9/llnnnnsss/+p+p+p+p+p+p+p+p+p/+p+p+p+p+p+p3/rbbggggs1 b - 1`
- **実測出力**:
  - `PH_MATE`: `tsume_oracle --list-moves` = `["1c1b+","3c3b+","3d2d","P*2b"]`、Kagero = **`MATE 1`**（`3d2d`）
  - `PH_NOMATE`: `remaining` 補完で玉方に歩 1 枚が渡り `P*2b` 合駒が発生するため、Kagero・GMN-02 ともに **`NO_MATE`**
- **原因**: 攻方持駒 `P` の有無が玉方残余持駒を変化させ詰み／不詰みを反転させるため、未使用持駒を省略した証明書共有は不健全。

### `CE-08`: `explicit` vs `remaining` 持駒補完（`TV-08`）
- **最小 SFEN**: `6lkl/9/9/9/9/9/9/9/7R1 b - 1`
- **期待値と各系出力**:
  - `explicit`（玉方持駒なし）: 攻方 `2i2h` 等で合駒不能となり 1 手詰み **`VALID`**
  - `remaining`（標準 40 枚残余付与）: 玉方に合駒が多数発生し 1 手詰み不成立 **`INVALID`**
- **原因・裁定**: Kagero（`remaining` 専用）が `explicit` 証明書を誤って `remaining` 解釈すると誤拒否するため、`BLK-03` に従い `UNKNOWN (UNSUPPORTED_PROFILE)` を返す。

### `CE-09`: 打ち歩詰め反則の拒否（`TV-07`）
- **最小 SFEN**: `7kl/9/7G1/9/9/9/9/9/9 b P 1`
- **期待値**: `P*2b` は 2c 金の紐付きで打ち歩詰め反則となるため $\mathrm{Legal}_{\mathrm{atk}}(P_0)$ に含まれず、証人辺 `P*2b` を含む証明書は **`INVALID (ILLEGAL_MOVE)`**。

### その他カタログ収録事項（参照リンク）
- `ADV-01A`〜`ADV-11E`（全 40 敵対ケース）および `SOL-01`〜`SOL-12` の完全リストと各要件への対応は `docs/PHASE2_ADVERSARIAL_TESTS.md` および `docs/PHASE2_REQUIREMENTS_TRACEABILITY.md` を参照。
