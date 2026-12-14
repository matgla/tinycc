# source/frontend/gen/core/state.c

## `tccgen_compile`

- hash: 6fecb1413f
- status: draft
- report: gc-drops-used-static-local.md, late-reopt-duplicates-static-local.md, global-init-ignores-alias-symbol.md, alias-of-tentative-variable-is-a-new-object.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: reports

**Says.**  Parses one translation unit and runs the end-of-unit phases (deferred and inline bodies, late re-compiles,
static GC, aliases) that produce its object; returns 0.

**Needs.**
1. Per-unit global state left by an earlier unit or a failed compile is reset before parsing.
2. Tentative definitions are placed before any deferred body addresses them.
3. Every body that reads or writes a static is parsed before the dead-static analysis uses the read set.
4. The dead-static analysis sees every way a static is read (name, address, data, `used`, alias, asm).
5. A body compiled again at the end of the unit means what it meant the first time and defines nothing twice.
6. An `inline_fns` entry is dropped only if its body was already emitted.
7. An entry kept for noreturn propagation is neither emitted twice nor lost.
8. The static GC keeps everything observable: relocated-to, global, `used`, alias targets.
9. Pending aliases are resolved after their targets have a final address, and the targets survive until then.
10. After an error nothing is re-compiled.

**Checked by.**
1. state.c:210-237, 267-269 (partly; the list was not audited against all file-scope state)
2. state.c:294 before 300
3. state.c:301 before 312
4. tu_func_summary.c: `tcc_ir_collect_tu_static_reads_preopt`; tu_dead_statics.c: `tu_named_in_data`; `used` at
   tu_func_summary.c:98. Variable aliases: NOTHING seen (alias reports are open for other passes)
5. NOTHING for static locals (late-reopt-duplicates-static-local.md); option pragmas and VLA bounds have open reports
6. state.c:342-346 (relies on `tu_static_writer` being set only by a compile; flags live on `type.ref`)
7. state.c:364-367; emit.c: `emit_inline_functions` skips `func_keep_tokens_for_noreturn`
8. emit.c:1370 covers file-scope `used` only: block-scope `used` NOTHING (gc-drops-used-static-local.md).
   Alias targets: attr_merge.c: `mark_pending_alias_targets_used`
9. state.c:392-396; fails for tentative targets (alias-of-tentative-variable-is-a-new-object.md)
10. state.c:310, 323, 355

**Tried.**
- 4: variable alias read, written static, writer noinline or not (`a2.c`, `b1.c`): same; the store was kept, reason not traced.
- 4/9: alias of a tentative static (`a1.c`, `a3.c`): o0, known. Write through alias (`a4.c`): hit, known (global_init).
- 5: static local counter, pointer to it, label table, under re-compile (`b2.c`-`b4.c`, `c1.c`-`c4.c`): same;
  the token inliners decline bodies with `static`.
- 6: typedef-shared function type, address-taken writers (`f1.c`-`f3.c`): same.
- 8: block-scope `used` const entry in a linker section (`d1.c`, `d2.c`): hit (gc-drops-used-static-local.md); with the
  GC off and a re-compiled body (`d4.c`): hit (late-reopt-duplicates-static-local.md).
- 8: writable (non-const) entries in a custom section (`d3.c`, `d5.c`, `e1.c`, `e2.c`): o0, not a tcc bug (the
  object's `myset` holds 7, WA; the judge's tests/ir_tests/qemu/mps2-an505/linker_script.ld copies only .data/.data*
  from flash (lines 69-75, boot.S:127), so an orphan writable section is placed in RAM and never initialized).

**Open.**
- Not exercised: lines 279-281 and 285-287 (yasc module paths), 367, 400; recovery after errors; a second unit in one state.
- `yasc_*` finishers, `check_*`, `unused_unit_end`, regpair adapters, eh_frame, debug and tcov ends were not read.
- Initialized writable data in a custom section reads 0 under the judge even at -O0 (`d3.c`, `d5.c`, `e1.c`, `e2.c`:
  o0): traced at verification to the judge's bare-metal linker script, not tcc (see Tried). Writable custom sections
  can only be tested with a const or `.data.*` section name under this judge.

## `tccgen_finish`

- hash: 7e0ed4c3c4
- status: draft
- report: tccgen-finish-keeps-yasc-borrow-tables.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Releases and resets the front end's per-unit state, on the normal and the error path, so that nothing from
one translation unit is read by the next one compiled in the same process.

**Needs.**
1. Facts keyed by token number are dropped (token numbers start over).
2. Facts keyed by `Sym *` are dropped (the pools are freed and the addresses reused).
3. Per-function and per-unit IR and optimizer caches are dropped.
4. State left by an error's longjmp (open calls, scopes, switches, labels, IR block) is unwound.
5. What reads Syms or token streams is torn down before those are freed.

**Checked by.**
1. state.c 472, 473, 474, 560, 561, 563-565; NOTHING for `result_binds` (decl/struct.c 865).
2. state.c 431, 464, 466, 535-560; NOTHING for `struct_params` and `field_borrows` (decl/struct.c 566, 592).
3. state.c 445, 449-450, 460, 472-474, 517-521.
4. state.c 428, 438-441, 475, 526, 528, 532-534, 568-576.
5. state.c 507-509, 525, 527, 532-535.

**Tried.**
- All conditions, one unit: out/z1.c (added at verification): same, 83 of 102 lines of tccgen_finish ran. out/multi/a.c, b2.c, b3_5.c: rejected by the judge (yasc without `// expect:`).
- 2, `struct_params`: **breaks** (not judgeable: needs two units in one process). In `out/multi`,
  `armv8m-tcc -ccompat -fsyntax-only b3_5.c` is clean; `... -fsyntax-only a2.c b3_5.c` rejects plain structs of the
  second file: `b3_5.c:132: error: 'v130' outlives every call: write 'struct u130 borrows(static)'`. a2.c declares 600
  `borrows` structs; their tag addresses stay in the table and new tags land on them. Reported in tccgen-finish-keeps-yasc-borrow-tables.md (written at verification). Fix (S): free `struct_params`,
  `field_borrows` and `result_binds` and zero their counts in a reset called here.
- 2, with smaller second files (b2.c, b3_0.c to b3_3.c): no error, no tag address coincided.
- 1, `result_binds`: read only (call.c, the `borrows(static)` result test); no program run. A redeclaration returning
  a borrowing struct overwrites the entry, so a stale one needs a callee that never binds.
- 2, `field_borrows`: read only; `yasc_note_field_sources` matches on the stale `Sym *`.

**Open.**
- The judge compiles one unit per process, and this function's results show only in a later unit: the break above
  was checked by hand (two files in one armv8m-tcc run), not by the judge.
- The search for unreset statics was a name-pattern grep, not a full audit. Not examined: whether `fe_sizeof_sym`,
  the objsize watch list, `nb_outlived_locals` and the module.c tables are reset elsewhere or are harmless if stale.
- Condition 4 was not attacked with erroneous units followed by a valid one.
- The bodies of callees in other files that code.md does not show (`tcc_debug_end`, `sym_pop`, ...) were not read.

## `funcall_scratch_free`

- hash: 63018f2624
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees a FuncallScratch and its three arrays, plus each saved_args_cid[i] below saved_arg_count.

**Needs.**  1. fs is NULL or a heap block from tcc_mallocz, not yet freed.
2. saved_args_cid has at least saved_arg_count entries, each NULL or owned heap.
3. fs is not still linked in funcall_scratch_stack.

**Checked by.**  1. line 67 / call.c:1804 tcc_mallocz.
2. call.c:1805-1807 allocate cap >= saved_arg_count entries zeroed (count only set under `< saved_args_cap`, call.c:2036/2193; set again at 3504 to the same bounded value); cid entries are never assigned in call.c, so all NULL.
3. callers: pop_free unlinks first; free_all pops head first.

**Tried.**  out/calls.c, out/bench.c (verifier): nested calls, struct and long long arguments; judge `same`, 8 of 9 lines ran (not 68).

**Open.**  Double free if a caller frees an unlinked-but-already-freed fs: both callers only reach live nodes.

## `funcall_scratch_pop_free`

- hash: 544b62f301
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Unlinks fs from funcall_scratch_stack (anywhere in the list) and frees it.

**Needs.**  1. fs is live (allocated, not yet freed).
2. If fs is not found on the list, freeing it is still right (never linked or already unlinked).
3. saved_arg_count is final and within the allocated cap.

**Checked by.**  1. call.c:1808-1809 push, 3505 sole caller, pairs with it.
2. loop 81-88 handles any position, no-op when absent.
3. call.c:3504 sets count from the bounded local.

**Tried.**  out/calls.c, out/bench.c (verifier): all 7 lines ran, judge `same`.

**Open.**  Error paths (longjmp out of a call) skip the pop; free_all at state.c:475 reclaims them.  Not tried with a program: no way found to leave a stale entry that tccgen_finish does not free.

## `funcall_scratch_free_all`

- hash: f613fa3ef1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees every node left on funcall_scratch_stack and empties it.

**Needs.**  1. Reads next before freeing the node.
2. Stack head is reset so no dangling pointer stays.

**Checked by.**  1. line 96 before 97.
2. line 98 advances head to next, ends NULL.

**Tried.**  out/calls.c, out/bench.c (verifier): only the empty-list path ran (not 96-98), judge `same`.

**Open.**  Only run from tccgen_finish; a scratch live during a nested compile would be freed early, not reachable here.

## `tccgen_init`

- hash: 2a75fec1e7
- status: draft
- report: tccgen-finish-keeps-yasc-borrow-tables.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Resets vstack, string literal pool, yasc source/default tables, builds the basic CTypes and the old-style function types, initialises initstr.

**Needs.**  1. Every per-unit table the front end keeps is reset here or in tccgen_finish.
2. char_type signedness follows s1->char_is_unsigned.
3. Syms pushed here live as long as the unit.

**Checked by.**  1. str_lit_pool_reset, yasc_src_reset, yasc_default_reset are called; the yasc borrow table is NOT reset (open report).
2. lines 164-165, pointer types derived after.
3. NOTHING checked here; sym_push lands on global_stack, freed at finish.

**Tried.**  out/calls.c, out/bench.c (verifier): all 42 lines ran, judge `same`. 3 not tried specifically (sym_push into global_stack and its release in tccgen_finish).

**Open.**  Per-unit state kept elsewhere (yasc borrowing table) is not reset here.

## `tcc_bench_log_phase`

- hash: 81b60e4e8a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds elapsed to *total_time and bumps *count when benchmarking is on, then logs.

**Needs.**  Trivial: none beyond the types (callers pass valid counters; "off" returns before any write).

**Checked by.**  none beyond the types.

**Tried.**  out/bench.c (verifier, `#pragma comment(option, "-bench")`): 5 of 6 lines ran, judge `same`.

**Open.**  nothing.
