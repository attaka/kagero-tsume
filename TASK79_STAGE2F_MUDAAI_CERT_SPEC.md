# TASK-79：Stage 2F 無駄合縮約証明書の形式化

**担当**: 独立数学監査担当 (`GMN-01`)
**基準コミット**: `9656154`（作業ブランチ `audit/phase2-theory`）
**対象**: 逐次再評価方式による無駄合縮約証明書（`MudaaiCert`）、大域値保存導出、諸性質の分離、独立検証器の必要十分検証条件と Fail-Closed 契約

---

## 1. 逐次再評価方式の無駄合縮約証明書候補構造（`MudaaiCert`）

Lean 4 で形式化した証明書構造 `MudaaiStepCert` および連鎖 `ValidMudaaiCertChain` を以下に示す：

```text
MudaaiCert {
  schema_version : "mudaai.cert.v1"
  root_sfen      : String          -- TASK-76 のルート局面結合対象
  ruleset_mode   : {single_king | dual_king_forbid | dual_king_allow}
  p0_init        : EdgeCostMap     -- 全合法手辺コスト 1
  steps          : List MudaaiStepCert
  final_value    : Nat             -- 縮約後ゲーム値（ExactPrice）
  status         : {VALID | UNKNOWN | INVALID}
}

MudaaiStepCert {
  step_index     : Nat
  u              : ExactBoardKey   -- 非詰・受方分岐節点
  w              : ExactBoardKey   -- 今回コスト 1 -> 0 へ縮約する合駒応手先
  p_prev         : EdgeCostMap
  p_next         : EdgeCostMap     -- (u, w) のみ 0 へ変更、他辺は p_prev と同一
  local_proof    : LowerBoundWitness(p_next, u, b) -- u における値保存証人
}
```

---

## 2. 各段階の局所健全性から大域値保存性を導く証明構造

1. **局所健全性 (`ValidMudaaiStep` `[証明済み]`)**:
   - コスト単調非増加：`∀ x y, p_next x y ≤ p_prev x y`
   - 変更局所性：`∀ x y, x ≠ u → p_next x y = p_prev x y`
   - 節点 `u` での下界保存：`∀ b, (∃ h, PriceWins G p_next h b u) → (∃ h, PriceWins G p_prev h b u)`
2. **1段階大域保存 (`thm_27_global_value_preservation` `[証明済み]`)**:
   上記3条件から、根を含む**すべての局面 `s`** について `ExactPrice G p_next s v ↔ ExactPrice G p_prev s v` が従う。
3. **有限連鎖による大域値保存 (`thm_79_mudaai_cert_soundness` `[証明済み]`)**:
   `ValidMudaaiCertChain G p0 steps` が成立すれば、最終コスト関数 `mudaaiFinalPrice p0 steps` について、根を含む全局面で
   $$\forall s, v,\quad \mathrm{ExactPrice}(G, \mathrm{mudaaiFinalPrice}(p_0, \mathit{steps}), s, v) \iff \mathrm{ExactPrice}(G, p_0, s, v)$$
   が成立する。

---

## 3. 停止性・決定性・非合流性・極大性・最大元非存在の独立分離

Stage 2F 設計において、以下の5性質は互いに独立であり、混同を禁止する：

| 性質 | 成立可否 | 根拠定理・条件 |
| :--- | :--- | :--- |
| **停止性** | 成立（有限辺集合） | 候補辺数 $|C|$ が毎段階厳密減少するため高々 $|C|$ 回で停止 |
| **決定性** | 固定走査順で成立 | 辺の列挙順（例：`ExactBoardKey`＋指し手辞書順）を固定した場合に同一出力 |
| **非合流性** | 一般に**不成立** | `thm_27_non_confluence` `[証明済み]`：同時縮約で値が崩壊する競合組が存在 |
| **極大性** | 条件付き成立 | 候補集合 $C$ 上の未縮約辺を再評価し、全候補で値保存が破れる状態で停止した場合（`thm_46_zero1_maximal`, `zero2_maximal` `[証明済み]`） |
| **最大元非存在** | 一般に**存在しない** | `thm_46_no_greatest_safe_set` `[証明済み]`：すべての安全縮約集合を包含する最大安全集合は存在しない |

---

## 4. 独立検証器の必要十分検証条件と Fail-Closed 契約

### 4.1 独立検証器が `VALID` を返すための必要十分条件

独立検証器 `verify_mudaai_cert(cert)` は、以下の**全項目**が成立したときに限り `VALID` を返す（それ以外は `INVALID` または `UNKNOWN`）：

1. **ルート整合**: `cert.root_sfen` の正規化キーが `p0` のルートと一致し、`p0` の全辺コストが 1 であること。
2. **連鎖整合**: `steps` の各 `i` について `steps[i].p_prev == steps[i-1].p_next`（`i=0` は `p0`）であること。
3. **局所変更制約**: 各ステップで `(u, w)` 以外の辺コストが変更されておらず、`p_next(u, w) = 0 ≤ p_prev(u, w)` であること。
4. **局所値保存証人**: 各ステップの節点 `u` における `local_proof` が `ValidLBTree` / 非循環条件・GHI 条件（`DepSet ⊆ hist`）・`¬IsMated` を満たし、`p_prev` 下での `u` の値を保存すること。
5. **非循環性**: 証明書グラフ内に循環証明（`REPETITION` の不正流用や親依存サイクル）が存在しないこと。

### 4.2 Fail-Closed 契約（`thm_79_mudaai_fail_closed` `[証明済み]`）

| 異常条件 | 必須出力状態 | 禁止事項 |
| :--- | :--- | :--- |
| 証明書の一部欠損・ハッシュ不一致 | `INVALID` | 欠損ステップを安全とみなして通過させること |
| 探索予算枯渇・タイムアウト (`local_proof` 未生成) | `UNKNOWN` | 「反証されなかった＝無駄合」とみなして縮約を確定すること |
| 循環依存・`DepSet` 違反 | `INVALID` | サイクルを含む証明木を受理すること |

`thm_79_mudaai_fail_closed` `[証明済み]` により、`status ≠ VALID` である限り、健全性主張 `status = VALID ∧ Sound` は恒偽となる。
