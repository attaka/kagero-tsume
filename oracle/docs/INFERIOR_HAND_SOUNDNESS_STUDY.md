# TASK-24：`inferior_hand` 実将棋一般健全性研究・永久回帰ロック・KT/RT 移植仕様

- **実行スクリプト**：`python3 oracle/tests/inferior_hand_research.py`
- **機械出力**：`oracle/results/inferior_hand_research.json`
- **関連形式証明**：`oracle/formal/OracleVerifierSoundness.lean`（Section 4：`thm_hand_monotone_win`, `thm_inferior_hand_empty_root_sound`）

## 1. 抽象 `HandMonotone` から実将棋 9×9 ルールへの架橋分析

Lean 4 定理 `thm_inferior_hand_empty_root_sound` は、抽象 1 ステップ単調性公理 `HandMonotone G le` の下で「空履歴ルートでの `inferior_hand` 枝刈りが詰み存在性を保存する」ことを機械証明している（`PROVEN`）。本タスクでは、この抽象公理が実将棋 9×9 ルール（単玉・双玉、`remaining`/`explicit`、攻方・受方打ち歩詰め、駒数保存、反復）において成立する条件と境界を精査した。

### 1.1 実測結果（`inferior_hand_research.json`）

| 実験 | 対象・条件 | 検証件数 | 違反・乖離 | 認識論的区分 |
|---|---|---:|---:|---|
| **Exp A**（1ステップ単調性監査） | 単玉・双玉 × `remaining`/`explicit` × 受方打ち歩詰め `forbid`/`allow` | 806 ペア | **0 件** | `EMPIRICALLY_VERIFIED` |
| **Exp B**（駒数保存・飽和境界監査） | `remaining` における上限飽和（18歩・4金・4銀・2飛等、`H_B' ≥ H_B ⇒ H_W' ≤ H_W`）と打ち歩詰め境界 | 6 境界ペア | **0 件** | `EMPIRICALLY_VERIFIED` |
| **Exp C**（空履歴ルート等価性） | 単玉・双玉・打ち歩詰め活性局面 120 局面（`exact` vs `inferior_hand`） | 120 局面 | **0 件**（`BOUNDED→UNBOUNDED` 不正昇格 0 件） | `EMPIRICALLY_VERIFIED` |
| **Exp D**（非空履歴反例 `C01..C04` 永久回帰ロック） | 単玉/双玉 × `remaining`/`explicit` × `forbid`/`allow` の 4 組合せ | **4/4 ロック通過** | 全 4 件で偽不詰み再現を確認 | `EMPIRICALLY_VERIFIED` |
| **証明利用分離監査** | `C01` の `inferior_hand` 証明書を `exact` へ偽装搬入 | 1 件 | **正当拒否**（`forged REPETITION at depth 0`） | `EMPIRICALLY_VERIFIED` |

### 1.2 駒数保存・打ち歩詰め境界の理論整理

- **`remaining` モードの駒数保存**：総駒数上限 $C_p$ の下で $H_B' \ge H_B$（盤面同一）であれば、後手持駒は $H_W' = C - B - H_B' \le C - B - H_B = H_W$ となり、後手の合駒候補集合は必ず縮小する（`m_hi ⊆ m_lo`）。
- **攻方打ち歩詰めとの相互作用**：歩打ち王手は玉に隣接する（距離 1）ため、受方の合駒による応手は原理上存在しない。したがって $H_B$ 増加により $H_W$ が減少しても、歩打ち王手に対する受方の合法応手集合（玉移動・盤上駒による捕獲）は変化せず、合法だった歩打ちが $H_B$ 増加によって打ち歩詰め（非合法）へ反転することはない。
- **未証明ギャップ（`UNPROVEN` 隔離）**：実将棋 9×9 の全合法局面・全規則（特に双玉下での受方打ち歩詰め・連続王手の千日手・非空履歴との複合）に対する `HandMonotone` の完全な形式証明（9×9 合法手生成器自体の機械証明）は未完である。したがって **実将棋一般健全性は `CONDITIONAL`（抽象定理 `PROVEN` + 実将棋 1ステップ 812件 `EMPIRICALLY_VERIFIED`、9×9 完全形式証明は `UNPROVEN`）** として厳格に隔離する。

## 2. 非空履歴反例 `C01..C04` 永久回帰ロック

以下 4 件を `oracle/tests/inferior_hand_research.py` の永久回帰ロックとして固定した（いずれも 4 手プレフィックス `G*8c 9c8c G*9c 8c9c` により攻方持駒が `3G → 1G` に減少した直後の 1 手詰み局面であり、`exact` は `MATE (1 ply)`、`inferior_hand` は誤って `UNBOUNDED_NO_MATE` を返す）。

| ID | 局面構造 | `white_hand` | `def_uchifuzume` | `exact` | `inferior_hand` |
|---|---|---|---|---|---|
| `C01_single_king_remaining` | 単玉 `4k4/9/r3G4/9/9/9/9/9/9 b 3G 1` | `remaining` | `forbid` | `MATE (1)` | `UNBOUNDED_NO_MATE`（誤判定確認） |
| `C02_single_king_explicit` | 単玉 `4k4/9/r3G4/9/9/9/9/9/9 b 3G 1` | `explicit` | `forbid` | `MATE (1)` | `UNBOUNDED_NO_MATE`（誤判定確認） |
| `C03_dual_king_remaining` | 双玉 `4k4/9/r3G4/9/9/9/9/9/4K4 b 3G 1` | `remaining` | `forbid` | `MATE (1)` | `UNBOUNDED_NO_MATE`（誤判定確認） |
| `C04_dual_king_explicit_allow` | 双玉 `4k4/9/r3G4/9/9/9/9/9/4K4 b 3G 1` | `explicit` | `allow` | `MATE (1)` | `UNBOUNDED_NO_MATE`（誤判定確認） |

## 3. KT / RT 移植仕様（探索利用 vs 証明利用の厳格分離）

KT（`kagero-tsume`）および RT（`rust-tsume`）へ `inferior_hand` / 優越関係を導入・運用する際は、以下の 4 箇条を必須要件とする。

1. **空履歴ルート限定（探索利用）**：`inferior_hand` 反復カットは初期履歴が空（`initial_history_moves = []`）かつ比較対象が探索開始以後の祖先節点である場合に限り探索ヒューリスティック／補助枝刈りとして許容する。非空履歴のプレフィックス祖先に対する `inferior_hand` カットは**無条件禁止**（`C01..C04` により反証済み）。
2. **証明利用の禁止（証明書根拠としての受理禁止）**：9×9 実将棋の一般形式証明が未完である限り、**いかなる証明書（`oracle.cert.v1` / Stage 2B・2C・2D DAG 証明書）においても `inferior_hand` カットを葉（`REPETITION`）の正当化根拠として受理してはならない**。証明書検証器は必ず厳密同一状態（`exact`）のみを受理すること。
3. **抽出フォールバック要件**：探索中に `hand_ge` / `inferior_hand` 優越キャッシュを用いた場合でも、証明書抽出時は厳密状態 DAG へ展開・再検証するフォールバック経路を必須とし、優越ヒント単独での証明書発行を禁止する（TASK-20 `hand_ge_isolation` で検証済み）。
4. **回帰テスト義務**：KT / RT 双方の CI に `C01..C04` と同等の非空履歴 1 手詰みテストを組み込み、偽不詰み・偽証明書搬入が再発しないことを継続監視する。
