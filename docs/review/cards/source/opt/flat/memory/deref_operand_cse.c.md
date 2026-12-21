# source/opt/flat/memory/deref_operand_cse.c

## `docse_apply`

- hash: c0b251fc0e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Inserts `Tv <- <read of the first use>` in front of an entry's first use, rewrites every recorded use to `Tv` and returns 1; returns 0 if that first use is an entry point.

**Needs.**
1. Every recorded use reads the same address, width and signedness as the first use.
2. The address vreg and the memory are unchanged from the first use to each later use.
3. The first use dominates every other use: no way into the region other than through the first use (jump, switch, asm goto, computed or non-local goto, setjmp).
4. No jump lands on the first use, as the inserted load would be skipped.
5. The read is not volatile.
6. `Tv` carries the narrow value extended as the original read extended it.
7. The recorded indices and `src1`/`src2` sides are still right at the time of the rewrite, also after earlier entries inserted.
8. Every index-based table (jump and switch targets, labels, scopes) follows the insertion.
9. The inserted load may stand there: it does not break flags or an adjacent instruction pair.
10. The new quad collides with no side table keyed by `orig_index`, and has a sensible source line.
11. The operand pool offset fits `operand_base`.

**Checked by.**
1. `deref_operand_cse.c: docse_record` (base vreg, btype, is_unsigned). Offset is part of the address vreg.
2. `deref_operand_cse.c: docse_clobbers`, `docse_defs_tracked_base`, `docse_ends_region`, called from `tcc_ir_opt_deref_operand_cse`.
3. `deref_operand_cse.c: docse_entry_map` and the flush at `entry_map[i]`; computed goto by the `IR_FN_IJUMP` bail; asm goto relies on `is_jump_target`; setjmp by `docse_clobbers`. Non-local goto: not traced.
4. Line 282.
5. `deref_operand_cse.c: docse_is_temp_deref` (`IROP_AUX_NONVOLATILE`); that the front end sets the bit rightly was not checked.
6. Lines 291-292 (same btype and is_unsigned), codegen of ASSIGN from an lvalue.
7. `deref_operand_cse.c: docse_flush` (indices and entry map shifted).
8. Line 301, `ir_insert.c: gsym_cse_insert_before`.
9. NOTHING (holds as long as ASSIGN of a deref is a plain load).
10. NOTHING: line 297 leaves `orig_index` 0 and `line_num` 0, though `tcc_ir_fresh_orig_index` exists for inserted instructions.
11. NOTHING in this function (`tcc_ir_pool_add` returns int; `TCC_IR_SMALL_QUAD` has a 16-bit `operand_base`).

**Tried.**
- 9: shifts, division and modulo through pointers beside compares, 64-bit add and switch (s2.c, s3.c, s4.c, p1.c): same.
- 10: asm goto back to a label at instruction 0 and later labels (ag3.c, ag4.c, ag5.c): same. No `-g` line-table check.
- 11: not run (needs a function with over 65535 pool operands).
- 1, 2, 6, 7: char/short of both signs, src2 uses, interleaved entries, base reassigned, store through an alias (s2.c, s3.c, p1.c): same; attacked, not guarded by these runs.
- 4: loop head at instruction 0 reading `*p` (z1.c): line 283 declined; judge says "missed" because nothing was rewritten.

**Open.**
- Reach is narrow: `ssa:cmp_loads`/`ssa:sym_loads` turn most embedded reads (CMP, ADD, SUB, MUL, logic) into LOADs before this pass. The programs that reached it used shifts, `/` and `%`. `tests/ir_tests/471_deref_cse_nop_join.c` no longer runs this function (0 of 25 lines).
- `orig_index` 0 also aliases `orig_ir_to_code_mapping[0]`, `barrel_shifts[0]` and the other side tables. No consumer that miscompiles was found, but not every one was read.
- Non-local goto, `-g` output, volatile bit origin and the on-device `TCC_IR_SMALL_QUAD` build were not looked at.
- Lines 290, 295 body and 302 are failure paths that did not run.

## `docse_is_temp_deref`

- hash: 09b60d428d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and the base vreg when op is a non-volatile, single-word integer (INT8/16/32), non-complex `[vreg]` deref whose base is a TEMP or PARAM.

**Needs.**  1. op really is a plain vreg-addressed lvalue, no offset carried by the operand.
2. The read is not volatile.
3. btype is a single word, so one TEMP can stand for it.
4. Base vreg is a real vreg.

**Checked by.**  1. line 117 (tag, is_lval, local/llocal); an offset would need a different tag.
2. line 119 (IROP_AUX_NONVOLATILE; absent = declined).
3. line 124 and 126.
4. lines 129-133.

**Tried.**  Programs c1.c, c2.c, ag1.c (judge: same). In every run the embedded `CMP T***DEREF***` forms are rewritten into LOAD by the SSA passes before ra_resolve_phis (dump), so line 119+ was never reached: the function was only run on non-deref operands. Could not make an embedded deref survive to the pass at -O2.

**Open.**  Whether any embedded deref reaches this pass at all after GVN; if not, the pass is dead and its conditions are untested.

## `docse_clobbers`

- hash: a789c5b112
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when the instruction may write memory (calls, stores, post-inc, block copy, asm, setjmp/longjmp, VLA, builtin apply) or has an lvalue dest.

**Needs.**  1. Every op that can write memory is covered, including ones that write memory through a vreg dest rather than an lvalue dest.
2. Returns-twice ops end the region.
3. A read inside the clobbering instruction is not recorded (call site continues).

**Checked by.**  1. explicit list 145-163 plus catch-all 169-172 (dest is lval). Atomics go through calls or INLINE_ASM.
2. lines 156-159.
3. deref_operand_cse.c: tcc_ir_opt_deref_operand_cse line 392.

**Tried.**  Read the op list in tccir.h: no other op with a memory side effect and a plain vreg dest found (PREFETCH, SWITCH_LOAD, INIT_CHAIN_SLOT/SET_CHAIN not examined for stores).

**Open.**  INIT_CHAIN_SLOT / SET_CHAIN (nested-function static chain stores to the frame) not in the list and has_dest may be 0; not checked whether they can alias a deref'd base.

## `docse_ends_region`

- hash: 18f60be035
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 for JUMP, SWITCH_TABLE, RETURNVOID, RETURNVALUE.

**Needs.**  none beyond the types

**Checked by.**  none needed: ending a region is the safe direction; IJUMP is excluded by the caller (line 360), JUMPIF is handled by entry points.

**Tried.**  nothing needed

**Open.**  nothing

## `docse_entry_map`

- hash: dee358bbfe
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Builds a per-instruction byte map of every instruction that can be entered other than by fall-through: is_jump_target, JUMP/JUMPIF destinations, switch-table default and entries.

**Needs.**  1. Every entry point is marked, including hidden ones (computed goto, asm goto labels, setjmp re-entry).
2. Indices stay in range.
3. The map is size n and zeroed.

**Checked by.**  1. lines 201-218; computed goto bails at deref_operand_cse.c:360 (IR_FN_IJUMP). asm goto labels: ag1.c relied on is_jump_target for the label; no evidence of a miss. setjmp re-entry: SETJMP is a clobber (line 156).
2. lines 206, 212, 217.
3. line 195 (tcc_mallocz).

**Tried.**  ag1.c: asm goto over the first of two reads of *p, label before the second. Judged 'same' (declared as expected output); but the deref never reached recording because no embedded deref survives to the pass, so this proves little.

**Open.**  The asm-goto-entry case was not shown to be covered by an entry marker; only that no program reached it. Open report gdcse-computed-goto-label.md concerns the sibling pass.

## `docse_record`

- hash: 53229cc598
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds a read use to the entry with the same base vreg, btype and signedness, or opens a new entry; silently drops over capacity.

**Needs.**  1. Two uses merged only if they read the same word: same base vreg, same width and sign, and the base unchanged between (caller).
2. Index/src2 flag stored correctly.
3. Overflow of tables drops the use rather than corrupting.

**Checked by.**  1. line 232 compares base_vr, btype, is_unsigned; no offset exists in the operand; redefinition is docse_defs_tracked_base.
2. lines 236, 247.
3. lines 234 and 241.

**Tried.**  c1.c/c2.c with mixed int, signed char, unsigned short reads. Lines 229-249 never ran (see docse_is_temp_deref).

**Open.**  Aux bits differing between uses (ALIGN4_OK/UNDERALIGN) are not compared; the temp copies the first use's operand only. Not exercised.

## `docse_defs_tracked_base`

- hash: 6a261830a2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 when q writes (as a vreg dest) one of the tracked base vregs.

**Needs.**  1. Every instruction that redefines a tracked base vreg ends the region.
2. Instructions with a second vreg def (UMULL/SMULL/UMAAL hi, PACK64) are seen.

**Checked by.**  1. line 263-268 for the dest vreg; memory-writing / post-inc defs are flushed by docse_clobbers.
2. NOTHING: only the dest vreg is compared.

**Tried.**  Reasoned: a 64-bit-result op writes its second vreg as a separate operand; a pointer temp is not normally the high half. No program built, since lines 261-269 never ran.

**Open.**  Second def of multi-result ops (UMULL, SMULL, UMAAL, ADC_GEN) not compared.

## `docse_flush`

- hash: eea68065cc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Materialises each entry with >=2 uses via docse_apply, shifts pending indices, rebuilds the entry map and clears the table.

**Needs.**  1. Pending use indices >= at are shifted by one per insert.
2. The entry map shifts, inserted ASSIGN is not an entry.
3. *cur and *n are advanced.
4. Allocation failure of the map does not desync.

**Checked by.**  1. lines 330-333 (>= at; uses of earlier entries are not shifted, but they were already applied).
2. lines 335-345.
3. lines 346-347.
4. holds by the allocator: tcc_mallocz (driver/libtcc.c:924) memsets the result unconditionally and tcc_malloc_at stops the compiler when out of memory, so it never returns NULL; the `if (em)` at 337 is dead (verifier correction: the earlier NOTHING claim of a short map was false).

**Tried.**  Lines 324-347 never ran in any program (no deref reached recording).

**Open.**  nothing beyond lines 324-347 never running.

## `tcc_ir_opt_deref_operand_cse`

- hash: 000ca0d447
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Materializes repeated non-volatile single-word integer deref reads through a `TEMP` or `PARAM` vreg within straight-line clobber-free regions into a shared `TEMP` `ASSIGN`.

**Needs.**
1. Bails if `n < 2`, pass disabled, or function contains `IR_FN_IJUMP`.
2. Builds `entry_map` from `is_jump_target` (including `tcc_ir_mark_hidden_targets`), `JUMP`, `JUMPIF`, and `SWITCH_TABLE`, and flushes before `NOP` skip when `i > 0 && entry_map[i]`.
3. Flushes and skips recording on any memory write, call, asm, setjmp, trap, or `dest_is_lval` (`docse_clobbers`).
4. Records only non-volatile `INT8`/`INT16`/`INT32` non-complex `TEMP`/`PARAM` derefs in value-read positions (`docse_op_reads_values`), and updates `entry_map` and pending `use_idx` on each insertion.
5. Flushes after recording on `docse_ends_region` or `docse_defs_tracked_base`.

**Checked by.**
1. `deref_operand_cse.c:356-361`
2. `deref_operand_cse.c:363-365, 380-385` (`docse_entry_map` at 193-221; `regalloc_phi.c:962` marks `asm goto` targets)
3. `deref_operand_cse.c:389-393`
4. `deref_operand_cse.c:395-401, 318-350`
5. `deref_operand_cse.c:406-408`

**Tried.**  `out/test_docse_gdcse.c`, `out/test_docse_gdcse2.c` (29/32 lines, `asm goto`, `setjmp`, `signed char`/`unsigned short`, `PARAM` redef), `out/test_gbs_docse_cov.c` (`IJUMP` bail at 361), `out/test_dss_vreg_map3.c` (30/32 lines): all `same`.

**Open.**  Nothing.
