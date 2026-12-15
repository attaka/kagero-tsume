# TASK-25: Phase 2〜4 数学研究成果統合と実装ロードマップ

- **作成担当**: GMN-01
- **統合対象**: TASK-21（`SatBound` 裁定）、TASK-22（Stage 2A〜2G 監査計画）、TASK-23（無駄合判別基盤）、TASK-24（作意手順導出基盤）
- **適用対象**: KT (`kagero-tsume`) / RT (`rust-tsume`) / `tsume-lab`

---

## 1. 定理・仮定・反例・未解決問題の統合サマリー

| 領域 | 確立された定理・成果（Lean 4 / 数学証明） | 必須仮定・境界条件 | 構成された反例 | 未解決問題（将来研究） |
|---|---|---|---|---|
| **`SatBound` 閾値（TASK-21）** | `thm_17_guarded_lb_root_soundness`, `thm_17_unguarded_lb_root_requires_d_plus_1` | `BOUND_EXHAUSTED` で `turn == DEF ⇒ Legal_def ≠ ∅` 必須（案 1） | `mate1Game`, `BOUNDARY-SB-01`, `BOUNDARY-SB-02` | —（裁定案 1 で確定可能） |
| **無駄合判別（TASK-23）** | `thm_23_price_wins_mono`, `thm_23_local_preservation_iff`, `thm_23_s5_path_monotone_subset` | 打ち合・非移動合・`P_now ⊆ P_proof` ガード・予算内完了 | `simGame`（同時縮約非保存）、移動合・逆王手合・打歩詰誘発合・品切れ | 移動合の一般書き換え変換、RT `mate_modulo` と REQ-002 定義の外延一致証明 |
| **作意導出（TASK-24）** | 3 層階層意味論（$\mathcal{M}_0 \to D_{\mathrm{nominal}} \to \Pi_{\mathrm{sakui}}$） | 無余詰証明・非変長・最小駒余りの辞書式順序 | 非限定・同手数余詰による非一意性 | 美学的非限定タイブレークの形式化 |
| **Phase 2 残課題（継続管理）** | `root_equiv_empty`, `thm_08_nomate_soundness`, `thm_05_hand_dominance_pos` | `ContractB` + 空初期履歴 + `PosInjective` | `ceGame`（THM-01）、`thm_dag_01_counterexample` | 単一共通ルート 9×9 GHI 反例（`OPEN-01`）、RT 持駒包絡の多項式変換、`M0` 完全形式化 |

---

## 2. システム別適用可能性と実装ロードマップ

### 2.1 KT（`kagero-tsume`）
- **Phase 2（進行中・凍結仕様 `b4d88dc` 準拠）**:
  - Stage 2B/2D 監査にて `BOUND_EXHAUSTED` 非詰み検査（`BOUNDARY-SB-01`/`02`）を P0 ゲートとして確定適用。
  - Stage 2A〜2G を順次独立監査し、`ProofDag` 検証器を完成させる。
- **Phase 3（無駄合・作意対応）**:
  - `mudaai_mode` 拡張プロファイルを追加し、TASK-23 の 5 種例外（特に移動合・逆王手合・打歩詰誘発合）を拒絶／分離する `ProofDag` 拡張を設計。

### 2.2 RT（`rust-tsume`）
- **短期**:
  - `S5_FUTILE_GUARD_DESIGN.md` の `futile_cache` ガード（`thm_23_s5_path_monotone_subset` で形式証明済み）を維持しつつ、`mate_memo` の経路依存性についても同等の包含検査または分離を検討。
- **中期**:
  - `SEMANTICS.md` §4.2（REQ-002 基準値保存対）と `src/mudaai.rs`（`mate_modulo_ctl`）の乖離を解消し、`tsume.cert.v1` 出力時に TASK-24 の「主手順＋下界＋無余詰」3 点セット証明書を出力可能にする。

### 2.3 `tsume-lab`（統合検証基盤）
- **Phase 2 連携**: `kagero.cert.v1` / `tsume.cert.v1` の相互変換アダプタと独立検証ハーネスに `BOUNDARY-SB-01`/`02` を組み込み、KT/RT 双方の境界回帰を自動検知する。
- **Phase 3 連携**: Look-up / ベンチマークコーパス（看寿賞等）に対し、Layer 0（$D_{\mathrm{strict}}$）・Layer 1（$D_{\mathrm{nominal}}$）・Layer 2（作意・余詰・変化長）の 3 層メトリクスを分離記録する評価パイプラインを構築する。
