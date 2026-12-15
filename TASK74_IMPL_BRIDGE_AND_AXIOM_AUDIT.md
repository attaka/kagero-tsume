# TASK-74：`OBL-IMPL-01` の分解・保証空白縮小・全 94 定理公理監査完遂

- **対象ファイル**: `/Users/ataka/kagero-tsume-theory/formal/KageroPhase2.lean`
- **基準からの更新**: `ac0d129`（87 `theorem` / 73 `#print axioms`）→ 本コミット（**94 `theorem` / 94 `#print axioms` 100% 監査完了**）

---

## 1. 全定理公理依存監査の完遂と過去の集計差（71 / 85 / 87 / 94）の説明

### 1.1 集計差の原因と解消 `[証明済み]`

過去の報告間で数値が異なって見えた理由は、**`#print axioms` 対象数**と**`theorem` 宣言総数（補助補題含む）**の集計基準の違いである：

| 時点・コミット | `#print axioms` 監査済み | 未監査の補助 `theorem` | `theorem` 宣言総数 | 備考 |
|---|---:|---:|---:|---|
| `6e742c0`（TASK-61..65） | 71 | 14 | **85** | 14 件の補助補題（うち 2 件 `private`）に `#print axioms` が未付与だった |
| `ac0d129`（TASK-66..70） | 73 | 14 | **87** | TASK-69 反例定理 2 件を追加（`#print axioms` 付） |
| **本コミット（TASK-71..75）** | **94** | **0** | **94** | 14 件の補助補題すべてに `#print axioms` を付与（`sim_safe_not_both_zero`, `mem_depSetList` の `private` を外し監査可能化）＋ TASK-71..75 の 7 定理を追加 |

### 1.2 全 94 定理の公理監査結果 `[証明済み]`

```text
$ cd /Users/ataka/kagero-tsume-theory/formal && ELAN_HOME=/Users/ataka/.elan PATH="/Users/ataka/.elan/bin:$PATH" lean KageroPhase2.lean
# exit_code: 0
# theorems=94 printed=94 missing=[]
```

全 94 定理が Lean 4.36.0 において `sorry` 0 件・`admit` 0 件・独自公理 0 件（使用公理は標準の `propext`, `Classical.choice`, `Quot.sound` のみ）であることを確認した。

---

## 2. 仮定充足可能性・非空虚性の再監査 `[証明済み]`

- **新規定理 `thm_74_global_bundle_nonvacuous`**:
  1 手詰ブリッジ `mate1Bridge : ShogiRulesetBridge Nat Nat` を具体的に構成し、
  `Nonempty (GlobalSolverBundle mate1Bridge mate1Bridge (fun a b => a = b) 0 0 1 0 (fun _ _ => 1) [] 1 0 1)`
  を `sorry` なしで証明した（使用公理 `[propext, Quot.sound]`）。
- これにより、`thm_65_global_solver_soundness` の 11 個の仮定フィールドがすべて同時に充足可能であり、定理が**空虚（vacuous）ではない**ことが Lean 4 上で直接証明された。

---

## 3. `OBL-IMPL-01` の細分化と認識論的分類

C++ 実装（`5e590b6` / `d352ab7`）と Lean モデル `ShogiRulesetBridge` との間の橋渡し義務 `OBL-IMPL-01` を 6 つの副義務へ分解した：

| 副義務 ID | 内容 | 現在の水準 | 解消可能性・次手 |
|---|---|---|---|
| `OBL-IMPL-01a` | `STEP_MASK` / `SLIDE_MASK` / 逆方向利き対称性 | **`[一般的数学証明]`** (`thm_61_*`) + **`[全有限領域網羅実測]`** (181,440 件) | 実質解消（表データが C++ と完全一致） |
| `OBL-IMPL-01b` | `Piece` コード単射性・`ExactBoardKey` 正規化冪等性・`sizeof == 98` | **`[一般的数学証明]`** (`thm_62_*`) + **`[全有限領域網羅実測]`** (256 バイト全数) | 実質解消 |
| `OBL-IMPL-01c` | 単駒移動・成り・`must_promote`・二歩・桂香打ち禁 | **`[全有限領域網羅実測]`** (`16,456` 成り、`162` 二歩、`6` 打ち禁) + `[構文対応]` | 盤上全座標規則の有限性により実測で高信頼。完全形式化は C++ 抽出待ち |
| `OBL-IMPL-01d` | 複合盤面（多駒遮蔽・ピン・王手放置・`apply_move`） | **`[構文対応]`** + 既存単体テスト・オラクル突合 | **未解消の核**：C++ AST → Lean 抽出器または独立リファレンス比較（Oracle 差分ファジング）が現実的 |
| `OBL-IMPL-01e` | `parse_sfen_checked` / `parse_certificate_json` 入力境界 | **`[構文対応]`** + `TASK-73` 反例特定（`PRE-03a` 受方持駒上書き） | `OBL-62-SFEN-HAND-OVERRIDE` 修正＋往復テストで大幅縮小可能 |
| `OBL-IMPL-01f` | コンパイラ（C++20 / UB 不在 / メモリ安全性） | **`[未証明]`**（TCB 外・UBSan/ASan テスト依存） | 形式的 C++ 検証（CompCert/VST 相当）は現実的コスト外のため、サニタイザ＋独立オラクル二重検査で統制 |

---

## 4. `OPEN-01` / `THM-06` の残存条件整理 `[未証明]`

`OPEN-01` / `THM-06`（「実探索器 `BoundedTT` / `Split-TT` が実行時に GHI 誤判定を起こさない」）を証明済みとするために残る条件は以下の 4 点であり、現時点では**すべて `[未証明]`** として維持する：

1. **TT 置換・上書き規則下の単調性**: スロット上書き・深さ優先置換が、保存済み境界値の上界／下界健全性を破壊しないこと。
2. **Path-History と TT キーの射影整合**: ハッシュ衝突回避（`ExactBoardKey` 比較）および経路依存ノード（`path_dependent = true`）の非共有、または `depSet ⊆ hist` / `P_now ⊆ P_proof` 検査の探索器内部での厳密実施。
3. **持駒優越（Dominance）の `ContractB` 整合**: 履歴条件付きの局面に対して持駒優越を適用する際、`thm_05_hand_dominance_pos` が要求する前提（`ContractB` 下の経路非依存性、または履歴包含）が保たれること（`ceGame` 系の経路依存逆転がないこと）。
4. **Fail-Closed 隔離**: 上記 1〜3 が探索器側で未証明であっても、**`IndependentVerifier::verify` が探索器出力を独立に検査・拒否する限り、KT 全体の最終判定健全性は `OPEN-01` に依存しない**（これが Stage 2A〜2E アーキテクチャの核心である）。
