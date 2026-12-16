# Kagero-Tsume Phase 2 独立研究成果 統合監査報告書（PHASE2_INTEGRATED_REVIEW）

- **作成担当**: GMN-00（主任開発・仕様管理・統合管理）
- **監査対象成果物**:
  - **GMN-00（主任仕様候補）**: `docs/PROOF_MODEL.md`, `docs/CERTIFICATE_FORMAT.md`, `docs/PHASE2_SPEC.md`, `docs/PHASE2_TEST_PLAN.md`（`fd196e2`）、`docs/interop/*`（`f4f1691`）
  - **GMN-01（独立数学研究）**: `PHASE2_THEORY_REPORT.md`（`PRE-01`〜`06`, `DEF-01`〜`10`, `LEM-01`〜`02`, `THM-01`〜`12`, `COR-01`〜`02`, `CNT-01`〜`08`, `REJ-01`〜`16`, `GAP-01`〜`09`）
  - **GMN-02（独立参照オラクル）**: `/Users/ataka/kagero-tsume-oracle/oracle/`（`feat/independent-oracle` @ `225e241`、`O01`〜`O14`, キュレーション 32 件, 網羅 242 件, 差分 99×4=396 実行）
  - **GMN-03（RT 互換性調査）**: `/Users/ataka/gmn03_interop/`（`TSUME_CERT_SEMANTICS.md`, `TSUME_CERT_CONVERSION.md`, `TSUME_CERT_PROTOCOL.md`, `INTEROP_TEST_VECTORS.md`, `tsume.cert.v1.schema.json`, `TV-01`〜`TV-14`、対 RT `c3ead9d` / `17ade61`）
  - **GMN-04（反例探索・敵対的テスト）**: `docs/PHASE2_ADVERSARIAL_TESTS.md` + `docs/phase2_adversarial_dataset/`（正常系 4 件 `BASE-01`〜`04` ＋ 敵対的反例 40 件 `ADV-01A`〜`11E` ＋ 探索器シナリオ 12 件 `SOL-01`〜`12`）
- **基準点維持**: Kagero `main`（`f986517`）・仕様候補（`fd196e2`）・RT（`c3ead9d`）の本体コードは未変更。

---

## 1. 監査総括と認識論的区分（多数決禁止）

全 5 系統の成果物を突合監査した結果、**Zero-Trust 独立検証器アーキテクチャの根幹には破綻がない**一方、**履歴意味論の境界（非空初期履歴・ContractA・劣勢持駒カット）・双玉残余駒規約・飽和算術・外部変換仮説**に関して、Phase 2 仕様凍結前に解消すべき **6 件の凍結阻害要因（`BLK-01`〜`BLK-06`）** を特定した。

以下に、全主張を 6 つの認識論的カテゴリへ厳格に分離する。

### 1.1 数学的に証明済みの事項（`[PROVEN]`）
- **位置ゲームの記憶不要決定性と単純戦略存在**（`LEM-01`）
- **空初期履歴下でのルート同値性**（`THM-02`: $\mathcal{G}_{\mathrm{pos}}$ と $\mathcal{G}_{\mathrm{hist}}^{(r)}$ は $L^*$ が一致）
- **途中節点での証明再利用条件**（`THM-03`, `COR-01`: 位置 `NoMate` と千日手葉なし `LB(D)` は無条件再利用可；`Mate` / `UB` は $\mathrm{Anc}(\rho) \cap \mathrm{Reach}(\Pi_p) = \emptyset$ 必須；千日手葉付き `LB(D)` は $\mathrm{Dep} \subseteq \mathrm{Anc}(\rho')$ または `in-degree <= 1` 必須）
- **純粋有界探索の経路独立性**（`THM-04`: 千日手枝刈りなしなら経路非依存）
- **位置ゲームでの持駒優越単調性**（`LEM-02`, `THM-05`: 無駄合なし基本モデル $\mathcal{M}_0$ で成立）
- **履歴付きゲームでの劣後ループ枝刈りのルート健全性**（`COR-02`: 駒保存則 `PRE-03a` かつ空初期履歴下で成立）
- **閉じた位置不変戦略グラフによる無制限 `NoMate` の健全性・完全性**（`THM-08`, `ALG-01`）
- **詰み DAG・純粋下界 DAG・最短手数確定（$n=1$ または $\text{Mate}_{\le n} \land \text{NoMate}_{\le n-2}$）の健全性・完全性**（`THM-09`, `THM-10`, `THM-12`）
- **`AncUnion` による固定 DAG 内の全経路無反復検証の必要十分性**（$\forall v.\; \mathrm{AncUnion}(v) \cap \mathrm{Reach}(v) = \emptyset \iff \forall u.\; \lambda(u) \notin \mathrm{AncUnion}(u)$）

### 1.2 実装によって確認済みの事項（`[IMPL-VERIFIED]`）
- **RT の 2 系統検証器の挙動差**: `proof.rs`（位置ゲーム）と `proof_history.rs`（`ContractA` / `ContractB`）が別実装として稼働し、迂回ループで差異が出ることが実験確認済み（`c3ead9d`）。
- **Kagero の 4 系統探索器の現行挙動**（`f986517`）: `--self-test` 52/52 PASS、ASan/UBSan/TSan PASS、`T42` 100/100 決定的 PASS。ただし `mid()` で `hand_ge(anc.black_hand, pos.hand[BLACK])` による劣勢持駒ループカットを実行（`SOL-04`, `ADV-06C`）、`T06` の 1T/4T で異なる詰み証人（`surplus=YES` vs `NO`）を選択（`SOL-11`）。
- **独立オラクル `tsume_oracle` の稼働**（`225e241`）: ASan/UBSan 含む `O01`〜`O14` 全 PASS。

### 1.3 有限のテスト範囲で確認済みの事項（`[TEST-BOUNDED]`）
- GMN-02 キュレーション 32/32 PASS、3×3 隅小規模 242 局面（`d=1,3`）PV 84/84 PASS・境界違反 0 件。
- Kagero `f986517` vs `tsume_oracle` 差分テスト 99 局面×4 モード＝396 実行で判定不一致 0 件（ただし小規模・劣勢ループ非発火コーパス中心）。
- GMN-04 敵対的データセット 44 件（`BASE-01`〜`04`, `ADV-01A`〜`11E`）の Python 独立検証器上での事前検証。

### 1.4 未証明の仮説（`[UNPROVEN]`）
- **H-1（9×9 実盤面での `THM-01` 具体 SFEN）**: 一般グラフでは反例証明済みだが、9×9 詰将棋規則 $\mathcal{M}_0$ での具体 SFEN 構成は未完了（`OPEN-01`）。
- **H-2（RT ⇔ Kagero 合法手集合の完全一致）**: 境界局面（ピン打ち歩詰め・遠隔合駒・双玉逆王手）を含む RT `c3ead9d` との直接全件差分検証は未実施（`INTEROP-01`）。
- **H-3（`tsume.cert.v1` 双方向変換可能性）**: 特に RT の持駒包絡下界（`PositionalDefenderStrategy`）と Kagero の非巡回 DAG（`ValueLowerBoundCertificate`）間の一般的・予算内変換可能性は未証明（RT→Kagero は最悪指数増大、Kagero `REPETITION` 葉→RT は理論的変換不能）。

### 1.5 具体的反例が存在する事項（`[DISPROVEN / COUNTEREXAMPLE]`）
- **途中節点 `MATE` の経路独立性**: `THM-01`（一般グラフ反例）により偽。
- **厳密一致千日手下での持駒優越単調性**: `THM-06` により一般には偽。
- **位置ゲーム上界＝履歴ゲーム上界**: `proof_history.rs` の 4 手迂回＋5 手詰（`CE-01`）により偽。
- **`ContractA`＝`ContractB`**: `ADV-05A`, `ADV-06A`, `TV-09` により非同値。
- **劣勢持駒ループカット＝厳密 `REPETITION`**: `ADV-06C`（`7k1/9/9/8R/9/9/9/9/9 b G 1`）により不一致。
- **不使用持駒を無視した証明駒・反証駒流用**: `ADV-07A`, `ADV-07B`（`SFEN_PH_MATE` vs `SFEN_PH_NOMATE`）により不健全。

### 1.6 仕様間で矛盾・ギャップがある事項（`[CONFLICT]`）
- `GAP-01`（`PROOF_MODEL.md` §4）: 非空初期履歴下での最短確定を位置的 $L^*$ と混同し得る記載。
- `GAP-02`（`PROOF_MODEL.md` §1.2）: `ContractA` まで `PerpetualCheck(4)` 同値に含めてしまっている記載。
- `GAP-03`（`PROOF_MODEL.md` §1.1 vs `kagero_tsume.cpp` vs RT）: 双玉時の残余駒扱い（`remaining` vs `explicit`）が曖昧。
- `GAP-04`（`PROOF_MODEL.md` §5.2）: `Reach(v)` 構築の $O(|V|^2)$ コストと `AncUnion` による $O(|V|)$ 簡約の未反映。
- `G-4`（`CERTIFICATE_FORMAT.md` §2.4）: `proven_lb` の `UINT32_MAX` 飽和算術および `ATTACK_ALL` 非空保証の明記不足（`ADV-08D`, `ADV-03C`）。
- `kagero.cert.v1` vs `tsume.cert.v1`: 単一フォーマットと 3 層分離フォーマットの責務境界の明確化が必要。

---

## 2. 履歴意味論の再監査（凍結阻害候補 7 項目の検証結果）

| # | 監査項目 | 結論と根拠 | 凍結への影響 |
| :---: | --- | --- | --- |
| **1** | **`ContractB ⇒ ContractA` の成立条件** | 詰み証明（`Mate` / `UpperBound`）では $\mathrm{Rec}_A(\pi) \subseteq \mathrm{Rec}_B(\pi)$ より `ContractB` 受理 $\implies$ `ContractA` 受理が常に成立（`TSUME_CERT_SEMANTICS` 補題 2）。ただし**逆は不成立**（`ADV-05A`, `TV-09`）。また不詰み証明（`LowerBound`）では `ContractA ⇒ ContractB`（`ADV-06A` で方向が逆転）。 | **要明記**（`BLK-02`） |
| **2** | **初回再到達 vs `PerpetualCheck(4)`** | 連続王手環境かつ `ContractB` かつ空初期履歴の下で、初回再到達失敗は `PerpetualCheck(4)` に対する**健全な帰着（十分条件）**である（`MATHEMATICAL_MODEL.md` 定理 3）。しかし**規則そのものとしては非同値**：(i) 初期履歴で既に複数回出現している場合、(ii) `ContractA` の ply 0 除外、(iii) 非王手手を含む場合（`CE-03`）。**探索の枝刈り健全性と千日手規則の意味論同値性を厳格に分離する**。 | **阻害要因解消要**（`BLK-02` / `GAP-02`） |
| **3** | **前提履歴（`initial_history_moves`）を含む場合の健全性** | 非空初期履歴ではルート同値性定理 `THM-02` が成立せず、`Mate` も `NoMate` も位置ゲームと乖離する（`THM-01`, `GAP-01`, `GAP-06`, `ADV-05D`）。よって非空初期履歴下での結果は「履歴 $\pi_0$ 条件付き（`conditional_on_initial_history`）」とし、位置的最短手数や位置的無制限不詰みへ無条件昇格させてはならない。 | **阻害要因解消要**（`BLK-01` / `GAP-01`） |
| **4** | **位置ゲーム vs 履歴ゲームの証明互換性** | RT の位置ゲーム `ProofDag`（迂回ループ許容）は履歴ゲーム `MateCertificate` と**非互換**（`proof_history.rs`, `CE-01`）。相互運用では履歴検証通過済み DAG のみを受け入れる。 | **対策済み・明記** |
| **5** | **DAG 共有時の経路依存情報の保存** | 詰み DAG は `AncUnion(v) ∩ Reach(v) = ∅`（または空履歴時 `node_state[v] ∉ Anc(π)`＋単一局面正規化）で健全・必要十分。有界下界 DAG は検証器自身がボトムアップで `Dep(v)` と `proven_lb(v)` を再計算し、`path_dependent: false` 偽装と `Dep(v) ≠ ∅` の共有（`in_degree > 1`）を拒否する（`THM-03`, `THM-11`, `ADV-05B`, `ADV-05C`）。 | **対策済み（`GAP-04` 最適化反映要）** |
| **6** | **TT 再利用に必要な履歴依存条件** | `THM-04` / `CNT-01` により、(a) 外部祖先の千日手または劣勢ループカット（`ADV-06C`）に依存した `NO_MATE` / `LB(D)` は局面キーのみの TT へ格納禁止、(b) `MATE` / `UB` の TT 再利用結果は独立検証器を通すまで確定としない。 | **阻害要因解消要**（`BLK-04` / `G-1`） |
| **7** | **`no_mate` および下界証明の変換健全性** | 位置不変 `NoMate` は `tsume.cert.v1` ⇔ `DisproofCertificate` 間で線形変換可能（`THM-08`）。一方、有界下界は RT 持駒包絡 ⇔ Kagero DAG 間で非対称（指数増大／`REPETITION` 葉変換不能）なため、**未証明の変換は実装契約に含めず `UNKNOWN (UNSUPPORTED_PROOF_RULE / UNSUPPORTED_PAYLOAD_FORMAT)` として扱う**。 | **阻害要因解消要**（`BLK-06`） |

---

## 3. 証明書仕様の統合整理（GMN-04 44 件 & `kagero.cert.v1` / `tsume.cert.v1`）

- **GMN-04 の 44 件対応付け**：`BASE-01`〜`04`（正常 4 件）および `ADV-01A`〜`11E`（敵対的 40 件）の全件を `docs/PHASE2_REQUIREMENTS_TRACEABILITY.md` にて `PROOF_MODEL.md` / `CERTIFICATE_FORMAT.md` / GMN-01 定理・拒絶テスト ID へ 1 対 1 で対応付けた。
- **3 層分離と変換ポリシー**：
  - **内部表現**（Kagero TT / RT `ProofDag`, `DisproofCertificate`, `PositionalDefenderStrategy`）
  - **Kagero Phase 2 検証フォーマット**（`kagero.cert.v1`：`CertificateExtractor` → `IndependentVerifier`）
  - **外部相互交換フォーマット**（`tsume.cert.v1`：`core.v1` プロファイル＋拡張規則識別子）
  - **3 値分離の徹底**：証明書不正（`INVALID`）、探索結果としての不詰み（`NO_MATE` + 検証済み `NoMateCertificate`）、予算枯渇・未対応規則・抽出不能（`UNKNOWN`）を絶対に混同しない。
