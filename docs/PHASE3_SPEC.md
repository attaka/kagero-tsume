# Phase 3：無駄合（候補B）確定仕様書

- **作成日**: 2026-12-17
- **根拠**: `docs/PHASE3_SURVEY.md` §6 の裁定 D1〜D7（2026-12-17）、rust-tsume `SEMANTICS.md` §4〜§6（候補B、2026-12-03 採用）
- **位置づけ**: Phase 3 の数学的契約・出力契約・証明書契約・受入条件。実装 PR はこの仕様に従う。

---

## 1. 範囲

- **対象**: 候補Bによる合駒の分類（無駄合 / 有効合）と、作品評価最短手数 D_nominal の上下界・証明書・出力。
- **対象外**:
  - R0（最終手の成・不成の同一視）は Phase 4 で扱う。R0 は本仕様の分類・D_nominal に影響しない（D7）。
  - 慣習上の無駄合の正式化。慣習判定は運用値として出力するだけで、証明の対象にしない（D1）。
  - 代数的ショートカット（PO-05）。v1 では不許可のまま（`RULING-07`、D4）。
  - 契約B（履歴付き作品評価）への拡張。本仕様の値は空履歴の根（契約A）について定める。

---

## 2. 数学的契約

### 2.1 ゲームと価格
- G を、履歴規則を固定した有限分岐の合法 AND/OR ゲーム（Kagero `Ruleset::core_v1`）とする。
- 玉方局面 P で王手がかかっているとき、応手を実応手 R(P)（玉の移動・王手駒の捕獲）と合駒 I(P)（打つ合・移動合）に分ける。
- **指定対** e = (P, a, c): a ∈ I(P)、c は P·a で a を取る合法な王手。
- **状態の識別**: 指定対の価格は「直前の手が合駒 a であった局面 P·a からの手 c」にだけ付く。P·a と a から P は一意に復元できるので、価格付きゲームの状態は「局面＋直前の玉方の手（合駒のときのみ）」とする。同じ局面でも、合駒以外の手で到達した場合は価格の対象外。
- **価格割当て** S（指定対の集合）に対し、S に属する対の捕獲 c を 0 手、それ以外のすべての手を 1 手と数える。
- **値 V_S(P)**: 有限強制詰み戦略について、全玉方応答上の最大費用を攻方が最小化した値。有限強制詰み戦略がなければ ∞。V_∅ は全手 1 手の基準ゲームの値（= D_strict、空履歴の根で）。
- **性質**（RT §4.1）: S ⊆ T なら V_T ≤ V_S。V_S が有限 ⇔ 厳密な有限強制詰みが存在する。
- **0 費用の循環はない**: 0 費用の辺は必ず費用 1 の合駒の直後にしか現れないので、どの 2 手も合計費用 ≥ 1。したがって費用予算を減らす下界探索は停止する。

### 2.2 分類（候補B）
対 e = (P, a, c) が**基準値保存対**であるとは、次のすべてが成り立つこと。
1. V_∅(P) が有限。
2. c の後（局面 P·a·c）から有限強制詰みがある。
3. V_∅(P) = V_{e}(P)（{e} は e だけを 0 手にした価格割当て）。

- 合駒 a が**無駄合**: 基準値保存対となる c が少なくとも 1 つある。
- 合駒 a が**有効合**: すべての合法な捕獲 c について基準値保存対でない（捕獲が 1 つもない場合を含む）。
- 分類は厳密ゲームだけから決まり、D_nominal に依存し返さない（同時不動点は採らない）。
- 分類は計算予算に依存しない。認証結果は Yes / No / Unknown の三値とする。

### 2.3 作品評価値
- C_strict を基準値保存対全体の集合とし、**分類を確定した後に同時に縮約**する: D_nominal(P) = V_{C_strict}(P)。
- D_nominal ≤ D_strict。個々の対が値を保存しても、同時縮約で値が下がることはある（RT §4.3 の反例）。「全無駄合を畳んでも基準値が保存される」とは主張しない。

### 2.4 D4 の個別規則
| 項目 | 規則 |
|---|---|
| 移動合 | 打つ合と同じく 2.2 で分類する。評価は全探索の上下界のみ。代数的ショートカット不可 |
| 連続合 | 各対を元の局面で個別に分類し、連鎖全体は 2.3 の同時縮約で評価する。連鎖単位の定義は設けない |
| 取った合駒 | c の後は、取った駒が攻方の持駒に入った**実際の局面**で評価する（RT と一致）。駒を返す評価は慣習判定（運用値）でのみ使う |
| 複数の捕獲 | 2.2 のとおり。いずれかの c で Yes が証明されれば無駄合。全 c で No が証明されれば有効合。それ以外は Unknown |
| 経路依存 | 証明に経路依存（`path_dep`・反復・GHI）の部分が混ざる対は v1 では Unknown |
| 打ち歩詰め | 打ち歩詰めの禁止手を根拠に分類しない（Phase 2F §6.2 を継承） |

---

## 3. 上下界による認証（D3）

### 3.1 証明の種類
Phase 2D の上界・下界証明に辺価格 p ∈ {0, 1} を加える。

| 記号 | 意味 | 証明 |
|---|---|---|
| UB_S(Q) ≤ n | 価格 S の下で Q から費用 n 以内に詰む | 価格付き詰み DAG（攻方戦略 1 本、全玉方応答） |
| LB_S(Q) ≥ d | 価格 S の下で Q から費用 d 未満では詰まない | 価格付き下界 DAG（`LowerBoundDagExtractor` の拡張。予算を価格分だけ減らす） |
| NoMate(Q) | Q から有限強制詰みがない | Phase 2 の不詰証明 |

### 3.2 対の判定
| 判定 | 必要な証明 |
|---|---|
| **Yes**（基準値保存対） | UB_∅(P) ≤ u、UB_∅(P·a·c) が有限、LB_{e}(P) ≥ u。V_e ≤ V_∅ なので両者が u で一致する |
| **No**（保存しない） | 次のいずれか: NoMate(P) / NoMate(P·a·c) / UB_{e}(P) ≤ u' かつ LB_∅(P) ≥ u'+1 |
| **Unknown** | 上のどちらも得られない（予算切れ・経路依存・範囲外） |

- No は安い上界で先に試し、Yes の候補にだけ下界を回してよい（評価順は自由、結果は同じ）。

### 3.3 D_nominal の区間
- Y = Yes の対、U = Unknown の対とする。
- **上界**: 価格 Y の下での価格付き詰み DAG。0 費用の辺はすべて Yes の対を参照しなければならない。
- **下界**: 価格 Y ∪ U の下での価格付き下界 DAG。合駒直後の捕獲を 1 手と数えてよいのは No が証明された対だけで、それ以外は 0 手と数える（保守的）。
- V_{Y∪U} ≤ D_nominal ≤ V_Y なので、D_nominal ∈ [LB, UB]。
- 対の網羅は DAG ごとに局所的に検査できる（全局面の対を列挙する必要はない）: 上界 DAG の 0 費用辺はすべて Yes を参照、下界 DAG の 1 費用捕獲辺はすべて No を参照。

### 3.4 状態
D_nominal とその他の値の状態は Phase 2D `ShortestProofStatus` と同じ語彙を使う。

| 状態 | 条件 |
|---|---|
| `CERTIFIED` | LB = UB（U が空でなくても一致すれば認証済み） |
| `UB_ONLY` | 上界のみ |
| `LB_ONLY` | 下界のみ |
| `GAP` | LB < UB |
| `OPERATIONAL` | 証明を伴わない運用値（慣習判定・運用無駄合探索） |
| `UNKNOWN` | 値を出せない、または運用探索が未完了 |

---

## 4. 出力契約（D5）

### 4.1 フィールド
各フィールドは「値・状態・理由」を必ず持つ。

| フィールド | 内容 | 取りうる状態 |
|---|---|---|
| `strict` | 厳密手数 D_strict（既存の Verdict 行） | CERTIFIED / UB_ONLY / LB_ONLY / GAP / UNKNOWN |
| `nominal` | D_nominal（候補B）の区間と対の集計（Yes/No/Unknown 件数） | CERTIFIED / UB_ONLY / LB_ONLY / GAP / UNKNOWN |
| `convention` | 慣習判定（既存の `NoMudaai:` 行、運用無駄合探索） | OPERATIONAL / UNKNOWN |
| `sakui` | 作意候補（既存の `SakuiEst:` 行） | OPERATIONAL / UNKNOWN（Phase 4 で拡張） |

### 4.2 理由の語彙
`none` / `node_limit` / `time_limit` / `external_stop` / `nominal_budget_exhausted` / `nominal_disabled` / `path_dependent` / `out_of_scope` / `verification_failed`。追加は仕様改訂で行う。

### 4.3 テキスト出力
- 既存行（`Verdict`, `PV`, `NoMudaai:`, `SakuiEst:`）のフィールドと順序は変えない。末尾への追加のみ許す。
- `NoMudaai:` 行は `convention` を表し、末尾に `status=OPERATIONAL|UNKNOWN reason=…` を付ける。未完了・スキップ・無効化時は `UNKNOWN` とし、`method=same_as_strict` を出さない（PR #8 で実施）。
- 新しい行 `Nominal : status=… lb=… ub=… pairs=yes:Y,no:N,unknown:K reason=…` を `NoMudaai:` 行の前に出す（候補B評価を有効にしたときのみ）。

### 4.4 JSON 出力
`--json` で 1 つの JSON オブジェクトを標準出力に出す（テキストは出さない）。

```json
{
  "format": "kagero.result.v1",
  "verdict": "MATE",
  "strict":     {"status": "CERTIFIED", "plies": 9, "reason": "none", "pv_usi": ["..."]},
  "nominal":    {"status": "GAP", "lb": 5, "ub": 7, "reason": "nominal_budget_exhausted",
                 "pairs": {"yes": 2, "no": 3, "unknown": 1}, "pv_usi": ["..."]},
  "convention": {"status": "OPERATIONAL", "plies": 7, "reason": "none", "method": "nominal_search", "pv_usi": ["..."]},
  "sakui":      {"status": "OPERATIONAL", "count": 1, "truncated": false, "reason": "none"},
  "evidence":   [{"pair_id": "...", "parent_sfen": "...", "interposition": "S*3b", "capture": "2a3b",
                  "v_base": [9, 9], "v_pair": [9, 9], "verdict": "YES", "reason": "none"}]
}
```

- 区間は `[lb, ub]`、片側が未証明なら `null`。∞ は `"inf"`。
- 終了コードは変更しない（D5-6）。

### 4.5 CLI 統合契約（KT-INSTANT-007、設計案・未実装）
- **既存動作**: `--no-nominal`、`--nominal-ms`、`--nominal-nodes` は慣習判定専用。候補Bは `--candidate-b` で明示起動し、`--json` 単独では追加探索しない。無効時の JSON `nominal` は `UNKNOWN / nominal_disabled`、テキスト追加行なし。
- **予算・対象範囲（要承認）**: `--candidate-b-ms` は正整数、暫定既定値 3000 ms、`NominalBudget.max_time_ms` へ渡す案。厳密な全処理応答期限は保証しない。試験では `max_extractions` で決定的に打ち切る。追加予算と `--export-bundle` は `--candidate-b` 必須とする案。単局面の通常/最短探索に限定し、`--unique`、`--self-test`、`--verify-cert`、`--export-cert` 等との新規併用を拒否する案。
- **認証ゲート**: `evaluate` 結果を直接公開せず `verify_bundle` の独立検証を必須とする。根・攻方不一致、検証 `INVALID` / `UNKNOWN` は値・証拠を非公開として `UNKNOWN` に降格し、`verification_failed` または特定できる予算理由を付ける。`VALID` のときだけ再計算した状態・区間と認証済み records を表示。空の UNKNOWN バンドルも `VALID` となり得る。
- **未証明値**: strict 上界だけで最短性を `CERTIFIED` にしない。`convention` と `sakui` は `OPERATIONAL` / `UNKNOWN` のみ。未証明の端点は `null`、無限大は文字列 `"inf"`、認証済み PV がなければ `pv_usi` は空配列。`--json` の標準出力は `kagero.result.v1` 単一オブジェクト、診断は標準エラー。
- **保存（要承認）**: `--export-bundle PATH` は検証 `VALID` かつ証明ありの場合のみ。一時ファイルを再読込・再検証して公開し、失敗時は既存ファイルを保護する。終了コード `2` は提案であり D5-6 の「既存コード不変」との整合を承認前に確定しない。

| 条件 | `strict` | `nominal` | `convention` / `sakui` | 終了コード |
|---|---|---|---|---|
| 既存コマンド、候補B無効 | 従来の証明強度 | JSON: `UNKNOWN / nominal_disabled`、テキスト追加なし | 既存の運用値 | 既存値 |
| 候補B有効、詰みなし・範囲外 | 既存の確定範囲 | `UNKNOWN / out_of_scope`（停止理由判明時は優先） | 運用値または `UNKNOWN` | 既存値 |
| 候補B有効、探索中断 | 証明済みの範囲 | `UNKNOWN`、特定できる `node_limit` / `time_limit` / `external_stop` / `nominal_budget_exhausted` | 未認証値は `UNKNOWN` | 既存値 |
| 候補B有効、検証失敗 | 証明済みの範囲 | `UNKNOWN / verification_failed`、特定できる検証予算理由は優先。値・証拠非公開 | 未認証値は `UNKNOWN` | 既存値 |
| 候補B有効、検証 `VALID` | 従来の証明強度 | 再計算した `CERTIFIED` / `GAP` / `UB_ONLY` / `LB_ONLY` / `UNKNOWN` | `OPERATIONAL` / `UNKNOWN` | 既存値 |
| バンドル保存失敗（要承認） | 従来の証明強度 | 保存成功を主張しない | 従来の運用値 | `2` 案（未承認） |

**承認待ち**: 3000 ms の既定値、フラグ併用制限、保存失敗時の終了コードと JSON の扱い。007 は文書化のみで、008 以降は実装しない。

---

## 5. 証明書契約（D6）

### 5.1 `kagero.cert.v2`
- v1 の各証明（mate / no_mate / value_upper_bound / value_lower_bound）に**辺価格を必須**で加えた形式。
- 辺ごとに `cost ∈ {0,1}` を持つ。対の識別子は辺に保存せず、検証器が親局面・直前の合駒・捕獲手から再計算する（`CERTIFICATE_FORMAT.md` §6）。
- 合駒直後のノードは「局面＋直前の合駒」で識別する（2.1）。
- v1 の検証器は `format_version` 不一致で UNKNOWN を返す（既存の fail-closed をそのまま利用）。v2 の検証器は v1 の証明を全辺 cost = 1 として受理してよい。

### 5.2 根拠レコード（対ごと）
| 項目 | 内容 |
|---|---|
| `pair_id` | (P のキー, a, c) から決まる識別子 |
| `parent` | P の SFEN と `ExactBoardKey` |
| `interposition` / `capture` | a と c（USI） |
| `v_base` | V_∅(P) の区間 |
| `v_pair` | V_{e}(P) の区間 |
| `verdict` | YES / NO / UNKNOWN |
| `reason` | 4.2 の語彙 |
| `proofs` | 判定を裏付ける証明（3.2 の表の各証明）のハッシュ。各証明は P を初期局面・`[x]`（x は P の応手）を初期履歴とする（`CERTIFICATE_FORMAT.md` §7） |

Unknown の対も理由付きで記録する。
UNKNOWN の対は `reason != none` を必須とし、`v_base`・`v_pair` の上下界はすべて null、`proofs.base_ub`・`proofs.pair_ub` は空配列、`after_capture`・`pair_lb`・`base_lb` は null とする。生成器は UNKNOWN への移行時に証明参照を消去し、独立検証器は参照が残る場合 INVALID とする。

### 5.3 バンドル
- 1 ファイル `kagero.bundle.v1`: 根の strict 証明、D_nominal の上界・下界証明、全根拠レコード、レコードが参照する全証明を収め、ハッシュ（SHA-256、正規化 JSON）で相互参照する。
- 慣習判定（運用値）はバンドルに入れない。

### 5.4 独立検証器の検査
1. 各証明を v2 の規則で検証する（価格付きの値の再計算を含む）。
2. 各根拠レコードの判定が 3.2 の表の証明と整合する（例: Yes なら LB_{e}(P) ≥ UB_∅(P) を再計算で確認）。
3. D_nominal の上界 DAG の 0 費用辺がすべて Yes のレコードを、下界 DAG の合駒直後の 1 費用捕獲辺がすべて No のレコードを参照する。
4. バンドルが主張する [LB, UB] と状態が、1〜3 の再計算結果と一致する。
5. どれか 1 つでも失敗・予算超過したら、該当する主張を UNKNOWN に落とす（昇格は禁止）。

---

## 6. 受入条件

### 6.1 抽象グラフ（`WeightedGameGraph`）
- RT §4.3 / Phase 2F `simGame` の反例: 2 対とも Yes、D_nominal = 1（基準値 2）で CERTIFIED。
- 捕獲が複数あり、一方だけ Yes の合駒 → 無駄合。全捕獲 No → 有効合。一方 Unknown・他方 No → Unknown。
- V_∅ = ∞ の合駒 → 有効合（No）。
- Unknown の対があっても区間が一致すれば CERTIFIED、一致しなければ GAP。

### 6.2 合成局面（公開しない KIF・SFEN は使わない）
- 打つ合の無駄合を含み D_nominal < D_strict となる局面。
- 移動合の無駄合を含む局面。
- 取った合駒を後で使う局面（RT と同じく実局面で評価されること）。
- 有効合（中合）を含み D_nominal = D_strict となる局面。
- 予算を絞ると `nominal` が GAP / UNKNOWN、`convention` が UNKNOWN になること。

### 6.3 証明書の変異試験
- 0 費用辺が Yes を参照しない、No のレコードが偽造、ハッシュ不一致、Yes の下界不足、v2 を v1 検証器に渡す — いずれも INVALID または UNKNOWN。

### 6.4 並列・回帰
- 1T と 4T で分類・区間・状態が一致する（予算内で完了する局面について）。
- 既存の self-test・phase2a〜f・CLI テストが通る。`verified=NO` 0 件。

### 6.5 RT との相互検証（任意）
- 打つ合のみの局面で RT `priced_graph` と分類・D_nominal を突き合わせる。不一致は RT 側・Kagero 側のどちらかの不具合として記録する。

---

## 7. 実装 PR の順序

| PR | 内容 | 依存 |
|---|---|---|
| 3-1 | 辺価格の追加: 抽象グラフ・詰み抽出・下界抽出・独立検証器、`kagero.cert.v2` の読み書き | — |
| 3-2 | 対の分類器（根拠レコード）と D_nominal 評価器、バンドルと検証器の検査 5.4（D2 の 1 段目） | 3-1 |
| 3-3 | CLI 統合: `Nominal :` 行、`--json`、`--export-bundle` | 3-2 |
| 3-4 | 旧 `MudaaiCertifier::certify` の撤去（D2 の 2 段目）。`certify_graph` 等は値保存チェックとして残し、試験・stage_c ツールの呼び出しは変更なし | 3-2 の受入完了 |

各 PR は AGENTS.md のマージ条件（CI green、横串チェック、`verified=NO` 0 件、探索変更時の 1T/4T 差分）に従う。
