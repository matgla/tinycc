# source/opt/ssa/string/const_string_fold.c

## `ensure_index_built`

- hash: 708e06a041
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Fills g_by_id from the handler registry once. Trivial.

**Needs.**  none beyond the types (ids in range checked at line 46; ids unique, verified by reading the registry).

**Checked by.**  line 46

**Tried.**  Nothing: no program (compile-time table, single-threaded compiler).

**Open.**  nothing

## `const_string_fold_core`

- hash: 3337ebf722
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Walks the calls, resolves a library string builtin by name, and runs the matching handler's can_fold/fold, marking the vreg index stale after each fold. Deciding (dispatch only; the facts live in the handlers).

**Needs.**  1. The callee is the library function, not a same-named user function.
2. The id is in range and has a handler.
3. The vreg index is not stale when a handler queries it after a fold.
4. Loop bound and instruction pointer stay valid when a fold edits the IR.
5. ctx may be NULL; handlers must cope.

**Checked by.**  1. line 80 (ir_opt_helper_table_name returns NULL for unit-local functions, then id 0/NULL name).
2. lines 86, 90.
3. line 102 (dirty after each fold).
4. NOTHING here: relies on handlers' fold not reallocating or reordering instructions in ways that break compact_instructions at line 67 (q is re-read each iteration; next_instruction_index re-read at line 65).
5. comment line 52-53; each handler's duty (str_strcpy checks).

**Tried.**  p1.c (strlen/strcmp of constant strings and a local buffer, mixed): judged same, 25 of 30 lines ran. Not run: a user-defined strlen, fortify, a fold.

**Open.**  Handler correctness (can_fold/fold in str_*.c) not examined; 4 is not tested against a fold that inserts instructions.

## `tcc_ir_ssa_opt_const_string_fold`

- hash: c23a4623c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Runs the core with the SSA context and rebuilds use chains if anything changed. Trivial.

**Needs.**  none beyond the types (rebuild after any change: line 114).

**Checked by.**  line 114-115

**Tried.**  Nothing beyond p1.c; the rebuild line not reached (no fold happened).

**Open.**  nothing

## `tcc_ir_ssa_opt_const_string_fold_flat`

- hash: 3bd338fa9c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Runs the core without SSA state. Trivial.

**Needs.**  none beyond the types (handlers accept ctx NULL).

**Checked by.**  line 122

**Tried.**  Nothing; ran in p1.c.

**Open.**  nothing
