# TASK-18：独立検査器自身の形式検証および TCB 分析報告書

- **作成日**: 2026-12-16
- **担当**: GMN-02（独立参照オラクル・監査トラック）
- **形式検証ファイル**: `oracle/formal/OracleVerifierSoundness.lean`
- **ツールチェーン**: `leanprover/lean4:v4.36.0`（`oracle/formal/lean-toolchain`）
- **検証結果**: **エラー 0 件・警告 0 件・`sorry` 0 件・独自公理 0 件**（外部ライブラリ非依存、純粋 Lean 4 コアで機械検証完了）

---

## 1. Python 独立検査器の信頼基盤（TCB）分析

独立検査器群（`cert_checker.py`, `nomate_normalizer.py`, `mudaai_sakui_oracle.py`）の信頼基盤（Trusted Computing Base: TCB）を層別に分解する：

| TCB 層 | コンポーネント | 検証手段 | 現状の保証水準 |
| --- | --- | --- | --- |
| **L1: 抽象証明検査論理** | 最短手数双対検査（`h-2` / `h-1` 偶奇）、位置不詰み縮約（Collapse Lemma）、非巡回 DAG 詰み検査、空履歴ルート `inferior_hand` 健全性 | **Lean 4 機械証明** (`OracleVerifierSoundness.lean`) | **`PROVEN`**（抽象モデル上） |
| **L2: 盤面・将棋規則実装** | `independent_shogi.py`（SFEN パーサ、王手生成、王手回避生成、打ち歩詰め・二歩・行き所のない駒） | C++ `tsume_oracle`・`python-shogi` 第三者実装との突合、敵対的テスト | **`EMPIRICALLY_VERIFIED`**（未形式検証） |
| **L3: シリアライズ・実行環境** | Python 3 ランタイム、`json` パーサ、OS プロセス実行 | 標準ライブラリ依存 | **TCB 残存（`UNPROVEN`）** |

**重要な境界宣言**:
本タスクの Lean 4 証明は **L1（抽象ゲーム `Game S` 上の証明検査アルゴリズムの健全性）** を機械検証したものであり、**Python 実装全体（L2/L3）の形式検証ではない**。抽象定理と実装の間のギャップ（将棋規則の正確性、JSON の完全パース、整数オーバーフロー防止等）は TCB として明示的に残存し、TASK-04・13・14・17 の差分テストおよび敵対的テストによって補完する。

---

## 2. Lean 4 機械検証済み定理一覧と実装対応

`oracle/formal/OracleVerifierSoundness.lean` において、以下の4定理群を `sorry` なしで証明した：

| 定理名（Lean 4） | 形式化された数学的命題 | 対応する実装箇所 | 認識論的分類 |
| --- | --- | --- | --- |
| `thm_shortest_dual_h_minus_1` | `WinWithin G t s h ∧ ¬WinWithin G t s (h-1) → ∀ k < h, ¬WinWithin G t s k` | `cert_checker.py` 最短保証検証（一般境界） | `PROVEN`（抽象） |
| `thm_shortest_dual_or_h_minus_2` | OR ルート奇数 `h ≥ 3` で `WinWithin .OR s h ∧ ¬WinWithin .OR s (h-2) → ∀ k < h, ¬WinWithin .OR s k` | `cert_checker.py` OR ルート `shorter_refutation` (`h-2`) 検証（TASK-14） | `PROVEN`（抽象） |
| `thm_shortest_dual_and_h_minus_2` | AND ルート偶数 `h ≥ 2` で `WinWithin .AND s h ∧ ¬WinWithin .AND s (h-2) → ∀ k < h, ¬WinWithin .AND s k` | `cert_checker.py` AND ルート `shorter_refutation` (`h-2`) 検証（TASK-14 `T20`） | `PROVEN`（抽象） |
| `thm_or_1_auto_shortest` | OR ルート `h = 1` は随伴反証なしで自動的に最短 | `cert_checker.py` `h = 1` 自明最短規則（TASK-14 `T21`） | `PROVEN`（抽象） |
| `thm_positional_nomate_sound` | `PositionalNoMateCert G InSet ∧ InSet t s → ∀ d, ¬WinWithin G t s d` | `nomate_normalizer.py` の `positional.nomate.v1` 独立検証器 | `PROVEN`（抽象） |
| `thm_collapse_tree_to_positional` | ルート閉じた有限 `HistNoMateTree G [] t₀ s₀` は有効な `PositionalNoMateCert` へ縮約でき、`∀ d, ¬WinWithin` を保存（Collapse Lemma） | `nomate_normalizer.py` の `oracle.cert.v1 → positional.nomate.v1` 変換（TASK-08） | `PROVEN`（抽象） |
| `thm_dag_mate_sound` | 順位関数 `rank` が全辺で真に減少する非巡回 `DagMateCert` の任意の節点 `v` は `WinWithin G (turn v) (state v) (rank v)` を満たす | DAG 詰み証明書検証論理（TASK-13 Stage 2B 適合性監査対象） | `PROVEN`（抽象） |
| `thm_hand_monotone_win` / `thm_inferior_hand_empty_root_sound` | 1手単調性 `HandMonotone G le` の仮定下で、空履歴ルートの最短詰み戦略は劣等持駒状態 `q ≼ rootS` を一切経由しない | TASK-15 `inferior_hand` 空履歴ルート健全性の抽象条件付き証明 | `PROVEN`（`HandMonotone` 仮定付き） |

---

## 3. 抽象定理と実装のギャップ（未証明事項の明示）

1. **9×9 将棋規則に対する `HandMonotone` 公理の未証明性 (`UNPROVEN`)**:
   - `thm_inferior_hand_empty_root_sound` は 1手単調性 `HandMonotone G le` を仮定している。
   - 9×9 将棋（単玉・双玉・`remaining`/`explicit`・打ち歩詰め境界）がこの仮定を満たすことは TASK-15 実験 A で **806/806 対・0 違反 (`EMPIRICALLY_VERIFIED`)** まで検証したが、将棋の具体規則全体に対する機械証明は未完了であるため、9×9 将棋一般健全性は **`UNPROVEN`** に留める（したがって `cert_checker.py` は `inferior_hand` を証明根拠として受理しない）。
2. **Python/C++ 実装コードの抽出・等価性検証の未実施 (`UNPROVEN`)**:
   - `cert_checker.py`、`nomate_normalizer.py`、`tsume_oracle.cpp` のコード自体が Lean 4 モデルと 1 対 1 に等価であることは機械証明されていない。
   - そのため、コードと仕様の整合は敵対的テスト（`cert_checker.py --test-adversarial` 21/21、`mudaai_sakui_oracle.py` 4/4、Stage 2B 変異体 30/35）によって実証的に担保する。

---

## 4. 再現手順

```bash
ELAN_HOME=/Users/ataka/.elan /Users/ataka/.elan/bin/lean oracle/formal/OracleVerifierSoundness.lean
```

終了コード `0`・出力空（エラー・警告なし）かつ `sorry` / `axiom` 出現数 0 件で検証完了する。
