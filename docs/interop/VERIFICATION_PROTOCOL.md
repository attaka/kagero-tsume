# RT / Kagero-Tsume 相互検証プロトコル（VERIFICATION_PROTOCOL）

本書は、RT と Kagero-Tsume の独立性を保ったまま正当性を相互検証するためのプロトコル、**合法手集合の直接差分検証**、および将来的な **TsumeLab 接続契約**を定義する。

---

## 1. 検証結果の 3 値契約（Valid / Invalid / Unknown）

両エンジンの独立検証器および相互検証ハーネスは、証明書不正と検証リソース不足を厳格に区別し、以下の 3 値のみを返却する。

| 状態 | 意味 | 公開上の扱い |
| --- | --- | --- |
| **`Valid`** | 規則・合法手網羅・手数境界・履歴条件・非循環性・状態一致をすべて検証完了し通過 | 証明書に基づく主張（`MATE` / `NO_MATE` / 上下界）を確定公開可 |
| **`Invalid`** | 構造破損・非合法手・分岐欠落/重複・不正終端・不正サイクル・履歴違反・境界違反・状態不一致を確定検出 | 証明不成立として拒否（`failure_kind` と `detail` を記録） |
| **`Unknown`** | 検証予算（ノード上限・時間上限・メモリ上限・外部停止フラグ）により検証途中で中断 | **証明済みとみなさない**。`Invalid` へ混同してはならない |

---

## 2. 最優先課題：合法手集合の直接差分検証プロトコル

定理 1（`MATHEMATICAL_MODEL.md`）より、**合法手集合が一致しない限り、いかなる証明書交換も健全性を保証できない**。そのため、証明書相互検証に先立ち「合法手集合の直接差分検証」を最優先（Priority 1）で実施する。

### 2.1 比較プロトコル
1. テスト局面（SFEN）と `king_mode = single_king` を両エンジンへ同一入力として与える。
2. 攻方手番局面では $\text{Legal}_{\text{atk}}(P)$（全合法王手）、玉方手番（王手状態）では $\text{Legal}_{\text{def}}(P)$（全合法応手）を**標準 USI 着手文字列のソート済み集合**として出力する。
3. 集合が完全一致（差集合が空）であることを検証する。不一致が 1 件でも発生した場合、該当 SFEN・手番・差分着手を自動保存し、証明書相互検証をブロックする。

### 2.2 必須テスト局面カテゴリ（実装依存バグの炙り出し）
- 打ち歩詰め（通常の打ち歩詰め、ピンで玉が取れないため打ち歩詰め成立、王手駒捕獲可能なため打ち歩詰め不成立）
- 二歩・行き所のない駒（歩・香・桂の成/不成制限）
- 両王手・開き王手・遠隔王手に対する合駒（移動合・打ち合・持駒枯渇）
- 単玉 SFEN における玉方残余駒補完の境界（駒種上限チェック）
- ランダム生成局面（数千局面規模）および `formal-52` / `zXXX` 到達局面

---

## 3. 証明書相互検証プロトコル（Cross-Verification）

1. **生成側（Producer）**: 一方のエンジンが探索結果から `tsume.cert.v1` 証明書をエクスポートする。
2. **自検証（Self-Check）**: 生成側の独立検証器で `Valid` を確認する。
3. **相手側検証（Cross-Check）**: 相手側エンジンの独立検証器（TT 非依存）へ `tsume.cert.v1` を入力し、`Valid` / `Invalid` / `Unknown` を取得する。
4. **不一致トリアージ**:
   - 一方が `Valid`、他方が `Invalid` の場合：**重大欠陥（P0）** として対象局面・証明書・`failure_kind` を凍結保存し、合法手差分 → 履歴契約解釈 → 検証器バグの順で原因特定する。
   - 一方が `Unknown` の場合：予算上限を引き上げて再検証し、リソース不足と論理誤りを切り分ける。

---

## 4. 将来的な TsumeLab 接続契約（確定事項・設計判断）

TsumeLab（`attaka/tsume-lab`）は両エンジンを統合可視化する解析ワークベンチであり、Phase 7 以降で以下の契約により接続する。

- **エンジン独立性の維持**: TsumeLab は RT と Kagero-Tsume をそれぞれ独立プロセス（JSON CLI / API）として呼び出し、内部ライブラリを共有しない。
- **共通レスポンス契約（案）**:
  - `verdict`: `"mate"` | `"no_mate"` | `"unknown"`
  - `certification_status`: `"certified_exact"` | `"certified_upper_bound"` | `"certified_no_mate"` | `"uncertified"` | `"unknown"`（RT `CertificationStatus` と整合）
  - `length_bounds`: `{ "lower": uint32 | null, "upper": uint32 | null }`（RT `LengthBounds` と整合）
  - `abort_reason`: `null` | `"time_limit"` | `"node_limit"` | `"memory_limit"` | `"depth_limit"` | `"external_stop"` | `"verification_failed"`
  - `certificate_ref`: 検証済み `tsume.cert.v1` ファイル参照（またはインライン参照）
  - `pv`: 代表手順（USI 配列）
- **不一致可視化と健全性原則**:
  - TsumeLab は RT と Kagero の結果（`verdict`, `length_bounds`, 検証状態）を並列表示し、不一致時には再現アーティファクト（SFEN + 双方の証明書 + 検証診断）を保存する。
  - **原則**: TsumeLab 上で「RT と Kagero の結果が一致した」場合でも、両方が独立検証器で `Valid` を返していない限り「数学的に証明済み」として表示してはならない。
