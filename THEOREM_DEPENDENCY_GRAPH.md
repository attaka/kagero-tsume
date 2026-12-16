# 定理・定義・仮定・実装契約 依存関係図（THEOREM_DEPENDENCY_GRAPH）
## Kagero Phase 2 数学基盤（v4 / TASK-01〜TASK-11 全項目統合）

- **作成**: 独立数学研究担当（GMN-01）
- **対象**: `PHASE2_THEORY_REPORT.md` v4 および補遺報告書群の全識別子
- **分類凡例**:
  - `PROVEN`: 基本モデル $\mathcal{M}_0$ および明示された `PRE-*` 下で無条件に紙上証明済み
  - `CONDITIONAL`: 明示的追加仮定（`ASM-REP-01..04`, `EmptyInitHist`, `PosInjective`, `PRE-03a` 等）の下で証明済み
  - `DISPROVEN`: 厳密な反例により一般命題としては偽であることが証明済み
  - `UNPROVEN`: 証明も反例構成も未完了
  - `SOLVER-ASSUMPTION`: 数学的定理ではなくソルバ実装・TCB・外部互換規約

---

## 1. 全体依存関係 DAG（階層構造）

```text
[Layer 0: 公理・適用前提 (PRE / ASM)]
  PRE-01(整形式局面)   PRE-02a/b(単双玉)   PRE-03a/b(駒保存/盤外駒)
  PRE-04a/b(ルート手番) PRE-05(M_0: 無駄合なし・全合法手1手・有限性)
  PRE-06a/b/c(千日手規則)   ASM-REP-01..04(実戦4回千日手対応仮定)
  ASM-01(Position TCB)     ASM-02(ContractA 外部RT互換規約)
       │
       ▼
[Layer 1: 状態空間・ゲーム意味論定義 (DEF)]
  DEF-01(局面とExactBoardKey) ──► DEF-02(経路履歴空間 H) ──► DEF-03(終端・r回千日手)
       │                                                         │
       ▼                                                         ▼
  DEF-04(最小不動点 W_d: 位置ゲーム & 履歴ゲーム) ◄──────────────┘
       ├──► DEF-REP-01/02(単調作用素 Φ とアトラクタ階数 α(p))
       ├──► DEF-05(有界詰み/不詰み・探索打ち切り分離)
       ├──► DEF-06(持駒優越半順序 ⪯)
       ├──► DEF-07(無制限不詰み戦略グラフ)
       ├──► DEF-08(Mate / UB DAG) / DEF-09a/b(NoMate_<=D DAG) / DEF-10(最短詰み対)
       ├──► DEF-DAG-01(ExtDisjoint / InternalPathSimple / NodeAcyclic / PosInjective / PosRanked)
       └──► DEF-11(tsume.cert.v1 表現非依存 6述語意味論)
       │
       ▼
[Layer 2: 基礎補題 (LEM)]
  DEF-04, DEF-REP-02 ──► LEM-01 / LEM-REP-01 (記憶不要決定性・α(p)厳密単調減少・単純経路) [PROVEN]
  DEF-06, PRE-05     ──► LEM-02 (合法手集合の優越保存・打ち歩詰め盤面依存性)               [PROVEN]
  DEF-01, PRE-04a    ──► LEM-03 (手番パリティ不変量: 攻方番=奇数 / 玉方番=偶数)             [PROVEN]
  DEF-DAG-01         ──► LEM-DAG-01 (PosInjective∧NodeAcyclic ⇒ PosRanked ⇒ InternalPathSimple) [PROVEN]
       │
       ▼
[Layer 3: 主定理・反例定理・系 (THM / COR)]
  (A) 千日手・ルート同値・途中再利用系:
    DEF-03, LEM-REP-01 ──► THM-REP-01 (経路単位生存集合の厳密真包含)                     [PROVEN]
    LEM-REP-01, PRE-05 ──► THM-02 / THM-REP-02 (空初期履歴ルート同値: 勝敗+最短手数)     [CONDITIONAL: EmptyInitHist]
    THM-REP-02, ASM-REP-01..04 ──► COR-REP-01 (実戦4回千日手とのルート同値)              [CONDITIONAL: ASM-REP-01..04]
    DEF-02..04         ──► THM-01 (履歴付きMATE経路依存反例: 独立性は偽)                 [DISPROVEN(独立性) / PROVEN(反例)]
    LEM-01, DEF-04     ──► THM-03 (途中節点証明再利用条件 1〜4)                          [CONDITIONAL(各条件)]
    THM-03             ──► COR-01 (ProofDag共有の非対称性)                               [PROVEN]

  (B) DAG検証・計算量系:
    DEF-DAG-01         ──► THM-DAG-01 (ExtDisjoint∧NodeAcyclic のみでの線形検証は不健全)  [DISPROVEN(健全性) / PROVEN(反例)]
    LEM-DAG-01         ──► THM-DAG-02 (ContractB: ExtDisjoint∧NodeAcyclic∧PosInjective) [CONDITIONAL: PosInjective]
    LEM-DAG-01         ──► THM-DAG-03 (ContractA: P_start除外の線形検証条件)             [CONDITIONAL: PosInjective]
    LEM-DAG-01         ──► THM-DAG-04 (PosRanked による非単射DAGの線形検証)              [CONDITIONAL: PosRanked]

  (C) 有界探索・持駒優越系:
    DEF-04, DEF-05     ──► THM-04 (純粋有界探索の経路独立性とTT健全性)                   [CONDITIONAL: 千日手カットなし]
    LEM-02, DEF-04     ──► THM-05 (位置ゲームの持駒優越単調性)                           [PROVEN]
    DEF-03, DEF-06     ──► THM-06 (厳密一致千日手履歴ゲームでの優越単調性破綻)           [DISPROVEN(単調性) / PROVEN(反例)]
    THM-02, THM-05     ──► THM-07 (履歴ゲーム優越単調性回復の2十分条件)                  [CONDITIONAL: 空履歴 or PRE-06c]
    LEM-01, THM-05     ──► COR-02 (劣後ループ枝刈りのルート健全性)                       [CONDITIONAL: 空履歴 + PRE-03a]

  (D) 証明書健全性・完全性・共通プロトコル系:
    LEM-01, DEF-07     ──► THM-08 (無制限不詰み戦略グラフの健全性・完全性)               [PROVEN]
    LEM-01, DEF-08     ──► THM-09 (Mate / Mate_<=U DAG の健全性・完全性)                 [PROVEN(健全) / CONDITIONAL(完全:空履歴)]
    DEF-09a, THM-03    ──► THM-10 (純粋 NoMate_<=D DAG の健全性・完全性)                 [PROVEN]
    DEF-09b, THM-03    ──► THM-11 (千日手葉付き NoMate_<=D の健全性・昇格制限)           [CONDITIONAL: Dep条件 / 昇格は空履歴]
    THM-02,09,10,LEM-03──► THM-12 (最短詰み手数確定定理)                                 [CONDITIONAL: PRE-04a + EmptyInitHist]
    DEF-11, LEM-03     ──► THM-CERT-01 (BoundedNoMate(d) ⇔ LowerBound(d+1) とパリティ)   [PROVEN]
    THM-01,02,03,11    ──► THM-CERT-02 (位置–履歴間の一方向含意と昇格禁止)               [PROVEN]
       │
       ▼
[Layer 4: 機械判定契約・アルゴリズム・拒絶テスト (CNT / ALG / REJ)]
  CNT-01..08, CNT-CERT-01..04, M1..M8, N1..N6, L1..L6
  ALG-01(VerifyNoMate), ALG-DAG-01(Bitset+RefCount AncUnion)
  REJ-01..16 (検証器拒絶テスト)
```

---

## 2. 全定理・補題・系の分類一覧と証明根拠

| ID | 名称 | 分類 | 直接依存ノード | 証明根拠 / 検証状態 |
|---|---|---|---|---|
| `LEM-01` (`LEM-REP-01`) | 位置ゲーム記憶不要決定性・$\alpha$厳密減少 | `PROVEN` | `PRE-01`, `PRE-05`, `DEF-04`, `DEF-REP-02` | 最小不動点帰納法（紙上証明＋Python有限モデル確認） |
| `LEM-02` | 合法手集合の優越保存 | `PROVEN` | `PRE-01`, `PRE-05`, `DEF-06` | 打ち歩詰め盤面独立性のケース分析（紙上証明） |
| `LEM-03` | 手番パリティ不変量 | `PROVEN` | `PRE-01`, `PRE-04`, `DEF-03` | 二部グラフ手番交代帰納法（紙上証明） |
| `LEM-DAG-01` | 単射性・ランク性・単純経路の含意鎖 | `PROVEN` | `DEF-DAG-01` | トポロジカル順序構成（紙上証明） |
| `THM-REP-01` | 経路単位生存集合の厳密真包含 | `PROVEN` | `DEF-03`, `LEM-REP-01` | 分離経路構成（紙上証明） |
| `THM-02` (`THM-REP-02`) | 空初期履歴ルート同値（勝敗＋最短手数） | `CONDITIONAL` | `PRE-01`, `PRE-05`, `LEM-REP-01`, `EmptyInitHist` | 勝敗・手数分離帰納法（紙上証明；Lean骨格作成） |
| `COR-REP-01` | 実戦4回千日手とのルート同値 | `CONDITIONAL` | `THM-REP-02`, `ASM-REP-01..04` | `THM-REP-02` ($r=4$) への帰着（紙上証明） |
| `THM-01` | 履歴付き `MATE` 経路独立性の否定 | `DISPROVEN` (独立性) / `PROVEN` (反例) | `DEF-02..04` | `CE-ABS-01`（一般グラフ）, `CE-SHOGI-01`（2起点9×9実将棋、独立オラクル検証済） |
| `OPEN-01` (単一共通ルート) | 単一共通ルート 9×9 実将棋 `THM-01` 反例 | `UNPROVEN` | `THM-01`, `PRE-01`, `PRE-05` | 2起点コアは `PROVEN`、単一共通ルート前段は未構成 |
| `THM-03` | 途中節点での証明再利用条件 (1)〜(4) | `CONDITIONAL` | `LEM-01`, `DEF-04`, `THM-02` | 経路結合と出現回数評価（紙上証明） |
| `COR-01` | ProofDag 共有非対称性 | `PROVEN` | `THM-03` | `THM-03` の直接系 |
| `THM-DAG-01` | `ExtDisjoint∧NodeAcyclic` 線形検証の不健全性 | `DISPROVEN` (健全性) / `PROVEN` (反例) | `DEF-DAG-01` | `CE-DAG-01`（独立オラクル検証済） |
| `THM-DAG-02` | `ContractB` 線形検証定理（`PosInjective` 付） | `CONDITIONAL` | `LEM-DAG-01`, `PosInjective` | `LEM-DAG-01` + `ExtDisjoint`（紙上証明） |
| `THM-DAG-03` | `ContractA` 線形検証定理 | `CONDITIONAL` | `LEM-DAG-01`, `PosInjective` | $P_{\mathrm{start}}$ 出現回数制約（紙上証明） |
| `THM-DAG-04` | `PosRanked` による非単射DAG線形検証 | `CONDITIONAL` | `LEM-DAG-01`, `PosRanked` | ランク厳密増加性（紙上証明） |
| `THM-04` | 純粋有界探索の経路独立性とTT健全性 | `CONDITIONAL` | `DEF-04`, `DEF-05`, 千日手カットなし | 残余深さ帰納法（紙上証明） |
| `THM-05` | 位置ゲームの持駒優越単調性 | `PROVEN` | `LEM-02`, `DEF-04`, `PRE-05` | $W_d^{\mathrm{pos}}$ 帰納法（紙上証明） |
| `THM-06` | 厳密千日手履歴ゲームでの優越単調性破綻 | `DISPROVEN` (単調性) / `PROVEN` (反例) | `DEF-03`, `DEF-06` | 抽象反例 `PROVEN`、9×9コア対 `CE-SHOGI-02` 検証済、単一共通プレフィックスは `UNPROVEN` |
| `THM-07` | 履歴ゲーム優越単調性回復の2十分条件 | `CONDITIONAL` | `THM-02`, `THM-05`, `PRE-06c` | (1)ルート同値、(2)推移律帰納法（紙上証明） |
| `COR-02` | 劣後ループ枝刈りのルート健全性 | `CONDITIONAL` | `LEM-01`, `THM-05`, `EmptyInitHist`, `PRE-03a` | $\alpha(p)$ 厳密減少との矛盾背理法（紙上証明） |
| `THM-08` | 無制限不詰み戦略グラフの健全性・完全性 | `PROVEN` | `LEM-01`, `DEF-07` | 距離帰納法（健全）＋ $\tau^*$ 構成（完全） |
| `THM-09` | `Mate` / `Mate_<=U` DAG の健全性・完全性 | `PROVEN` (健全) / `CONDITIONAL` (完全:空履歴) | `LEM-01`, `DEF-08` | トポロジカル逆順帰納法＋ $\sigma^*$ 構成 |
| `THM-10` | 純粋 `NoMate_<=D` DAG の健全性・完全性 | `PROVEN` | `DEF-09a`, `THM-03`(3) | トポロジカル逆順帰納法＋残余深さ展開 |
| `THM-11` | 千日手葉付き `NoMate_<=D` の健全性 | `CONDITIONAL` | `DEF-09b`, `THM-03`(4) | `Dep(v)` 包含検査（位置昇格は空履歴限定） |
| `THM-12` | 最短詰み手数確定定理 | `CONDITIONAL` | `THM-02`, `THM-09`, `THM-10`, `LEM-03`, `PRE-04a` | 上下界＋奇数パリティ（紙上証明） |
| `THM-CERT-01` | `BoundedNoMate(d) ⇔ LowerBound(d+1)` とパリティ | `PROVEN` | `DEF-11`, `LEM-03` | 離散整数境界＋手番パリティ（紙上証明） |
| `THM-CERT-02` | `tsume.cert.v1` 位置–履歴間の一方向含意 | `PROVEN` | `THM-01`, `THM-02`, `THM-03`, `THM-11` | `THM-01..03` の統合（紙上証明） |
