# 暫定仕様と正式仕様適合性チェックリスト（Provisional Semantics）

本ドキュメントは、Kagero詰将棋エンジン独立検証用オラクル（`tsume_oracle`）において、Phase 2以降の数学的意味論が最終確定していない項目を**暫定仕様**として明示し、正式仕様確定後に最小のコストで適合性を検証・切替できるようにするための仕様管理表である。

## 1. 暫定仕様パラメータ一覧（S1〜S8）

オラクルは未確定の意味論をハードコードせず、CLIフラグおよび `SemanticsPolicy` 構造体として明示的にパラメータ化している。

| ID | 意味論項目 | オラクル暫定デフォルト | 代替候補（切替フラグ） | 既存本体（`kagero_tsume` @ `f986517`）の現状 | 検証テストID |
|---|---|---|---|---|---|
| **S1** | 履歴契約（初期局面 $P_{\text{start}}$ の反復記録含有） | `contract_b`（$P_{\text{start}}$ を含む） | `contract_a`（$P_{\text{start}}$ を除外）<br>`--history-contract b\|a` | 探索経路スタックに開始局面を含む構成に整合 | `O07`, `C23`, `C24` |
| **S2** | 連続王手の千日手判定閾値 | `2`（2回目出現＝初回再訪で不詰） | `4`（通常将棋の同一局面4回）<br>`--rep-threshold 2\|4` | 初回再訪（2回目出現）でループカット | `O08`, `C25` |
| **S3** | 反復判定の同値キー | `exact`（盤面・手番・持駒の完全一致） | `inferior_hand`（盤面・手番一致かつ攻方持駒 $\le$ 祖先）<br>`--rep-key exact\|inferior_hand` | `mid()` 内で `hand_ge(anc.black_hand, pos.hand[BLACK])`（`inferior_hand` 相当）を使用 | `O09` |
| **S4** | 玉方持駒の補完規則 | `remaining`（標準40枚から盤面・攻方持駒を除いた残余すべて） | `explicit`（SFENに明記された玉方持駒のみ）<br>`--white-hand remaining\|explicit` | 詰将棋慣例どおり残余すべてを玉方持駒として補完 | `O10`, `C17`, `C18` |
| **S5** | 双玉局面での玉方合駒・打ち歩詰め扱い | `forbid`（玉方の歩打ち合駒が攻方玉を詰ます場合を禁止） | `allow`（玉方の打ち歩合駒を許容）<br>`--def-uchifuzume forbid\|allow` | 一般合法手側での扱いはPhase 2仕様確定待ち | `O13`, `C21`, `C22` |
| **S6** | 詰み定義モデル（合駒・無駄合いの扱い） | `strict`（すべての合法合駒を1手として数える基本厳密モデル） | 将来Phase 3で無駄合い除外モデル（作意手数推定・$D_{\text{nominal}}$ 相当）を別層で追加予定 | `--no-nominal` が `strict` に一致 | 全差分テスト |
| **S7** | 双玉局面での逆王手・自玉王手放置 | `check_only`（攻方は自玉の王手を解除しつつ玉方玉に王手する合法手のみ許可、無ければ `UNBOUNDED_NO_MATE`） | 逆王手時を即時敗北・別ステータスとする拡張案 | 自玉王手解除＋王手の合法手のみで探索 | `O12`, `C19`, `C20` |
| **S8** | 手数境界 $d=0$ での終端判定優先順位 | `rep_first`（`MATED` → `REPETITION` → `BOUND_EXHAUSTED`） | `bound_first`（`MATED` → `BOUND_EXHAUSTED` → `REPETITION`）<br>`--terminal-order rep_first\|bound_first` | 境界と反復の同時発生はPhase 2証明木仕様で確定予定 | `C26`, `C27` |

## 2. 判定値の4値体系と独立証明の合成規則

オラクルは次の4値を厳密に区別する。

- `MATE`: 指定手数上限 `max_plies` 以内に必至の詰みを証明。`exact_shortest=true`（デフォルト）では全OR分岐を探索し、`shortest_guaranteed=true` により厳密最短手数を保証する。
- `BOUNDED_NO_MATE`: 指定手数上限 `max_plies` 以内には詰みが存在しないことを証明（探索中に1回以上 `plies_left == 0` の手数境界打ち切りに依存）。
- `UNBOUNDED_NO_MATE`: 手数上限 `max_plies` に一度も依存せず（王手不能 `NO_CHECKS` または反復 `REPETITION` のみで）不詰を証明。
- `UNKNOWN`: 計算資源上限（`node_limit` または `time_limit`）により未確定で中断。偽の詰み・偽の不詰へフォールバックしない。

### OR/ANDノードでの健全な合成規則

1. **ORノード（攻方）**:
   - 1つでも `MATE` の子が存在すれば、他の兄弟が `UNKNOWN` であっても `MATE` を保持する（独立証明の保存）。ただし兄弟に `UNKNOWN` があり `best_plies > 1` の場合は `shortest_guaranteed = false` に降格する。
   - すべての子が `UNBOUNDED_NO_MATE` のときのみ `UNBOUNDED_NO_MATE` を返す。
   - `MATE` も `UNKNOWN` もなく、少なくとも1つの子が `BOUNDED_NO_MATE` であれば `BOUNDED_NO_MATE` を返す。
2. **ANDノード（玉方）**:
   - 1つでも `UNBOUNDED_NO_MATE` の応手があれば、直ちに `UNBOUNDED_NO_MATE` を返す。
   - `UNBOUNDED_NO_MATE` がなく、少なくとも1つの応手が `BOUNDED_NO_MATE` であれば、他の応手が `UNKNOWN` であっても有界不詰（`BOUNDED_NO_MATE`）を返す。
   - すべての応手が `MATE` のときのみ `MATE` を返す。

## 3. 正式仕様確定後の適合性検証手順

Phase 2（証明モデル・証明書形式）およびPhase 3（無駄合い・作意モデル）の正式仕様が確定した際、以下の手順でオラクルと本体探索器の適合性を検証する。

1. **S1〜S8の正式採用値の確定**: Phase 2正式仕様（`docs/PROOF_MODEL.md` 等）と本表のS1〜S8を突き合わせる。
2. **CLIフラグによる無改修適合テスト**:
   - 例: 正式仕様が `contract_a` や `inferior_hand` を採用した場合、`tsume_oracle --history-contract a --rep-key inferior_hand ...` で即座に差分テストを実行できる。
3. **デフォルト値の同期**: 正式仕様が確定した項目から `SemanticsPolicy` のデフォルト値を更新し、暫定フラグを互換オプションとして維持する。
4. **S3（`exact` vs `inferior_hand`）の重点確認**: 既存本体 `kagero_tsume` は `mid()` で `inferior_hand` 相当の優越ループカットを行っているため、Phase 2正式仕様が `exact` を採用する場合は、劣位持駒再訪が起きる小規模局面群でオラクル（`--rep-key exact`）と本体との差分検証を重点実施する。
