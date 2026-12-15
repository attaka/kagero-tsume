# TASK-30：RT / KT / `tsume-lab` 共通数学基盤と研究ロードマップ

- **作成日**: 2026-12-15
- **担当**: GMN-01（独立数学研究・監査責任者）
- **対象**: `rust-tsume`（RT）、`kagero-tsume`（KT）、`tsume-lab` の3者間における共通数学基盤、資産分類、未証明ギャップ一覧、および Phase 3+ 優先順位

---

## 1. 共通数学基盤と実装責務境界

| 層 | 共通仕様・責任主体 | 具体的内容 |
| --- | --- | --- |
| **共通数学意味論・仕様層** | **3者共通**（`GMN-01` 理論監査 + `tsume-lab` 仕様統合） | 経路履歴付き状態空間（`ContractB`/`A`）、AND/OR ゲーム最小不動点、$\text{NoMate}_{\le d}$ 下界意味論、価格付き無駄合意味論（`PriceWins`）、Layer 0〜2 階層分離 |
| **共通外部証明書・適合テスト層** | **3者共通**（`tsume.cert.v1` + `tsume_oracle`） | `core.v1`（`mate`, `value_upper_bound`, `value_lower_bound`, `no_mate`）、`tsume_oracle` による全合法手・境界ケース適合スイート（`BOUNDARY-SB-01/02` 等） |
| **KT（`kagero-tsume`）実装層** | **KT 担当** | C++ 探索エンジン、Phase 2 証明書生成、Stage 2B ゼロトラスト検証器（`verifier.cpp`）、M2 並列・省メモリ最適化、作意導出実装 |
| **RT（`rust-tsume`）実装層** | **RT 担当** | Rust 探索エンジン、`ProofDag` / `DisproofCertificate`、`REQ-002` 無駄合理論と `S5` ガード、および `INT-GAP-01`（先行ゼロ持駒バグ・合法性 API 接続・`value_lower_bound` DAG 抽出）の解消 |
| **`tsume-lab` 統合ベンチ層** | **`tsume-lab` 担当** | 看寿賞 KIF 等のベンチマーク実行基盤、RT/KT 出力の `tsume.cert.v1` 相互検証ハーネス、Layer 2 作意・余詰比較評価 |

---

## 2. 再利用可能な RT 資産 vs KT 固有作業の分類

### 2.1 RT から再利用・共通化可能な資産
1. **`REQ-002` 価格付き無駄合モデル（`Req002P0.lean`, `Req002CapturePrice.lean`）**:
   KT 側の `formal/KageroPhase2.lean`（`MudaaiTheory` / `MudaaiComposition`）と同一の価格付き意味論に基づいており、無駄合判定・証明書設計（TASK-27/28）の共通基盤としてそのまま接続可能。
2. **`S5` 経路単調性ガード（`S5_FUTILE_GUARD_DESIGN.md`）**:
   `thm_23_s5_path_monotone_subset` により Lean 4 で証明された「履歴部分集合 $P_{\text{now}} \subseteq P_{\text{proof}}$ による再利用条件」は、KT の履歴付き TT 再利用にも直結する。
3. **`ProofDag` / `DisproofCertificate` 構造**:
   `CERTIFICATE_SPEC.md` §4 の通り、`mate` / `value_upper_bound` / `no_mate` については `tsume.cert.v1` と高い構造互換性を持つ。

### 2.2 KT 固有として維持・推進すべき作業
1. **Stage 2B〜2G ゼロトラスト検証器と `SatBound` 境界実装**:
   `verifier.cpp` で先行実装された案1（`BOUND_EXHAUSTED` の `¬IsMated` 検査 + `Finite(0)` + `>= Finite(d)`）および `AncUnion` / `Dep(v)` 検査は、RT 側に先駆けて `value_lower_bound` の完全な DAG 検証器を提供する KT 固有の強み。
2. **並列探索（`PAR-01..06`）における履歴・証明書マージとメモリ予算管理**。
3. **作意導出（`--sakui-mode`）および Stage 2 最小化アルゴリズム**。

---

## 3. 抽象 Lean 定理と 9×9 実将棋 / C++ / Rust 実装の未証明ギャップ一覧

以下は、現時点で Lean 4.36.0 による機械検証が完了している**抽象モデル（`Game Pos`）上の定理**と、**9×9 実将棋ルールおよび C++/Rust 実装**との間に残存する未証明ギャップである（既証明事項と厳密に区別する）。

| ID | 未証明ギャップの内容 | 現状の根拠・代替手段 | 影響範囲 |
| --- | --- | --- | --- |
| **G-01** | **抽象 `Game Pos` と 9×9 実将棋規則の同型性未証明**: 二歩・打ち歩詰め・行き所のない駒・王手放置禁止・4回千日手規則を実装した `ExactBoardKey` / `generate_legal_checks` の正当性は Lean 上で形式化されていない。 | `tsume_oracle` との差分テスト・変異テスト（27/27 検出等）による経験的検証 | Layer 0 全体 |
| **G-02** | **単一共通起点 9×9 実将棋 GHI 反例（`OPEN-01`）と単一共通プレフィックス反例（`THM-06`）**: 抽象 6 節点ゲームでは証明済み（`thm_01_path1_wins` / `path2_loses`）だが、9×9 実将棋の合法局面列からの実例構築は未完了。 | 有界探索で未発見（未発見＝非存在の証明ではない） | 経路独立 TT 再利用の限界境界 |
| **G-03** | **RT 持駒包絡の多項式変換と `ProofDag` 共有条件**: 持駒優越単調性（`thm_05_hand_dominance_pos`）は位置ゲーム上でのみ証明済みであり、履歴付きゲーム・無駄合縮約との結合および多項式変換は未証明。 | 将来研究として分離維持 | 持駒優越 TT・証明書圧縮 |
| **G-04** | **無制限不詰み閉位置戦略正規化器**: `no_mate` 証明書の閉位置戦略正規化器（ループ許容型検証の完全な独立実装・健全性接続）は未整備。 | `verifier.cpp` では `NO_MATE` 構造検査を実施済み（`IsClosedDefenderSet` との形式的洗練が未了） | `no_mate` 相互運用 |
| **G-05** | **RT 側 `value_lower_bound` DAG 抽出未実装（`CERTIFICATE_SPEC.md` §4）**: RT は `LengthBounds.lower` スカラ値のみ保持しており、`tsume.cert.v1` の `value_lower_bound` DAG 生成が未確認。 | ゲート B（Phase 2F+）として分離 | RT ↔ KT 相互検証 |
| **G-06** | **C++ / Rust 実装と Lean 4 モデル間の形式的洗練（Refinement）**: `verifier.cpp` や `mudaai.rs` の整数境界・ハッシュ・メモリ操作が抽象モデルを忠実に洗練していることの機械証明は未実施。 | 単体テスト・境界ケース（`BOUNDARY-SB-01/02`） | TCB 全体の形式的保証 |

---

## 4. Phase 3+ 研究の優先順位付け

1. **P0（最優先・ゲート B 解除条件）**:
   - **G-05 / `INT-GAP-01` 解消支援**: `tsume.cert.v1` 相互運用のための RT 側 `value_lower_bound` 抽出仕様と SFEN/合法性契約の統一。
   - **G-04 完了**: 無制限不詰み証明書（`no_mate`）の独立検証器・閉戦略検証の最終監査（Stage 2C/2D）。
2. **P1（Phase 3 無駄合・作意機能の中核）**:
   - **TASK-28 `mudaai.v1` 拡張証明書のプロトタイプ検証**: `thm_27_global_value_preservation` / `thm_27_seq_composition` に基づく `futility_witness` 検査器の実装と `simGame` 型反例の拒否テスト。
   - **TASK-29 Layer 2 作意・無余詰バンドルの標準化**: `tsume-lab` 看寿賞ベンチマークを用いた途中余詰検出・集合値意味論の評価。
3. **P2（長期基礎研究）**:
   - **G-02（`OPEN-01` / `THM-06` 9×9 実将棋反例探索）**: 構成的探索による実将棋での GHI 実例の解明。
   - **G-01 / G-03**: 9×9 将棋合法手生成・持駒包絡の Lean 4 形式化拡張。
