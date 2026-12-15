# Kagero-Tsume Phase 2 仕様書・段階的実装計画（PHASE2_SPEC — 改訂候補）

本書は、Phase 2（証明基盤の整備）のアーキテクチャ境界、探索と証明の分離、信頼基盤（TCB）、RT（`rust-tsume`）相互運用ゲートとの分離、および `2A`〜`2G` の段階的実装計画を定義する。

関連仕様書：
- 数学的証明モデル：`docs/PROOF_MODEL.md`
- 証明書型・シリアライズ仕様：`docs/CERTIFICATE_FORMAT.md`
- 検証・テスト計画：`docs/PHASE2_TEST_PLAN.md`

---

## 1. 基本原則と探索・証明の分離（`BLK-04`）

Phase 2 では Zero-Trust Solver アーキテクチャを採用し、**探索結果（`SolverOutcome`）**と**証明結果（`VerificationResult`）**を独立した状態として管理する。

| コンポーネント | 責務 | 参照を許可される状態 | 禁止事項 |
| --- | --- | --- | --- |
| **探索器 (`DfPnSolver`)** | 詰み・不詰み・有界手数の候補発見 | `TT`, `BoundedTT`, 優越判定, `hand_ge` 劣勢持駒カット, `pn/dn`, 段階合駒展開 | 未検証の探索結果を確定済み証明結果として外部公開すること |
| **証明書生成器 (`CertificateExtractor`)** | 探索記録から `kagero.cert.v1` 候補を構築 | 探索器の `TT` / `BoundedTT` / 盤面遷移 | **劣勢持駒ループカット（`hand_ge`）を `ExactBoardKey` 一致の `REPETITION` 葉へ変換すること（`ADV-06C` / `CNT-01`）** |
| **独立検証器 (`IndependentVerifier`)** | 証明書と初期局面・規則のみから数学的正当性を再検証 | `initial_sfen`, `initial_history_moves`, 規則セット, 証明書, `VerifyBudget` | 探索 TT・探索順序・優越・`pn/dn`・未検証フラグ（`path_dependent` 等）を信頼すること |

### `hand_ge` 劣勢持駒カットへの対処契約（`BLK-04`）
既存の `DfPnSolver` が行う `hand_ge(anc.black_hand, pos.hand[BLACK])` による探索上の閉路除去は、探索最適化として直ちに廃止する必要はない。ただし、証明の健全性を侵害しないよう、`hand_ge` カットに依存する証明候補については以下のいずれかのみを許可する：
1. **独立した健全な証明規則による認証**: `COR-02` 等を形式化した独立規則・専用検証器を導入して検証する（Phase 2 基本モデル $\mathcal{M}_0$ 外の将来拡張）。
2. **厳密探索による証明の再構築**: 抽出時に `hand_ge` カットを無効化した局所厳密探索（`ExactBoardKey` のみ）で該当部分木を再構築する。
3. **`UNKNOWN` への降格**: 再構築が予算超過または不能な場合、抽出失敗として証明結果を **`UNKNOWN`** へ降格し、決して `REPETITION` 葉として誤出力しない。

### 結果公開の契約（`BLK-01`, `BLK-06`）
- 公開される `MATE` は、`MateCertificate` または `ValueUpperBoundCertificate` が `IndependentVerifier` で `VALID` となった場合のみ確定とする。
- 公開される位置的最短手数確定（`strict_mate_exact`、$n$ 奇数）は、**`initial_history_moves == []`** の下でのみ許可し、上界（$\text{Mate}_{\le n}$）と下界（$n=1$ または `bound_plies = n - 2` の $\text{NoMate}_{\le n-2}$）の双方が `VALID` のときのみ確定とする（非空初期履歴時は `conditional_on_initial_history` として区別）。
- 公開される無制限 `NO_MATE` は、`initial_history_moves == []` かつ `NoMateCertificate`（閉じた位置不変戦略）が `VALID` の場合のみ確定とする。

---

## 2. 独立検証器の設計と信頼基盤（TCB）

### 2.1 独立検証器の保証事項（`BLK-05`, `BLK-06`）
1. **TT 非依存検証**: `DfPnSolver` および TT を一切参照せず、純粋関数 `verify_certificate(const Certificate&, const VerifyBudget&)` として実行可能。
2. **合法手の完全再生成と空虚真排除**: 各局面で `generate_checks` / `generate_evasions` を再生成し、`ATTACK_ALL` には `edges.size() >= 1` を強制して空集合による空虚真を排除する（王手なしは `NO_CHECKS` 専用処理）。
3. **ゼロトラスト構造・履歴・飽和算術検証**:
   - 全ノード到達可能性（`UNREACHABLE_NODE`）、全流入エッジの `ExactBoardKey` 一致（`STATE_MISMATCH`）。
   - 詰み DAG では `AncUnion(v) ∩ Reach(v) = ∅`（単一局面正規化＋空初期履歴時は線形 $O((|V|+|E|)|K|)$、一般 DAG は $O((|V|+|E|)(|V|+r)|K|)$ で予算超過時は `UNKNOWN`）。
   - 有界不詰み DAG では検証器自身がボトムアップで `Dep(v)` と `SatBound`（`Infinite | Finite(0..UINT32_MAX-1)`）を算出し、`path_dependent: false` 偽装・共有違反（`PATH_DEPENDENT_SHARING`）・境界不足（`BOUND_VIOLATION`）を拒否し、表現上限超過時は `UNKNOWN (VERIFY_BOUND_OVERFLOW)` を返す。
4. **3 値分離**: `VALID` / `INVALID`（証明義務違反） / `UNKNOWN`（未知形式 `UNSUPPORTED_FORMAT_VERSION`・非対応プロファイル `UNSUPPORTED_PROFILE`・未知規則 `UNSUPPORTED_PROOF_RULE`・予算超過 `VERIFY_*_LIMIT`・外部停止 `VERIFY_EXTERNAL_STOP`）を厳格分離する。

### 2.2 信頼基盤（TCB）のエンドツーエンド境界と共倒れ防止
従来の「共有 TCB は `Position` のみ」という表現を改め、**偽陽性 `VALID` を防ぐために正当性を信頼しなければならないエンドツーエンドの信頼境界（詳細は `docs/PHASE2_TCB.md`）**として TCB を定義する：
- **TCB 内（検証器側信頼境界）**:
  1. **共有盤面・将棋規則プリミティブ**: `Position`（盤面表現・`do_move`/`undo_move`・`in_check`・`generate_checks`・`generate_evasions`・打歩詰/二歩/行所のない駒判定）。
  2. **独立証明書検証器コア (`IndependentVerifier`)**: DAG 構造（到達可能性・非循環・ID 範囲）、分岐網羅性・重複排除、終端正当性、状態一致・共有禁止。
  3. **履歴・同値検証機構**: `initial_history_moves` 合法再生、`ExactBoardKey` 完全同値判定、`AncUnion`/`Reach`、`Dep(v)`、千日手規則（ContractA/B）。
  4. **構文解析・入力バリデータ**: 厳格 JSON スキーマ検証（未知フィールド拒否・評価順序固定）、`parse_sfen`、USI 指し手パーサ、ヘッダ整合検証。
  5. **算術・資源境界ガード**: `SatBound` 飽和算術（即 `VERIFY_BOUND_OVERFLOW` 遷移）、ノード／時間／メモリ／外部停止予算監視。
  6. **命題等価性ゲート（相互運用時）**: `tsume.cert.v1` 等から変換された場合でも変換前後で命題・規則が等価であることの確認。
- **TCB 外（信頼不要・バグがあっても TCB が `INVALID`/`UNKNOWN` で弾く層）**:
  `DfPnSolver`・TT / `BoundedTT`・`pn`/`dn`・優越判定・`hand_ge` 劣勢持駒カット・段階合駒展開・評価/並び替えヒューリスティック・`CertificateExtractor`。
- **3 層防御**: (1) TCB 境界のコード分離、(2) 素朴全疑似合法手フィルタとの単体差分テスト（Stage 2B 必須）、(3) 独立全幅オラクル（`225e241`）および RT（`c3ead9d`）との相互照合。

---

## 3. RT 相互運用状況と凍結ゲートの分離（`BLK-03`, `BLK-06`）

ローカルの RT（`/Users/ataka/rust-tsume/rust-tsume` @ `c3ead9d`）に対する `/tmp` プローブ実測（`docs/interop/DIFFERENTIAL_TEST_REPORT.md`）により、以下を確認した：
- **一致確認事項**: 単玉 `checking_moves` / `evasion_moves` / `is_uchifuzume` / `ProofDag` 上界 / `ExactMinimal`（`BASE-01`, `BASE-02`, `PH_MATE`, `TV-05`, `TV-06_dual`, `SOL-11_T06`）。
- **確認された差異**: RT `Board::from_sfen` は **`explicit`（残余駒補完なし）** であり、`remaining` 仕様の Kagero / GMN-02 とは `PH_NOMATE` や `TV-08` で結果が反転する（`BLK-03`）。また `ADV-06C` は RT で `UNKNOWN`（500k visits）となる。
- **未実測事項**: RT 既存公開 API には `ValueLowerBound` 独立外部証明書出力および非空 `initial_history_moves` 付き `ProofDag` 検証が存在しないため、これらは未実測。

> **凍結ゲートの分離方針**:
> 三者一致は一般的健全性の証明ではない。また、RT との完全な相互運用（`tsume.cert.v1` 外部アダプタや RT 側 `remaining` プロファイル統一）の完了は、**Kagero Phase 2 単独仕様の凍結条件と分離**する。Kagero Phase 2 単独仕様は `kagero.cert.v1` と独立検証器・TCB 検証の完結をもって凍結可能とし、`tsume.cert.v1` 相互運用は `2F` 以降／別ゲートとして管理する。

---

## 4. 段階的実装計画（`2A`〜`2G`）

| 段階 | 名称 | 主な実装内容 | 依存 | 実装前受入条件（AC） | 実装後検証 |
| :---: | --- | --- | :---: | --- | --- |
| **2A** | 型契約・`kagero.cert.v1` | `CertificateHeader` (`claim_scope` 含む), `ProofDag`, `SatBound`, `VerificationResult`（`INVALID`/`UNKNOWN` 分離）と JSON 往復 | 仕様 `APPROVE` | 警告 0 ビルド、全型境界値（`UINT32_MAX-1`）・プロファイル拒否（`explicit` → `UNKNOWN`）単体仕様定義 | `--self-test` 新規ユニットテスト、`-Wall -Wextra -Werror` |
| **2B** | 独立検証器＋TCB単体検証 | TT 非依存 `IndependentVerifier`（全 4 種、`SatBound`、非空 `ATTACK_ALL`、`AncUnion`/`Reach`、履歴契約 A/B、3 値分離）＋素朴全合法手差分 | 2A | 正常 4 種 `VALID`、敵対 47 件（`BASE-01`〜`04`, `ADV-01A`〜`11F`）全件 `INVALID`/`UNKNOWN` 一致、TCB 単体 100% 一致 | 敵対スイート全件＋予算中断 4 種＋ASan/UBSan |
| **2C** | 詰み証明書生成 | `DfPnSolver` → `CertificateExtractor` → `IndependentVerifier` 統合（抽出失敗時 `UNKNOWN` 降格） | 2B | 全詰みテストで `MateCertificate` / `ValueUpperBoundCertificate` が `VALID` | 既存 52 件 + 1T/4T + `formal-52` 上界検証 |
| **2D** | 有界不詰み・最短確定 | `ValueLowerBoundCertificate` 抽出（**`hand_ge` カット依存時は再構築または `UNKNOWN` 降格**）、上界＋下界双方 `VALID` かつ空初期履歴のみで `strict_mate_exact` | 2C | **`ADV-06C / CNT-01` 必須回帰通過**（`REPETITION` 誤変換ゼロ）、最短確定局面で上下界双方 `VALID` | `ADV-06C`, 3〜11 手詰スイート, 独立オラクル照合 |
| **2E** | 無制限不詰み証明 | `NoMateCertificate` 抽出（`BOUND_EXHAUSTED`/`REPETITION` 禁止、閉包位置不変戦略のみ、抽出不能時 `UNKNOWN`） | 2B | 不詰みスイート（`T02`, `T12`, `T13`, `T16` 等）で `VALID`、探索打ち切り時非生成 | 不詰みスイート＋改ざんテスト |
| **2F** | DAG 共有・永続化・外部検証 | `kagero.cert.v1` 入出力（`--export-cert`, `--verify-cert`）、（任意で `tsume.cert.v1` `core.v1` アダプタ；未対応時は `UNKNOWN`） | 2C, 2D, 2E | 別プロセス `--verify-cert` で TT ゼロ状態から 100% 一致、改ざん JSON 拒否 | CLI ラウンドトリップ、メモリ計測、`formal-52` 出力確認 |
| **2G** | 差分検証・攻撃的テスト・独立レビュー | 独立オラクル（`225e241`）＋RT（`c3ead9d`）相互照合、全敵対テスト、Sanitizer、`formal-52` 比較、別コンテキスト独立レビュー | 2F | 全必須テスト・Sanitizer PASS、攻撃的改ざん 100% 拒否、`formal-52` 判定退行 0、独立レビュー `APPROVE` | 全テスト＋ASan/UBSan/TSan＋ベンチマーク＋独立レビューゲート |
