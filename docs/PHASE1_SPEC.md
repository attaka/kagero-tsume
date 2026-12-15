# Phase 1：探索健全性の確立 — 調査・仕様・受入条件

- **対象ブランチ**：`fix/phase1-search-soundness`（ベース：`main` `64002a7`）
- **対象ソース**：`src/kagero_tsume.cpp`（ベース時点 8,741 行）

---

## Step 1：現行仕様・実装・既知不具合の調査（7項目監査）

### 項目1：探索深度制限への到達と数学的な不詰みの分離
- **不具合箇所**：
  - `mid_worker()`（L3095-3097）および `mid()`（L3684-3686）：
    `if (depth >= max_depth_) return {INF_PN, 0, safe_disproof_hand(pos), Move::none(), true};`
  - `solve()`（L2154-2155）：`else if (root.dn == 0 && !aborted_) res.verdict = Verdict::NO_MATE;`
  - `check_uniqueness()`（L2264-2276）：`ch.dn == 0` を無条件に不詰み扱いし、`unknown_branches` に計上しない。
- **問題点**：
  - `depth >= max_depth_` 到達時に `dn == 0` を返しているため、`path_dependent = true` で `ST_DISPROVEN` の TT 登録自体は抑止されていても、親ノードへ `dn == 0` が伝播する。ルートまで伝播すると「深度打ち切り」にもかかわらず誤った `Verdict::NO_MATE` を返却する。
  - 連続王手の千日手（`path_` 一致、L3120 / L3711）は詰将棋規則上の数学的反証（攻め方負け）であるのに対し、深度制限到達は探索打ち切り（`UNKNOWN`）であり意味論が異なる。両者が単一の `path_dependent` で混同されている。
  - さらに `ST_WORKING` 登録（L3365 / L3925）では `any_path_dep` や深度打ち切り子を含む `cur_pn` / `cur_dn` を無条件に TT へ格納しており、別経路から再利用されるリスクがある。

### 項目2：ノード数・時間・メモリ等の制限到達時の `UNKNOWN` 扱いと確定性分離
- **不具合箇所**：
  - `solve()`（L1973-2010、L2026-2037）：`root.pn == 0` の時点で `res.verdict = Verdict::MATE;` を設定し、`cfg.verify_proof == true` かつ `!res.verified` でも `Verdict::MATE` のまま返却する。
  - `SolverConfig`（L1860-1872）：Stage 1 / Stage 2 探索に対する wall-clock 時間制限（`max_time_ms`）および外部停止フラグ（`external_stop`）がない。
  - `solve_parallel()`（L3011-3013）および `solve_bounded_parallel()`（L4567-4569）：`!solved && total_nodes >= max_nodes_` のみで `aborted_` を立てており、ノード数以外の理由で `!solved` 終了した場合に `aborted_` が立たない経路がある。
  - `minimize_strict_pv()`（L2168-2170）：`aborted_` を退避・復元し独自のノード上限を使うため、外部停止要求や Stage 2 時間切れ状態が上書き・無視され得る。

### 項目3：余詰検査における証明検証失敗の未確定分岐計上
- **不具合箇所**：
  - `check_uniqueness()`（L2264-2276）：`ch.pn == 0` で `verify_from_tt` が `!vr.ok` の場合、`else { ures.unknown_branches++; }` が欠落しており黙って不詰み扱いになる。
  - 同ループで `ch.dn == 0` が深度制限由来の場合も `unknown_branches` に計上されない。

### 項目4：固定長 `MoveList` の容量超過による合法手欠落の防止
- **不具合箇所**：
  - `struct MoveList`（L353-368）：`static constexpr int CAP = 256;`、`void push_back(Move m) { if (n < CAP) buf[n++] = m; }`。257 手目以降を黙って破棄する。
  - `MoveList::CAP` に依存する内部配列は `mid` / `mid_worker` / `mid_bounded` / `mid_bounded_worker` / `partition_staged_evasions` / `NominalExclusionSolver` / `order`・`score` に計 10 箇所存在する。

### 項目5・6：証明駒・反証駒・優越判定・TT・千日手・4系統意味論一致
1. **有界探索 `plies_left <= 0` の端末証明駒過小指定（健全性バグ）**：
   - `mid_bounded()`（L4202-4205）および `mid_bounded_worker()`（L4587-4591）で、玉方手番かつ応手なし（詰み）の場合に `HAND_EMPTY` を返している。遠距離王手で間に合駒マスがあり玉方持駒 0 のために詰んでいる局面では、`backprop_proof_and(pos, HAND_EMPTY, has_interpose_square(pos))` が必須。`HAND_EMPTY` を返すと攻め方持駒が少ない（＝玉方に合駒が残る）局面へ偽の `ST_PROVEN` が優越波及する。
2. **4系統間の非対称性**：
   - `mid()`（L3766）の `looped` 分岐に `stats_.loop_cuts++` が欠落（`mid_worker()` L3181 では計上）。
   - `solve_bounded_parallel()`（L4561-4566）で `staged_inter_nodes` / `staged_inter_opened` / `staged_inter_total` の集約が欠落（`solve_parallel()` L3007-3009 では集約済み）。

### 項目7：SFEN 入力検証および USI 状態管理
- **`parse_sfen()`（L562-672）**：フィールド不足黙認、余剰トークン無視、連続数字（`"117"`）、`"0P"`/`"1P"`/`"02P"`/`"PP"` 受理、非数値手数無視。
- **`run_usi()`（L8520-8561）**：`has_valid_position` 不在、`parse_sfen` 戻り値無視、`position ... moves ...` 無視、`usinewgame` / `setoption` / `go mate <ms|infinite>` / `stop` 未実装、探索と標準入力の並行処理なし。

---

## Step 2：要求仕様と数学的契約の明文化

### 契約 1：打ち切り・千日手・有界反証の意味論分離と TT 健全性
以下の 4 概念を明確に分離して管理する：

| 概念 | 数学的意味 | `NodeOutcome` / `BoundedOutcome` 表現 | TT 登録可否 |
| :--- | :--- | :--- | :--- |
| 連続王手の千日手（`path_` ヒット） | 経路依存の数学的反証（攻め方負け） | `dn=0, path_dependent=true, depth_truncated=false` | `ST_DISPROVEN` 不可、`ST_WORKING` 不可 |
| 探索深度制限到達（`depth >= max_depth_`） | 探索打ち切り（未確定） | `dn=0, path_dependent=true, depth_truncated=true` | `ST_DISPROVEN` 不可、`ST_WORKING` 不可 |
| 探索予算切れ / 外部停止（`max_nodes`, `max_time_ms`, `external_stop`） | 探索中断（未確定） | `aborted_=true`, `abort_reason_!=NONE` | 登録しない（即返却） |
| 有界探索の手数上限到達（`plies_left <= 0` で未詰み） | 「指定手数以内では詰まない」数学的反証 | `BoundedOutcome{INF_PN, 0, none, hand}`（`aborted_=false`） | `btt_` に `ST_DISPROVEN(plies_left)` 登録可 |

- **独立証明の維持（過度な UNKNOWN 降格の禁止）**：
  - **OR ノード**：ある子 `i` が `c_pn[i] == 0`（真の詰み証明）を返せば、他の兄弟に `depth_truncated` な子があっても OR ノードの詰み証明は独立に成立するため `PROVEN`（`depth_truncated = false`）を維持する。全子が `dn == 0` の場合は、1 つでも `c_trunc[i]` があれば `depth_truncated = true` とし、`NO_MATE` にしない。
  - **AND ノード**：全子 `0..n-1` が `c_pn[i] == 0` であれば `PROVEN`。1 つでも `c_dn[i] == 0 && !c_trunc[i]`（数学的反証）があればそれを優先選択し `depth_truncated = false` とする（他の兄弟が打ち切りでも反証は独立に成立する）。真の反証がなく `c_trunc[i]` のみで `cur_dn == 0` となった場合は `depth_truncated = true` として伝播する。
- **`ST_WORKING` の TT 汚染防止**：
  - `any_trunc || any_path_dep` が真のノードでは `tt_.store(..., ST_WORKING, ...)` も禁止し、打ち切りや経路依存を含む `pn`/`dn` が別経路で再利用される経路を遮断する。

### 契約 2：結果の確定性（`Verdict`）と探索終了理由（`AbortReason`）の独立管理
- `enum class AbortReason { NONE, NODE_LIMIT, TIME_LIMIT, DEPTH_LIMIT, EXTERNAL_STOP, VERIFICATION_FAILED, MOVELIST_OVERFLOW };` を導入し、`SolveResult::abort_reason` として `verdict` と独立に保持する。
- **既成立証明の保全**：
  - Stage 1 で強制詰みが証明・検証済み（`verified == true`）になった後に Stage 2（最短性探索）が `TIME_LIMIT` / `NODE_LIMIT` / `EXTERNAL_STOP` に達した場合、**既存の証明を破棄せず**以下を返す：
    - `verdict = Verdict::MATE`
    - `verified = true`
    - `shortest_proven = false`
    - `strict_claim = "strict_mate_upper_bound"`
    - `abort_reason = TIME_LIMIT`（または該当理由）
- **未検証結果の降格（公開判定の分離）**：
  - `cfg.verify_proof == true` のとき、Stage 1 の探索器内部で `root.pn == 0`（または mate-in-1 ヒット）であっても `verified == false` ならば、公開される確定判定を **`verdict = Verdict::UNKNOWN`**, **`abort_reason = AbortReason::VERIFICATION_FAILED`** に降格する。

### 契約 3：`MoveList` の最大合法手数上界・超過時安全遷移・スタック消費
- **最大合法手数の数学的上界**：
  - 日本将棋連盟の標準将棋規則（9×9 盤、40 駒、二歩・行き所のない駒禁止）における 1 局面の最大合法手数は **593 手**（歴史的構成および全駒種最大移動先＋全持駒打ちの総和上界で証明済み）。
  - 詰将棋における OR ノードの合法王手集合および AND ノードの合法応手集合（玉移動・王手駒取り・移動合・打合）はいずれも一般将棋の合法手集合の真部分集合（攻方玉不在の単玉でも王手・応手の定義上、最大合法手数 593 手を上回らない）。
- **容量超過時の安全保証**：
  - `MoveList::CAP = 600` とし、すべての合法将棋局面でヒープ確保ゼロを維持する。
  - さらに、万一の非合法テスト構成等で `n >= CAP` となった場合は、黙って破棄せず `std::vector<Move> overflow_buf;` へ動的退避しつつ `overflowed = true` を立てる。探索器（`mid`, `mid_worker`, `mid_bounded`, `mid_bounded_worker`）は `moves.size() > MoveList::CAP` または `moves.overflowed` を検知した場合、固定長作業配列への範囲外アクセスや合法手欠落を起こさず即座に `aborted_ = true` / `abort_reason_ = MOVELIST_OVERFLOW`（`UNKNOWN`）へ安全遷移する。
- **内部配列・添字・スタック消費の監査**：
  - `MoveList::CAP` 依存の 10 箇所の配列をすべて監査済み。`c_path_dep`, `c_trunc`, `c_skipped` を 1 バイトの `c_flags[MoveList::CAP]` にビットパックし、フレームあたりのサイズを抑える。
  - 1 フレームあたり概算サイズ：`MoveList(2400B) + c_pn/dn/ph/dh/hand(12000B) + c_hash(4800B) + c_flags(600B) ≈ 20.0 KiB`。
  - デフォルト `max_depth = 200` で最大約 `4.0 MiB`（macOS メインスレッド 8 MiB、並列ワーカー 16 MiB 以内）。さらにメインスレッドで `max_depth > 250` が指定された場合でも安全に動作するよう、スタック実測テストで検証する。

### 契約 4：探索予算の統一と適用範囲
- `SolverConfig` に `uint64_t max_nodes`, `double max_time_ms = 0.0`（0 以下は無制限）, `std::atomic<bool>* external_stop = nullptr` を定義する。

| 処理 | `max_nodes` | `max_time_ms` | `external_stop` | Phase 1 での扱い |
| :--- | :---: | :---: | :---: | :--- |
| 通常探索（`mid` / `mid_worker`） | 適用 | 適用 | 適用 | 完全統一（4096ノード周期で時間・停止検査） |
| 有界探索（`mid_bounded` / `mid_bounded_worker`） | 適用 | 適用 | 適用 | 完全統一（Stage 1 消費ノード・開始時刻を引き継ぎ） |
| 証明再検証（`verify_from_tt` / `verify_from_bounded_tt`） | `deep_tiebreak_nodes` | 適用（deadline 検査） | 適用 | deadline / stop 超過時は検証未完了として安全終了 |
| PV 最小化（`minimize_strict_pv`） | 残余予算内 | 適用（共有 deadline） | 適用 | **既存の `aborted_` / `abort_reason_` を上書き・無効化しない** |
| 無駄合除外（`NominalExclusionSolver`） | `nominal_max_nodes` | `nominal_time_ms` + 全体 deadline | 適用 | Phase 1 で `external_stop` と全体 deadline を伝播；完全一元化は Phase 5 |
| 作意候補列挙（`enumerate_sakui_*`） | ノード上限 | 全体 deadline | 適用 | Phase 1 で停止フラグ尊重；統一予算会計は Phase 5 |
| 完全性評価（`evaluate_composition`） | `eval_nodes` | 分岐時間上限 + 全体 deadline | 適用 | Phase 1 で `unknown_branches` 計上確認済み；全体一元化は Phase 4/5 |

### 契約 5：SFEN（一般将棋 vs 詰将棋）および USI の契約
- **一般将棋 SFEN と詰将棋 SFEN の差異**：
  1. **攻方玉（先手玉 `K`）**：一般将棋では必須だが、詰将棋では単玉作品で省略される。`parse_sfen` は `king_cnt[WHITE] == 1` かつ `king_cnt[BLACK] <= 1` を受理する。
  2. **玉方持駒の補完**：詰将棋 SFEN では玉方（後手）持駒を省略し「残余駒すべてを玉方持駒とする」慣習がある。`parse_sfen` は盤面・攻方持駒・明示的玉方持駒の合計が `TOTAL_PIECES[pt]` 以下であることを検証したうえで、残余駒を `hand[WHITE]` に補完する。
  3. **必須トークンと手数トークン**：盤面・手番（`b`/`w`）・持駒（`-` または駒表記）の 3 トークンを必須とする。4 トークン目（手数）は省略可とし、存在する場合は正の整数（`>= 1`、数字のみ）を受理する。5 トークン目以降の余剰トークンは拒否する。
  4. **非正規表現の扱い**：既存データ互換性を確認したうえで、連続数字（`"117"`）、`"0P"`・`"1P"`・`"02P"`、同一陣営同一駒種の重複（`"PP"`・`"2P3P"`）、二歩、行き所のない駒、非手番玉への王手放置を拒否する。
- **USI 状態管理と並行 `stop` 契約**：
  1. `position` は一時 `Position tmp;` 上で `parse_sfen`（または `startpos`）および `moves ...` の全着手の合法性検証（一般合法手生成 `generate_legal_moves` との照合）を完了した場合のみ `cur_pos = tmp; has_valid_pos = true;` へ反映する。失敗時は `has_valid_pos = false;` とし旧局面や部分更新局面を絶対に探索しない。
  2. 探索は専用ワーカースレッドで非同期実行し、標準入力スレッドが探索中も `stop` / `quit` を即座に受信・処理する。
  3. 世代番号（`uint64_t search_gen`）と探索スレッドの確実な `join()` により、`stop` や新規 `position` / `usinewgame` 後に古い探索結果が新しい局面の結果として出力されることを構造的に防止する。
  4. `usinewgame` / `setoption` 変更時は実行中探索を停止・`join()` したうえで TT・`BoundedTT`・局面状態を確実にリセットする。

---

## Step 3：受入条件と回帰テストケース

### 受入条件
1. **AC-1**：深度制限・予算切れ・千日手・有界反証の 4 概念が分離され、制限到達による誤った `NO_MATE` が発生せず、かつ独立証明は維持される。
2. **AC-2**：`Verdict` と `AbortReason` が独立管理され、検証失敗は `UNKNOWN` 降格、強制詰み証明後の最短性打ち切りは `MATE (verified=true, shortest_proven=false, abort_reason=TIME_LIMIT/NODE_LIMIT)` を保持する。
3. **AC-3**：`check_uniqueness()` の検証失敗・深度打ち切り・予算打ち切りがすべて `unknown_branches` に計上される。
4. **AC-4**：`MoveList` は 257 手超の合法手を欠落させず、超過時は `UNKNOWN` 遷移する。1T/4T とも最大深度でスタック破壊なし。
5. **AC-5**：有界探索 `plies_left <= 0` の証明駒が健全であり、4 系統（通常/有界 × 1T/4T）で判定・手数・統計が一致する。
6. **AC-6**：SFEN 厳密検証および USI 並行 `stop` / 局面切替 / 合法手検証が仕様どおり動作する。
7. **AC-7**：既存 38 件 + 新規回帰テスト全件 PASS、ASan/UBSan/TSan 検査実施、`formal-52`（4T 20M）で `64002a7` と 10 指標を比較。

### 回帰テストケース（`--self-test` 追加：`T39`〜`T52`）
- `T39_depth_limit_not_nomate_1T` / `T40_depth_limit_not_nomate_4T`：深度制限による `UNKNOWN`（`abort_reason == DEPTH_LIMIT`、`NO_MATE` にならないこと）。
- `T41_depth_trunc_independent_proof`：片方の兄弟が深度打ち切りでも独立に証明可能な兄弟がある OR ノードで `MATE` が維持されること、および TT へ打ち切り情報が混入しないこと。
- `T42_time_and_stop_unknown_1T` / `T43_time_and_stop_unknown_4T`：時間制限・外部停止フラグによる `UNKNOWN` と予算遵守（`minimize_strict_pv` 含む）。
- `T44_unverified_mate_downgrade`：検証失敗時に `MATE` が `UNKNOWN (VERIFICATION_FAILED)` へ降格されること。
- `T45_mate_then_shortest_abort`：強制詰み証明後に最短性探索が予算切れした際、`MATE` / `verified=true` / `shortest_proven=false` / `strict_mate_upper_bound` / `abort_reason` が保持されること。
- `T46_uniqueness_unknown_accounting`：`check_uniqueness` で検証失敗・深度打ち切り・ノード打ち切りが `unknown_branches` に計上されること。
- `T47_movelist_over256_and_overflow`：257 手超の合法手生成で欠落ゼロ、および `MoveList` 超過検知で黙殺されないこと。
- `T48_bounded_ply0_proof_hand_1T` / `T49_bounded_ply0_proof_hand_4T`：有界探索 `plies_left == 0` の遠距離王手証明駒健全性。
- `T50_sfen_strict_validation`：一般将棋・詰将棋 SFEN 契約の正例・負例検証。
- `T51_usi_stop_and_position_switch`：USI 並行 `stop`、不正 `position` 後の `go`、`position moves` 合法性検証、`usinewgame`、局面切替時の旧結果抑止。
- `T52_four_path_parity`：通常/有界 × 1T/4T の 4 系統判定・統計整合性。

---

## 残存制約および後続フェーズへの申し送り

1. **TT 非依存の独立証明書検証（Phase 2 へ委譲）**:
   - Phase 1 時点の証明検証（`verify_from_tt` / `verify_from_bounded_tt`）は探索時の置換表（`TT` / `BoundedTT`）に依存する内部検証器である。
   - 探索器・TT に依存せず初期局面・規則・証明書のみで再検証できる外部出力可能な証明書（`MateCertificate` / `NoMateCertificate` / `ValueUpperBoundCertificate` / `ValueLowerBoundCertificate` / `ProofDag`）および独立検証器は **Phase 2** で実装する。
2. **後続フェーズへ委譲する予算適用範囲（Phase 3〜5）**:
   - Phase 1 では通常探索・有界探索・並列探索・証明再検証（`verify_rec` / `verify_bounded_rec`）・`minimize_strict_pv`・`check_uniqueness` について `max_nodes` / `max_time_ms` / `external_stop` を統一適用し、`NominalExclusionSolver` 起動前にも残余時間・外部停止を検査する。
   - 一方、`NominalExclusionSolver` 内部の探索ループ、作意候補列挙（`sakui_mode`）、および完全性評価（`evaluate_composition`）の細粒度な統一予算会計・形式化は **Phase 3〜5** で統合する。
3. **浅い深度制限時の保守的挙動（Phase 6 候補）**:
   - AND ノードで `depth >= max_depth_` による打ち切り子を引いた場合、未展開の別の子に非打ち切り反証子が存在しても探索を打ち切って保守的に `UNKNOWN (depth_limit)` を返す（偽 `NO_MATE` / 偽 `MATE` は起こさない）。

