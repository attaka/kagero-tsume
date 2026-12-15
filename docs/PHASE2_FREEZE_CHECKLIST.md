# Kagero-Tsume Phase 2 仕様凍結チェックリスト（PHASE2_FREEZE_CHECKLIST）

本書は、Phase 2 仕様凍結ゲート（7 条件）の充足状況、および **Kagero 単独凍結ゲート（ゲート A）** と **RT 完全相互運用ゲート（ゲート B）** の分離を明確にするための公式チェックリストである。

---

## 1. 固定基準点の確認

| 対象 | コミット SHA | 状態 |
| --- | --- | --- |
| Kagero `main` | `f986517` | 無変更・維持 |
| Kagero 仕様当初ベース | `fd196e2` | 履歴保存 |
| Kagero 統合監査基準 | `5c2f0ce` | 履歴保存 |
| Kagero 凍結候補ベース | `e94c9fe` | 改訂反映・Round 2 完了 |
| RT (`rust-tsume`) | `c3ead9d` | 無変更・維持 |
| 独立オラクル (`feat/independent-oracle`) | `225e241` | 無変更・維持 |

---

## 2. 凍結ゲート 7 条件チェックリスト

| # | 凍結ゲート要件 | 充足状況 | 根拠文書・確認結果 |
| :---: | --- | :---: | --- |
| **1** | `BLK-01`〜`06` の独立再監査完了 | **充足（完了）** | Round 1・Round 2 ともに `GMN-01`〜`04` 全員の再監査を完了（`PHASE2_INDEPENDENT_REVIEW_SUMMARY.md`）。 |
| **2** | 未解決 P0 / P1 / P2 が **0 件** | **充足（0 件）** | `docs/PHASE2_FINAL_BLOCKERS.md` 参照（Round 1・Round 2 指摘事項すべて解消済）。 |
| **3** | 仕様に採用された数学的主張に未証明事項が存在しない（未証明・未実測は契約外隔離） | **充足** | `ContractA ⇔ PerpetualCheck(4)`・`hand_ge ⇔ REPETITION`・RT 持駒包絡変換はすべて契約外へ隔離済（`PROOF_MODEL.md` §1.2, `CERTIFICATE_FORMAT.md` §5）。 |
| **4** | 必須反例・回帰テストと期待結果が確定している | **充足** | `docs/phase2_adversarial_dataset/manifest.json`（全 47 件）、`ADV-06C / CNT-01` 必須回帰確定、`PHASE2_TEST_PLAN.md` 更新済。 |
| **5** | 証明書検証器の TCB と健全性契約が明確である | **充足** | `docs/PHASE2_TCB.md` および `docs/PHASE2_SPEC.md` §2.2 にてエンドツーエンド 3 層 TCB と TCB 外境界を明文化済。 |
| **6** | Kagero 単独凍結ゲートと RT 完全相互運用ゲートが分離されている | **充足** | `PHASE2_FREEZE_CANDIDATE.md` §3（ゲート A vs ゲート B）および本書 §3 参照。 |
| **7** | `GMN-01`〜`GMN-04` 全員が最終 `APPROVE` を提出している | **充足（4/4 APPROVE）** | Round 2 にて `GMN-01`, `GMN-02`, `GMN-03`, `GMN-04` 全員が `APPROVE` を提出済。 |

---

## 3. ゲート分離の確認

- **ゲート A（Kagero Phase 2 単独凍結ゲート）**: `kagero.cert.v1`、`IndependentVerifier`、エンドツーエンド TCB、`2A`〜`2G` 実装計画、敵対データセット 47 件の仕様凍結を対象とする。上記 7 条件すべてを充足し、研究責任者の正式凍結承認を申請可能な状態である。
- **ゲート B（RT 完全相互運用ゲート）**: RT（`c3ead9d`）側の `remaining` プロファイル対応、`ValueLowerBound` 外部出力対応、`tsume.cert.v1` ラウンドトリップ検証を対象とし、**Phase 2F 以降の別ゲートとして分離**する（ゲート A の凍結を阻害しない）。
