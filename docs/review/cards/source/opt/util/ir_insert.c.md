# source/opt/util/ir_insert.c

## `gsym_cse_insert_before`

- hash: 2f75b5503a
- status: draft
- report: insert-orig-index-zero-alias.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.** Inserts `*new_q` at `before_idx`, shifts the later instructions, and moves jump targets, switch-table
targets, label positions and frame scopes at or after `before_idx` up by one; returns `before_idx`.

**Needs.**
1. The array has room for one more record.
2. `new_q` does not point into the array (it may be reallocated and is shifted).
3. Every JUMP/JUMPIF and switch-table target at or after `before_idx` moves by one.
4. Each jump's target operand is moved once: no two jumps share a pool entry.
5. Every other instruction index held outside the array moves too (labels, asm goto, frame scopes, switch_heads, self_exp).
6. No way in to the old `before_idx` needs the new instruction (a jump there now skips it), hidden entries included.
7. The new instruction has its own `orig_index`, since side tables are keyed by it.
8. The new instruction is not itself a JUMP/JUMPIF (the patch loop would move its target again).
9. Index arrays and CFGs the caller keeps are shifted or rebuilt.

**Checked by.**
1. lines 19-24.
2. All callers pass a local (`global_deref_cse.c`, `deref_operand_cse.c`, `symaddr_cse.c`, `stackoff_addr_cse.c`, `struct_arg_split.c`).
3. lines 30-54.
4. NOTHING.
5. line 55 (labels, so asm goto and label addresses; frame scopes); `function_pipeline.c` zeroes `nb_self_exp` and `switch_heads_n` before any caller runs.
6. `global_deref_cse.c: gdcse_apply` and `deref_operand_cse.c: docse_apply` test `is_jump_target` (computed goto: open report gdcse-computed-goto-label.md); entry hoists and `struct_arg_split` want the skip.
7. NOTHING (only `struct_arg_split.c` sets one): see the report.
8. All callers insert ASSIGN or a copy of a PARAM.
9. `docse_apply`/`gdcse_apply` use `use_idx + 1`; `struct_arg_split` shifts `call`; `regalloc_entry.c` rebuilds the CFG.

**Tried.**
4. Not attacked. No pass that copies a JUMP record with its `operand_base` was searched for.
7. Broken: out/zh.c, out/n2.c (hit at -O1, -O2, -Os).
Others: out/lp.c (back edge to the entry), out/sw3.c and out/sw4.c (switch table with an entry hoist): same.

**Open.**
- The growth path (lines 21-23) never ran.
- `lt_*`, `un_aggs.idx` and other diagnostic tables indexed by instruction were assumed to be consumed before optimisation; not verified.
- Condition 4, and condition 7 through `deref_operand_cse`.
- An entry hoist in front of `__builtin_apply_args` was not tried.
- The open report ra-branch-thread-stale-frame-scope-end.md concerns another inserter.
