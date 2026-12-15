# TASK-16：独立オラクルの適用範囲拡大（17〜25手詰め・高分岐限界実測）

- **作成日**: 2026-12-16
- **担当**: GMN-02（独立参照オラクル・監査トラック）
- **実行スクリプト**: `oracle/tests/deep_ply_25_suite.py`
- **実測データ**: `oracle/results/deep_ply_25_suite.json`
- **方針**: 独立性・健全性を損なう枝刈り（TT・優越関係・df-pn・段階的合駒展開）を**一切導入せず**、純粋な全幅 AND/OR 探索のまま 17〜25 手詰めおよび高分岐局面の限界を実測した。

---

## 1. 17〜25手詰め強制詰みスケーリング実測結果

全7局面（単玉2局面・双玉5局面）について、独立オラクルによる最短詰み証明、$k-2$ 手境界反証、`cert_checker.py` によるゼロトラスト証明書検証（随伴 `shorter_refutation` を含む）、および Kagero 本体（1T / 4T、`--shortest --no-nominal`）との差分検証を実施した。ピークメモリ（RSS）は macOS `/usr/bin/time -l` の `maximum resident set size` から計測した。

| ケース ID | 期待手数 | 玉構成 | Oracle 判定 / 手数 | `shortest_guaranteed` | 探索ノード数 | 所要時間 (ms) | ピーク RSS (KB) | $k-2$ 境界判定 | 証明書検証 | Kagero 1T / 4T |
| --- | ---: | --- | --- | --- | ---: | ---: | ---: | --- | --- | --- |
| `D17_dk_3S` | 17 | 双玉 | `MATE` / 17 | `true` | 321 | 2.11 | 1,952 | `BOUNDED_NO_MATE` | `PASS` (shortest) | `MATE` 17 / 17 |
| `D17_sk_3S` | 17 | 単玉 | `MATE` / 17 | `true` | 5,083 | 40.44 | 1,984 | `BOUNDED_NO_MATE` | `PASS` (shortest) | `MATE` 17 / 17 |
| `D19_dk_4S` | 19 | 双玉 | `MATE` / 19 | `true` | 1,491 | 9.03 | 1,984 | `BOUNDED_NO_MATE` | `PASS` (shortest) | `MATE` 19 / 19 |
| `D19_sk_4S` | 19 | 単玉 | `MATE` / 19 | `true` | 61,152 | 508.28 | 2,128 | `BOUNDED_NO_MATE` | `PASS` (shortest) | `MATE` 19 / 19 |
| `D21_dk_4SP` | 21 | 双玉 | `MATE` / 21 | `true` | 15,325 | 97.17 | 2,144 | `BOUNDED_NO_MATE` | `PASS` (shortest) | `MATE` 21 / 21 |
| `D23_dk_Lwall` | 23 | 双玉 | `MATE` / 23 | `true` | 30,023 | 210.76 | 2,192 | `BOUNDED_NO_MATE` | `PASS` (shortest) | `MATE` 23 / 23 |
| `D25_dk_Lwall_G4SP` | 25 | 双玉 | `MATE` / 25 | `true` | 2,076,072 | 17,479.48 | 2,240 | `BOUNDED_NO_MATE` (※) | `PASS` (shortest) | `MATE` 25 / 25 |

*(※) `D25_dk_Lwall_G4SP` の $k-2$（$d=23$）境界反証は高分岐スイープ `HB03_25ply_h_minus_2_frontier` にて独立計測し、**526,562 ノード / 4,700.0 ms / 2,240 KB RSS** で `BOUNDED_NO_MATE` を完全証明している。また `D25_dk_Lwall_G4SP` 本体実行時には `cert_checker.py` が 25手 `MATE_PROOF` と 23手 `shorter_refutation` の双方をゼロトラスト検証して `PASS` した。*

---

## 2. 高分岐局面の全幅探索限界と `UNKNOWN` 安全性実測

4種類の高分岐レジームについてノード予算を段階的に増加させ、全幅探索の限界挙動および予算超過時の誤判定（偽の `BOUNDED_NO_MATE` / `UNBOUNDED_NO_MATE` または偽の `shortest_guaranteed=true`）の有無を検証した。

| フロンティア ID | 特性 | `max_plies` | 予算 (nodes) | 判定 | `abort_reason` | 実測ノード | 時間 (ms) | ピーク RSS (KB) | 安全性 |
| --- | --- | ---: | ---: | --- | --- | ---: | ---: | ---: | --- |
| `HB01_remaining_interposition_17` | 17手 `remaining` 全合駒展開 | 17 | 10,000 | `MATE` | `node_limit` | 10,000 | 222.5 | 2,032 | `SAFE` (`sg=false`) |
| `HB01_remaining_interposition_17` | 同上 | 17 | 50,000 | `MATE` | `none` | 30,183 | 647.8 | 2,128 | `SAFE` (`sg=true`) |
| `HB02_discovered_check_slider` | 飛馬の空き王手爆発（15+王手/手） | 15 | 200,000 | `UNKNOWN` | `node_limit` | 200,000 | 962.3 | 2,192 | `SAFE` |
| `HB03_25ply_h_minus_2_frontier` | 25手局面の $d=23$ 反証境界 | 23 | 200,000 | `UNKNOWN` | `node_limit` | 200,000 | 1,681.4 | 2,144 | `SAFE` |
| `HB03_25ply_h_minus_2_frontier` | 同上 | 23 | 1,000,000 | `BOUNDED_NO_MATE` | `none` | 526,562 | 4,700.0 | 2,240 | `SAFE` |
| `HB04_open_board_multi_drops` | 開放盤面・多持駒双方打ち分岐 | 9 | 200,000 | `UNKNOWN` | `node_limit` | 200,000 | 2,930.5 | 2,192 | `SAFE` |

- **偽不詰み・偽最短保証の発生件数**: **0 / 12**（全予算超過ケースで安全に `UNKNOWN` または `sg=false` にフォールバック）。

---

## 3. 全幅探索の実測限界分析

1. **メモリ空間（RSS）**: 深さ優先全幅探索は置換表（TT）を持たないため、メモリ使用量は深さ $d$ に対し $O(d)$ で推移し、**25手詰め・207万ノード到達時でもピーク RSS は 2,240 KB（約 2.2 MB）** に収まる。限界律速要因はメモリではなく**探索ノード数と時間**である。
2. **分岐構造による実測上限**:
   - **低分岐廊下構造（持駒1〜2種）**: 17〜23手詰めが **2 ms〜211 ms（321〜30,023 ノード）**、25手詰め（持駒3種 `G4SP`）が **17.5 秒（2,076,072 ノード）** で厳密最短証明まで完走可能。
   - **高分岐構造（空き王手連発・開放盤面多持駒・遠隔王手 `remaining` 全合駒）**: 9〜15手であっても 20万ノード（1〜3秒）以内に指数爆発し `UNKNOWN` に達する。これは全幅参照オラクルの理論的限界であり、健全性維持のため意図的に枝刈りを導入しない。

---

## 4. 認識論的分類

- **証明済み (`PROVEN`)**: 全幅探索で `abort_reason != none` の枝が混入した場合に `BOUNDED_NO_MATE` / `UNBOUNDED_NO_MATE` / `shortest_guaranteed=true` を昇格させない伝播規則（TASK-01 健全性監査および TASK-14 実装規約）。
- **実測済み (`EMPIRICALLY_VERIFIED`)**: 17〜25手詰め全7局面での完全最短証明・ゼロトラスト証明書検証・Kagero 1T/4T 完全一致（7/7）、ピーク RSS 1.95〜2.24 MB、高分岐12プローブでの誤判定 0 件。
- **未証明 (`UNPROVEN`)**: 任意の一般25手詰め（高分岐実戦詰将棋等）に対する現実時間内での完走可能性（指数計算量のため一般には不可）。
- **比較不能 (`INCOMPARABLE`)**: 本スイートでは比較不能ケースなし（`explicit` モードの7局面はすべて遠隔王手合駒が存在せず、`remaining` モードの Kagero と完全に同一の手数に収束）。
