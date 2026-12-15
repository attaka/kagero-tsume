# 独立参照オラクル 数学的健全性監査報告書 (`ORACLE_SOUNDNESS.md`)

- **対象実装**: `oracle/src/tsume_oracle.cpp` (`FullWidthOracle`, `generate_tsume_checks`, `generate_tsume_evasions`, `has_any_legal_general_evasion`)
- **基準コミット**: `225e241`（`feat/independent-oracle`）＋ Task 1〜4 拡張
- **位置付け**: Phase 2 正式仕様の独断凍結は行わず、現行の暫定意味論（`SemanticsPolicy`）の下でオラクル自身の健全性・完全性・停止性を監査する。

> **認識論的分類ラベル（Epistemic Classification）**
> - `PROVEN`: 有限状態空間上の帰納法・集合論・コード構造から演繹的に証明された主張。
> - `EMPIRICALLY_VERIFIED`: 固定シード・網羅・差分・敵対的テストにより実測確認された主張。
> - `CONJECTURE`: 理論的根拠はあるが一般証明が未完了の予想。
> - `UNPROVEN`: 探索範囲内で反例未発見または未証明であり、健全性・完全性が証明済みとは扱えない主張。

---

## 1. 状態空間と4値判定の必要十分条件

ポリシー $\Pi = (\text{HistoryContract}, \text{rep\_threshold}, \text{rep\_key}, \text{white\_hand}, \text{def\_uchifuzume}, \text{terminal\_order})$ を固定する。
探索状態は 3 つ組 $(s, H, d)$ とする。ここで $s \in \mathcal{S}$ は厳格 SFEN で表現される合法局面（盤面・両者持駒・手番）、$H = [s_0, \dots, s_{k-1}]$ は現在の経路上の祖先列、$d \in \mathbb{Z}_{\ge 0}$ は残余手数上限（`plies_left`）である。

履歴参照集合 $\text{Rec}_\Pi(H)$ は以下で定義される：
- `contract_b`: $\text{Rec}_\Pi(H) = \{ H[i] \mid 0 \le i < |H| \}$
- `contract_a`: $\text{Rec}_\Pi(H) = \{ H[i] \mid 1 \le i < |H| \}$

反復述語 $\text{IsRep}_\Pi(s, H)$ は、$\text{Rec}_\Pi(H)$ 中に $s$ と `rep_key` 一致する要素が $\text{rep\_threshold} - 1$ 個以上存在するとき真である。

### 1.1 理想意味論（無制限資源下）における必要十分条件 `[PROVEN]`

資源制限（`max_nodes`, `max_time_ms`）が発動しない場合、オラクルの判定値 $V_\Pi(s, H, d) \in \{\text{MATE}, \text{UNBOUNDED\_NO\_MATE}, \text{BOUNDED\_NO\_MATE}\}$ は以下で一意に帰納定義される：

1. **AND 節点（玉方手番・王手状態）**:
   - **詰み葉 (`MATED`)**: $\text{Evasions}_\Pi(s) = \emptyset$ かつ $\neg \text{IsRep}_\Pi(s, H)$ $\iff$ $V = \text{MATE}$ ($0$ 手、$p_{\text{dep}} = \text{false}$)。
     - 注意：`plies_left == 0` でも既に詰み（合法応手 0）であれば `MATED` と判定する。
   - **反復葉 (`REPETITION`)**:
     - `rep_first` 時：$\text{IsRep}_\Pi(s, H)$ が真であれば `plies_left == 0` でも `UNBOUNDED_NO_MATE` ($p_{\text{dep}} = \text{true}$)。
     - `bound_first` 時：$\text{Evasions}_\Pi(s) \neq \emptyset$ かつ $d = 0$ ならば反復より先に `BOUND_EXHAUSTED` $\to$ `BOUNDED_NO_MATE` ($p_{\text{dep}} = \text{false}$)。
   - **深度境界葉 (`BOUND_EXHAUSTED`)**: 上記に該当せず $d = 0$ $\iff$ `BOUNDED_NO_MATE` ($p_{\text{dep}} = \text{false}$)。
   - **内部節点 ($d \ge 1, \text{Evasions}_\Pi(s) \neq \emptyset$)**:
     - $V = \text{MATE} \iff \forall m \in \text{Evasions}_\Pi(s),\; V_\Pi(\text{apply}(s, m), H \cdot s, d - 1) = \text{MATE}$。
     - $V = \text{UNBOUNDED\_NO\_MATE} \iff \exists m \in \text{Evasions}_\Pi(s),\; V_\Pi(\text{apply}(s, m), H \cdot s, d - 1) = \text{UNBOUNDED\_NO\_MATE}$。
     - $V = \text{BOUNDED\_NO\_MATE} \iff \bigl(\neg \exists m: \text{UNBOUNDED\_NO\_MATE}\bigr) \land \bigl(\exists m: \text{BOUNDED\_NO\_MATE}\bigr)$。

2. **OR 節点（攻方手番）**:
   - **`bound_first` の優先規則**: `terminal_order == bound_first` かつ $d = 0$ の場合、`IsRep` や `Checks == ∅` の検査より先に `BOUND_EXHAUSTED` $\to$ `BOUNDED_NO_MATE` を返す（`tsume_oracle.cpp` 730–734 行）。
   - **反復葉 (`REPETITION`)**: `IsRep` が真 $\iff$ `UNBOUNDED_NO_MATE` ($p_{\text{dep}} = \text{true}$)。
   - **王手なし葉 (`NO_CHECKS`)**: $\text{Checks}_\Pi(s) = \emptyset$ $\iff$ `UNBOUNDED_NO_MATE` ($p_{\text{dep}} = \text{false}$)。
   - **深度境界葉 (`BOUND_EXHAUSTED`)**: 上記に該当せず $d = 0$ $\iff$ `BOUNDED_NO_MATE` ($p_{\text{dep}} = \text{false}$)。
   - **内部節点 ($d \ge 1, \text{Checks}_\Pi(s) \neq \emptyset$)**:
     - $V = \text{MATE} \iff \exists m \in \text{Checks}_\Pi(s),\; V_\Pi(\text{apply}(s, m), H \cdot s, d - 1) = \text{MATE}$。
     - $V = \text{UNBOUNDED\_NO\_MATE} \iff \forall m \in \text{Checks}_\Pi(s),\; V_\Pi(\text{apply}(s, m), H \cdot s, d - 1) = \text{UNBOUNDED\_NO\_MATE}$。
     - $V = \text{BOUNDED\_NO\_MATE} \iff \bigl(\forall m: V_m \in \{\text{UNBOUNDED\_NO\_MATE}, \text{BOUNDED\_NO\_MATE}\}\bigr) \land \bigl(\exists m: V_m = \text{BOUNDED\_NO\_MATE}\bigr)$。

3. **`UNKNOWN` の必要十分条件（資源制限下） `[PROVEN]`**:
   - 資源枯渇（`stats_.nodes >= max_nodes` または `now >= deadline`）が発生しなかった場合、`UNKNOWN` は絶対に返されない。
   - 資源枯渇が発生した場合、`UNKNOWN` は「確定的な `MATE` 証明木も、確定的な `UNBOUNDED_NO_MATE` / `BOUNDED_NO_MATE` 証明木も構築できなかったこと」を意味する。
   - **重要な精密化（Task 4 P6 で実証確認）**: OR 節点で既に $k$ 手詰み（$k > 1$）が発見された後に兄弟枝で資源枯渇（`any_unknown = true`）が発生した場合、`verdict = MATE`（$k$ 手以内の詰みの存在は健全）を返しつつ、`shortest_guaranteed = false`（最短手数保証なし）を明示する。`shortest_guaranteed == true` の場合のみ $k$ が厳密最短手数であることが保証される（`PROVEN`、`property_tests.py` P6 320 実行で `EMPIRICALLY_VERIFIED`）。

---

## 2. 有界不詰みから無界不詰みへの不正昇格の不在 `[PROVEN]`

**定理 2.1（不正昇格の不在）**: 任意の局面・履歴・深度・資源制限下において、部分木に 1 つでも `BOUND_EXHAUSTED` 葉に依存する唯一の反駁経路しか持たない節点が `UNBOUNDED_NO_MATE` へ昇格することはない。

**証明（構造帰納法） `[PROVEN]`**:
- **葉**: `BOUND_EXHAUSTED` 葉は常に `BOUNDED_NO_MATE` を返す。`UNBOUNDED_NO_MATE` を返す葉は `NO_CHECKS` および `REPETITION` のみであり、いずれも `plies_left` の枯渇に依存しない。
- **AND 節点**: 返り値が `UNBOUNDED_NO_MATE` となるのは、ある合法応手 $m$ の子結果が `UNBOUNDED_NO_MATE` の場合に限られる（`tsume_oracle.cpp` 665–676 行）。`BOUNDED_NO_MATE` の子しか存在しない場合は `any_bounded_nm == true` となり `BOUNDED_NO_MATE` を返す（713–723 行）。なお、先に `BOUNDED_NO_MATE` の子が見つかっても即座に打ち切らず残りの応手を走査し、別の合法応手に `UNBOUNDED_NO_MATE` があればそちらを採用するが、これは独立した無界反駁応手の存在による正当な判定であり、有界反駁の昇格ではない。
- **OR 節点**: 返り値が `UNBOUNDED_NO_MATE` となるのは、`!found_mate && !any_unknown && !any_bounded_nm` の場合、すなわち**すべての合法王手**の子結果が `UNBOUNDED_NO_MATE` である場合に限られる（789–812 行）。1 つでも `BOUNDED_NO_MATE` が含まれれば `any_bounded_nm == true` となり `BOUNDED_NO_MATE` を返す。また 1 つでも `UNKNOWN` が含まれれば `UNKNOWN` を返す。
- 独立証明書検査器（`cert_checker.py`）においても、`UNBOUNDED_NO_MATE_PROOF` に `BOUND_EXHAUSTED` 葉が 1 つでも混入すると即座に拒否される（敵対的テスト `T06_bounded_leaf_in_unbounded_cert` で `EMPIRICALLY_VERIFIED`）。$\square$

---

## 3. AND/OR 節点における判定値および `path_dependent` 伝播規則の形式化 `[PROVEN]`

判定値と `path_dependent` フラグ $p \in \{\text{false}, \text{true}\}$ の組 $(V, p)$ の伝播規則を表にまとめる。

### 3.1 葉節点
| 葉の種類 | 判定値 $V$ | `path_dependent` $p$ |
|---|---|---|
| `MATED` | `MATE` | `false` |
| `NO_CHECKS` | `UNBOUNDED_NO_MATE` | `false` |
| `REPETITION` | `UNBOUNDED_NO_MATE` | `true` |
| `BOUND_EXHAUSTED` | `BOUNDED_NO_MATE` | `false` |
| 資源枯渇 (`budget`) | `UNKNOWN` | `false` |

### 3.2 AND 節点（玉方：全応手集合 $E = \{m_1, \dots, m_r\}$、子結果 $(V_i, p_i)$）
| 出力判定値 $V$ | 成立条件 | 出力 `path_dependent` $p$ |
|---|---|---|
| `UNBOUNDED_NO_MATE` | $\exists i: V_i = \text{UNBOUNDED\_NO\_MATE}$（最初の該当枝 $i^*$ を採用） | $p_{i^*}$ |
| `MATE` | $\forall i: V_i = \text{MATE}$ | `false`（詰み証明は反復葉を一切含まない） |
| `BOUNDED_NO_MATE` | $(\neg \exists i: V_i = \text{UNBOUNDED\_NO\_MATE}) \land (\exists i: V_i = \text{BOUNDED\_NO\_MATE})$ | $\bigvee_{\{i \mid V_i = \text{BOUNDED\_NO\_MATE}\}} p_i$ |
| `UNKNOWN` | 上記以外（$\exists i: V_i = \text{UNKNOWN}$ かつ不詰み反駁未確定） | `false` |

> **監査メモ（AND 節点の `BOUNDED_NO_MATE` における `path_dependent` の保守性） `[PROVEN]`**:
> `tsume_oracle.cpp` 685 行では `BOUNDED_NO_MATE` の兄弟枝すべてにわたって `any_bounded_pdep |= ch.path_dep` を取っているが、実際に証明書として採用されるのは最初の `BOUNDED_NO_MATE` 枝 `bounded_escape_move` のみである。すなわち、採用された 1 枝が `path_dep == false` でも別枝が `path_dep == true` なら `any_bounded_pdep` は `true` に倒れる（**保守的上界 / over-approximation**）。健全性（真に経路依存な反駁を `path_dependent = false` と誤記しない）は保たれるが、タイトな値を得るには採用枝 `bounded_escape_move` の `path_dep` のみを伝播させるのが厳密である。独立証明書検査器 `cert_checker.py` は証明書木自身から厳密な `verified_path_dependent` を独立計算するため、この差異も自動検出可能である。

### 3.3 OR 節点（攻方：全王手集合 $C = \{m_1, \dots, m_r\}$、子結果 $(V_i, p_i)$）
| 出力判定値 $V$ | 成立条件 | 出力 `path_dependent` $p$ |
|---|---|---|
| `MATE` | $\exists i: V_i = \text{MATE}$ | `false` |
| `UNKNOWN` | $(\neg \exists i: V_i = \text{MATE}) \land (\exists i: V_i = \text{UNKNOWN})$ | $\bigvee_{\{i \mid V_i \in \{\text{UNBOUNDED}, \text{BOUNDED}\}\}} p_i$ |
| `BOUNDED_NO_MATE` | $(\forall i: V_i \in \{\text{UNBOUNDED}, \text{BOUNDED}\}) \land (\exists i: V_i = \text{BOUNDED})$ | $\bigvee_{i=1}^r p_i$ |
| `UNBOUNDED_NO_MATE` | $\forall i: V_i = \text{UNBOUNDED\_NO\_MATE}$ | $\bigvee_{i=1}^r p_i$ |

---

## 4. 打ち歩詰め再帰検査の停止性・健全性・完全性

双玉局面において、攻方の歩打ちに対する玉方の合駒が再び攻方玉への歩打ちになる場合、打ち歩詰め判定関数 `has_any_legal_general_evasion(pos, pol, depth)` は相互再帰する。

### 4.1 停止性 `[PROVEN]`
- 各再帰呼出しは必ず**盤上への歩打ち (`P*`)** を 1 手進めた局面で発生する。
- 歩打ちは非捕獲手（空きマスへの打ち込み）であるため、着手側の持駒の歩は厳密に 1 枚減少し、相手側の持駒の歩は増えない。
- したがって両者の持駒の歩の総和 $N_P = \text{hand}[B][P] + \text{hand}[W][P]$ は再帰のたびに厳密に 1 ずつ減少する。
- 標準将棋の駒総数保存則により $N_P \le 18$ であるため、再帰深度は理論上最大 **18**（双玉で各側最大 9 枚ずつの交互歩打ち、実際には二歩制約によりさらに小さい）で必ず停止する。
- 基準コミット `225e241` では安全弁の上限が `4` であったが、本監査において上限を `18` へ引き上げた（`tsume_oracle.cpp` 384・402 行）。これにより深度上限による打ち切りが到達不能となり、**完全な停止性と無打ち切り性**が同時に成立する。

### 4.2 健全性・完全性 `[PROVEN]`
- `generate_tsume_checks`（425–427 行）は `P*` の着手後局面 `nxt` に対し、`has_any_legal_general_evasion(nxt, pol, 1)` が `false`（合法な一般応手が 0 件）のときに限りその歩打ちを除外する。
- `has_any_legal_general_evasion` は `generate_pseudo_legal_moves` の全候補について自殺手（自玉王手放置）と（該当ポリシー下の）玉方打ち歩詰めを除外して存在判定を行うため、将棋規則上の打ち歩詰め定義（「歩を打って即座に相手玉を詰める手」）と必要十分条件で一致する。
- 単玉局面では玉方に打ち歩詰めが発生しないため再帰深度は常に 1 で終了する。
- 双玉局面における玉方の歩打ち合駒による攻方玉打ち歩詰めは、`DefUchifuzumePolicy::FORBID` / `ALLOW` で明示的に切り替え可能であり、テスト `O13` および `E05`–`E07` で `EMPIRICALLY_VERIFIED`。

---

## 5. PV 合法性検証と強制詰み証明の厳密な区別 `[PROVEN]`

本オラクルでは以下の 2 つを厳密に区別する：

| 観点 | PV 合法性検証 (`--verify-pv`) | 強制詰み証明 (`--emit-cert` + `cert_checker.py`) |
|---|---|---|
| 検査対象 | 1 本の単線手順 $[m_1, m_2, \dots, m_{2k-1}]$ | 全幅 AND/OR 証明木 $T$ |
| 攻方手（奇数手） | 各 $m_{2i-1}$ が合法王手であることを検証 | 各 `OR_CHOICE` の 1 手が合法王手であることを検証 |
| 玉方手（偶数手） | 提示された 1 手 $m_{2i}$ の合法性のみ検証 | 各 `AND_ALL` で**全合法応手集合 $\text{Evasions}_\Pi(s)$ の完全被覆**を検証 |
| 終端 | 最終局面が `MATED` であることを検証 | 全葉が `MATED` であり、`plies_left >= 0` を満たすことを検証 |
| 数学的含意 | 「少なくとも 1 つの玉方応手列で詰みに至る（必要条件）」 | 「**すべての**玉方応手に対して $d$ 手以内で強制詰み（必要十分条件）」 |

したがって、**PV 合法性検証の合格は強制詰み（`MATE`）の証明にはならない**（玉方が別の応手で逃れる偽詰みを排除できない）。強制詰みの独立保証は、Task 3 で構築した全幅 AND/OR 証明木とゼロトラスト検査器 `cert_checker.py` によって初めて達成される（敵対的テスト `T05_missing_defender_evasion` により、応手 1 手欠落の偽証明木が確実に拒否されることを `EMPIRICALLY_VERIFIED`）。

---

## 6. 監査結果サマリと残存課題

| 項目 | 結論 | 分類 |
|---|---|---|
| 4 値判定（`MATE` / `BOUNDED_NO_MATE` / `UNBOUNDED_NO_MATE` / `UNKNOWN`）の必要十分条件 | ポリシー $\Pi$ 固定下で形式化完了 | `PROVEN` |
| `BOUNDED_NO_MATE` $\to$ `UNBOUNDED_NO_MATE` の不正昇格不在 | 構造帰納法により不在を証明 | `PROVEN` |
| `path_dependent` 伝播の健全性 | 保守的上界として健全（AND の `BOUNDED_NO_MATE` のみ厳密値より保守的になり得る） | `PROVEN` |
| 打ち歩詰め再帰検査の停止性・健全性・完全性 | 歩 18 枚保存則＋再帰上限 18 により保証 | `PROVEN` |
| PV 検証と強制詰み証明の分離 | `cert_checker.py` により強制詰み全応手被覆を独立検証 | `PROVEN` / `EMPIRICALLY_VERIFIED` |
| `shortest_guaranteed` と資源制限時の最短性 | `max_nodes` / `max_ms` 制限下で `MATE` 存在は健全、最短性は `shortest_guaranteed == true` のときのみ保証 | `PROVEN` / `EMPIRICALLY_VERIFIED` |
| 正式仕様（Phase 2 凍結後）への最終適合性 | 正式仕様未凍結のため未確定（`SPEC_ALIGNMENT_AUDIT.md` にて突合済み・凍結後即再検証可能） | `UNPROVEN` |

---

## 7. 最終健全性確立の追記（TASK-06・TASK-07）

### 7.1 TASK-06：打ち歩詰め再帰の深度上限依存性の完全解消 `[PROVEN]`
- 旧実装に存在した数値深度上限（`uchifuzume_depth` / `depth < 18`）を C++ オラクル（`oracle/src/tsume_oracle.cpp`）および独立 Python 規則エンジン（`oracle/verifier/independent_shogi.py`）の双方から完全に撤去した。
- **整礎停止性証明（Well-Founded Termination）**: 打ち歩詰め相互再帰は、盤上への非捕獲歩打ち（`P*`）による王手判定時のみ発生する。盤上歩打ちは手番側の持駒歩を 1 枚消費し駒捕獲を伴わないため、双方の持駒歩合計 $M(s) = \text{hand}_B(P) + \text{hand}_W(P) \in \mathbb{N}$ が再帰呼び出しごとに厳密に 1 減少する（$M(s') = M(s) - 1 < M(s)$）。$(\mathbb{N}, <)$ の整礎性より、任意の有限初期局面（標準将棋の歩 18 枚上限に依存しない一般局面を含む）において再帰は必ず有限回で停止する。
- 実装上も各再帰呼び出し直前に `assert(total_hand_pawns(nxt) == cur_pawns - 1)` を配置し、Release / ASan+UBSan の内蔵テスト `O15_uchifuzume_no_depth_cap_variant`（17 歩持ち打ち歩詰め）を含め 15/15 PASS を確認した（`PROVEN` / `EMPIRICALLY_VERIFIED`）。

### 7.2 TASK-07：最短手数保証（`shortest_guaranteed`）の独立検証化 `[PROVEN]` / `[EMPIRICALLY_VERIFIED]`
- 従来の `MATE_PROOF` は「$d$ 手以内の詰み存在（上界）」のみを独立証明し、`claimed_shortest_guaranteed = true` の真偽は探索器自己申告に依存していた。
- 本改修により、オラクルが `MATE` かつ `shortest_guaranteed = true`（手数 $h \ge 2$）の証明書を出力する際、随伴探索（OR ルート奇数手詰みは `max_plies = h - 2`、それ以外は `h - 1`）を実行し、独立した `BOUNDED_NO_MATE_PROOF` を `shorter_refutation` フィールドに埋め込む仕様とした。随伴証明が構築できない場合（資源枯渇等）は `claimed_shortest_guaranteed` を必ず `false` へ降格する。
- ゼロトラスト検査器 `cert_checker.py` は、`claimed_shortest_guaranteed == true` かつ検証高さ $h \ge 2$ の場合、`shorter_refutation` の存在・同一局面/履歴/ポリシー・`max_plies` の厳密一致・および `shorter_refutation` 自身の再帰的ゼロトラスト検証を必須とした。敵対的テスト `T12`〜`T15`（欠落・上限偽装・改竄・正当な `--any-mate`）を含め 15/15 PASS（`EMPIRICALLY_VERIFIED`）。

---

## 8. 追加研究・健全性強化の追記（TASK-14・TASK-15・TASK-18）

### 8.1 TASK-14：最短手数証明（`h-2` / `h-1` 偶奇・開始手番・随伴一致性）の厳密化 `[PROVEN]` / `[EMPIRICALLY_VERIFIED]`
- **偶奇と開始手番による厳密下界規則（`PROVEN`、Lean 4 定理 `thm_shortest_dual_h_minus_1` / `thm_shortest_dual_or_h_minus_2` / `thm_shortest_dual_and_h_minus_2` / `thm_or_1_auto_shortest` で機械検証済み）**:
  - 攻方手番（OR ルート）から開始する詰み木は常に奇数手数 $h = 2k+1$ となるため、より短い詰みの上限は $h - 2$（$h = 1$ のときは自明に最短で随伴証明書は必ず `null`）。
  - 玉方手番（AND ルート）から開始する詰み木は常に偶数手数 $h = 2k$ となるため、より短い詰みの上限は $h - 2$（$h = 2$ では $d = 0$ の `BOUNDED_NO_MATE_PROOF` により即座に `MATED` でないこと＝応手存在を独立証明する）。
  - 手番整合性に違反する奇偶の `MATE_PROOF` は `cert_checker.py` が構造的に拒否する。
- **随伴証明書（`shorter_refutation`）の厳格一致性検査**:
  - 主証明と随伴証明で `initial_sfen`、`prefix_moves`、および `policy` 全 7 項目（`history_contract`, `rep_threshold`, `rep_key`, `white_hand`, `def_uchifuzume`, `terminal_order`, `model`）の完全一致を要求。
  - `shorter_refutation.cert_kind` は `BOUNDED_NO_MATE_PROOF` のみを許可し、`UNBOUNDED_NO_MATE_PROOF` の流用は拒否する（`MATE` が存在する局面で `UNBOUNDED_NO_MATE_PROOF` は論理矛盾）。
  - `h <= 1` で非 `null` の `shorter_refutation` を添付する偽装も拒否する。
- **検証結果**: `tsume_oracle --self-test` Release / ASan+UBSan **15/15 PASS**、`cert_checker.py --test-adversarial` 敵対的テスト（`T16`〜`T21` 追加）**21/21 PASS**（`EMPIRICALLY_VERIFIED`）。

### 8.2 TASK-15：`inferior_hand` の空履歴／非空履歴および探索利用／証明利用の厳密分離
- **非空履歴での不健全性 (`PROVEN` / `EMPIRICALLY_VERIFIED`)**: `oracle/tests/inferior_hand_research.py` 実験 C にて単玉・双玉 × `remaining`/`explicit` の **4/4 具体 9×9 反例**（`C01..C04`、`4k4/9/r3G4/9/9/9/9/9/9 b 3G 1` 等＋4 手前置 `G*8c 9c8c G*9c 8c9c`）を構成し、`exact` では 1 手 `MATE` なのに `inferior_hand` が `UNBOUNDED_NO_MATE` を返すことを確認した。
- **空履歴ルートでの探索利用 vs 証明利用の分離**:
  - 抽象持駒単調性を仮定した条件付き定理は Lean 4 で機械証明済み（`thm_hand_monotone_win`, `thm_inferior_hand_empty_root_sound`, `PROVEN`）。
  - 9×9 実将棋における 1 手合法手単調性は 806/806（違反 0）、空履歴ルート比較は 120/120（不一致 0）で `EMPIRICALLY_VERIFIED` だが、双玉・`remaining`・打ち歩詰めを含む 9×9 全空間での無条件一般証明は `UNPROVEN`。
  - したがって未証明の最適化である `inferior_hand` を `exact` 証明書の `REPETITION` 葉根拠として受理することは禁止し、密輸試行が `cert_checker.py` で拒否されることを確認済み。

### 8.3 TASK-18：独立検査器自身の形式検証（Lean 4）と TCB 境界
- `oracle/formal/OracleVerifierSoundness.lean`（Lean `v4.36.0`、`sorry` 0 件・カスタム公理 0 件・警告 0 件）にて、最短手数二重証明、位置的不詰み縮約（Collapse Lemma）、非巡回 DAG 詰み証明書健全性、および抽象持駒単調性下の `inferior_hand` 空履歴ルート健全性の全 9 定理を機械証明した（`PROVEN`）。
- Python 実装全体（SFEN パーサ・9×9 合法手生成器・JSON 走査器）は TCB（信頼計算基盤）として残るため、抽象定理の機械証明と実装全体の形式検証を厳密に区別する（詳細は `oracle/docs/FORMAL_VERIFICATION_REPORT.md`）。
