# source/opt/util/ir_insert.c

## `gsym_cse_insert_before`

- hash: a82ec99867
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: rewrites

**Says.**  Inserts `*new_q` at `before_idx`, shifts later instructions up by one, gives the new instruction a fresh `orig_index`, and advances jump targets, switch tables, labels, and frame scopes at or past `before_idx`.

**Needs.**
1. `0 <= before_idx <= ir->next_instruction_index`, `ir->compact_instructions_size > 0`, and `new_q` has a valid `operand_base`.
2. New instruction receives a unique `orig_index` not colliding with existing side-table keys.
3. All control-flow targets `>= before_idx` (`JUMP`, `JUMPIF`, `SWITCH_TABLE` entries and `default_target`, `label_pos` for `&&label` and `asm goto`) advance by `+1`, so edges into `before_idx` land on `before_idx + 1` (and callers inserting mid-function must ensure `!is_jump_target` and no incoming hidden edge at `before_idx`).
4. Frame/exec scope ends and block starts (`frame_objs`, `exec_scope`) and any still-live IR index tables (`switch_heads`, `self_exp`, `vreg_index`) stay consistent with shifted indices.

**Checked by.**
1. Callers (`symaddr_cse.c:173`, `stackoff_addr_cse.c:120`, `global_deref_cse.c:234`, `deref_operand_cse.c:301`) pass `0`, `slot >= 0`, or `first > 0` (`< n`). Lines 19-24 double `compact_instructions` via `tcc_hot_realloc` (NOTHING if `compact_instructions_size == 0`, cannot occur on non-empty body).
2. Line 31 sets `orig_index = tcc_ir_fresh_orig_index(ir)`.
3. Lines 34-43 patch `JUMP`/`JUMPIF` targets `>= before_idx`; lines 45-58 patch `switch_tables[t].default_target` and `targets[j]`; line 59 calls `tcc_ir_frame_scope_insert(ir, before_idx)` which shifts `label_pos` (used by `&&label` and `asm goto`). Callers at `before_idx > 0` (`deref_operand_cse.c:282`, `global_deref_cse.c:218`) check `is_jump_target` (`global_deref_cse` missing computed goto check is open report `gdcse-computed-goto-label.md`).
4. Line 59 calls `tcc_ir_frame_scope_insert(ir, before_idx)`; `switch_heads` and `self_exp` are already consumed/zeroed in `tcc_ir_opt_run_function_pipeline` (`function_pipeline.c:437,443`) before any caller runs; `vreg_index` is not open at any of the 4 callers.

**Tried.**
- `t04_insert_before_loop0.c`, `t07_gsym_cse_insert.c`, `t14_insert_realloc_and_volatile_idx.c`, `t16_gsym_realloc_switch.c`, `t19_copy_fwd_and_setif.c`, `t21_gsym_realloc.c`: `same` (23 of 26 lines ran in `t07`, covering shift, `orig_index`, `JUMP`/`JUMPIF` patching, `switch_tables`, and `tcc_ir_frame_scope_insert`).

**Open.**  Lines 21-23 (`tcc_hot_realloc` growth path when `next_instruction_index + 1 >= compact_instructions_size`) were not hit by `t19`/`t21`.
