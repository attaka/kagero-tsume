# RT / Kagero-Tsume 相互運用 数学的モデル（MATHEMATICAL_MODEL）

本書は、独立した研究システムである `rust-tsume`（RT、`c3ead9d`）と `Kagero-Tsume`（`f986517` / Phase 2 仕様候補 `fd196e2`）の相互運用に向けた数学的基礎を整理する。

> **文書ステータス**: 研究・設計ドラフト（未凍結）。`RT_KAGERO_COMPATIBILITY.md` の条件付き受入に基づく整理であり、両リポジトリ本体への変更は行わない。

---

## 1. 確定事項・未証明事項・設計判断・実装依存事項の区分

- **確定事項（コード・仕様で確認済み）**:
  - 両エンジンとも局面同値性には Zobrist ハッシュ単体ではなく完全一致キー（`ExactBoardKey`）を要求する（RT `proof_history.rs`、Kagero `PROOF_MODEL.md`）。
  - RT には位置ゲーム用検証器（`proof.rs`: `check_proof_dag_for_controlled`）と履歴ゲーム用検証器（`proof_history.rs`: `check_proof_dag_history_for_controlled`, `HistoryContract::{ContractA, ContractB}`）の 2 系統が存在する。
  - RT には位置不変・玉方不変戦略 `DisproofCertificate`（`tt_dfpn.rs`）と上下界状態 `LengthBounds`（`convention.rs`）が存在する。
- **未証明事項（仮説・今後の検証課題）**:
  - 既存の RT 内部表現（`ProofDag`, `DisproofCertificate`, `LengthBounds`）と統一外部形式 `tsume.cert.v1` との**完全な双方向ロスレス変換可能性**（特に `ValueLowerBoundCertificate` 相当の DAG 抽出）。
  - 単玉・双玉の境界局面や特殊合法手（打ち歩詰め・遠隔合駒・ピン）における両エンジンの合法手集合の 100% 一致（直接差分検証が未実施）。
- **設計判断**:
  - 内部探索器・TT・ヒューリスティックは共通化せず、数学的意味論・外部証明書契約・独立検証プロトコルのみを共通化する。
  - 「両エンジンの判定が一致したこと」のみをもって数学的正当性の証明とみなさない（各エンジンの独立検証器で `Valid` を確認する）。
- **実装依存事項**:
  - 単玉詰将棋における余剰駒の玉方持駒への自動補完規約、および SFEN 入力の厳格性（3/4 トークン、非正規表記の拒否範囲）。

---

## 2. 基本ゲームモデルの同値性

### 2.1 局面と合法手集合
基本ゲームモデルの状態は $P = (B, H_{\text{atk}}, H_{\text{def}}, \text{turn}, R)$ で表される。
- $\text{Legal}_{\text{atk}}(P)$: 攻方が玉方玉へ王手をかける合法手集合（打ち歩詰め・二歩・行き所のない駒・自玉王手放置を除く）。
- $\text{Legal}_{\text{def}}(P)$: 玉方が玉方玉の王手を解除する合法手集合（玉移動・王手駒捕獲・合法合駒）。

### 定理 1（合法手同値性下のゲーム同値性）
初期局面 $P_0$ から到達可能なすべての局面 $P$ について、エンジン $A$（RT）とエンジン $B$（Kagero）の合法手集合が一致する（$\text{Legal}_{\text{atk}}^A(P) = \text{Legal}_{\text{atk}}^B(P)$ かつ $\text{Legal}_{\text{def}}^A(P) = \text{Legal}_{\text{def}}^B(P)$）ならば、無駄合排除なし基本モデルにおける強制詰み判定・不詰み判定・厳密最短手数 $L^*(P_0)$ は両エンジン間で完全に同値である。

- **成立条件**: 規則パラメータ（`king_mode`, `history_contract`, `uchifuzume`, `mudaai_mode`）が一致し、初期局面の玉方持駒補完結果が一致すること。
- **反例（実装依存の乖離リスク）**: 打ち歩詰め判定において「王手駒を玉で取る手がピン等で非合法となるため実質詰み（打ち歩詰め反則）」となる境界局面や、単玉 SFEN の残余駒補完有無が食い違う場合、ゲーム木自体が分岐し同値性が崩れる。

---

## 3. 上界証明の意味論的同値性

RT と Kagero の「詰み証明 DAG」を比較する際、**位置ゲーム（Positional Game）** と **履歴ゲーム（History Game）** を厳格に区別する必要がある。

### 定理 2（履歴無再到達 DAG における上界証明の同値性）
`ProofDag` $D$ がルート $P_0$ に対して：
1. すべての `ATTACK_OR` / `DEFEND_AND` / `MATED` が合法手網羅と遷移一致を満たし（位置妥当性）、
2. 非循環であり、
3. 履歴契約 $\mathcal{C}_{\text{hist}}$ の下で**すべての根葉経路に既出局面への再到達が存在しない**（`Rec(π) ∩ Reach(v) = ∅`）

とき、$D$ の最長根葉パス長 $U$ は RT（`proof_history.rs` の `HistoryVerdict::Accepted { upper_bound: U }`）および Kagero（`ValueUpperBoundCertificate` の `h(root) <= U`）の双方において意味論的に同値な強制詰み手数上界 $\text{Mate}_{\le U}(P_0)$ を与える。

### 反例 1（位置ゲーム上界 $\neq$ 履歴ゲーム上界）
- **構成**: 真の最短手数 5 手の詰み手順の冒頭に、2 手進めて元の局面に戻る 4 手の王手往復（迂回ループ展開）を接続した有限木 $T$（最長パス 9 手）。
- **結果**: RT の位置ゲーム検証器（`check_proof_dag_for_controlled`）は経路履歴を見ないため `true`（上界 9 手）を受理する（`rust-tsume/src/proof_history.rs` に実験記録あり）。しかし履歴ゲーム検証器（RT `proof_history.rs` および Kagero `IndependentVerifier`）は千日手再到達を検出して**拒否（`Revisit` / `HISTORY_REVISIT`）**する。
- **帰結**: RT の位置ゲーム用 `ProofDag` をそのまま Kagero の `MateCertificate` へ変換して「有効」とみなすことは**不健全（Unsound）**である。相互運用プロファイルでは必ず履歴ゲーム検証を通過した上界証明のみを受理する。

---

## 4. 下界証明の表現間変換可能性

- **Kagero 側**: `ValueLowerBoundCertificate` として、`ATTACK_ALL`, `DEFEND_CHOICE`, `NO_CHECKS`, `REPETITION`, `BOUND_EXHAUSTED` から成る明示的 DAG を定義。
- **RT 側**: `LengthBounds { lower, upper }`（`convention.rs`）として結果メタデータを保持するが、独立検証可能な外部下界証明書 DAG 形式は現行コード（`c3ead9d`）では未実装（未確認）。

### 補題 1（有界不詰み戦略と下界 DAG の表現等価性）
履歴契約 $\mathcal{C}_{\text{hist}}$ の下での有界ゲーム（残り手数 $d$）において、$\text{NoMate}_{\le d}(P_0, \pi_0)$ が成立することは、深さ高々 $d$ の有限木（または `Dep(v)` 共有禁止規則を満たす DAG）から成る健全な `ValueLowerBoundCertificate` が存在することの必要十分条件である。

- **未証明事項**: 探索器の TT（または BoundedTT）に蓄えられた断片情報から、探索やり直しなしに常に多項式サイズで `ValueLowerBoundCertificate` を抽出・相互変換できるかは未証明。特に RT 側の探索結果から `tsume.cert.v1` の `value_lower_bound` への変換器実装は今後の研究課題である。

---

## 5. 千日手・履歴規則の整合性（ContractA/B と PerpetualCheck(4)）

名称の一致ではなく、数学的意味（初期記録集合・発生回数閾値・連続王手条件）で整合性を検証する。

### 5.1 ContractA と ContractB
起点局面 $P_{\text{start}}$ から初期履歴 $m_1, \dots, m_r$ を経た経路 $\pi = [P_{\text{start}}, P_1, \dots, P_k]$ に対し：
- **ContractB**: $\text{Rec}_B(\pi) = \{P_{\text{start}}, P_1, \dots, P_{k-1}\}$（初期局面も記録）。
- **ContractA**: $\text{Rec}_A(\pi) = \{P_1, \dots, P_{k-1}\}$（ply 0 の $P_{\text{start}}$ のみ記録除外）。

### 補題 2（詰み証明における ContractB $\implies$ ContractA）
$\text{Rec}_A(\pi) \subseteq \text{Rec}_B(\pi)$ がすべての経路で成り立つため、任意の詰み証明 `ProofDag` が ContractB で受理されるなら、同一の `ProofDag` は ContractA でも必ず受理される。

### 反例 2（ContractA $\not\implies$ ContractB）
- 2 手目で $P_{\text{start}}$ に戻り、4 手目以降で別手順により詰む（ply $\ge 1$ の局面には再到達しない）証明書は、ContractA では `Accepted` となるが ContractB では `Revisit` として拒否される。

### 5.2 初回再到達失敗規則と `PerpetualCheck(4)`（4 回千日手）の比較
実戦将棋規則における連続王手の千日手（`PerpetualCheck(4)`）は「同一局面が 4 回出現した時点で攻方の反則負け」と定義される。一方、RT `proof_history.rs` および Kagero `PROOF_MODEL.md` は「記録済み局面への**最初の再到達（2 回目出現）**で攻方不詰み（`REPETITION`）」と定義する。

### 定理 3（連続王手環境における初回再到達規則の十分性）
すべての攻方手が王手である詰将棋において、玉方に非決定性（同一局面でも前回と異なる手を選ぶ自由）を許す場合でも、攻方が記録済み局面 $P_i$ へ再到達した時点で、玉方は「$P_i$ からその再到達に至るまでの玉方応手列を以後そのまま繰り返す」戦略を固定できる。これにより攻方は同一手順の反復または別の手への逸脱を強いられ、同一局面 4 回出現による連続王手の千日手（攻方反則）を回避できない。したがって、ContractB の下で初回再到達を不詰みとみなすことは `PerpetualCheck(4)` に対する**健全な帰着**である。

### 反例 3（初回再到達 $\neq$ `PerpetualCheck(4)` となる境界条件）
1. **前提履歴がある場合**: `initial_history_moves` の中で既に $P_0$ が 2 回出現していた場合、`PerpetualCheck(4)` では残り 2 回の再出現まで許容されるが、初回再到達モデルでは 1 回目の再到達で即座に終了する。
2. **ContractA の ply 0**: ContractA では $P_{\text{start}}$ の初回出現が記録されないため、$P_{\text{start}}$ への 1 回目の帰還（2 回目出現）は許容され、2 回目の帰還（3 回目出現）で初めて停止する。これは `PerpetualCheck(4)`（4 回出現）とも ContractB（2 回出現）とも異なる独自の契約である。
3. **非王手手を含む一般将棋**: 攻方が王手以外の指し手を選べる場合、2 回目出現は直ちに連続王手千日手（反則）にはならず、引き分け（千日手）または別手順への変化となるため同値性は成立しない。

---

## 6. 証明書変換時の健全性保存

### 定理 4（変換関数 $\tau$ の健全性保存条件）
エンジン $E_1$ の証明書 $C_1$ を外部形式（またはエンジン $E_2$ の形式）$C_2 = \tau(C_1)$ へ変換する際、以下の 4 条件をすべて満たす場合に限り健全性が保存される：
1. **規則ヘッダ不変**: `king_mode`, `history_contract`, `mudaai_mode`, `uchifuzume` を黙って変更・緩和しない（例：ContractA の証明を ContractB として出力しない）。
2. **意味論昇格の禁止**: 位置ゲームのみの `ProofDag` を履歴ゲームの `MateCertificate` へ無検査で昇格させない。有界不詰み（`BOUND_EXHAUSTED` / `REPETITION` 葉を含む）を無制限不詰み `NoMateCertificate` へ変換しない。
3. **経路依存ノードの展開保存**: `Dep(v) ≠ ∅` を持つノードが DAG 上で共有されている場合、変換先が `Dep(v)` を表現できないなら該当ノードを木展開（非共有化）すること。
4. **独立再検証の強制**: 変換後の $C_2$ は、受け手側エンジンの独立検証器で `initial_sfen` + `initial_history_moves` から TT 非依存で再検証し、`Valid` を得た場合のみ確定とする。

### 反例 4（不健全な変換）
- `ValueLowerBoundCertificate` で片方の経路のみ `REPETITION` 葉を使う共有ノードを、`path_dependent` 情報を落として `tsume.cert.v1` に変換し、検証器が `NodeId` 単体メモ化を行うと、履歴を持たない別経路からの到達を誤って `Valid` としてしまう。
