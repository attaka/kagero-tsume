# TASK-52：固定コミット `5e590b6` における 4 系統（正本・Lean・C++・Oracle）整合性検証

- **監査対象**: `/Users/ataka/kagero-tsume` コミット `5e590b683ff50397d46227723490590c643604e2`
- **監査担当**: GMN-01（独立数学監査担当）
- **作成日**: 2026-12-16（JST）

---

## 1. 4 系統突合サマリ

| 系統 | 検証対象・基準 | 検証方法 | 整合結果 |
|---|---|---|---|
| **1. 正本仕様** | `docs/PROOF_MODEL.md`, `CERTIFICATE_FORMAT.md`, `PHASE2_FREEZE_READINESS.md` (`5e590b6`) | 直接読解・差分突合 | **整合（`[実測済み]`）** |
| **2. Lean 4 形式化** | `formal/KageroPhase2.lean`（`leanprover/lean4:v4.36.0`, 47 定理） | `lean` コンパイル・`#print axioms` 確認 | **整合（`[証明済み]`）** |
| **3. C++ 検証器** | `src/proof/{sat_bound,types,board_key,verifier}.{hpp,cpp}`, `cert_json.cpp` (`5e590b6`) | 分離 worktree 構築・ASan/UBSan 実行・独立プローブ 19 件 | **整合（`[実測済み]`）** |
| **4. 独立オラクル** | `/Users/ataka/kagero-tsume-oracle/oracle/tsume_oracle` | `--self-test` (15/15) + `--list-moves` 差分 (10/10) + `NAT-BE-01/02` | **整合（`[実測済み]`）** |

---

## 2. 契約項目別 4 系統対応表

| 契約項目 | 正本仕様 (`5e590b6`) | Lean 4 (`KageroPhase2.lean`) | C++ 検証器 (`5e590b6`) | Oracle (`tsume_oracle`) |
|---|---|---|---|---|
| **SatBound 案 1** | `PROOF_MODEL` §4.2, `CERT_FORMAT` §3.2 | `thm_17_guarded_lb_root_soundness` | `BOUND_EXHAUSTED` `¬IsMated` + `>= Finite(d)` | `BOUNDED_NO_MATE(d)` ↔ `Finite(d)`（オフセット 0） |
| **`ATTACK_ALL` 空虚真排除** | `edges.size() >= 1` 必須 | `ValidLBTree.attackAll` 網羅＋`noChecks` 分離 | `u.edges.empty()` 先行検査 → `MISSING_BRANCH` | `no_check_leaves` と分離 |
| **空初期履歴の根同値性** | `THM-02`（`ContractB` + `hist == []`） | `root_equiv_empty`（`WPos ↔ WHistB []`） | `single_pos_normalized` 高速化を `ContractB && hist.empty()` に限定 | `--prefix-moves ""` 既定一致 |
| **`ContractA` vs `ContractB`** | `PROOF_MODEL` §1.2 4 規則分離 | `WHistB` 意味論 | `rec_start = (CONTRACT_B ? 0 : 1)` + `v_0` 除外制御 | `--history-contract b\|a` |
| **単玉・双玉・`remaining` (`PRE-03a`)** | `PROOF_MODEL` §1.1 | `ShogiRulesetBridge` 抽象契約 | `parse_sfen_checked` 総駒保存＋残余玉方補完 | `--white-hand remaining` |
| **4 段階評価順序 + `UNKNOWN` 分離** | `CERT_FORMAT` §2・§4 | 型レベル対象外（IUT 境界契約） | `cert_json.cpp` Step 1→4 + `VerificationStatus::UNKNOWN` | `--max-nodes` 超過等分離 |
| **合法手生成（打ち歩詰め・自玉王手）** | `PROOF_MODEL` §2 | `BridgeBisim` 義務（`ASM-BRIDGE`） | `generate_legal_checks` / `evasions` / `shogi_legal_moves` | `oracle_differential_moves` 10/10 完全一致 |

---

## 3. 独立監査で発見した再現性・周辺所見（非阻害事項）

1. **`docs/phase2_adversarial_dataset/manifest.json` の `.gitignore` 除外（P2・再現性所見、`[実測済み]`）**:
   - `5e590b6` をクリーンな別 worktree へチェックアウトして `tests/test_phase2b.cpp` を実行すると、`docs/phase2_adversarial_dataset/manifest.json` が `.gitignore`（`*manifest*.json`）により未追跡のため `Assertion failed: (ifs.good() && "failed to open test file")` で異常終了する。
   - 作業ツリー上の既存 `manifest.json` を配置して実行すると 47/47 + 10/10 + 5/5 + 10/10 全件合格する。これは検証器本体の数学的健全性を損なうものではないが、クリーン環境での再現性確保のため追跡対象化が望ましい。
2. **形式化境界の明示（`[未証明]` 隔離維持）**:
   - C++ 9×9 盤面合法手生成と Lean `ShogiRulesetBridge` 間の完全な双模倣証明（`ASM-BRIDGE-01..04`）は機械検証未了であり、独立オラクルとの差分テスト（10/10 `[実測済み]`）により運用保証している。
   - `ADV-05F`（`open=1`）は公式ゲート外に隔離されている。
