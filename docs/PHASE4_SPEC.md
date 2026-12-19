# Phase 4：作品の完全性判定 — 確定仕様書

- **作成日**: 2026-12-18
- **根拠**: `docs/PHASE4_SURVEY.md` §4 の論点 D1〜D6（2026-12-18、所有者裁定「推奨で」）、`docs/PHASE3_SPEC.md`（候補B）
- **位置づけ**: Phase 4 の数学的契約・出力契約・証明書契約・受入条件。実装 PR はこの仕様に従う。

## 1. 裁定（D1〜D6）
| 論点 | 裁定 |
|---|---|
| D1 評価の範囲 | 作意手順の木全体（攻方の全王手 × 玉方の全応手）。代表 PV だけでは判定しない。予算切れは `Unknown`。 |
| D2 4 分類 | 確認できた不完全性があれば `Incomplete`（証明書付きのみ）。未検証分岐・予算切れ・非対応規則があれば `Unknown`。注記だけなら `CompleteWithNotes`、何もなければ `Complete`。欠陥と注記の分け方は §3。 |
| D3 証明書 | 既存の `kagero.cert.v2` と `kagero.bundle.v1` を再利用する。新しい形式は作らない。 |
| D4 無駄合 | 運用系（`NominalExclusionSolver`）ではなく、Phase 3 の候補B（`D_nominal` 区間）を使う。区間が確定しない分岐は `Unknown`。 |
| D5 双玉・千日手 | 双玉（先手玉が盤上にある局面）は `Unknown`（`reason=unsupported_ruleset`）。千日手は探索の既存規約（連続王手の千日手は攻方の負け、`Ruleset::core_v1`）に従い、独自の所見を持たない。 |
| D6 作意 | 作意は運用値のまま。`Complete` の条件に含めず、作意の一意性・網羅性は主張しない。 |

## 2. 解の木
根（詰方番）の作意手順 `π` を `evaluate` の入力とする。Phase 4 の手数契約は Phase 3 候補B の名目費用 **`D_nominal`**（無駄合対 `(a, c)` の辺費用は合駒 `a = 1`・捕獲 `c = 0`、その他の手はすべて `1`）に統一し、strict PV・慣習手数（`convention` / `NoMudaai`）・名目費用を次のとおり区別して管理する。
- **strict PV**: 厳密ゲーム（全辺費用 `1`）の最短 PV。
- **慣習手数（`convention`）**: 無駄合対を 0 手とみなす表示・運用値（Phase 3 §1 のとおり証明対象外）。
- **名目費用（`D_nominal`）**: 解の木の残費用 `rem` および余詰・変長判定の基準値。`π`（`main_pv`）の要素数 `main_pv.size()` は作意手順上の走査位置（`spine_idx`）の管理にのみ使い、残費用 `rem` とは分離する。
- **最終手判定（作意・変化共通）**: 詰方節点 `p` の手 `m*`（子局面 `q = p·m*`）が最終手と認定されるのは、(a) `q` が即詰み（合法応手 0、`D_nominal = 1`）、または (b) `ub_proof` DAG 上で `q` 以降の全分岐が「合駒（費用 `1`）→ 検証済み `PairVerdict::YES` の捕獲（費用 `0`）」の連鎖のみから成り、連続無駄合の捕獲後を含めすべての末端が `MATED` に到達することを検証できた場合に限る。全応手の無駄合分類だけでは終局と認定しない。
- **根から末端までの `rem` 契約**: 作意の末端節点の検証済み名目費用を `r_end`（即詰みなら `1`、検証済み無駄合終局なら `D_nominal(p_end, m_end*) ≥ 2`）とし、根の残費用を `r_0 = (main_pv.size() - 1) + r_end` と定める。作意上の各節点では 1 手進むごとに `rem` を `1` 減らし、すべての詰方節点で `V*(p, m*) == rem` を要求する（末端のみの緩和は行わない）。
- 詰方節点 `p`（残名目費用 `rem`）: `π` の手 `m*` 以外のすべての王手 `m` を `D_nominal` 基準で調べる。
- 玉方節点 `q`（残名目費用 `r`）: `D_nominal` 下で無駄合を除いた全応手を調べる。`π` の応手以外の各応手 `d` について、`q·d` から名目費用 `r−1` 以内で詰むことの証明（上界証明書）が要る。それが示せた `d` の先も、その局面の `D_nominal` 最短手順を `π_d`（残費用 `k = D_nominal(q·d)`）として木を広げる。変化の即詰み最終手（`D_nominal = 1`）では、その局面で即詰みになる全王手のうち詰方の残存持駒枚数（駒余り）が最少の手（同点時は USI 文字列の辞書順最小）を `π_d` の正規の基準手とする（ソルバーが選んだ手に依存させない）。
- 木の末端は詰み（即詰み、または検証済み無駄合終局）。重複局面は `(ExactBoardKey, rem)`（`rem` は `D_nominal` 残費用）で共有する。

## 3. 所見の分類
各所見は「位置（根からの手順）・手・種別・根拠」を持ち、手数比較はすべて `D_nominal` 基準で行う（例: 即詰み `D_nominal = 1` と最終手無駄合詰み `D_nominal = 2` が競合した場合、即詰み側は `shorter_yozume` と判定する）。

| 種別 | 定義（`D_nominal` 基準） | 分類 |
|---|---|---|
| `shorter_yozume` | 攻方節点で `m ≠ m*` が名目費用 `rem−1` 以下で詰む | 欠陥 |
| `same_length_yozume` | 攻方節点で `m ≠ m*` がちょうど名目費用 `rem` で詰む（最終手以外） | 欠陥 |
| `final_move_non_unique` | 最終手の別解（名目費用 `rem`、R0 同値を除く） | 欠陥 |
| `variable_length_defence` | 玉方の応手 `d` が `π` より長い（名目費用 `> r−1`）詰みになる（`D_nominal` 下） | 欠陥 |
| `better_surplus` | 同名目費用の別手順の駒余りが `π` より少ない | 欠陥 |
| `surplus` | `π` の終局時（無駄合捕獲前）に攻方の持駒が残る | 既定は欠陥。`--surplus-policy note` なら注記 |
| `same_length_surplus` | 同名目費用の別手順の駒余りが `π` より多い | 既定は欠陥。`--surplus-policy note` なら注記 |
| `promotion_equivalent` | 最終手の成・不成が、`from`・`to`・持駒とも同一（R0） | 注記（`Complete` の妨げにならない） |

R0 は最終手だけ（Phase 3 §1 と同じ）。それ以外の成・不成の同値は定義せず、別手として扱う。

## 4. 判定
双玉は以下の優先順位に先立ち、欠陥の有無にかかわらず `Unknown / unsupported_ruleset` とする。
1. 欠陥が 1 件でも**検証済みの根拠つき**で存在 → `Incomplete`（他に未検証分岐があっても `Incomplete` を優先）。
2. そうでなく、未検証の分岐（予算切れ・`D_nominal` が `GAP` / `UNKNOWN`・非対応規則）が 1 件でもある → `Unknown`。
3. そうでなく、注記が 1 件でもある → `CompleteWithNotes`。
4. それ以外 → `Complete`。

`Complete` と `CompleteWithNotes` は、解の木のすべての節点で §2 の調査を終え、攻方の代替王手がすべて「`r−1` 手以内に詰まない」ことの証明（下界証明書）を持つときだけ出す。証明書を持たない節点は未検証として数える。

## 5. 証明書
- **欠陥の根拠**: その別手・別応手の局面の詰み証明書（`kagero.cert.v2`、MATE または VALUE_UPPER_BOUND）。独立検証器で `VALID` と確認済みのものだけを使う。
- **`Complete` の根拠**: 攻方の代替王手ごとの下界証明書（`VALUE_LOWER_BOUND`、`no mate within r−1`）と、玉方の各応手の上界証明書。
- バンドルは `kagero.bundle.v1`（Phase 3 §5）を拡張せず、`kagero.completeness.v1` を別ファイルで出す。各所見・各節点が証明書を SHA-256 で参照し、第三者が `--verify-cert` で個別に、`--verify-completeness` で木全体を再検証できる。検証器は、参照された証明書が検証済みで、木が §2 の網羅条件を満たすことを調べる。**探索側の主張は信用しない**。
- 予算切れの節点は証明書を持てないので、`Unknown` に落とす（fail-closed）。

## 6. 出力契約
`--completeness`（既定は無効）で有効にする。
- テキスト: `Completeness : status=<Complete|CompleteWithNotes|Incomplete|Unknown> defects=<n> notes=<n> unknown=<n> reason=<...>` を 1 行。
- `--json`: `kagero.result.v1` に `completeness` オブジェクトを追加（既存キーは不変）。`status`、`reason`、`defects` / `notes` / `unknown_branches` の件数、`coverage`（調べた攻方・玉方節点数）、`findings`（種別・位置・手・根拠証明書の SHA）。
- `reason`: `none`、`budget_exhausted`、`nominal_gap`、`unsupported_ruleset`、`proof_missing`、`verification_failed`。
- 終了コードは変えない（`Incomplete` や `Unknown` でも 0。既存の判定出力と同じ）。

## 7. 受入条件と試験
| 条件 | 試験（合成局面のみ） |
|---|---|
| 既知の完全作 | 一意解の合成局面が `Complete`（1T/4T 一致） |
| 余詰 | `shorter_yozume`、`same_length_yozume`、`final_move_non_unique` それぞれ `Incomplete` |
| 変長 | 玉方に長い応手がある局面が `Incomplete` |
| 駒余り | 既定で `Incomplete`、`--surplus-policy note` で `CompleteWithNotes` |
| R0 | 最終手の成・不成のみ異なる局面が `Complete` を妨げない |
| 予算切れ | 低予算で `Unknown`。`Complete` を出さない |
| 双玉 | `Unknown`（`unsupported_ruleset`） |
| 改ざん | 証明書を落とす・差し替える変異で `Complete` が `Unknown` / 検証失敗になる |
| 代表 PV 以外 | 作意の別変化の中だけに余詰がある局面を `Incomplete` にできる（現行の `--eval` では見逃す） |
| 回帰 | `make test`、`verified=NO` 0 件、横串チェック（探索を変えない） |

## 8. 実装 PR の順序
| PR | 内容 | 依存 |
|---|---|---|
| 4-2 | 解の木の走査と所見の分類器・4 分類の判定器（探索を変えない。`evaluate_composition` を置き換え） | 本仕様 |
| 4-3 | `kagero.completeness.v1` の書き出しと `--verify-completeness`、独立検証器の検査 | 4-2 |
| 4-4 | CLI（`--completeness`、`Completeness :` 行、`--json`）、受入試験 | 4-3 |

## 9. 4-2 着手前の調査結果（実装上の前提）
- 厳密（無駄合を除かない）な意味論だけで木を走査すると **偽の `Complete` が出る**。無駄合の除外は玉方の選択肢を減らすので、厳密では「`r` 手以内に詰まない」代替手が、除外後は詰む（余詰になる）ことがある。したがって D4 の候補B（`D_nominal`）を、解の木の各節点の判定に使うことが必須で、後回しにできない。厳密だけで走査する版は、`Complete` を一切出さず `Unknown`（`nominal_gap`）に落とす場合に限り暫定として許される。
- 部分木の根ごとに `D_nominal` を求める必要がある。`proof::nominal::evaluate_nominal_for_cli(root_sfen, attacker, ...)` は SFEN と攻方の色を受けるが、**玉方手番の根（攻方の代替手を指した直後の局面）は受け付けない**（実測: `--sfen '… w …'` は `Verdict : UNKNOWN`、`Nominal : reason=out_of_scope`。ソルバーが攻方番の根だけを受け、証明書ヘッダも攻方番の根を前提にする）。したがって、攻方の代替手 `m` ごとに子局面を根にして `D_nominal` を求める方法は使えない。4-2 の最初の作業は、評価器に「根の第 1 手を指定する」入口（根は攻方番のまま、第 1 手だけを `m` に制限して `D_nominal` と証明書を作る）を足す小さな PR を先に出すこと。厳密側には同等の仕組み（`check_uniqueness` が第 1 手ごとに子局面を探索する）が既にあるので、その候補B 版にあたる。
- 有界探索の「`k` 手以内に詰むか」の問い合わせ（`mid_bounded`）は `DfPnSolver` の非公開メンバー。解の木の走査はこのクラスの内部（またはその公開入口）に置く。厳密な部分木の問い合わせは、局面ごとに別の小さな `DfPnSolver`（TT 小）を作ると互いに干渉しない。

### 9.1 「根の第 1 手を指定する」入口の調査（4-2 前提の続き）
- 詰み証明の抽出器（`MateDagExtractor`）には `root_move`（根の攻方の手を 1 手に制限）が既にある（`extractor_mate.hpp:44`）。上界側（MATE 証明書）は、攻方節点の辺が 1 本なので、制限した根でも通常の証明書として表せる。
- **下界側が表現できない**: 下界証明書（`VALUE_LOWER_BOUND`）は根の攻方の全王手の反証を要求し、証明書にも検証器にも「根の第 1 手を制限した」という記述がない。制限した根の下界（`m` を指しても `t` 手以内に詰まない）は、現行の形式では証明書にできない。
- したがって「根の第 1 手を指定する入口」は小さな PR にならない。(a) 証明書ヘッダに根の第 1 手の制限を持たせ、検証器が根の攻方節点でその 1 手だけを調べるよう拡張する（形式の変更。`kagero.cert.v2` の互換性に関わる）、または (b) 玉方手番の根を証明書とソルバーの両方で受け付けるよう一般化する、のどちらかが要る。どちらも**証明書の意味論を変える**ため、所有者の裁定が要る。
- 4-2 は、この裁定が出るまで着手しない。厳密側だけ（無駄合を除かない）の走査は、§9 のとおり偽の `Complete` を避けるため `Complete` を出さない暫定版にしかならない。

### 9.2 (a) の実装（4-1）

`kagero.cert.v2` ヘッダに任意の `root_move` を追加（`types.hpp`、`cert_json.cpp`、`extractor_mate.cpp` の書き出し、`verifier.cpp`、`extractor_lb.cpp` の `LowerBoundExtractionRequest::root_move`）。仕様は `CERTIFICATE_FORMAT.md` §6.1。価格付き（v2）要求でのみ指定できる。下界抽出器は根を単独の節点にして記憶化しない。テストは `tests/test_phase3c.cpp`（改ざん: 削除・不一致・入れ替え・v1）。名目評価器（`NominalRequest`）への配線は次の PR（4-2）。

4-2a（配線済み）: `NominalRequest::root_move` を上界（`mate_at` / `mate_id`）・下界（`lower_bound`、v2 のみ）・`strict_cert` に伝え、束の `root_move` を `verify_bundle` が同じ制限で再検査する（`CERTIFICATE_FORMAT.md` §7.1・§7.3、`tests/test_phase3c.cpp`）。合法な王手でない `root_move` は `UNKNOWN`（`out_of_scope`）。

### 9.3 4-2b-1（所見の分類器と 4 分類の判定器）
`src/proof/completeness.{hpp,cpp}`（§3 の分類表、§4 の判定、fail-closed。探索・証明書・局面は扱わない）と `tests/test_phase4a.cpp`（`make test-phase4`）。`promotion_equivalent` は注記件数に数えず `Complete` を妨げない。
残りは 4-2b-2（解の木の走査で所見を集める部分、`evaluate_composition` の置き換え）。`kagero.completeness.v1` と CLI は 4-3・4-4。

4-2b-2a（攻方側のみ）: `src/proof/completeness_walk.{hpp,cpp}` と `tests/test_phase4b.cpp`。作意をたどり、攻方節点の代替王手を oracle（`root_move` つき名目評価器 + `verify_bundle`）で調べ、`shorter_yozume` / `same_length_yozume` / `final_move_non_unique` / `promotion_equivalent` を集める（受理条件は `.hpp`、fail-closed）。
玉方節点は作意の応手だけをたどり、各節点を未検証分岐（`proof_missing`）にするので `Complete` 系は出ない。残りは 4-2b-2b（玉方の応手の網羅、`variable_length_defence`）と 4-2b-2c（駒余り系の所見）。
