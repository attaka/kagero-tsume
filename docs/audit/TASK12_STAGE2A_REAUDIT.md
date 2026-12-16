# TASK-12：Stage 2A 修正後の独立再監査報告書

- **作成担当**: GMN-03（相互運用性・仕様整合性 独立監査責任者）
- **提出先**: 主任エージェント（GMN-00）
- **監査対象**: `kagero-tsume` `d93fdc5`（`fix(proof): harden SatBound encapsulation, ExactBoardKey normalization, and adversarial SFEN tests`）および `feat/phase2b-independent-verifier` 作業ツリーの `src/proof/types.hpp`（`2A-01` 修正差分）

---

## 1. `2A-01` 修正方針の推奨と適用状況確認

TASK-10 で指摘した `2A-01`（`parse_sfen_checked` が `key.turn != expected_attacker` を無条件強制するため奇数長 `initial_history_moves` の初期 SFEN $Q_0$ を誤拒否する問題）に対し、GMN-03 として **`attacker`（`PRE-03a` 残余駒補完・`single_king` 玉判定用）と `expected_turn`（$Q_0$ の期待手番判定用）の分離** を正式推奨する。

現在、`feat/phase2b-independent-verifier` 作業ツリーの `src/proof/types.hpp` において、GMN-00 により以下の修正が適用されていることを確認した（現時点では**未コミット**）：

```cpp
inline SfenParseResult parse_sfen_checked(
    const std::string& sfen,
    const Ruleset& ruleset,
    Color expected_attacker,
    ProfileScope scope = ProfileScope::KAGERO_INTERNAL,
    std::optional<Color> expected_turn_override = std::nullopt)
...
const Color required_turn = expected_turn_override.value_or(expected_attacker);
if (key.turn != required_turn) {
    return malformed("SFEN turn mismatch");
}
```

---

## 2. 履歴長別回帰テスト設計（空・偶数長・奇数長・不正履歴）

Stage 2A/2B 境界の `parse_sfen_checked` および初期履歴検証契約に対し、以下の **8 グループ** の回帰テストを設計した。

| テスト ID | 履歴種別 | `king_mode` | `attacker` | `expected_turn_override` | 入力 SFEN 手番・状態 | 期待結果 | 検証する不変条件 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `HIST-REG-01` | 空履歴（長さ 0） | `single_king` | `BLACK` | `BLACK`（または省略） | `b`（合法） | `VALID` | $Q_0 = P_0$、`PRE-03a` 補完（攻方明示・玉方残余） |
| `HIST-REG-02` | 偶数長（長さ 2） | `single_king` | `BLACK` | `BLACK` | `b`（合法） | `VALID` | 偶数手前は攻方手番、補完整合 |
| `HIST-REG-03` | **奇数長（長さ 1）** | `single_king` | `BLACK` | **`WHITE`** | `w`（合法） | **`VALID`** | `key.turn == WHITE` かつ `PRE-03a` は依然 `BLACK` 明示・`WHITE` 残余、`single_king` は攻方玉 0・玉方玉 1 を維持 |
| `HIST-REG-04` | **奇数長（長さ 1）** | `dual_king` | `BLACK` | **`WHITE`** | `w`（両玉・非手番先手玉に王手なし） | **`VALID`** | 双玉奇数長履歴で正常受理 |
| `HIST-REG-05` | **奇数長（長さ 1・不正）** | `dual_king` | `BLACK` | **`WHITE`** | `w`（非手番先手玉に後手歩の王手放置） | **`INVALID (MALFORMED_HEADER_OR_SFEN)`** | `opp(key.turn)` による非手番玉王手放置検査が奇数長でも正しく機能 |
| `HIST-REG-06` | 不正履歴（手番不一致） | `single_king` | `BLACK` | `WHITE` | `b`（期待 `w` に対し不一致） | **`INVALID (MALFORMED_HEADER_OR_SFEN)`** | 履歴長偶奇と SFEN 手番の矛盾を拒否 |
| `HIST-REG-07` | 後方互換（第 5 引数省略） | `single_king` | `BLACK` | `std::nullopt` | `b` → `VALID`、`w` → `INVALID` | 既存挙動一致 | 既存呼び出し元の 100% 後方互換 |
| `HIST-REG-08` | `VerifyBudget` 既定安全性 | — | — | — | 既定構築 `VerifyBudget{}` | `simulate_sat_bound_overflow == false` | テスト注入フラグの既定オフ保証 |

---

## 3. 独立再監査の実測結果と残存留意事項

1. **実測検証（独立テストバイナリ・リポジトリ非改変）**:
   - 上記 `HIST-REG-01`〜`08` を独立テストコード（`/tmp/test_phase2a_reaudit.cpp`）として構成し、修正後 `src/proof/types.hpp` / `board_key.hpp` / `sat_bound.hpp` に対し `clang++ -std=c++20 -Wall -Wextra -Werror -pedantic -fsanitize=address,undefined` でコンパイル・実行した。
   - **結果**: **`test_phase2a_reaudit: ALL 8 REGRESSION GROUPS PASSED`**（警告 0・ASan/UBSan エラー 0）。
2. **独立再監査判定**:
   - **`2A-01` 技術修正**: **PASS（解消確認済み）**。`attacker` と `required_turn` の分離により、単玉・双玉の奇数長初期履歴で `PRE-03a` 補完・玉枚数・非手番玉王手放置検査のすべてが正確に動作することを確認した。
3. **GMN-00 への残存留意事項（2 点）**:
   - **留意 1（コミット未固定）**: `src/proof/types.hpp` の `2A-01` 修正は現在 `feat/phase2b-independent-verifier` 上で未コミットであり、`tests/test_phase2a.cpp` への `HIST-REG-01..08` 追加も未反映。Stage 2B コミット時に必ず組み込み・固定すること。
   - **留意 2（テスト注入フラグ境界）**: `VerifyBudget` に追加された `bool simulate_sat_bound_overflow = false;` は `ADV-08D` 検証用として機能するが、本番 CLI 引数へ露出させてはならない（テストハーネス専用フラグとして隔離すること）。
