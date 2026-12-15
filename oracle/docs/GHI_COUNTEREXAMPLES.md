# GHI・反復判定研究報告書 (`GHI_COUNTEREXAMPLES.md`)

- **実行スクリプト**: `oracle/tests/ghi_research.py`
- **実測結果JSON**: `oracle/results/ghi_research.json`
- **検証器**: 独立ゼロトラスト証明書検査器 `oracle/verifier/cert_checker.py`

> **認識論的分類ラベル**: `PROVEN` / `EMPIRICALLY_VERIFIED` / `CONJECTURE` / `UNPROVEN` を各主張に明記する。反例が発見されなかった範囲については探索範囲と未証明事項を明示し、健全性が証明されたとは扱わない。

---

## 1. `exact` と `inferior_hand` の反復判定に関する独立健全性検証

### 1.1 `exact` 反復判定（盤面・手番・持駒の完全一致） `[PROVEN]`
- **定義**: 現在の探索状態 $s$ が $\text{Rec}_\Pi(H)$ 中の祖先 $a$ と盤面・手番・両者持駒すべてで一致する回数 $+ 1 \ge \text{rep\_threshold}$ のとき、攻方反則（連続王手の千日手相当）として `UNBOUNDED_NO_MATE`（`REPETITION`）とする。
- **健全性**: 詰将棋の定義上、攻方が同一局面を反復しても詰みに至らないため、反復枝の打ち切りは定義そのもの（公理）として健全である。

### 1.2 `inferior_hand` 反復判定（盤面・手番一致かつ攻方持駒劣位 $H_{\text{cur}} \le H_{\text{anc}}$）
- **重要な分離**:
  1. **部分局面 $P_4$ 単体の評価（履歴 $H = [P_0, P_1, P_2, P_3]$ 付き）**: `exact` と `inferior_hand` は**異なる判定値を返し得る**（後述 **反例 G2** により `PROVEN` / `EMPIRICALLY_VERIFIED`）。
  2. **空履歴ルート $P_0$ の詰み存在判定（`MATE` の有無）**: 「攻方持駒優越単調性」
     $$\forall B, H_1 \le H_2:\; \text{Mate}_\Pi(B, H_1, d) \implies \text{Mate}_\Pi(B, H_2, d) \land \text{plies}(B, H_2) \le \text{plies}(B, H_1)$$
     が成り立つならば、祖先 $P_{\text{anc}} = (B, H_{\text{anc}})$ から手を進めて劣位局面 $P_{\text{cur}} = (B, H_{\text{cur}})$（$H_{\text{cur}} \le H_{\text{anc}}$）へ至る経路は、$P_{\text{anc}}$ からより少ない手数で同じ詰みへ到達できるため、**空履歴ルート $P_0$ の最短詰み存在判定を損なわない**（`CONJECTURE`：単調性成立を前提とした条件付き健全性。Task 4 P5 で 102 ペア実測違反 0 件により `EMPIRICALLY_VERIFIED` だが、双玉・特殊規則を含む全 9×9 局面での一般的形式証明は未完了のため無条件健全性は `UNPROVEN`）。
  3. **有界不詰み／無界不詰みの境界**: 部分木で `inferior_hand` が `REPETITION` を返した場合、その部分木は `path_dependent = true` となるため、履歴を忘却して転置表（TT）へ保存すると他経路で誤った不詰み伝播（GHI 汚染）を引き起こす（`PROVEN`：反例 G2）。

---

## 2. 具体的な 9×9 合法 SFEN 反例・実証事例

すべての SFEN・手順・判定値は `tsume_oracle --emit-cert -` により証明書木を出力し、独立検査器 `cert_checker.py` で全件検証済みである。

### 2.1 実験 G1：同一局面 $Q$ が祖先履歴により `MATE(1)` $\leftrightarrow$ `UNBOUNDED_NO_MATE` へ反転 `[PROVEN / EMPIRICALLY_VERIFIED]`

- **SFEN ($Q$)**: `9/9/9/3lll3/4kn3/3R5/4G4/9/9 b G 1`
  - 5五玉、4五桂、4四・5四・6四香（玉方）、6六飛・5七金（攻方）、攻方持駒：金 1。
- **合法 4 手連続王手サイクル（$Q \to Q$）**: `6f5f 5e6e 5f6f 6e5e`
  - 1. ▲5六飛（王手） 2. △6五玉 3. ▲6六飛（王手） 4. △5五玉 $\implies$ 盤面・手番・持駒が $Q$ と完全一致。
- **結果（`max_plies=3`, デフォルトポリシー `contract_b`, `rep_threshold=2`, `rep_key=exact`）**:
  - **空履歴で $Q$ を評価**: `MATE`（1 手詰み：▲5六金、`MATE_PROOF` 独立検証 PASS）
  - **4 手サイクル後の履歴付きで $Q$ を評価**: `UNBOUNDED_NO_MATE`（`path_dependent = true`、`REPETITION` 葉、`UNBOUNDED_NO_MATE_PROOF` 独立検証 PASS）

### 2.2 実験 G2：`exact` vs `inferior_hand` が 9×9 合法手順で分岐する具体例 `[PROVEN / EMPIRICALLY_VERIFIED]`

- **SFEN ($P_0$)**: `3nkn3/3g5/4+P4/9/9/9/9/9/9 b 3G 1`
  - 5一玉、4一・6一桂、6二金（玉方）、5三と（攻方）、攻方持駒：金 3（金総数 $1+3=4$ で駒総数保存則を厳密充足）。
- **合法 4 手連続王手手順（$P_0 \to P_4$）**: `G*5b 6b5b G*6b 5b6b`
  - 1. ▲5二金打（王手） 2. △同金（6二→5二） 3. ▲6二金打（王手） 4. △同金（5二→6二）
  - 到達局面 $P_4$ は $P_0$ と**盤面・手番が完全一致**し、攻方持駒のみ `1G < 3G` と厳密劣位になる。
- **実測結果（`max_plies=3`）**:
  - **$P_4$ を `rep_key=exact` で評価**: `MATE`（1 手詰み：▲4二金打、`MATE_PROOF` 独立検証 PASS）
  - **$P_4$ を `rep_key=inferior_hand` で評価**: `UNBOUNDED_NO_MATE`（`path_dependent = true`、`REPETITION` 葉、`UNBOUNDED_NO_MATE_PROOF` 独立検証 PASS）
  - **ルート $P_0$ 直接評価**: `exact` / `inferior_hand` ともに `MATE`（1 手詰み：▲4二金打）で一致。

### 2.3 実験 G3：履歴契約 A/B・反復閾値 2/4・終端優先順位の差異マトリクス `[PROVEN / EMPIRICALLY_VERIFIED]`

実験 G1 の同一 SFEN（`9/9/9/3lll3/4kn3/3R5/4G4/9/9 b G 1`）＋合法 4 手サイクル（`6f5f 5e6e 5f6f 6e5e`）上でパラメータのみを切り替えた実測結果：

| 設定ラベル | `history_contract` | `rep_threshold` | `terminal_order` | `max_plies` | 判定値 | `plies` | `path_dependent` | 証明書種別 | 独立検査 |
|---|---|---|---|---:|---|---:|---|---|---|
| `contract_b_t2_rep_first_d1` | `contract_b` | 2 | `rep_first` | 1 | `UNBOUNDED_NO_MATE` | -1 | `true` | `UNBOUNDED_NO_MATE_PROOF` | PASS |
| `contract_a_t2_rep_first_d1` | `contract_a` | 2 | `rep_first` | 1 | `MATE` | 1 | `false` | `MATE_PROOF` | PASS |
| `contract_b_t4_rep_first_d1` | `contract_b` | 4 | `rep_first` | 1 | `MATE` | 1 | `false` | `MATE_PROOF` | PASS |
| `contract_b_t2_rep_first_d0` | `contract_b` | 2 | `rep_first` | 0 | `UNBOUNDED_NO_MATE` | -1 | `true` | `UNBOUNDED_NO_MATE_PROOF` | PASS |
| `contract_b_t2_bound_first_d0` | `contract_b` | 2 | `bound_first` | 0 | `BOUNDED_NO_MATE` | -1 | `false` | `BOUNDED_NO_MATE_PROOF` | PASS |

単一の 9×9 合法局面と単一の 4 手サイクルから、これら 3 軸（履歴契約・反復閾値・終端優先順位）のすべての差異が明瞭に分離・再現された。

### 2.4 実験 G4：単一ルートからの二経路 GHI（Single-Root Dual-Path GHI） `[PROVEN / EMPIRICALLY_VERIFIED]`

- **単一ルート SFEN ($P_0$)**: `9/9/9/3lll3/4kn3/2R6/4G4/9/9 b G 1`（G1 の飛車を 7 六へ 1 マスずらした局面）。
- **経路 1（4 手で $Q$ へ初回到達）**: `7f5f 5e6e 5f6f 6e5e`
  - 到達局面 $Q$ は経路 1 の履歴に未出現のため、$Q$ の判定値は **`MATE`（1 手詰み、`MATE_PROOF` 独立検証 PASS）**。
- **経路 2（8 手で $Q$ へ 2 回目到達）**: `7f5f 5e6e 5f6f 6e5e 6f5f 5e6e 5f6f 6e5e`
  - 到達局面 $Q$ は経路 2 の 4 手目に出現済みのため、$Q$ の判定値は **`UNBOUNDED_NO_MATE`（`path_dependent = true`、`UNBOUNDED_NO_MATE_PROOF` 独立検証 PASS）**。
- **含意**: 同一ルート探索木内部で、同一ハッシュ・同一盤面・同一持駒・同一手番の $Q$ が到達経路により `MATE` と `UNBOUNDED_NO_MATE` の正反対の値を取る。これは TT に経路依存の不詰みを無条件キャッシュすると偽不詰みを生む古典的 GHI 現象の 9×9 具体的実例である。

---

## 3. GMN-01 `OPEN-01`（位置戦略へ還元不能な経路依存 `UNBOUNDED_NO_MATE`）の検討と探索

GMN-01 / `MATHEMATICAL_MODEL.md` の `OPEN-01`（「閉じた位置戦略 `NoMateCertificate` に還元できない、真に経路依存な `UNBOUNDED_NO_MATE` 9×9 合法局面は存在するか」）を理論と実験の両面から検討した。

### 3.1 理論的整理（空履歴ルート vs 非空履歴部分局面）
1. **空履歴ルート（$H = [P_0]$, `rep_key = exact`, `contract_b`）における位置決定性 `[PROVEN]`**:
   - 9×9 将棋の状態空間 $\mathcal{S}$ は有限であり、合法王手・合法応手（打ち歩詰め判定を含む）および終端条件（`MATED`, `NO_CHECKS`）はすべて局面 $s \in \mathcal{S}$ のみに依存する（履歴非依存）。
   - したがって、空履歴ルートからの無界詰将棋ゲームは、攻方の勝利条件を到達目標 $T = \text{MATED}$（Reachability）、玉方の勝利条件を $\mathcal{S} \setminus T$ に留まり続けること（`NO_CHECKS` または無限反復＝Safety）とする**有限 2 人ゼロ和到達／安全性ゲーム（Reachability–Safety Game）**と等価である。
   - 有限安全性ゲームの位置決定性定理（Positional Determinacy of Safety Games）により、攻方のアトラクタ補集合 $W_{\text{def}} = \mathcal{S} \setminus \text{Attr}_{\text{OR}}(\text{MATED})$ は玉方にとって閉じたトラップであり、$P_0 \in W_{\text{def}}$ ならば**履歴に依存しない位置戦略 $\sigma^* : (W_{\text{def}} \cap V_{\text{AND}}) \to \text{Move}$ が必ず存在する**。
   - すなわち、**空履歴ルート・`exact` 反復条件の下では、`OPEN-01` の反例（位置戦略へ還元不能な `UNBOUNDED_NO_MATE`）は数学的に存在しない**（`PROVEN`）。
2. **非空履歴を持つ部分局面（$H_0 \neq [Q]$, `contract_b`）における反例の存在 `[PROVEN / EMPIRICALLY_VERIFIED]`**:
   - 一方、探索途中の部分局面 $(Q, H_0)$ においては、$Q \in \text{Attr}_{\text{OR}}(\text{MATED})$ であっても $Q \in \text{Rec}_\Pi(H_0)$ であれば即座に `REPETITION` で `UNBOUNDED_NO_MATE` となる。
   - この場合は「履歴非依存な位置戦略」では絶対に再現できない（**反例 G1・G4 により構成的証明済み**）。

### 3.2 実験 G5：DFS 証明木における複数応手選択の実測 `[EMPIRICALLY_VERIFIED]`
- **探索範囲**:
  - 手動構成の千日手向け小箱 28 局面 ＋ 固定シード（`20261215`）で自動生成した狭域 3×3 / 4×3 隅・端ボックス 200 局面（有効 227 局面、`max_plies = 7`, `max_nodes = 200,000`）。
- **実測結果**:
  - 判定内訳：`UNBOUNDED_NO_MATE` 152 件、`MATE` 27 件、`BOUNDED_NO_MATE` 36 件、`UNKNOWN` 12 件。
  - `UNBOUNDED_NO_MATE_PROOF` 証明書：**152/152 件**すべて `cert_checker.py` 独立検証 PASS。
  - うち `path_dependent = true`（`REPETITION` 葉を含む）: **13 件**。
  - 生の DFS 証明木内で同一 AND 局面に対し 2 種類以上の異なる応手を選択していた局面：**23 件**（うち `REPETITION` 葉を含むもの 4 件：`6gkl/9/7B1/9/9/9/9/9/9 b - 1`, `6lkl/9/7B1/9/9/9/9/9/9 b - 1`, `8s/7kS/9/9/9/9/9/9/9 b - 1`, `6R2/6sk1/9/9/9/9/9/9/9 b - 1`）。
- **重要な解釈上の注意**:
  - 上記 23 件は「オラクルの DFS 探索木が、残余深度や探索順序の違いにより同一 AND 局面で別の逃げ手を先に採用した」結果であり、**位置戦略が存在しないこと（`OPEN-01` の空履歴反例）を意味しない**。実際、3.1 の定理により空履歴ルートでは位置戦略への正規化（閉トラップ圧縮）が理論上常に可能である。
  - ただし、`AD-04` の閉じた位置戦略 `NoMateCertificate` をオラクルの DFS 証明木から直接自動変換するには、複数選択された AND 局面を単一応手へ正規化する後処理が必要であることが実測で確認された。

---

## 4. 未証明事項・残存課題の明示

| 項目 | 現状と探索限界 | 分類 |
|---|---|---|
| `inferior_hand` 下での空履歴ルート無条件健全性（双玉・全 9×9 局面） | Task 4 P5 で 102 ペア違反 0 件を確認したが、全 9×9 空間での一般証明は未完了 | `UNPROVEN` |
| `OPEN-01`（空履歴ルート・`exact` 反復・標準詰将棋） | 有限安全性ゲームの位置決定性により反例不在を導出 | `PROVEN` |
| `OPEN-01`（非空履歴部分局面・`contract_b`） | 9×9 具体 SFEN（G1, G4）により反例を構成 | `PROVEN` / `EMPIRICALLY_VERIFIED` |
| `OPEN-01`（`rep_threshold = 4` や `inferior_hand` 下での位置戦略還元性） | `rep_threshold = 4` の空履歴ルートも安全性ゲームに帰着するが、`inferior_hand` 下での閉位置証明書構築は未証明 | `UNPROVEN` |
| G5 実験の探索範囲 | 227 局面・最大 7 手・200,000 ノードに限定（大規模局面・11 手以上の長手数ループは未探索） | `EMPIRICALLY_VERIFIED`（範囲限定） |

---

## 5. 最終検証追記（TASK-08 回帰テスト・TASK-09 `inferior_hand` 監査）

### 5.1 G5 複数選択 AND 23 事例の回帰テスト化（TASK-08）
- `oracle/verifier/cert_normalizer.py --test-g5` により、G5 の 152 件の `UNBOUNDED_NO_MATE_PROOF`（うち DFS 証明木内で同一 AND 局面に複数応手が選択されていた **23 事例すべて**を含む）を毎回 `positional.nomate.v1` へ正規化し、`verify_positional_nomate` でゼロトラスト検証する回帰テストを確立した。
- 実測結果（`oracle/results/cert_normalizer_g5.json`）：**152/152 PASS（複数選択 23/23 PASS、失敗 0 件）**（`EMPIRICALLY_VERIFIED`）。

### 5.2 `inferior_hand` 空履歴ルート健全性監査（TASK-09）
- `oracle/tests/inferior_hand_audit.py`（固定シード `20261216`、`oracle/results/inferior_hand_audit.json`）により、単玉・双玉双方で `inferior_hand`（盤面・手番一致かつ攻方持駒 $\le$ 祖先攻方持駒）の健全性構成要素を個別に監査した：
  1. **`uchifuzume_hand_independence`（打ち歩詰め判定の攻方持駒独立性）**: 単玉 100 局面＋双玉 100 局面（`remaining` / `explicit` 混在）＝ **200/200 違反 0 件**（`EMPIRICALLY_VERIFIED`）。
  2. **`move_set_hand_monotonicity`（攻方合法王手集合の持駒単調性）**: 単玉 100 局面＋双玉 100 局面 ＝ **200/200 違反 0 件**（`EMPIRICALLY_VERIFIED`）。
  3. **`empty_history_root_equivalence`（`exact` vs `inferior_hand` の空履歴ルート判定比較、`max_plies=7`, `max_nodes=150,000`）**:
     - 単玉（150 局面）：双方確定 135 件（`MATE` 27、`UNBOUNDED_NO_MATE` 76、`BOUNDED_NO_MATE` 32、片側/双方 `UNKNOWN` 15）で **135/135 完全一致（健全性違反 0 件）**。なお 2 局面で `inferior_hand` 側が `BOUNDED_NO_MATE` より早く `UNBOUNDED_NO_MATE` へ到達（早期打切り）。
     - 双玉（150 局面）：双方確定 142 件（`MATE` 53、`UNBOUNDED_NO_MATE` 56、`BOUNDED_NO_MATE` 33、`UNKNOWN` 8）で **142/142 完全一致（健全性違反 0 件）**。
  4. **`non_empty_history_isolation_G2`（非空履歴での判定反転の隔離確認）**: 非空履歴（祖先がより多い攻方持駒を保持）では、`exact` が `MATE(1)` を返す部分局面に対し `inferior_hand` が `UNBOUNDED_NO_MATE` を返すことを確認（`PROVEN`：非空履歴では不健全）。
- **未証明事項の厳格隔離（`UNPROVEN`）**:
  - 上記 277 件の空履歴ルート比較および 400 件の補題検査で反例は 0 件であったが、**双玉・`remaining` 持駒補完・打ち歩詰め・二歩を含む 9×9 全合法局面における `inferior_hand` 空履歴ルート健全性の一般証明は未完了（`UNPROVEN`）** である。特に双玉局面では、攻方持駒減少に伴い `remaining` 補完下の玉方持駒が増加し、玉方歩打ち合駒の打ち歩詰め判定（`def_uchifuzume = forbid`）と相互作用する境界条件の形式的機械証明が未実施であるため、`core.v1` の証明書規則では GMN-00 (`b4d88dc` / `ADV-06C`) と整合して `inferior_hand` を `REPETITION` 葉として受理しない方針を維持する。

---

## 6. `inferior_hand` 一般健全性の深掘り研究（TASK-15・TASK-18）

`oracle/tests/inferior_hand_research.py`（実測結果 `oracle/results/inferior_hand_research.json`）および Lean 4 形式化（`oracle/formal/OracleVerifierSoundness.lean`）により、空履歴／非空履歴・探索利用／証明利用の 4 象限を厳格分離した。

### 6.1 実験 A：1 手合法手集合の持駒単調性（双玉・`remaining`・打ち歩詰め境界を含む） `[EMPIRICALLY_VERIFIED]`
- 単玉／双玉 × `remaining`/`explicit` × `def_uchifuzume=forbid/allow` の全組合せ（打ち歩詰め境界局面を含む）に対し、攻方持駒単調性 $H_1 \le H_2 \implies \text{Checks}(B, H_1) \subseteq \text{Checks}(B, H_2)$ および玉方応手逆単調性を検査。
- **実測結果**: **806/806 チェック、違反 0 件**。

### 6.2 実験 B：空履歴ルートでの `exact` vs `inferior_hand` 探索比較 `[EMPIRICALLY_VERIFIED]`
- 単玉・双玉・`remaining`/`explicit` 混在の 120 9×9 局面で空履歴ルート探索を比較。
- **実測結果**: **120/120 一致（`MATE` 有無・手数の不一致 0 件、有界不詰みから無界不詰みへの不正昇格 0 件）**。

### 6.3 実験 C：非空履歴における 9×9 具体的反例 `C01..C04` `[PROVEN]` / `[EMPIRICALLY_VERIFIED]`
- 単玉・双玉 × `remaining`/`explicit` の 4 条件すべてにおいて、`exact` が 1 手 `MATE` を証明する部分局面で `inferior_hand` が偽の `UNBOUNDED_NO_MATE` を返す具体的 9×9 反例を構成した：
  - `C01` / `C02`（単玉、`remaining` / `explicit`）：SFEN `4k4/9/r3G4/9/9/9/9/9/9 b 3G 1`＋前置 4 手 `G*8c 9c8c G*9c 8c9c` $\implies$ `exact`: `MATE(1)`、`inferior_hand`: `UNBOUNDED_NO_MATE`。
  - `C03` / `C04`（双玉、`remaining` / `explicit`）：SFEN `4k4/9/r3G4/9/9/9/9/9/4K4 b 3G 1`＋前置 4 手 `G*8c 9c8c G*9c 8c9c` $\implies$ `exact`: `MATE(1)`、`inferior_hand`: `UNBOUNDED_NO_MATE`。
- **証明利用の拒否確認**: `inferior_hand` で生成した `REPETITION` 葉を `exact` 証明書へ偽装密輸したケースは `cert_checker.py` により確実に拒否される（`EMPIRICALLY_VERIFIED`）。

### 6.4 抽象条件付き定理（Lean 4）と 9×9 実盤面の境界
- **証明済み (`PROVEN`)**: 抽象ゲーム上で持駒単調性仮定（攻方手集合の単調性・玉方手集合の逆単調性・遷移の単調性）が成立するならば、空履歴ルートにおける `inferior_hand` 打ち切りは詰み存在および最短性を保存する（Lean 4 定理 `thm_hand_monotone_win`, `thm_inferior_hand_empty_root_sound`）。
- **未証明 (`UNPROVEN`)**: 双玉・`remaining`・二歩・打ち歩詰めを含む 9×9 将棋実規則全体が上記抽象仮定を全合法局面で無条件に満たすことの形式証明は未完了である。したがって、`inferior_hand` は探索時の経験的最適化（空履歴ルート限定）と位置付け、証明書 (`oracle.cert.v1` / `kagero.cert.v1`) の正当化根拠としては一切受理しない。
