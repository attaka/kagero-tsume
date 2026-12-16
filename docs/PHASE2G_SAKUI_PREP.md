# Stage 2G 準備資料：作意・完全性認証の概念整理（TASK-2G-PREP）

- **作成日**: 2026-12-16（JST）
- **担当**: GMN-00（Lead）
- **理論基盤**: `kagero-tsume-theory`（`formal/KageroPhase2.lean` `9656154`, `TASK75_STAGE2F_2G_MATH_SPEC.md`）
- **用語規約**: すべて「作意」を使用する。

---

## 1. 作意・完全性認証における 7 概念の関係整理

| 概念 | 数学的定義・位置づけ | 混同禁止事項 |
|---|---|---|
| **作意集合（Sakui Set）** | 無駄合縮約後のコスト関数 $p_m$ 上で、攻方が `CookFreeAt`（唯一最善手）を満たし、受方が最長延命（同長非限定を含む）を選んだ結果として到達する全変化の集合。 | 単一 PV（1 本の手順列）と同一視してはならない。 |
| **代表手順（Representative PV）** | 作意集合の中から決定論的タイブレーク規則により 1 本だけ選び出した手順。 | 代表手順 1 本の検証だけでは全変化の無余詰・完全性を証明できない（`thm_48_mainline_only_counterexample`）。 |
| **余詰（Yozume / Cook）** | 本手順または任意の受方変化内の攻方手番ノード $p$ において、最短手数を達成する攻方合法手が 2 つ以上存在すること（`¬ CookFreeAt`）。 | 本手順上の攻方ノードだけを検査して「無余詰」と判定してはならない（`varCookGame` 反例）。 |
| **非限定（Non-uniqueness）** | 受方手番ノードにおいて、同一の最長延命手数（および同等の終端条件）を与える合法応手が 2 つ以上存在すること。 | 攻方の「余詰」とは明確に分離し、受方非限定の有無を独立フィールドで記録する。 |
| **変化長手数（Variation Length）** | ある受方変化において最短手数で詰む場合の手数 $L_{\text{var}}$。本手順長 $L_{\text{main}}$ との対比（迂回手・変同・変長）を把握するための量。 | 通常詰手数（最短上界 $U$）や無駄合除外後手数（$v_{\text{mudaai}}$）と混同しない。 |
| **駒余り（Surplus Pieces）** | 終端 `MATED` 局面における攻方持駒総数 $r = \text{hand\_total}(\text{hand}[\text{BLACK}]) > 0$ の有無。 | 「同手数駒余りあり」と「同手数駒余りなし」の区別、および終端全変化の集計を省略しない。 |
| **無駄合縮約（Muda-ai Contraction）** | Stage 2F の逐次再評価により大域 `ExactPrice` を保存しつつ合駒辺コストを $1 \to 0$ へ縮約する操作（O2）。 | 非合流性（`simGame`）により縮約順序依存性があるため、縮約結果だけで作意全体の完全性を主張できない。 |

---

## 2. 完全性認証の 5 つの独立証明義務（O1〜O5）

Stage 2G の完全性認証（`sakui.cert.v1` 候補）は単一フラグに潰さず、以下の 5 つの独立義務へ分解する：

1. **O1. 最短性（`ShortestPos`）**: 上界 `MATE` / `VALUE_UPPER_BOUND` ($U$) と下界 `VALUE_LOWER_BOUND` ($L \ge U - 1$, 奇数 $U$ 時) の両立による通常最短手数確定（`thm_71_shortest_from_ub_lb`）。
2. **O2. 無駄合縮約価値（`ExactPrice`）**: 逐次再評価チェーン `ChainPreserves` による縮約後根価値 $v_{\text{mudaai}}$ の正当性（`thm_33_seq_exact_preservation`）。
3. **O3. 全変化無余詰（`CookFreeAt`）**: 本手順のみならず、**受方の全合法応手から派生するすべての変化**の攻方ノードで `CookFreeAt` が成立すること（`thm_48_sakui_bundle_soundness`）。
4. **O4. 非限定・変化長手数・駒余り集計**: `MATE` DAG 内の全 `DEFEND_AND` 分岐長および全終端 `MATED` 局面の攻方持駒を直接集計し、通常手数・作意手数・変化最長手数・駒余り有無を分離出力する。
5. **O5. 代表手順の決定論的選択（`RULING-08` 確定）**: O1〜O4 を前提として、固定タイブレーク規則（(1) 変化長最長 → (2) 駒余りなし優先 → (3) 盤上移動優先（非駒打ち）→ (4) USI ASCII 辞書順）で作意集合から 1 本を選択する。

---

## 3. Fail-Closed 原則（`thm_75_unknown_not_defect_free` / `RULING-09` 確定）

- 予算枯渇・時間切れ・`external_stop` による **`UNKNOWN` は「欠陥不存在（無余詰・非限定なし・駒余りなし）」を一切含意しない**。
- `COMPLETE_SAKUI_CERTIFIED` を返してよいのは **O1〜O4 のすべてが `VALID` で完了したときのみ**であり、いずれか 1 つでも `UNKNOWN` の場合は全体判定を必ず `UNKNOWN` とする（`RULING-09`。なお RT 側 Gate B は別ゲートとして分離維持する）。
- 単一 PV 生成（例：`NominalExclusionSolver::select_nominal_pv`）を作意集合の完全証明と混同することを禁止する。
