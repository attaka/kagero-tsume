# 敵対的データセット 47件版 vs 61件版 差分台帳（和集合 63 ケース）

## 1. サマリー（期待値の統一・上書き・削除は未実施 / GMN-00 裁定 C-01 待ち）

- **47件版（`dataset_47_bundled`）**: 基準 RC `9c5b6bf6d669b761684af6de2a9eb8b6aee5f8b1` 同梱 `docs/phase2_adversarial_dataset/manifest.json`（47 件）
- **61件版（`dataset_61_external`）**: 外部固定 `409d58efa74bbc1add999fde2584ae417834ca6a` `docs/phase2_adversarial_dataset/manifest.json`（61 件）
- **和集合総数**: **63** ケース（共通 45 / 47件版のみ 2 / 61件版のみ 16）

### 主な差異（GMN-00 裁定 `C-01` 対象）

1. **`ADV-08D`（期待値および予算オーバーライドの不一致）**:
   - 47件版: `expected = UNKNOWN/VERIFY_BOUND_OVERFLOW`, `budget_override = {"simulate_sat_bound_overflow": true}`
   - 61件版: `expected = INVALID/BOUND_VIOLATION`, `budget_override = null`
   - 基準 RC `9c5b6bf6d669` 実測 (`simulate_sat_bound_overflow=true`): `UNKNOWN/VERIFY_BOUND_OVERFLOW`
   - 基準 RC `9c5b6bf6d669` 実測 (`simulate_sat_bound_overflow=false`, manifest 生値): 47側 JSON `INVALID/BOUND_VIOLATION` / 61側 JSON `INVALID/MALFORMED_HEADER_OR_SFEN`
   - **注意**: 61件版に存在する 16 件の非共通ケース＋`ADV-08D` の期待値は `PHASE2_RC_FINAL_RECONCILIATION.md` `REC-02` および `C-01` として GMN-00 裁定待ちであり、本ファイルで期待値を変更していない。
2. **`ADV-11F`（ケース意味の更新）**:
   - 47件版: `cases/ADV-11F_nonempty_history_with_positional_scope.json` -> `INVALID/MALFORMED_HEADER_OR_SFEN`
   - 61件版: `cases/ADV-11F_truncated_json_input.json` -> `INVALID/MALFORMED_HEADER_OR_SFEN`
3. **47件版のみ**: `ADV-03D, ADV-08E`
4. **61件版のみ**: `ADV-01E, ADV-02F, ADV-04D, ADV-05E, ADV-05F, ADV-05G, ADV-06D, ADV-06E, ADV-06F, ADV-07C, ADV-07D, ADV-10E, ADV-11G, ADV-11H, ADV-11I, ADV-11J`

## 2. 全 63 ケース和集合差分表

| Case ID | 区分 | 47件版 Expected | 61件版 Expected | 47件版 File | 61件版 File | JSON SHA-256 一致 |
|---|---|---|---|---|---|---|
| `ADV-01A` | SHARED_DIFF | `INVALID/MISSING_BRANCH` | `INVALID/MISSING_BRANCH` | `cases/ADV-01A_missing_evasion_defend_and.json` | `cases/ADV-01A_missing_evasion_defend_and.json` | DIFF |
| `ADV-01B` | SHARED_DIFF | `INVALID/MISSING_BRANCH` | `INVALID/MISSING_BRANCH` | `cases/ADV-01B_missing_interpose_defend_and.json` | `cases/ADV-01B_missing_interpose_defend_and.json` | DIFF |
| `ADV-01C` | SHARED_DIFF | `INVALID/MISSING_BRANCH` | `INVALID/MISSING_BRANCH` | `cases/ADV-01C_missing_check_attack_all.json` | `cases/ADV-01C_missing_check_attack_all.json` | DIFF |
| `ADV-01D` | SHARED_DIFF | `INVALID/EXTRA_OR_DUPLICATE_BRANCH` | `INVALID/EXTRA_OR_DUPLICATE_BRANCH` | `cases/ADV-01D_duplicate_branch_defend_and.json` | `cases/ADV-01D_duplicate_branch_defend_and.json` | DIFF |
| `ADV-01E` | ONLY_61 | — | `INVALID/MISSING_BRANCH` | — | `cases/ADV-01E_empty_attack_all_vacuous.json` | N/A |
| `ADV-02A` | SHARED_DIFF | `INVALID/ILLEGAL_MOVE` | `INVALID/ILLEGAL_MOVE` | `cases/ADV-02A_uchifuzume_mate.json` | `cases/ADV-02A_uchifuzume_mate.json` | DIFF |
| `ADV-02B` | SHARED_DIFF | `INVALID/ILLEGAL_MOVE` | `INVALID/ILLEGAL_MOVE` | `cases/ADV-02B_nifu_mate.json` | `cases/ADV-02B_nifu_mate.json` | DIFF |
| `ADV-02C` | SHARED_DIFF | `INVALID/ILLEGAL_MOVE` | `INVALID/ILLEGAL_MOVE` | `cases/ADV-02C_dead_square_drop.json` | `cases/ADV-02C_dead_square_drop.json` | DIFF |
| `ADV-02D` | SHARED_DIFF | `INVALID/ILLEGAL_MOVE` | `INVALID/ILLEGAL_MOVE` | `cases/ADV-02D_dual_king_self_check.json` | `cases/ADV-02D_dual_king_self_check.json` | DIFF |
| `ADV-02E` | SHARED_DIFF | `INVALID/INVALID_TERMINAL` | `INVALID/INVALID_TERMINAL` | `cases/ADV-02E_false_mated_terminal.json` | `cases/ADV-02E_false_mated_terminal.json` | DIFF |
| `ADV-02F` | ONLY_61 | — | `INVALID/ILLEGAL_MOVE` | — | `cases/ADV-02F_non_check_attack_or.json` | N/A |
| `ADV-03A` | SHARED_DIFF | `INVALID/FORBIDDEN_NODE_KIND` | `INVALID/FORBIDDEN_NODE_KIND` | `cases/ADV-03A_nomate_with_bound_exhausted.json` | `cases/ADV-03A_nomate_with_bound_exhausted.json` | DIFF |
| `ADV-03B` | SHARED_DIFF | `INVALID/FORBIDDEN_NODE_KIND` | `INVALID/FORBIDDEN_NODE_KIND` | `cases/ADV-03B_nomate_with_repetition.json` | `cases/ADV-03B_nomate_with_repetition.json` | DIFF |
| `ADV-03C` | SHARED_DIFF | `INVALID/INVALID_TERMINAL` | `INVALID/INVALID_TERMINAL` | `cases/ADV-03C_false_no_checks_terminal.json` | `cases/ADV-03C_false_no_checks_terminal.json` | DIFF |
| `ADV-03D` | ONLY_47 | `INVALID/MISSING_BRANCH` | — | `cases/ADV-03D_empty_attack_all.json` | — | N/A |
| `ADV-04A` | SHARED_DIFF | `INVALID/STATE_MISMATCH` | `INVALID/STATE_MISMATCH` | `cases/ADV-04A_board_only_hand_mismatch.json` | `cases/ADV-04A_board_only_hand_mismatch.json` | DIFF |
| `ADV-04B` | SHARED_DIFF | `INVALID/STATE_MISMATCH` | `INVALID/STATE_MISMATCH` | `cases/ADV-04B_nomate_backedge_hand_diff.json` | `cases/ADV-04B_nomate_backedge_hand_diff.json` | DIFF |
| `ADV-04C` | SHARED_DIFF | `INVALID/BOUND_VIOLATION` | `INVALID/BOUND_VIOLATION` | `cases/ADV-04C_mate_sharing_wrong_depth_bound.json` | `cases/ADV-04C_mate_sharing_wrong_depth_bound.json` | DIFF |
| `ADV-04D` | ONLY_61 | — | `INVALID/STATE_MISMATCH` | — | `cases/ADV-04D_hash_collision_state_mismatch.json` | N/A |
| `ADV-05A` | SHARED_DIFF | `INVALID/HISTORY_REVISIT` | `INVALID/HISTORY_REVISIT` | `cases/ADV-05A_mate_history_revisit_shared.json` | `cases/ADV-05A_mate_history_revisit_shared.json` | DIFF |
| `ADV-05B` | SHARED_DIFF | `INVALID/PATH_DEPENDENT_SHARING` | `INVALID/PATH_DEPENDENT_SHARING` | `cases/ADV-05B_lb_spoofed_path_dependent_false.json` | `cases/ADV-05B_lb_spoofed_path_dependent_false.json` | DIFF |
| `ADV-05C` | SHARED_DIFF | `INVALID/PATH_DEPENDENT_SHARING` | `INVALID/PATH_DEPENDENT_SHARING` | `cases/ADV-05C_lb_shared_path_dependent_node.json` | `cases/ADV-05C_lb_shared_path_dependent_node.json` | DIFF |
| `ADV-05D` | SHARED_DIFF | `INVALID/HISTORY_REVISIT` | `INVALID/HISTORY_REVISIT` | `cases/ADV-05D_initial_history_prefix_collision.json` | `cases/ADV-05D_initial_history_prefix_collision.json` | DIFF |
| `ADV-05E` | ONLY_61 | — | `INVALID/HISTORY_REVISIT` | — | `cases/ADV-05E_contract_a_midpath_index1_revisit.json` | N/A |
| `ADV-05F` | ONLY_61 | — | `VALID/NONE` | — | `cases/ADV-05F_contract_a_prefix_index0_allowed.json` | N/A |
| `ADV-05G` | ONLY_61 | — | `INVALID/PATH_DEPENDENT_SHARING` | — | `cases/ADV-05G_cross_history_internal_node_sharing.json` | N/A |
| `ADV-06A` | SHARED_DIFF | `INVALID/INVALID_TERMINAL` | `INVALID/INVALID_TERMINAL` | `cases/ADV-06A_contract_a_forbids_pstart_repetition.json` | `cases/ADV-06A_contract_a_forbids_pstart_repetition.json` | DIFF |
| `ADV-06B` | SHARED_DIFF | `INVALID/INVALID_TERMINAL` | `INVALID/INVALID_TERMINAL` | `cases/ADV-06B_false_repetition_leaf.json` | `cases/ADV-06B_false_repetition_leaf.json` | DIFF |
| `ADV-06C` | SHARED_DIFF | `INVALID/INVALID_TERMINAL` | `INVALID/INVALID_TERMINAL` | `cases/ADV-06C_inferior_hand_as_repetition.json` | `cases/ADV-06C_inferior_hand_as_repetition.json` | DIFF |
| `ADV-06D` | ONLY_61 | — | `INVALID/STATE_MISMATCH` | — | `cases/ADV-06D_inferior_hand_loop_backedge_state_mismatch.json` | N/A |
| `ADV-06E` | ONLY_61 | — | `INVALID/STATE_MISMATCH` | — | `cases/ADV-06E_dominance_direction_inversion_defender.json` | N/A |
| `ADV-06F` | ONLY_61 | — | `VALID/NONE` | — | `cases/ADV-06F_rep_threshold_r2_boundary_valid.json` | N/A |
| `ADV-07A` | SHARED_DIFF | `INVALID/INVALID_TERMINAL` | `INVALID/INVALID_TERMINAL` | `cases/ADV-07A_proof_hand_underestimate_cert.json` | `cases/ADV-07A_proof_hand_underestimate_cert.json` | DIFF |
| `ADV-07B` | SHARED_DIFF | `INVALID/ILLEGAL_MOVE` | `INVALID/ILLEGAL_MOVE` | `cases/ADV-07B_disproof_hand_overgeneralize_cert.json` | `cases/ADV-07B_disproof_hand_overgeneralize_cert.json` | DIFF |
| `ADV-07C` | ONLY_61 | — | `INVALID/ILLEGAL_MOVE` | — | `cases/ADV-07C_uchifuzume_hand_interaction.json` | N/A |
| `ADV-07D` | ONLY_61 | — | `INVALID/ILLEGAL_MOVE` | — | `cases/ADV-07D_dual_king_counter_check_interpose.json` | N/A |
| `ADV-08A` | SHARED_DIFF | `INVALID/BOUND_VIOLATION` | `INVALID/BOUND_VIOLATION` | `cases/ADV-08A_upper_bound_too_small.json` | `cases/ADV-08A_upper_bound_too_small.json` | DIFF |
| `ADV-08B` | SHARED_DIFF | `INVALID/MALFORMED_HEADER_OR_SFEN` | `INVALID/MALFORMED_HEADER_OR_SFEN` | `cases/ADV-08B_upper_bound_even_value.json` | `cases/ADV-08B_upper_bound_even_value.json` | DIFF |
| `ADV-08C` | SHARED_DIFF | `INVALID/BOUND_VIOLATION` | `INVALID/BOUND_VIOLATION` | `cases/ADV-08C_lower_bound_exceeds_proven_lb.json` | `cases/ADV-08C_lower_bound_exceeds_proven_lb.json` | DIFF |
| `ADV-08D` | SHARED_DIFF | `UNKNOWN/VERIFY_BOUND_OVERFLOW` | `INVALID/BOUND_VIOLATION` | `cases/ADV-08D_lower_bound_uint32_max_overflow.json` | `cases/ADV-08D_lower_bound_uint32_max_overflow.json` | DIFF |
| `ADV-08E` | ONLY_47 | `INVALID/MALFORMED_HEADER_OR_SFEN` | — | `cases/ADV-08E_lower_bound_header_exceeds_max.json` | — | N/A |
| `ADV-09A` | SHARED_DIFF | `INVALID/CYCLE_DETECTED` | `INVALID/CYCLE_DETECTED` | `cases/ADV-09A_mate_cycle.json` | `cases/ADV-09A_mate_cycle.json` | DIFF |
| `ADV-09B` | SHARED_DIFF | `INVALID/CYCLE_DETECTED` | `INVALID/CYCLE_DETECTED` | `cases/ADV-09B_lower_bound_cycle.json` | `cases/ADV-09B_lower_bound_cycle.json` | DIFF |
| `ADV-09C` | SHARED_DIFF | `INVALID/UNREACHABLE_NODE` | `INVALID/UNREACHABLE_NODE` | `cases/ADV-09C_unreachable_cycle_island.json` | `cases/ADV-09C_unreachable_cycle_island.json` | DIFF |
| `ADV-10A` | SHARED_DIFF | `UNKNOWN/VERIFY_NODE_LIMIT` | `UNKNOWN/VERIFY_NODE_LIMIT` | `cases/ADV-10A_verify_node_limit.json` | `cases/ADV-10A_verify_node_limit.json` | DIFF |
| `ADV-10B` | SHARED_DIFF | `UNKNOWN/VERIFY_MEMORY_LIMIT` | `UNKNOWN/VERIFY_MEMORY_LIMIT` | `cases/ADV-10B_verify_memory_limit.json` | `cases/ADV-10B_verify_memory_limit.json` | DIFF |
| `ADV-10C` | SHARED_DIFF | `UNKNOWN/VERIFY_TIME_LIMIT` | `UNKNOWN/VERIFY_TIME_LIMIT` | `cases/ADV-10C_verify_deadline_expired.json` | `cases/ADV-10C_verify_deadline_expired.json` | DIFF |
| `ADV-10D` | SHARED_DIFF | `UNKNOWN/VERIFY_EXTERNAL_STOP` | `UNKNOWN/VERIFY_EXTERNAL_STOP` | `cases/ADV-10D_verify_external_stop.json` | `cases/ADV-10D_verify_external_stop.json` | DIFF |
| `ADV-10E` | ONLY_61 | — | `INVALID/FORBIDDEN_NODE_KIND` | — | `cases/ADV-10E_partial_mate_after_budget_exhaustion.json` | N/A |
| `ADV-11A` | SHARED_DIFF | `UNKNOWN/UNSUPPORTED_FORMAT_VERSION` | `UNKNOWN/UNSUPPORTED_FORMAT_VERSION` | `cases/ADV-11A_unsupported_format_version.json` | `cases/ADV-11A_unsupported_format_version.json` | DIFF |
| `ADV-11B` | SHARED_DIFF | `INVALID/MALFORMED_HEADER_OR_SFEN` | `INVALID/MALFORMED_HEADER_OR_SFEN` | `cases/ADV-11B_kind_claim_mismatch.json` | `cases/ADV-11B_kind_claim_mismatch.json` | DIFF |
| `ADV-11C` | SHARED_DIFF | `INVALID/MALFORMED_HEADER_OR_SFEN` | `INVALID/MALFORMED_HEADER_OR_SFEN` | `cases/ADV-11C_king_mode_mismatch.json` | `cases/ADV-11C_king_mode_mismatch.json` | DIFF |
| `ADV-11D` | SHARED_DIFF | `INVALID/NODE_ID_OUT_OF_RANGE` | `INVALID/NODE_ID_OUT_OF_RANGE` | `cases/ADV-11D_node_id_out_of_range.json` | `cases/ADV-11D_node_id_out_of_range.json` | DIFF |
| `ADV-11E` | SHARED_DIFF | `INVALID/FORBIDDEN_NODE_KIND` | `INVALID/FORBIDDEN_NODE_KIND` | `cases/ADV-11E_mate_forbidden_node_kind.json` | `cases/ADV-11E_mate_forbidden_node_kind.json` | DIFF |
| `ADV-11F` | SHARED_DIFF | `INVALID/MALFORMED_HEADER_OR_SFEN` | `INVALID/MALFORMED_HEADER_OR_SFEN` | `cases/ADV-11F_nonempty_history_with_positional_scope.json` | `cases/ADV-11F_truncated_json_input.json` | DIFF |
| `ADV-11G` | ONLY_61 | — | `INVALID/MALFORMED_HEADER_OR_SFEN` | — | `cases/ADV-11G_duplicate_node_ids.json` | N/A |
| `ADV-11H` | ONLY_61 | — | `INVALID/MALFORMED_HEADER_OR_SFEN` | — | `cases/ADV-11H_bound_plies_uint32_overflow.json` | N/A |
| `ADV-11I` | ONLY_61 | — | `INVALID/MALFORMED_HEADER_OR_SFEN` | — | `cases/ADV-11I_bound_plies_negative.json` | N/A |
| `ADV-11J` | ONLY_61 | — | `INVALID/MALFORMED_HEADER_OR_SFEN` | — | `cases/ADV-11J_piece_conservation_exceeded.json` | N/A |
| `BASE-01` | SHARED_DIFF | `VALID/NONE` | `VALID/NONE` | `cases/BASE-01_mate_1ply.json` | `cases/BASE-01_mate_1ply.json` | DIFF |
| `BASE-02` | SHARED_DIFF | `VALID/NONE` | `VALID/NONE` | `cases/BASE-02_upper_bound_3ply.json` | `cases/BASE-02_upper_bound_3ply.json` | DIFF |
| `BASE-03` | SHARED_DIFF | `VALID/NONE` | `VALID/NONE` | `cases/BASE-03_lower_bound_1ply.json` | `cases/BASE-03_lower_bound_1ply.json` | DIFF |
| `BASE-04` | SHARED_DIFF | `VALID/NONE` | `VALID/NONE` | `cases/BASE-04_nomate_cycle.json` | `cases/BASE-04_nomate_cycle.json` | DIFF |
