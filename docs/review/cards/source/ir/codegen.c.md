# source/ir/codegen.c

## `tcc_ir_codegen_cmp_jmp_set`

- hash: b14f66e720
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Turns a pending VT_CMP or VT_JMP/VT_JMPI value on vtop into a 0/1 int temp vreg (SETIF / ASSIGN 0/1 diamond on the jump chains) and leaves vtop as that plain vreg.

**Needs.**
1. Every path out of the diamond (fall-through compare, jtrue chain, jfalse chain, VT_JMP chain, plain path) writes the SAME dest vreg with the correct 0 or 1.
2. The jump chains (jtrue, jfalse, VT_JMP c.i) are backpatched to the right arm and the end jump lands after the last arm.
3. No later ASSIGN is coalesced into the last arm only (dest has two defs): basic_block_start is set after the diamond.
4. The SETIF condition is the compare's cmp_op, with no flag-clobbering instruction between the compare and the call.
5. vtop is the value the chains belong to (jtrue/jfalse/c.i not stale, no deeper vstack entry also a pending flag value).
6. The result has no stale r/sym/offset/lvalue bit on vtop (vr set, r = 0), and the type of vtop can hold 0/1.

**Checked by.**
1. 859, 878, 894, 904, 914, 927 (same dest on every put); 942, 948, 960 for VT_JMP.
2. 887, 901, 906, 918 (jtrue/jfalse/skip/end); 958, 962 for VT_JMP.
3. 919 and 984 (bb_start); comment 964-983 names the concrete past bug.
4. NOTHING here: SETIF is put straight after reading vtop->cmp_op (878, 927); that no flag-clobbering IR sits between compare and call is the callers' job (call.c:2023, vstack.c:54), which I did not read.
5. NOTHING (only vtop is read; callers are responsible for deeper vstack entries; not read).
6. 930-931, 985-986 (vr set, r=0); type is left as the caller had it.

**Tried.**  (4) int, unsigned, long long, float, double, pointer compares inside `||`/`&&`/`!` chains (out/a1.c, a3.c, b1.c, c1.c): same at all levels.
(5) chains as args with other pending args, variadic, nested calls, array index, operands of binary ops (out/e1.c, c1.c): same.
(1,2,3) nested and/or/not shapes giving jtrue+jfalse together (out/b1.c; lines 898-906 ran) and constant-folded dead arms giving VT_JMP (out/d1.c, a3.c): same.
Contexts: assignment to int/char/short/_Bool/volatile/static/member/array element, return, switch, ternary, casts to 64-bit/double, loops, initializers, compound literal, inline args (a2, c1, c2, d1): same.
e1.c first gave "o0" only because my variadic call read a long long as int (UB); I fixed the program and it was then "same".

**Open.**  No programs for vector compares (vector.c), defer.c:265, ret.c:769, or a pending chain with a deeper vstack entry that is also a flag value. Callers' guarantees for 4 and 5 not read. No bug found.

## `tcc_ir_codegen_backpatch_jumps`

- hash: 2e9c10a3c1
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  After the real codegen pass, patches every emitted JUMP/JUMPIF branch to its target's code address (using the threaded/inverted target in `retarget` when set) and fills each switch table's 32-bit entries with `(target_addr | thumb bit) - table_start`.

**Needs.**
1. `ir_to_code_mapping[i]` of every JUMP/JUMPIF that is patched is the address of its emitted branch instruction.
2. A JUMP/JUMPIF the real pass did not emit (dropped, hopped, span-empty, orphaned) is flagged `jump_elided & 2`, so it is not patched at a stale address.
3. `ir_to_code_mapping[target]` for every target (index 0..n, n = epilogue) is final (after pad/widen/pool flush) and is the first emitted byte at or after the target.
4. A target outside 0..n is skipped, not read out of the mapping (mapping has n+1 entries).
5. `retarget[i]` (threaded/inverted form) names the target the emitted branch kind (cond, CBZ) really goes to; -1 means "use the IR dest".
6. `dest.u.imm32` is the jump index (ARM: imm32 operand; same as `irop_get_imm32`).
7. Switch: `table_code_addr` is the address of that table's data in the real pass, and each table is emitted once (one SWITCH_TABLE op per table id); `table_code_addr` of a table not emitted is <= 0.
8. Switch: every entry target is a valid IR index or the epilogue; the table data is not moved after emission (pool flush between dispatch and table).
9. `tcc_gen_machine_backpatch_jump` can encode the distance (branch range / widening done earlier).

**Checked by.**
1. codegen.c: tcc_generate_code lines 6992, 7008, 7040 (set in the JUMP/JUMPIF cases), not in this function.
2. line 1841 (flag test); the flag is set by the caller at 6756, 6784, 6969, 6978; an ICE check at 7313 guards the dropped span.
3. codegen.c: tcc_generate_code line 5121 (pad before the address is taken), 7755 (epilogue); pad widening guards at 5090-5110.
4. line 1851 (`< 0 || > n`).
5. NOTHING in this function (caller 6983-7027 computes it and mirrors it in the rehearsal; `ir_codegen_jumpif_form`).
6. NOTHING (the 64-bit pooled case is handled by `irop_get_imm32` in the emitter but not here; ARM operands are never pooled for a jump index).
7. line 1869 (`table_start <= 0`); `table_code_addr` is written only in the real pass (arm-thumb-emit.c:902; the dry passes only advance `ind`), so no stale value from a dry pass. One op per table id: NOTHING.
8. line 1877 (range, else epilogue); the table is kept contiguous with its dispatch by `tcc_gen_machine_reserve_pool_bytes` (codegen.c 7058).
9. NOTHING here (backend `tcc_gen_machine_backpatch_jump`, branch_opt in the dry pass).

**Tried.**
- 7 (one table per op): switch inlined twice (a1.c), loop with switch (b1.c), three switches in a function (a2.c, d2_*): same. Loop unroll refuses switch loops (loop_unroll.c 1131, SWITCH_TABLE is a branch op), so I found no way to duplicate a SWITCH_TABLE op.
- 1,3,5: jump threading, hops, inverted JUMPIFs, phi-copy-only join blocks, continue/break/goto (b2.c, c1.c, t1..t4, m1..m3): same; line 1848 (retarget) ran in c1.c.
- 9: 6/60/400-statement bodies over conditionals, loops, switch (d0..d2): same (branch-range widening held).
- 1-3,8: 48 random structured programs (gen.py, gen3.py: nested if/for/do/switch/break/continue/return; g11-g34, m200-m212 judged): same; the 1.1 MB h103 and the two h101/h102 (too many vregs) are resource limits, not judged evidence.
- Computed goto / label addresses with threading (e1.c): same.

**Open.**
Weak on lines 1852 and 1880 (out-of-range target, never ran: no program produced a table entry or jump with an index outside 0..n). x86_64 path (`irop_get_imm32` for I64 jump operands, `dest.u.imm32` raw) not looked at. Condition 7 (a table op emitted twice) is attacked but I never produced duplicated SWITCH_TABLE ops. IJUMP-heavy code ran only once.

## `tcc_ir_codegen_generate`

- hash: a0bb06fc53
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites+reports

**Says.**  Lowers the post-RA IR of one function to Thumb-2: sizes the frame (outgoing/nested-call/scratch areas), runs a discovery dry pass, a rehearsal pass and the real pass, fusing neighbouring IR ops (CBZ, SUBS, UMLAL, MUL+ADD, LDM/STM, LDRD/STRD, predicated ALU), dropping/threading/inverting jumps from the rehearsal's layout, then backpatches jumps and the epilogue.

**Needs.**
1. A fusion that consumes IR op i+k (CMP, ADD, SELECT, STORE, LOAD, ASSIGN) must not swallow a branch target: no jump may land on a skipped op.
2. A fusion that rewrites a result (MUL+ADD, UMULL+ADD to UMLAL, ADD/SUB/AND to flag-setting form) must have the intermediate used nowhere else.
3. A CMP elided by a flag-setting op (ADDS/SUBS/ANDS, CMP+SUB to SUBS, CBZ, SUBS+IT) must see the same flags as the CMP would, on every path to the consuming JUMPIF/SELECT.
4. A CBZ/CBNZ and a narrowed forward branch must reach their target in the real pass (range, pool flushes, inline asm of unknown size, dry-versus-real drift).
5. A JUMP/return jump dropped, a JUMPIF inverted over a jump, a branch threaded, an orphan JUMP elided: only code-free ops (in the real pass too) lie in the span, nothing else branches into it, and no label address / asm goto / IJUMP / switch table lands there.
6. Frame areas (outgoing args, dyn windows, nested-call saves, scratch saves, demoted slots) are sized and placed so every SP/FP-relative address agrees in all three passes.
7. Nested-call saves cover every R0-R3 value live across a call (liveness before the first FUNCPARAM and after the call, plus caller_save intervals).
8. LDM/STM and LDRD/STRD block copies keep the order semantics of the loads-then-stores they replace (overlap, word registers dying at their store, base register not in the list, no volatile).
9. Tail-call-only / leaf flags are consistent with what is emitted (epilogue present when a return or branch targets it; LR saved when a scratch or a noreturn call needs it).
10. The pass state (flags_live, skip_cmp/select, cbz_*, or_flag, spill/imm/mov_equiv/strldr caches) is reset at every branch target and in every pass; a skipped op does not leave a stale index.
11. The phase-3 scratch-conflict fixup (reassign/demote/spare) leaves allocation, prologue mask and frame consistent for the real pass.

**Checked by.**
1. 5260-5268 (MUL+ADD: not jump target, next_nonnop_no_label); 5430-5436, 5465-5467 (UMULL); 5516-5517 ir_codegen_cmp0_fuses(branch_target_reset); 6064-6073 (STORE STRD checks both is_jump_target and branch_target_reset); 5912-5914, 5944-5946, 5971-5973 (spill block copy: is_jump_target only, but next_nonnop_no_label returns -1 over a flagged NOP); ASSIGN LDRD/STRD 6829-6831 and 6887-6889 and LOAD_INDEXED LDRD 6178-6181 check is_jump_target only, not branch_target_reset (attacked, not guarded: no program found where is_jump_target is clear on a branch target at -O1+); copy scans: ir_codegen_copy_word_access rejects flagged ops (helper, line 3744).
2. 5301-5305 ir_codegen_vreg_used_elsewhere (MUL+ADD); 5436 ir_codegen_count_vreg_uses == 1, 5472 (UMLAL); temp_dies_at_store 5934, 5967, 6006-6009 (spill block copy).
3. 5603-5651 (CMP+SUB to SUBS: same vreg, same immediate, no target in (sub, jumpif], no volatile); 5788-5796 (AND); 5336-5356, 5568-5589 (CBZ via ir_codegen_cbz_form, helper); 5659-5727 (64-bit EQ/NE, follows ASSIGN/JUMP). NOT guarded: a jump target on a NOP or identity move between the CMP and the SUB (5611-5614, 5623-5626 skip those without a target test), only attacked (b1.c, b2.c ran 5618-5651 and agreed).
4. cbz_forward_ok_biased in arm-thumb-call.c (helper: bounds from rehearsal, rehearsal_range_has_asm, 64-byte cushion); asm1.c sweeps asm sizes 10..1200 nops across CBZ and narrowed branches.
5. 6963-7045 plus helpers 1520-1800 (jump_hopped, thread_target, jumpif_hops_jump, mark_orphaned_jumps: label_addr/asm_goto/IJUMP bail-outs 1494, 1763-1766); ICE guards 6753-6755, 7310-7313.
6. 4341-4357, 4373-4392, 7596-7614, 7652-7695; per-pass save/restore of loc and bases 7349-7353.
7. 4159-4243 (need_save = arg regs & live_before(first_param-1) & live_after(i+1) | caller_save_mask_at). Depends on the liveness table being exact: not independently verified.
8. 3763-3857 helpers (word access, scans) and reg_block_copy / interleaved_word_copy in arm-thumb-call.c (list & dst_base reject, ascending order, overlap truncation 3961-3965); volatile via copy_word_access 3752.
9. 4258-4262, 4294-4326, 4398-4428, 7764-7771 (epilogue when num_return_jumps or epilogue_branches); the epilogue_branches counter does not count a switch-table entry or a CAS exit to the epilogue (6993, 7009, 7041 count JUMP/JUMPIF only): attacked in t1.c, no break.
10. 5058-5062, 5189-5200, 4969 (cbz_enabled), per-pass declarations 4941-4952 (reset every pass).
11. NOTHING independent: code 7449-7600 was reached only by j1.c (integer DCT, tables, pinned params), which agreed; 7508-7512 (demotion) and 7573-7589 (spare scratch) never ran.

**Tried.**
- 1,3: a1.c, b1.c, b2.c (counted-down loops `n >= K` with break/continue/goto, n read after loop, two loops on n, 64-bit n, narrow n, large K, pointer bump) with lines 5618-5651 (SUBS fusion) running: same.
- 1,3: a4.c 64-bit EQ/NE, SETIF/SELECT, subs+it, or-flag shapes: same.
- 2: m1.c mul-by-const+add with the product reused, UMLAL shapes with accumulator reused, signed/unsigned, store form: same (5454-5459 ran).
- 4: g_A.c..g_D.c (63 functions each, bodies of 1..63 statements with pool constants between a CBZ/CBNZ/b<cond> and its target), asm1.c (nop sweeps 10..1200 inside if/else/while): same.
- 5: r1-r4, r11-r14 random structured control flow (if/else, loops, break/continue, switch with fallthrough, goto, early return, 64-bit compares, narrow vars, calls); hop/thread/orphan lines 6969-6987 and 7025 ran: same.
- 6,7: a3.c (nested calls with live R0-R3), c1.c (big by-value structs, doubles, alloca, VLA across calls), d1.c (outgoing args > TCC_DYN_ARGS_MIN windows with locals and incoming stack args, lines 4345-4356 ran): same.
- 8: m2.c, n1.c (struct copies 3..40 words, memmove with overlap both directions, p[i+1]=p[i] chains, copies through the same base): batched/block/LDRD paths ran: same. Interleaved copy (5887-5895) did not run through LOAD/ASSIGN; ran only via LOAD_INDEXED lines.
- 8: s1.c (adjacent stores/loads through pointers and frame arrays, a branch target between them, goto into the second store): STRD/LDRD indexed lines ran: same. rp.c (18 rotating live values, forces ASSIGN LDRD/STRD 6825-6922): same.
- 9: t1.c tail-call-only with multiple returns, switch of returns, void variants: same.
- 11: pr.c, pr2.c (full register file plus 64-bit, double, div, big frame, switch, memcpy), j1.c, j2.c (jpeg-style DCT/colour conversion, soft float, 64-bit): j1.c reached the fixup, same; the others never reached 7449.

**Open.**
- Lines read in detail: 3987-5240, 5240-5760, 5860-6040, 6738-7130, 7253-7811. Not reviewed: 5760-5860 only skimmed, 6040-6740 (STORE and the indexed load/store peepholes, LOAD_INDEXED/STORE_INDEXED scale forms 6455-6700 mostly never ran: 6513-6718 not covered by any program), 7131-7253 skimmed.
- Never ran: 4018-4020 (orig mapping), 4041-4044, 4297-4302 (noreturn LR), 4323-4325, 4420-4427, 4665-4783 (can_skip_dry_run paths all but the first), 4800-4810 (cross_jump_alloc in the skip path), 7004-7012 (CAS jumpif), 7046-7057 (IJUMP), 7155-7225 (setjmp, builtin_apply, chain), 7243-7251 (BLOCK_COPY), 7508-7512, 7573-7589. Cards without hits there are "weak".
- The skip-dry-run path (4653-4812) is reached only for a function with no forward branch and spare registers; none of my programs reached its inner demotion lines.
- Open question: only is_jump_target is checked (not branch_target_reset) before ASSIGN LDRD/STRD (6831, 6889), LOAD_INDEXED LDRD (6181), spill block copy (5914, 5946) and MUL/UMULL fusions; the STORE STRD site (6070) does check it and says why. I found no input where they differ at -O1 and up.

## `tcc_ir_fill_registers`

- hash: ff6463a47e
- status: draft
- report: none
- by: MiniMax-M4, 2026-12-03
- kind: fact

**Says.**  For each operand of an inline asm statement (`source/ir/codegen.c:1295`) it rewrites the operand's saved SValue into the place register allocation gave it — a physical register, a frame slot with its final offset, the caller's argument area, or a constant — and copies the allocation into `pr0_reg`/`pr0_spilled`/`pr1_reg`/`pr1_spilled`.

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.
1. A vreg in a register: `sv->r` is that register number, and no flag on it changes its meaning.
2. A vreg in a register that holds a pointer to dereference (`old_r & VT_LVAL`, `old_v < VT_CONST`): VT_LVAL stays, so the operand prints `[rN]` and its register stays reserved (`codegen.c:1362`).
3. A vreg with a spill slot or a frame home (`r0 & PREG_SPILLED` or `offset != 0`): `sv->r` is VT_LOCAL with `sv->c.i` the slot's final frame offset — VT_LVAL for a value, no VT_LVAL for an address-of, VT_LLOCAL|VT_LVAL for a pointer deref.
4. The operand's own sub-component offset (a member, an element, `__imag__` of a complex parameter) is added to that base offset, never dropped.
5. A stack-passed parameter with no register and no home: `sv->c.i` is the offset of the *operand* in the caller's argument area, and VT_PARAM is set.
6. A register-passed parameter: VT_LVAL is not kept for the parameter's own value, and VT_PARAM is dropped once it lives in a callee slot.
7. A parameter a nested function captured (`nested_home`): its home is in this frame, so VT_PARAM is not set.
8. VT_PARAM is set only when `c.i` is an offset in the caller's argument area.
9. A local or parameter slot without a vreg is left exactly as it was (`source/ir/frame.c: tcc_ir_asm_frame_ref` pins those slots from `sv->r` and `sv->c.i`).
10. A constant or symbol operand without a valid vreg keeps VT_CONST, VT_SYM/VT_LVAL and `c.i`.
11. A vreg with neither a register nor a slot (dead, or never allocated) is not reported as a location: `old_r`'s front-end register number means nothing after allocation.
12. `pr0_reg`/`pr0_spilled`/`pr1_reg`/`pr1_spilled` mirror the allocation (`codegen.c:1366-1368` un-reserves them).
13. The register number is masked to the register bits.
14. `interval` is not NULL before it is dereferenced.

**Checked by.**
1. 141; the flags 78-79
2. 79, 85 (a register parameter is excluded: 79, 118)
3. 88-136; 103-107 (load against address-of); 113, 118-126 (double indirection)
4. NOTHING — 53 and 73 overwrite `sv->c.i`
5. 46, 53 (the base offset only), 59
6. 66-67, 79, 118, 127-135
7. 132
8. 59 for a parameter with no home; NOTHING for a stack parameter that has one (131-135 sets VT_PARAM with `c.i` = `allocation.offset`)
9. 31-38
10. 144-151, 152-156
11. NOTHING — 88 and 138 are both false and no branch runs
12. 69-72, 33-36, 49-52; NOTHING in 144-156 and in the fall-through, which keep what the SValue came with
13. NOTHING
14. 46 tests `interval &&`; 69 does not

**Tried.**
- Need 4, 5 broken: out/pL.c (`"m"(__imag__ z)`, `float _Complex` on the stack as 5th argument) — judge "o0": host 1073741834, tcc 1065353226 at -O0, -O1, -O2 and -Os, the real part's bits. out/pQ2.c (same operand, `double _Complex`) — judge "o0": host 1717986928, tcc 2576980388. 53 replaces the operand's offset by `interval->original_offset`; `machine_op.c:246-252` keeps that offset for the same case. out/pQ.c is the same shape with both low words 0 and judged "same": insensitive, not evidence.
- Need 11 broken by the known bug `asm-memory-operand-loses-its-address`: out/pI.c (member of a stack struct parameter), out/pJ.c (member of a register struct parameter), out/pY.c (member of a volatile local struct), out/probe0.c (member of a local struct), out/probe2.c and out/pG.c (`"m"(*q)`, `"m"(a[i&1])`) — all judge "hit" at -O1, -O2 and -Os. The saved vreg is dead after a pass rewrote the marker, 88 and 138 are both false, and the front end's register number survives.
- Need 5, 8: out/pA.c, out/pD.c, out/pU.c, out/probe5.c — a stack parameter as an `"m"` or `"r"` operand, with and without `&param` — judge "same", 29 of 54 lines, 47-60 run. The parameter keeps `offset == 0` (pA) or gets a register (pD, pU), so 131-135 never sets VT_PARAM on a frame offset.
- Need 7: out/pE.c — a parameter captured by a nested function as an `"m"` operand — judge "rejected" (clang has no nested functions); armv8m-tcc compiles it at -O0, -O1 and -O2 and the operand reads the parameter's frame slot. Not judged.
- Need 6: out/pM.c, out/pW.c — `__imag__` of a register-passed complex parameter, split and whole — judge "same"; the allocator gives the accessed half its own home, so 73's offset is right there.
- Need 3: out/pS.c, out/pF.c, out/pH.c, out/probe4.c — an operand in a frame slot (address-taken local, `"=m"`, `"m"` on a register parameter) — judge "same", 27 of 54 lines; probe4 runs 111, pS/pF/pH run 89, 103, 106, 113, 118.
- Need 9: out/pX.c, out/pN.c — a local array element operand, volatile and not — judge "same", 24 of 54 lines, 33-37 run.
- Need 10: out/pZ2.c — `"r"(5)` and `"i"(7)` — judge "same", 144-151 run. out/pZ.c (`"m"` on a global and on a global array element) is judge "error": the link fails with "literal relocation out of range", the assembler's literal pool, not this function.
- Need 2: out/probe1.c, out/probe3.c, out/pR4.c, out/pR5.c — `"m"(*p)` with the pointer live across one to four calls and 8 to 14 live values — judge "same", 20 of 54 lines, 85 runs; out/pB.c was rejected (uninitialised t1..t3).
- Not evidence: out/pR1.c, out/pR2.c, out/pR3.c were judge "rejected" (uninitialised t1..t3; `ldr` and a `register ... asm("r4")` variable on the hosts); out/pT1.c stops the compiler at every level with "asm constraint 9 ('=r') could not be satisfied" (twelve `"=r"` outputs, the solver has nine registers), which is not this function; out/pK.c, out/pO.c, out/pP.c were only compiled locally.
- Needs 3 (VT_LLOCAL), 12, 13, 14: out/pC.c, out/pT2.c, out/pR4.c, out/pR5.c — `"+r"`, `"r"` and `"m"(*p)` operands under pressure — judge "same", 19-20 of 54 lines: no operand's vreg was ever spilled, so 125, 134 and the internal error below were not reached.

**Open.**
- 57, 125, 134, 152 and 156 never ran in a judged program; 57 may have run in pL/pQ2, whose verdict carries no coverage.
- 118-126 produce VT_LLOCAL, which `svalue_to_iroperand` rejects ("internal: VT_LLOCAL operand reached the IR"), so a spilled pointer deref would stop the compiler. I could not make a deref base spill: the front end always loads it into a fresh temp right before the asm.
- 141 does not mask `allocation.r0`: with `-mfloat-abi=hard` a VFP register encoding (bit 6 = VT_LVAL) would leak into `sv->r`. The judge builds soft float, so untested.
- 79 and 118 drop VT_LVAL for a deref whose base vreg is a parameter; the front end never gives such an operand the parameter's vreg, so I found no program that reaches it.
- 69 dereferences `interval` without the NULL test 46 has; `vreg.c:319` returns NULL only for hand-built IR.
- The defect in needs 4 and 5 is not filed as a docs/bugs report: its programs are judged "o0" (wrong at -O0 as well) and the task allows a report only for a "hit".

## `try_demote_scratch_conflict`

- hash: 0b088100e2
- status: draft
- report: none
- by: Claude Sonnet 5.5 (medium), 2026-12-04
- kind: fact

**Says.**  Moves the interval that holds register `r` at instruction `insn_i` from the register to a (pending) stack slot, or to its caller-side home if it is a stack-passed parameter, when that frees `r` for at least 4 instructions the dry run had to save around; returns the vreg, or -1 if it did nothing.

**Needs.**
1. The holder is a plain one-register integer vreg: not address-taken, not float/long long/complex, not a register parameter, not phi-pinned, not already spilled, not a coalesced class member, not a rematerialised constant.
2. No other interval uses `r` (as r0 or r1) anywhere in the holder's [start,end], in real liveness and not only in the interval model (a loop-carried value is live outside its interval).
3. The value is right in memory: every definition of the vreg stores and every use reloads, in every kind of instruction that reads or writes it (asm operand, call argument/result, indexed or post-increment operand, narrow type, conditional execution).
4. [start,end] covers every reference of the vreg, so that releasing `r` there releases it exactly where the register used to be needed.
5. Releasing the `r` bit in live_regs_by_instruction over [start,end] frees nothing that something other than this interval needs (loop live-in bits from the refine pass, anchor/spare/static-chain registers).
6. The vreg has one LS interval, and the ir_iv and ls_iv agree on `r`; the caller later gives all of them the same slot.
7. Each instruction that now reloads the vreg finds a scratch register (the freed `r`) although the dry run did not predict that reload; the scratch save area is sized for what is left.
8. The stack slot does not overlap other frame areas (outgoing, nested save, scratch save), and a stack-parameter home still holds the value.
9. The count test (blocked >= 4, 2*blocked > refs+4) only decides whether it pays; it is not a correctness condition.

**Checked by.**
1. codegen.c 2330-2352 (every listed property has its own test; `ir_iv->allocation.r0 != r` at 2346 ties the two descriptions together).
2. codegen.c 2362-2371, over the LS intervals only; for the real-liveness part: NOTHING (it relies on the allocator having made the intervals disjoint).
3. NOTHING in this function; the ordinary spill code of the backend is relied upon (codegen.c 7666-7699 only gives the slot).
4. codegen.c 2354-2357 takes start/end from the LS interval; whether that is all of the liveness: NOTHING.
5. codegen.c 2447-2450 clears the bit only inside [start,end]; the loop-live-in and reserved-register part: NOTHING.
6. codegen.c 2346 (ir_iv side) and codegen.c 7694 (the caller sets the slot of every LS interval of the vreg); that the vreg has only one LS interval: NOTHING.
7. codegen.c 2403-2408 counts only the free registers of the live map, not the reload; the caller skips the scratch-area trim when any demotion happened (codegen.c 7537) and sizes the area from dry_insn_saves and the global bitmap (7626-7660); for the reload itself: NOTHING.
8. codegen.c 7666-7699 (caller); the stack-parameter home (2431-2436): NOTHING.
9. codegen.c 2416, 2420 (performance only).

**Tried.**
- 5 noinline functions with 30 live values and volatile global copies (the 413_scratch_demote_spill shape), in a loop: demotion fires (3 per function); output equal at every level (out/a1.c, e3.c, c*.c, i*.c).
- Same with a call with 5 args in the window, a diamond, a loop-carried value used on a conditional path, `switch`, division, pointer post-increment, indirect call, narrow `signed char`/`unsigned` values, conditional select (a1, b1-b3, g3, k1): "same" (demotion fired in most of them; checked with `-v`).
- Loop-carried locals (vars, several defs) as the demoted holder: out/d3.c, j1.c: "same".
- VLA/alloca frame and a call-heavy frame with nested calls (e1, e2, f3): demotion never fired ("missed"/"same" without the lines).
- Stack parameters (5th to 8th int, narrow, written in the loop) under the same pressure (a2, a3, i1-i4): the demoted vregs are always TEMPs; the parameters are copied to temps first, so the stack-parameter home path (2431-2436) never ran.
- Inline asm: only the host-valid empty asm with "+r"/"r" operands (f1, f2): demotion did not fire; asm host-only files were rejected for ARM mnemonics.
- Condition 7: no program in which a reload needs a second scratch was found.
- The hits in g2.c, h1.c and h5.c do not come from this function (it never demoted there): see the report line.

**Open.**
- Weak: lines 2332, 2338-2347, 2352, 2357, 2370 and 2433-2435 never ran in any program; the demotions that ran were nearly all TEMPs holding loaded globals, and a few loop-carried VARs.
- Conditions 2 (real liveness of loop-carried values against the interval model), 5, 6 and 7 have no line and were not attacked with a program that fires: the allocator and the backend must be reviewed for them.
- The 4-demotion limit and the frame layout of the slots are in the caller (7666-7699) and were not reviewed; only a few programs ran with calls in the window.
- Known bugs met: none from README.md. The `ldrsh` of `unsigned short` through `gens_fusion.c:ir_gen_deref_indexed_fusion` (NEW) was met on the way and is the report.
- 2026-12-04 (Claude Opus 5.5): while attacking this function Sonnet hit an unrelated bug in flat ir_gen_deref_indexed_fusion (unsigned dropped on the scaled-index load), filed as flat-deref-indexed-scaled-load-drops-unsigned.md on that function's card.

## `ir_codegen_flag_window_end`

- hash: ff9f47a014
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-07
- kind: fact

**Says.** Returns the index of the first instruction after `i` that is not a NOP, identity move, or plain load/store whose dest does not name `vreg`, stopping at a CMP, a jump target, or after 8 steps.

**Needs.**
1. `i` is a valid instruction index within `ir`.
2. `allow_stores` is true only when the caller proved `vreg` lives in a register no store can alias.
3. No instruction in the scanned window is a branch target known only through `branch_target_reset[]` (not caught by `is_jump_target`).

**Checked by.**
1. L3052 (loop bound `j < n` where `n = ir->next_instruction_index`).
2. NOTHING.
3. NOTHING (no `branch_target_reset` parameter or check).

**Tried.**
2. 9 programs ran this function (r1_1, r1_2, r1_3, r1_6, r2_1, r2_2, r2_3, r2_5, r2_6); all verdicts "same". No program supplied `allow_stores=1` with a store that could alias `vreg`.
3. No program placed a `branch_target_reset`-only target inside the scanned window; r1_7's back-edge target was before the window. All "same".

**Open.** The `branch_target_reset[]` condition is the caller's responsibility per the comment; no caller was verified to enforce it.

## `ir_codegen_offer_cas_branch`

- hash: ea125cb147
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  After an inline-atomic CALL, if the next two real ops are `CMP/TEST_ZERO` then `JUMPIF EQ` with no label or flag reader in the way, it hands the CMP's operands and the JUMPIF's target to the backend and returns 1 with their indices; the caller then skips the CMP and JUMPIF if the backend fused them into the LDREX/STREX loop's exits.

**Needs.**
1. Nothing can enter between the CALL, the CMP and the JUMPIF (no label, no address-taken or switch/asm-goto entry), so skipping the CMP is invisible.
2. The CMP does not touch a volatile.
3. The branch is EQ and its target is a real instruction index, not inside (i, j].
4. Nothing on the fall-through edge or at the target reads the CMP's flags, however far along.
5. The CMP compares the CALL's own result with the CAS's expected operand (the fused exits are only that test).
6. The CMP operands are values, not loads (lval).
7. The CALL really is an inline 4-byte CAS; the loop's exits then equal the CMP+JUMPIF outcome.
8. A backward target (target <= i) is handled by the backend's branch encoding.

**Checked by.**
1. 3087 and 3094 (next_nonnop_no_label returns -1 at a NOP jump target or reset), 3091 and 3098 (`is_jump_target`, `branch_target_reset`). Computed-goto and asm-goto entries: the is_jump_target flag only, with no line of its own (hidden-entry: NOTHING beyond that flag).
2. 3092 (ir_codegen_op_touches_volatile, CMP only; it covers VAR/PARAM vregs, not temps or memory operands).
3. 3101-3107.
4. 3108, but only the first non-NOP op at j+1 and at target is looked at. A reader after an intervening non-flag op is NOTHING.
5. Not here. thumb_inline_atomic_call: `mach_same_reg(&lhs, rout)` and `cas_branch_expected_is` (arm-thumb-call.c:2812-2814).
6. 3111, 3118.
7. Caller 7137 (symbol callee, value not dropped) and the backend's `fuse` condition (op == AX_CAS && size == 4 ...), arm-thumb-call.c:2812.
8. Partly: arm-thumb-call.c:2916 requires `cmp_ir > call_idx` for the CBZ form, else a conditional jump encoding. Not checked here.

**Tried.**
- a1.c: do-while on a CAS helper (the helper is not the builtin, so it was not fused), same.
- a2.c: do-while with `&&` on a builtin CAS, a CAS in a loop with the break on failure, and a result stored through a pointer; same, the offer reached its end.
- a3.c: backward `goto top` after a successful CAS, a bool result used afterwards, a CAS in a loop with a changing expected value; same.
- a4.c: success and failure arms that set flags (`k > 0 ? k : -k`), a CAS result tested again by `k == 3` and `ok && k > 2`; same.
- a5.c: expected constant 0 (the TEST_ZERO path was not reached: the frontend appears to emit CMP #0), a volatile expected, a CAS in a `for(;;)` with `continue`; same.

**Open.**
- Lines 3124-3126 (TEST_ZERO) and 3112/3119 (lval rejection) never ran in my programs, so they are unchecked.
- Need 4 with a flag reader beyond the first op (two ops after the JUMPIF, as with ra:redundant_cmp), and need 8 with a target at or before the CALL (my programs may not have produced one in the JUMPIF EQ form), were not shown to break. I did not read the redundant_cmp pass to build such a program.
- Weak: the function is guarded mostly by the backend's own checks, and the hosts agreed on every program I ran. No new bug found.

## `ir_codegen_setif_or`

- hash: 2bf489e955
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Decides whether `SETIF t; [t2 <- t]; d <- x OR t` can become a copy of x plus a conditional ORR #1 under the compare's live flags; returns the OR's and the copy's indexes and x.

**Needs.**
1. SETIF's dest is a plain TEMP vreg, not an lval.
2. Between SETIF and OR lie only NOPs and at most one ASSIGN copy of t, so the flags are untouched.
3. Neither the copy nor the OR is a jump target, by any entry, the hidden ones included (computed goto, asm goto, switch table).
4. t (and t2) have exactly one use: the copy, then the OR.
5. The OR has no barrel-shifted operand, and t is exactly one of its operands (not both).
6. x is a plain vreg (not an immediate, symbol, lval or t), and d is not an lval.
7. x and d have the same btype, so the 32-bit ORR #1 on the low word is the whole OR (t is 0/1; a wider copy has zero high bits).
8. The backend can do it: register or spill operands, no 64-bit swap (tcc_gen_machine_can_or_flag, checked by the caller).

**Checked by.**
1. 3163
2. 3166, 3179 (ir_skip_nops_forward); the copy is not emitted, caller 6803
3. 3167, 3180 (is_jump_target flag only; address-taken labels and hidden entries are NOTHING for this flag)
4. 3173, 3184 (tcc_ir_vreg_has_single_use)
5. 3184 (barrel shift), 3188-3194 (x != t)
6. 3194-3195
7. 3195 btype of d vs x; the type of t and t2 is NOTHING (the 0/1 value makes it harmless)
8. codegen.c:7102 (can_or_flag)

**Tried.**
- NOTHING for 3: the dest of a SETIF whose value crosses an address-taken label is a VAR vreg, so 3163 rejects it first. I could not build a case with a TEMP across a hidden entry (out/a2.c, e1.c: the function was reached but returned 0 at 3163).
- 32-bit unsigned/signed/short/char/_Bool flag ORs, shifted x, a 64-bit x OR a zero-extended flag, one OR chain with two flags (out/a1.c, b1.c, b2.c, c1.c): same.
- Spilled x with a large frame, and 64-bit x with register pressure (out/p1.c): same.

**Open.**
- The copy path (3172-3182, a flag copied into a TEMP between SETIF and OR) did run to its end in a1.c, b1.c and p1.c (verifier's judge run: only its early returns 3174, 3177, 3181 did not), all `same`; c1.c ran 3190-3191 (t as the first operand). 3193 (OR with t in neither operand) cannot happen from this call.
- Soft-float use (the sticky-bit OR the backend comment names) was not reached: the compiler-rt helpers are not counted in this file (c2.c, missed).
- Hidden entries on the copy path were not reached.
- Weak: the code ran, but the jump-target rejects (3168, 3181) did not.

## `ir_codegen_count_vreg_uses`

- hash: 32dbc527f6
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-07
- kind: fact

**Says.** Returns the number of operand slots across all instructions that name `vreg` as a source (src1, src2) or MAC accumulator.

**Needs.**
1. `vreg >= 0` (otherwise returns 0).
2. The count includes every operand slot that can read or write `vreg` for the fusion being gated (including dest operands of STORE/STORE_INDEXED and indexed scale operands).

**Checked by.**
1. L3275.
2. NOTHING (dest operands and indexed scale operands are not counted; only src1, src2, and MAC accumulator are inspected).

**Tried.**
2. No program ran this function at all (every verdict lists it as "did not run").

**Open.** This function was never reached by any program. The reviewer identifies Path 6 (dest operands of STORE/STORE_INDEXED and indexed scale operands are not counted), but no program exercised it.

## `ir_codegen_vreg_refs_in`

- hash: 9d4ad39bda
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-07
- kind: fact

**Says.** Returns the number of operand slots of instruction `q` that name `vreg` (dest, src1, src2, MAC accumulator).

**Needs.**
1. `q` is not a NOP.
2. All operand slots including dest, src1, src2, and MAC accumulator are checked.

**Checked by.**
1. L3310–3311.
2. L3312–3320 (covers dest, src1, src2, MAC accumulator).

**Tried.**
1. r2_1 and r2_3 ran 10–11 of 14 lines (not: 3311, 3317–3320). All "same".
2. Dest check (L3312–3313) was reached. MAC accumulator check (L3318–3320) was not reached by any program. All "same".

**Open.** The MAC accumulator check was not exercised by any program. No reviewer-identified path concerns this function's correctness.

## `ir_codegen_vreg_used_elsewhere`

- hash: 8d66bd8828
- status: draft
- report: mul-const-add-fuse-both-addends-mul-result.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if `vreg` is named by any operand slot of any instruction other than its def (`def_idx`) and one consumer (`use_idx`); for TEMPs it uses a per-pass cached count of operand slots minus the slots in those two instructions.

**Needs.**
1. Every operand slot that can read the vreg is counted (dest incl. STORE lval dest, src1, src2, MAC 4th operand).
2. The cached count (built at the first query, reused across passes 0-2) never undercounts: nothing added or retargeted after it was built.
3. The slots subtracted for def and use are exactly the ones belonging to the two instructions; the use instruction must not name the vreg twice (caller then needs both operands to be the MUL result).
4. Non-TEMP vregs (VAR/PARAM) and temps beyond next_temporary_variable take the full scan, skipping def and use.
5. vreg < 0 means "not used elsewhere".

**Checked by.**
1. 3346-3353, 3312-3320 (has_dest/src1/src2 and MAC slot 3).
2. NOTHING independent: comment 3326-3327 claims passes only drop operations; I did not read the passes between codegen passes.
3. NOTHING: 3361-3363 subtracts the use instruction's refs, so `t + t` gives total 0 (open report).
4. 3367-3374.
5. 3332.

**Tried.**
- 1: a1.c, a2.c, a3.c: t = x*C read again after the ADD via store through pointer, store value, loop, switch, goto, call arg, 64-bit widen, double convert, index, asm "+r", ternary, loop-carried reuse: same (26-27 of 34 lines).
- 2: only indirectly, same programs at all levels.
- 4: never ran (3367-3374 not reached: mul dest was always a TEMP).

**Open.**  Slot 3 of SELECT/LOAD_INDEXED/STORE_INDEXED is not counted (3352 only for MAC ops); I assumed it is an immediate and did not build a program. The non-TEMP full-scan path was not run. Whether any pass between codegen passes 0 and 2 adds a reference was not checked. Old local-model card read afterwards only for orientation; no claim of it contradicted.

## `decode_mop_args`

- hash: f2f3d03495
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Builds the MachineOperands (dest, src1, src2, scale, accum) one IR quad needs. For `dest` mode 2 it first tries `ir_codegen_before_ret_peephole`, which can rewrite the live interval's register to R0/R0:R1 (next op RETURNVALUE), to the register of an ASSIGN's destination, or to R0+param_idx (next op FUNCPARAMVAL).

**Needs.**
1. A decoded slot is only used if its spec bit is set. Slots without the bit stay uninitialised and must never be read.
2. A peephole retarget of the dest vreg is only legal if the vreg is defined once, at i (`li->start == i`).
3. RETURNVALUE form: no use of the vreg is left after j that would read the old allocation (it dies at the return), and R0/R1 are free for the load's other inputs (address registers dying at i may be overwritten, 64-bit pair loads must read the address before clobbering it).
4. ASSIGN form: the vreg dies at j (end == j), the target register holds no live value over [i, j], and pair widths match.
5. FUNCPARAMVAL form: the value is consumed only by this call, Rparam_idx is not occupied by another live interval (either half of a pair) over [i, call-1], and param_idx is really the physical register index of this argument (64-bit args, structs, doubles, variadics do not shift it).
6. The peephole's synthetic MachineOperand matches what the register allocation will say at later decodes (the real run reads the dry-run cache).
7. mop_fixup_subcomponent only applies to a sub-component of a register pair, not to DP/ASSIGN operands.
8. The scale and accum operands read at operand_base+3 are in the pool for the ops whose spec asks for them.

**Checked by.**
1. codegen.c: callers pass `spec` per op; the accum read (3450-3451) ran in a1, a3, a4, b1, b3, e1, f1, f2 (verifier's judge run).
2. 2721, 2735/2771/2842: `li->start != i` returns false.
3. NOTHING for "no use after j" (RETURNVALUE form has no `li->end` test, 2735-2739). Pair-address overlap relies on the backend load emitter, not on a line here.
4. 2771 (end == j), 2780-2782 (pair), 2793-2798 (spilled). NOTHING for "target register free over [i, j]" (no ir_reg_conflict call in the ASSIGN form; only the NOP gap between i and j makes it plausible).
5. 2822 (not pair), 2831 (not lval), 2850-2862 (call is next, vreg ends there), 2872 (param_idx <= 3), 2881 (ir_reg_conflict, both halves, 2510). param_idx == physical register for 64-bit/struct/double args: NOTHING here (relies on the encoder of src2).
6. 2744-2750, 2806-2812, 2888-2894 build the operand from the same registers just patched.
7. 2469-2472 (STACKOFF, not struct, r1 >= 0); only src1 mode 2 applies it, 3437.
8. tcc_ir_op_get_scale bounds check at tccir_operand.c:1606; accum at 3450 has no bounds check: NOTHING.

**Tried.**
- a1/a4/b3: calls with up to six int args, each a load, indexed, volatile, repeated vreg, nested call args; same.
- a2/g1/b1/e1: 64-bit and double loads into return, into reassigned variables in loops/branches, address reg in r0/r1; same.
- a3/f1/f2: loads feeding args after or before 64-bit, struct, double, float, printf varargs, also float-abi hard; same.
- b2/b4: float/double/short/char loads to return and to args; same.
- 3450-3451 (accum): ran in 8 of the 12 programs (17 of 17 lines), all `same`; not in a2, b2, b4, g1.

**Open.**  Every line ran (the accum and scale reads too, in 8 programs). Weak: the code ran fully, but all programs were simple and gave "same"; ASSIGN-form register-free condition and RETURNVALUE no-later-use are unguarded by a line but I could not build a program that breaks them.

## `mop_cache_new`

- hash: 2c976a95d0
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-07
- kind: fact

**Says.** Allocates and returns a zero-initialized MopCache with an `at` array of `n` entries.

**Needs.**
1. `n` is a valid allocation size.

**Checked by.**
1. NOTHING (no explicit check; tcc_mallocz handles the allocation).

**Tried.**
1. All programs ran all 4 lines. All "same".

**Open.** Nothing. Trivial allocation.

## `tcc_ir_mop_cache_free`

- hash: d3100e715d
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-07
- kind: fact

**Says.** Frees all chunks, the `at` array, and the MopCache struct.

**Needs.**
1. `cache` is a valid MopCache pointer or NULL.
2. `mc->nchunks` and `mc->chunks` are consistent (no double-free, no out-of-bounds).

**Checked by.**
1. L3502–3503 (NULL guard).
2. NOTHING (assumes caller maintained chunk integrity).

**Tried.**
1. All programs ran all 9 lines. All "same".
2. All programs ran all 9 lines. All "same". No program triggered a double-free or out-of-bounds chunk access.

**Open.** Nothing specific; the function trusts its caller to maintain chunk integrity.

## `mop_spec_mask`

- hash: 7e4cd4a28b
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-07
- kind: fact

**Says.** Returns a bitmask indicating which operand slots a MopSpec describes.

**Needs.**
1. `spec` fields are consistent with the instruction being described.

**Checked by.**
1. NOTHING (pure mapping; correctness depends on caller).

**Tried.**
1. All programs ran all 3 lines. All "same".

**Open.** Nothing. Trivial lookup.

## `mop_cache_record`

- hash: a4fe24c7ff
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-07
- kind: fact

**Says.** Returns a pointer to the cache record for instruction `i`, or NULL if none exists.

**Needs.**
1. `i` is within the bounds of `mc->at`.
2. If `mc->at[i]` is non-zero, the computed chunk index and offset are valid.

**Checked by.**
1. NOTHING (no bounds check on `i`).
2. L3520 (arithmetic on at[i]; assumes valid).

**Tried.**
1. All programs ran all 3 lines. All "same". No program passed an out-of-bounds `i`.
2. All programs ran all 3 lines. All "same".

**Open.** No bounds check on `i`; the caller must ensure `i < mc->n`. No program exercised an out-of-bounds access.

## `mop_cache_put`

- hash: 7085d82936
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-07
- kind: fact

**Says.** Records instruction `i`'s decoded operands into the cache, allocating a new chunk if needed.

**Needs.**
1. `mc` is a valid MopCache.
2. `i` is within the bounds of `mc->at`.
3. `spec` is consistent with the instruction's actual operand layout.
4. Chunk allocation does not overflow memory.

**Checked by.**
1. NOTHING (assumes valid).
2. L3528 (mop_cache_record assumes valid i).
3. NOTHING (caller's responsibility).
4. L3531–3541 (chunk growth logic).

**Tried.**
1. All programs ran 23 of 24 lines. All "same".
2. All programs ran 23 of 24 lines. All "same".
3. All programs ran 23 of 24 lines. All "same".
4. Line 3536 (cap clamping to MOP_CACHE_CHUNK) was never reached. All "same".

**Open.** Line 3536 (cap clamping) was never exercised. No program triggered the cap condition.

## `mop_cache_get`

- hash: cfb98d5c19
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-07
- kind: fact

**Says.** Replays instruction `i`'s recorded decode into `*a`; returns 0 when not recorded or when the record lacks a slot the spec requires.

**Needs.**
1. `mc` is a valid MopCache.
2. `i` is within bounds.
3. The record's mask covers all slots the spec requires.

**Checked by.**
1. NOTHING (assumes valid).
2. L3559 (mop_cache_record).
3. L3560 (mask check).

**Tried.**
1. All programs ran 12 of 13 lines. All "same".
2. All programs ran 12 of 13 lines. All "same".
3. Line 3561 (return 0 on miss or mask mismatch) was never reached. All "same".

**Open.** Line 3561 (the miss/mask-mismatch return path) was never exercised. No program hit a cache miss or mask mismatch.

## `ir_decode_cached`

- hash: 79276f57e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the decoded MopArgs of instruction i: in the real run (pass 2) with the cache on, the record stored by the dry-run, otherwise a fresh decode_mop_args(), which the dry-run (passes 0 and 1) also stores.

**Needs.**
1. A replayed record equals what a fresh decode would give in the real run (no allocation, spill or peephole decision changed since the put).
2. A replayed record has every slot the requesting spec asks for (a slot the record lacks means re-decode).
3. A record is used only for the same decode "flavour": dest==2 (return peephole) / src1==2 (subcomponent fixup) records are not replayed for a spec of 1 or the reverse, since the mask ignores the level.
4. A record never recorded, or recorded as the empty sentinel (the skipped-instruction case), is re-decoded rather than returned.
5. mop_cache_put overwrites the record of i in place when the mask is the same, so the real run sees the last (pass 1) decode, not pass 0.
6. Callers that decode a neighbour instruction (next_j, store_i, ...) pass use_mop_cache=0 and mop_cache=NULL, so they neither read nor put and cannot corrupt record i.
7. A cache dropped when the interval table is mutated (any_fixup) or instructions are merged (cross_jump_alloc) is never read: use_mop_cache is 0 / the pointer NULL.

**Checked by.**
1. codegen.c 3587-3603 (replay), 7580-7591 (cache freed when intervals mutate). Only partly: allocation patches by the return peephole persist from the dry-run, and the comment 3577-3586 claims this is why everything is replayed. Not proven for every peephole that can differ between passes.
2. codegen.c 3560 (mop_cache_get: spec mask & ~record mask).
3. NOTHING. mop_spec_mask (3511-3515) maps dest 1 and 2, src1 1 and 2 to the same bit. Safe today only because the callers with a different level on the same i all pass no cache (3760, 5274, 5442, 5920).
4. codegen.c 3601-3602 (dest.kind / src1.kind != NONE); a record that has neither because the instruction really has neither (a spec with only src2) is just re-decoded, harmless.
5. codegen.c 3529 (same mask -> same record), 3547-3552.
6. codegen.c 3760, 5274, 5442, 5920 (use_mop_cache=0, cache NULL).
7. codegen.c 7587-7591, 7728-7731.

**Tried.**  (4 files, judge: all `same`, 9 of 9 lines of ir_decode_cached ran in each)
- out/a1.c: LOAD followed by RETURNVALUE / ASSIGN / FUNCPARAMVAL (int, 64-bit pair), plus 900-int and 300-long-long volatile frames to push the frame size up.
- out/a2.c: conditional-defined temp then ASSIGN (li->start < i), loops with load+copy, load feeding call args.
- out/b1.c: MLA loop, indexed loads of u16/s8, returns of i64/double/float, store then reload, 10-live-value register pressure.
- out/b2.c: struct of two floats, _Complex float sum, select with load, indirect call with 5 args (stack arg), 64-bit compose from two loads.

**Open.**  Condition 1 is the real risk and was not shown false: it depends on which peepholes and fixups run between the dry-run and the real run (the STRD-spill fusion, whose frame offset differs by pass, was not specifically reached; large frames gave no difference). Condition 3 is latent (no caller currently triggers it). decode_mop_args, machine_op_from_ir and the peephole bodies were not reviewed beyond what code.md shows. Did not read the earlier local-model card.

## `ir_decode_at`

- hash: 59f85a9884
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-07
- kind: fact

**Says.** Calls ir_decode_cached with fields extracted from an IrDecodeCtx.

**Needs.**
1. `c` is a valid IrDecodeCtx with consistent fields.

**Checked by.**
1. NOTHING (caller guarantees).

**Tried.**
1. All programs ran all 3 lines. All "same".

**Open.** Nothing. Trivial wrapper.

## `ir_codegen_reserve_scratch_area`

- hash: 7c9b6d6717
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-07
- kind: fact

**Says.** Carves a save area of `slots` registers out of the frame, updating `loc` and setting base offsets for outgoing/nested call areas.

**Needs.**
1. `slots >= 0`.
2. `ir` has valid frame layout state (call_outgoing_size, call_nested_save_size are consistent).
3. The frame layout ordering (outgoing at bottom, nested above, scratch above) is maintained.

**Checked by.**
1. NOTHING (no check on slots).
2. NOTHING (assumes valid ir state).
3. L3653–3662 (conditional layout logic).

**Tried.**
1. No program ran this function (all verdicts list it as "did not run").
2. No program ran this function.
3. No program ran this function.

**Open.** This function was never reached by any program. No reviewer-identified path concerns this function.

## `ir_codegen_temp_uses`

- hash: fa11507e00
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns an array, indexed by TEMP position, of how many operand slots name each TEMP across all non-NOP instructions (plus one for a phi-pinned TEMP), so a copy peephole can tell that a loaded temp's only use is its STORE.

**Needs.**
1. The array is large enough and zeroed for every TEMP position that can occur (n = next_temporary_variable).
2. Every operand slot that can hold a TEMP is counted: dest, src1, src2, and the fourth slot of MAC ops, LOAD/STORE_INDEXED and SELECT.
3. NOP'd instructions are not counted, and the slots of live ones are not over-read (pool bounds).
4. Counts are still true when read: no later pass in codegen adds a use of a TEMP or retargets operands after the one-time scan.
5. A TEMP read under another name (phi-pinned register shared by reload_elim or an identity phi copy) is counted.
6. The ops with a fourth pool slot that the list omits (LOAD/STORE_POSTINC, FMA family, SMLA*) are either listed or have a slot that can hold no TEMP.

**Checked by.**
1. codegen.c:3669-3670 (n clamps to 1; mallocz); positions >= n skipped at 3683.
2. codegen.c:3676-3679 (has_dest/src1/src2 from irop_config + 4th slot).
3. codegen.c:3674 skips NOP. No pool bounds check on operand_base+k: NOTHING (relies on the verifier irverify.c:73).
4. NOTHING (the array is built once at codegen.c:4907, before the passes loop; peepholes that rewrite operands during the passes are not shown to keep it true).
5. codegen.c:3694-3702 (phi_pinned adds one use).
6. tcc_ir_op_is_mac covers MLA/UMAAL/FMA/FMS/FNMS/SMLA*; POSTINC slot 3 is the increment, built from an ADD's immediate src2 (regalloc_post.c:1850-1865, k in 1..255), so it holds no TEMP: regalloc_post.c.

**Tried.**
- out/t1.c: chained struct copies `*x = *y = *z` and re-copy: same.
- out/t2.c: struct copy to two destinations plus a field read of the loaded source, swap via temp: same.
- out/t3.c: loop copying a struct while a field of the temp is used again, struct returned by value: same.
- out/t4.c: conditional modification of the temp before the store; temp stored twice and read: same (all 24 lines ran).
- out/t5.c: 6-word struct held across a loop, returned field of the copied temp, store then copy back: same.
- out/t6.c: short-member struct copy to two places, goto path between load and store: same.
None of these reached line 3701 except t4 (phi_pinned branch ran once); no hit.

**Open.**  Weak: the function is 39 lines and ran on every program, but I could not build a program that makes it miscount; six programs, all agreeing. Not shown: whether a pass between the scan (codegen.c:4907) and the peephole (5868, 5934, 5967) rewrites operands (condition 4), whether the batched-word-copy peephole's other conditions (consecutive offsets, a store between load and use) are right; those are in other functions. No pool bounds check at 3682 (condition 3) relies on the verifier. No new bug; no report applies.

## `ir_codegen_temp_dies_at_store`

- hash: d040b8b998
- status: draft
- report: none
- by: qwen3.8-flash-next + qwen4-35b-a3b (local next35), verified by qwen3.8-flash-next, 2026-12-07
- kind: fact

**Says.** Returns 1 if `vr` is a TEMP vreg with exactly 2 operand uses (its def and its store), meaning it dies at the store.

**Needs.**
1. `uses` is a valid non-NULL array of size `nuses`.
2. `vr` is a valid TEMP vreg within bounds.
3. A count of exactly 2 implies the value is defined once and stored once with no other reads.

**Checked by.**
1. L3710 (`uses &&` guard).
2. L3710–3711 (type and position bounds checks).
3. NOTHING (assumes count==2 implies exactly def+store; does not verify which instructions contributed).

**Tried.**
1. r1_3, r1_4, r1_1 second pass, r1_2 second pass, r2_6 ran all 3 lines. All "same".
2. All programs that ran it passed the bounds checks. All "same".
3. All programs that ran it returned either 0 or 1. All "same". No program triggered a false positive from a count of 2 that did not correspond to def+store.

**Open.** Path 17 (count of 2 without knowing which instructions contributed) was not exercised. The reviewer notes this as a potential false positive but no program triggered it.

## `ir_codegen_copy_word_access`

- hash: e7c8e3b8c1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Decides whether IR instruction idx is one plain 32-bit word LOAD/STORE (or constant-displacement LOAD_INDEXED/STORE_INDEXED) of a frame slot or a register deref, and returns its base (register or frame marker), offset, word register and vreg for the LDM/STM copy fusions.

**Needs.**
1. idx is in range and the instruction is not a jump target (also not one reset by branch_target_reset), so no hidden entry lands inside the run.
2. The op is the expected LOAD/STORE (or indexed) kind.
3. The word is a core register, 32-bit, not a deref, INT32/FLOAT32.
4. The access is not volatile.
5. The address is word-aligned (no packed/underaligned hint, align4 for register bases).
6. Indexed form: constant displacement, scale 0, base a register deref.
7. A frame-slot access is a plain slot (not a deref of the slot); a register base is a deref of that register.
8. A FLOAT32 word sits in a core register, not a VFP register, since w.reg is later used as a core register in LDM/STM.
9. The registers are the final allocation (dry-run vs real-run decode agree).

**Checked by.**
1. 3744, 3747 (is_jump_target; branch_target_reset). Address-taken label / switch case in a run: NOT proven by this function, only by is_jump_target being set for them.
2. 3750-3752
3. 3765-3766
4. 3774 (tcc_ir_access_is_volatile)
5. 3774-3775 (underalign_hint; align4 only for register bases, a frame slot is checked later by the consumer: (off & 3))
6. 3779-3781
7. 3786, 3792
8. NOTHING in this function. val->kind == MACH_OP_REG does not tell a VFP register from a core one.
9. ir_decode_cached, with is_dry_run and use_mop_cache 0, so decoded fresh each call (3760); the before-ret peephole patches can differ between passes.

**Tried.**
- 8: out/a1.c (hard float, four float members copied through pointers, float temporaries): same, no hit.
- 1: out/c1.c (computed goto into the middle of a copy run, switch fallthrough copy, conditional between loads), out/c2.c (asm goto inside a run): same.
- 4: out/b2.c (volatile source and destination structs, volatile store between word copies): same.
- 5: out/b1.c (packed structs, members at odd offset): same (3774 returned 0).
- shapes: out/a2.c, out/a3.c (struct copies of 3, 5 and 6 words, negative and positive displacements, reversed order, overlap-style shifts by a word, copy through a pointer loaded from memory): same, 39 and 41 of 45 lines ran.
- inline asm with memory clobber and a store to the source between the loads (out/c3.c): same.

**Open.**  The decisions this function feeds (base register reuse, overlap, scratch register choice) are in the callers and tcc_gen_machine_reg_block_copy; I read the latter but did not attack it. Lines 3745 (idx out of range) and 3767 never ran; 3748 ran in b2/c1/c2, 3776 in b2/c2/c3 and 3781 in a3 (verifier's judge run), all `same`. Condition 8 is attacked, not guarded: with -mfloat-abi=hard the programs did not make the allocator put a float word in an S register on a copy run, so it is unconfirmed either way. No new bug found.

## `ir_codegen_scan_batched_word_copy`

- hash: ac0b58f95a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Recognises a run of 3..8 consecutive word loads from one base at +4 steps followed by the same number of stores to one base at +4 steps (same vregs, same registers, in load order) and returns the index of the last store, so the caller can emit one LDM and one STM.

**Needs.**
1. Every access is a plain, non-volatile, aligned 32-bit access (int32/float32, not 64-bit) with no jump target on it.
2. The run is contiguous: no instruction (except NOPs) between its loads and stores, and no label inside.
3. Each loaded temp dies at its own store (no other use).
4. The loaded registers are pairwise distinct (a single list entry per word).
5. Loads walk one base upward by exactly 4; stores walk one base upward by exactly 4.
6. Store k stores the word loaded k (same vreg and register), so LDM/STM order maps word to word.
7. Source or destination base is a register or the frame slot sentinel (not a real register number).
8. A float32 value is in a core register (register numbers go into an LDM list).
9. The store base is not one of the loaded registers (the LDM would destroy it before the STM) and the load registers are not clobbered by the base arithmetic.

**Checked by.**
1. 3765-3767, 3774-3775, 3747 (copy_word_access)
2. 3846 / 3832 (next_nonnop_no_label), loop adjacency of `last`
3. 3822 (uses == 2 through the caller's temp_uses)
4. 3824-3826
5. 3834-3837, 3856
6. 3848-3849
7. 3788 (MACH_BLOCK_COPY_FRAME == -1); arm-thumb-call.c: tcc_gen_machine_reg_block_copy rejects base < 0 or >= 16
8. NOTHING in this function (only 3766 admits FLOAT32); the backend rejects r >= 16 or SP/PC, so a VFP number outside 0..15 is refused there
9. arm-thumb-call.c: tcc_gen_machine_reg_block_copy (`list & dst_base`), not this function

**Tried.**
- a1/b2/e2 (hard float): float struct and float temp copies. No run reached the store phase.
- a3: int temps loaded then stored explicitly, including overlapping +1/-1 word moves. The optimizer breaks the batch before this function.
- b1/e1/g3/g5/g8/g9/h1: struct copies of 3, 4, 5, 8, 9 words, ptr to ptr, local to ptr, ptr to local, nested field at offset 4, array element, call result, global pointer. All "same", no miscompile.

**Open.**  Weak: the code hardly ran. Lines 3849-3862 (the store phase) never executed in any program. At -O1 and up the optimizer turns word 0 into a plain deref load placed after the indexed loads of words 1..n, so the loads are 4,8,12,0 while the stores are 0,4,8,12. The run therefore ends with n=3 and the store check fails at the first store, or the larger copies go through __tcc_wcopy_N. I found no source shape that gives an unrotated run. So the store matching, the reg-equality check (3849) and the caller's use of the result are unreviewed by execution. Frame (spill) sources and the 8-word cap (3831) were not reached either.

## `ir_codegen_scan_interleaved_word_copy`

- hash: 4cea225421
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Finds a run of 2..16 consecutive `ldr rW,[base,#s+4k]; str rW,[base,#d+4k]` word pairs through one base register, trimmed so that no store lands on a word a later load of the chunk reads, and returns it for LDRD/LDM fusion.

**Needs.**
1. Each load and its store are adjacent instructions with no jump target between them or inside the run.
2. The loaded temp dies at its store (no other use).
3. Both sides use the same base register, with the offsets advancing by 4 per word.
4. No word register in the run is the base register (it is never overwritten).
5. Loads and stores are plain 32-bit non-volatile and 4-aligned (pointer align4, offsets multiples of 4).
6. A destination above the source (overlap) is cut to d = (dst-src)/4 words, so loads in the chunk never read a word the chunk stores. A destination below the source needs no cut.
7. Word registers are core registers with numbers 0..15, since they go into a bitmask used as a register set.
8. The frame base is not accepted (MACH_BLOCK_COPY_FRAME is rejected at n == 0), so no frame-slot aliasing is possible.
9. Nothing between start and last_i other than the words writes memory or registers.

**Checked by.**
1. 3747 and 3993-3998 (copy_word_access rejects is_jump_target and branch_target_reset; next_nonnop_no_label returns -1 on a NOP that is a jump target).
2. 3895 (temp_dies_at_store, uses == 2).
3. 3898-3911 (base and offset equality per word).
4. 3912.
5. 3765-3776 (volatile, underalign, align4), 3920 (offset & 3).
6. 3924-3927.
7. NOTHING: `1u << lw.reg` at 3914 has no range check. A VFP s-register (TREG_F0 = 13) would alias SP, LR or PC, or a shift of 16 or more. In practice floats are loaded through core registers, so it was not reached.
8. 3903.
9. NOTHING in this function: it relies on consecutive non-NOP instructions (3897, 3917) and on block_copy_free_at in the backend (not reviewed).

**Tried.**
- Overlapping unrolled copies p[d+k]=p[k] with d = 2, 3, 5 and p[k]=p[k+1] (ov2, ov3, ov5-style, ovm1): all agree, and the cut at 3925 ran.
- 20-24 word runs, including d = 17, d = -3 and d = 4 (big20, big17o, bigneg, big4o): all agree.
- A jump target in the middle of a run (lab.c): agrees.
- A pointer loaded from memory and used as the base (bas.c): agrees.
- Register pressure with 8 live parameters (prs.c): agrees.
- A run with an unrelated read after it (ov3b.c): agrees.
- A volatile store in the run (vol.c): the scan correctly rejects the run, and the program agrees.
- Struct assignment (sw.c) and a struct copy through different bases: the scan did not accept them; the programs agree.
- Float arrays with the hard ABI (hf1, hf2): missed at 3895, so floats there are not copied word by word through VFP registers. The soft-float form (hf3) agrees.

**Open.**  Not reached: 3904, 3913 (the base register as a word register) and 3927. The VFP-register mask overflow (need 7) was not triggered. The backend (tcc_gen_machine_interleaved_word_copy, block_copy_free_at) was not reviewed. No bug found; weak on the register-freedom claim (need 9).

## `tcc_ir_caller_save_mask_at`

- hash: e3e681c35b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the mask of r0-r3/r12 that hold a ra:caller_save interval live strictly across the call at call_idx, minus the call's own result registers, so call lowering saves and reloads them.

**Needs.**
1. Every caller_save interval live across the call (start < call < end) is in the mask.
2. The register read is the final one (li->allocation after post-RA fixups); moved/spilled intervals are excluded.
3. A caller_save interval occupying more than one register (r1 of a pair) has all its registers in the mask.
4. Caller-saved registers other than r0-r3/r12 (VFP s0-s15, r9, lr) that hold such an interval are saved.
5. The call's result registers are removed (both r0 and r1 of the dest), and only when the dest is the call's.
6. The cached caller_save_idx is valid: built after RA finished, count matches the flagged intervals.
7. The lsi->start/end range equals the live range codegen sees (loop back-edge extensions included).

**Checked by.**
1. codegen.c:3952-3956 (strict range test on lsi; end == call_idx skipped because the value dies as an argument; regalloc.c:1171-1175 bars an indirect-target use)
2. codegen.c:3957-3964
3. regalloc.c:1164 only creates INT-class candidates; whether a 64-bit pair can be one is NOT checked here (r1 never read, line 3960-3964)
4. regalloc.c:1164 (reg_type == LS_REG_TYPE_INT) and regalloc_scan.c:2750 cs_order {3,2,1,12,0}
5. codegen.c:3975-3978
6. codegen.c:3945-3951 + tccls.c:85-87 (cleared when intervals are rewritten)
7. NOTHING (lsi range from regalloc_scan.c:2973 vs li range; not compared)

**Tried.**
3. c2/e3 (uint64 accumulators across calls with 11 live ints, -O1/-O2): same; no 64-bit interval was caller_save in them.
7. d3/e4 (call as last statement of loop body, nested loops, do-while): same.
Programs that ran the mask (b2, c2, c3, d3, d4, e3, e4): all same, 24-30 of 32 lines.
Programs with stack-argument calls (c1, e1), indirect calls (c4, e2) and call-as-last-in-loop with void result (d1), nested calls (d2): missed; ra:caller_save never fired there.

**Open.**  Not reached: 3959 (no live interval for the vreg), 3962 (demoted/spilled/offset != 0), 3978 (dest r1). Code hardly ran on struct-return, stack-arg and indirect calls, so those are weak. Hard-float (float-abi: hard) not tried. 3955 end-extension by back-edge not shown to be safe, only not broken. Weak: the code ran only on simple int/uint64 direct calls.

## `ir_codegen_before_ret_peephole`

- hash: 780219f0ac
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  If instruction i's dest vreg is read by the next non-NOP (RETURNVALUE, ASSIGN, or a 32-bit FUNCPARAMVAL), it
rewrites that vreg's interval allocation to R0[:R1], the ASSIGN dest's registers, or R<param_idx>, and returns a REG operand.

**Needs.**
1. The dest operand is a value definition, not a deref dest (where the vreg is a pointer being read).
2. The consumer reads this vreg.
3. The consumer is reached only through i (no label, switch, computed-goto or asm-goto entry on it).
4. No other def or use of the vreg depends on the old allocation.
5. Writing the target register at i destroys no live value.
6. Width matches: pair or single, and no memory-only type.
7. A deref read by the consumer (`*T`) still works after retargeting.
8. FUNCPARAMVAL: the call that reads the parameter is the one where the interval ends, with no code between that clobbers R<n>.
9. If the vreg is a PARAM, moving its incoming value to the new register at entry destroys no other incoming value.
10. The dry run and the real run use the same allocation for every instruction.
11. The ASSIGN target register is of a class the producing instruction can write.

**Checked by.**
1. NOTHING (2736/2771/2842 `li->start == i` covers it only indirectly, and not for a PARAM at i == 0).
2. 2732, 2763, 2826.
3. 2721 (`is_jump_target`; that every hidden entry sets it was not verified).
4. ASSIGN: 2771. FUNCPARAMVAL: 2842, 2862. RETURNVALUE: 2736 checks only `start`; for `end` / later defs NOTHING.
5. ASSIGN: 2793, 2797 and adjacency. FUNCPARAMVAL: 2881. RETURNVALUE: adjacency, which depends on 4.
6. 2702, 2727, 2781, 2822.
7. FUNCPARAMVAL: 2831. RETURNVALUE/ASSIGN: no test; by reading, the deref goes through the same register.
8. 2849-2862.
9. FUNCPARAMVAL: 2881 (by reading). RETURNVALUE and ASSIGN: NOTHING.
10. codegen.c: ir_decode_cached (replays the dry-run decode).
11. 2793 (`< NB_REGS`) only.

**Tried.**
- 1: `*p = x; return p;` (b.c): same. No deref-dest ASSIGN/LOAD was produced or seen.
- 4: `if (c) { v = *p; return v; } v = *q; call(); return v;`, with loop, 64-bit, select, call-result and address-taken
  forms (a.c, b.c): same. SSA splits the variable; line 2737 never ran in any program.
- 3: computed goto and switch (e.c): same at -O1 and above. asm goto was not run (host rejects ARM asm).
- 9: overwritten parameters returned or passed on (g.c, g2.c, i.c, j.c, k.c). i.c and g.c (its `p6`, output stops there) are hits, but they are the open
  wide-param-home-overlaps-live-param.md (-O1 `p6`: `mov r0, r2; mov r1, r3; add.w r2, r0, #8`): P1 is already in r0:r1 without the peephole firing on it. Its variant needs
  no widening load. g2.c (without the 64-bit cases): same.
- 11: no float-register program; soft-float flags only.
- 5, 6, 8: argument shuffles, 64-bit arguments, function pointers, loop copies, register pressure (c.c, d.c, f.c, h.c, l.c): same.
- e.c first version gave "o0" in a cleanup function: the open cleanup-attribute-runs-before-return-value-is-read.md.

**Open.**
Weak on the RETURNVALUE `start != i` path and on conflict/bail lines (2737, 2777, 2782, 2786, 2798, 2882 mostly or
never ran). asm goto, setjmp, hard-float and nested functions were not attacked. The pre-patch copy of the
FUNCPARAMVAL logic (ir_codegen_pre_patch_funcparam_allocations) was read, not tested separately.

## `tcc_ir_codegen_test_gen`

- hash: 5c57b850f2
- status: draft
- report: complex-condition-test-gen-real-part-only.md, float-truth-test-negative-zero.md, complex-to-bool-cast-tests-real-part-only.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Emits the branch taken when the truth of `vtop` differs from `invert` (nonzero for invert=0), links it into
the jump chain `test`, resolves the opposite chain to the fall-through, pops `vtop` and returns the new chain head.

**Needs.**
1. The operand is not an error union.
2. VT_CMP: the flags set for it are still live at the JUMPIF.
3. `cmp_op ^ invert` is the exact negation, also for unordered floating compares.
4. Chains of the taken polarity are all kept in the returned chain; chains of the other polarity land after the new jump.
5. VT_JMP/VT_JMPI: the polarity decides between merging the chain and emitting JUMP then resolving the chain.
6. Constant path: the value is known at compile time (not a symbol address, lvalue or "nonconst" fold).
7. Constant path: `c.i != 0` equals the C truth of the constant for its type.
8. TEST_ZERO: zero bits are equivalent to a false value for the type (all of it, ignoring a zero's sign).
9. TEST_ZERO reads exactly the object's width, once (bit-fields extracted first).
10. After an unconditional jump code is off, and any later entry (label, case, patched chain) turns it on again.

**Checked by.**
1. 1025-1026
2. frontend/gen/value/vstack.c: vcheck_cmp (materializes VT_CMP before another value is pushed; body not reviewed)
3. NOTHING in this function (relies on the backend condition mapping)
4. 1032-1073, 1080-1091; ir/gen/jump.c: tcc_ir_backpatch_first
5. 1078, 1096-1101
6. 1106 (with tcc_ir_codegen_cond_nonconst, 1014-1019)
7. NOTHING for `_Complex` (1108): new report
8. NOTHING for `_Complex` (new report; the cast path has its own) or -0.0 (float-truth-test-negative-zero.md)
9. 1134-1135 for bit-fields; width and volatile are left to the TEST_ZERO lowering (not reviewed)
10. 1121-1122; ir/gen/jump.c: tcc_ir_backpatch_to_here; labels and cases are outside this function

**Tried.**  (programs in out/; judge "same" = attacked, not guarded)
- 3: nan.c, NaN in `<`, `!(>=)`, `<=` with `||`, `!(>)` with `&&`, loop condition: same.
- 2, 4: jm.c, nested `&&`/`||`/`?:`/`?: ` GNU in if/while/do: same.
- 5: jm2.c, `a || 0`, `a && 1` in if/while/do/for/?: , both polarities: same.
- 7 (real types): fc.c, `0.0f`, `1.0 - 1.0`, `0.0L`, `(float)0.0` conditions: same.
- 9: mem.c, bit-fields, packed long long, _Bool, short, symbol and weak addresses, `n * 0`: same. Volatile read count not observed.
- 10: mem.c, `goto` into an `if (0)` body: same.
- 7, 8: cc.c, cx.c, cx2.c, ci.c: o0, the new report. cb.c: o0; its runtime `(_Bool)z` is complex-to-bool-cast-tests-real-part-only.md, its constant cast complex-const-cast-to-integer-type-wrong.md, its constant `?:` the new report.

**Open.**  Lines 1082 and 1088 never ran (empty VT_JMP chain; merging a non-empty incoming `test` into a VT_JMP chain).
Line 1026 not run. TEST_ZERO lowering, vcheck_cmp and the backend float condition mapping were not read in full.
cb.c's constant `(_Bool)__builtin_complex(0.0, 1.0)` giving 0 is already complex-const-cast-to-integer-type-wrong.md.

## `tcc_ir_register_allocation_params`

- hash: d0586a818d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Records in each PARAM interval the register the argument arrives in (r0-r3, or s0-s15 under hard-float), or -1 for the caller's stack, and drops the local home of stack-passed ones (except captured or register-allocated).

**Needs.**
1. Register words that params.c already placed (struct, HFA, _Complex) keep their register and are counted as used.
2. A core-register scalar gets the register `tcc_abi_classify_argument` gave it, including the even-pair skip for 64-bit and r0 taken by the sret pointer.
3. Under hard-float, a scalar float/double gets the same s-register as in the classifier (back-fill, no back-fill after the bank closes).
4. Every stack-passed parameter reads as stack-passed (reg0 = reg1 = -1) at the offset the classifier gave.
5. A stack-passed VFP candidate closes the VFP bank only; any other stack-passed parameter closes the core registers.
6. The hard-float and variadic decision is the same as the classifier's.
7. PARAM vreg order is argument order.
8. A second run (`tcc_ir_codegen_params_setup`) gives the same result.
9. A stack parameter keeps a local home only if the prologue fills it (nested capture) and a register only if the prologue loads it.
10. The float/64-bit/complex flags on the interval agree with the type the classifier saw.

**Checked by.**
1. codegen.c:261-266 (VFP), 320-331 (core)
2. codegen.c:335-338, 374, 346-347 (recount, not the classifier's answer); sret counts as the first PARAM (params.c: tcc_ir_params_add_hidden_sret)
3. codegen.c:274-296 (copy of arm_aapcs.c:84-113)
4. codegen.c:300-304; params.c: params_mark_stack; offset from symtab.c `tcc_ir_set_original_offset`
5. codegen.c:307-310; params.c sets use_vfp for HFA, vreg.c:399 for float types
6. codegen.c:252 (`ir->is_variadic` against `call_layout.is_variadic`; nothing ties the two together here)
7. params.c: tcc_ir_params_process_arguments (one loop in argument order)
8. codegen.c:261, 300, 320
9. codegen.c:199-202; arm-thumb-frame.c prologue (681, 693)
10. symtab.c:1422-1437

**Tried.**  No condition is NOTHING. All "same" (attacked, not proof); hf, cx, many, hv use the hard-float pragma.
- mix.c: 8-byte struct, split long struct, sret with 64-bit skip, stack params after a struct.
- hf.c, many.c: float/double back-fill, VFP bank full, HFA, sret with HFA return, ints after stack floats.
- cx.c: double HFAs, float/double _Complex, long struct after VFP spill.
- hv.c: hard-float variadic with named floats.
- addr.c: address-taken register and stack params, variadic long long, K&R narrow params.
- knr.c: K&R float parameter.
- nest.c: captured stack params (int, long long, double); clang ran a hand-expanded equivalent.
- st.c: over/under-aligned typedefs, volatile and narrow stack params, _Complex int/long long on the stack.

**Open.**
- Never ran in any program, judged by lines run per file: 296, 327, 355-356, 364-366, 380-381, 386-388. From reading, the stack fallbacks (355-388) are unreachable because params.c marks every stack parameter; 296 likewise.
- The x86_64 branch (216-247) was not reviewed.
- __fp16/_Float16/__bf16 parameters under hard-float: interoperability with gcc not checked (the judge builds one TU).
- Hard-float was reached only through `#pragma comment(option, ...)`; the judge passes -mfloat-abi=soft.

## `tcc_ir_avoid_spilling_stack_passed_params`

- hash: f52a5934b1
- status: draft
- report: nested-captured-stack-composite-param-partly-copied.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Clears the linear-scan registers and slot of every stack-passed PARAM, so that it lives in the caller's argument
area, except a nested-captured one with a slot and one read at least twice that may keep its core registers.

**Needs.**
1. No register-passed parameter is classified as stack-passed.
2. Every stack-passed parameter that must not keep its allocation is classified as stack-passed.
3. A kept frame slot (nested capture) is as large as the parameter and the prologue fills all of it.
4. A parameter sent to the caller's area has there the same representation its uses expect (K&R promoted types).
5. An address-taken or volatile parameter stays in memory.
6. A kept register is shared with no other value that exists at entry.
7. A kept register holds its value from the prologue to the first use (the LS interval starts at entry).
8. A kept register or pair matches the parameter's width and bank.
9. The prologue loads exactly the parameters that kept registers.

**Checked by.**
1. 642-667 (`incoming_stack`); the recount 689-704 can only lag behind the real core register number (reasoned, not tested).
2. 658-660; `params.c: params_mark_stack` at the STACK and in-place split cases.
3. NOTHING: 760 tests only that a slot exists. Broken, see report.
4. NOTHING in this function.
5. 765-767 reset; 509 and 519 (`addrtaken`, `is_volatile`).
6. 523-540 (params and static chain only).
7. NOTHING in this function (assumed from linear scan).
8. 511-522.
9. `arm-thumb-frame.c: prologue` (`allocation.offset == 0 && alloc_r0 <= R12`).

**Tried.**
- 3: out/n1.c, n2.c, n3.c, n5.c `o0`; out/n4.c (captured char, double, int) same.
- 4: out/b.c (K&R float, signed char, short on the stack) same: attacked, not guarded.
- 7: out/a.c, b.c, k.c (loops, 64-bit, address taken, volatile) same: attacked, not guarded.
- 1, 2 under hard-float: out/hf.c, hf2.c (VFP bank full, HFA on the stack, back-filling) same.

**Open.**  x86_64 branch (637-648) not judged. Lines 690-691, 702 and 761 were not seen to run in any program that was
judged `same` (761 is the buggy path; an `o0` verdict prints no line counts). Condition 7 was not traced in regalloc.c.
Conditions 6 and the static chain were not attacked directly.

## `ir_codegen_mark_orphaned_jumps`

- hash: cf57b3fdaf
- status: draft
- report: redundant-cmp-ignores-barrel-shift.md, vrp-regreg-fold-ignores-barrel-shift.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  In the real codegen pass, sets bit 4 of `codegen_rehearsal_empty[x]` on every JUMP that nothing can reach once branches are threaded, so the real pass drops it; every mark is re-judged until none changes (or all are cleared after 16 rounds).

**Needs.**
1. No hidden entry (IJUMP, label address, asm goto) can land on a marked JUMP.
2. The code before a marked JUMP never falls into it (a return, an emitted JUMP, or a dropped span-empty JUMP whose target lies past it).
3. No JUMP or JUMPIF, as the real pass emits it, lands on a marked JUMP: threaded, cut short at any hop, inverted over the jump after it, or falling through once inverted.
4. No switch table entry lands on a marked JUMP.
5. A JUMPIF from an inline CAS loop exit (bit 5), branched unthreaded, does not land on a marked JUMP.
6. The marks and the layout they feed (`jump_spans_empty`, `jumpif_hops_jump`) reach a fixed point; the layout of the final marks is the one the real pass uses.
7. A marked JUMP's own branch does not keep another JUMP alive (it is skipped as dropped).

**Checked by.**
1. codegen.c:1752 (label_addr, asm_goto), 1754-1756 (IJUMP).
2. codegen.c:1764-1773 (first filter), 1789 + `ir_codegen_orphan_unfed` 1715-1730 (each round).
3. codegen.c:1803 (threaded landing), 1812-1815 (inverted over jump/return), 1816-1822 (hop).
4. codegen.c:1825-1829.
5. codegen.c:1808-1809.
6. codegen.c:1779-1787 (rounds, the clear-all at 16); the fixed-point claim itself is only argued by the comment.
7. codegen.c:1797 (`empty[b] & 16` skip). That a dropped JUMP's own target needs no landing rests on the real pass dropping it.

Landing on a hop that the real pass takes only in some situations (e.g. `jump_hopped` needing bit 2, an inverted emission, not a fused JUMPIF) is judged against the rehearsal's bits, not the real pass's choice: that is not checked here.

**Tried.**  
- 12 programs (a1-d2, h1; loops with early returns, break/continue, goto joins, switch with dense tables inside loops, phi-copy diamonds): no divergence from hosts caused by this function. Marks were set and cleared in b1, c2, d1, d2, h1; the switch-table unmark loop ran in h1; the round-16 clear-all, the hop branch (1819-1822) and the IJUMP/label/asm-goto/CAS early exits never ran (weak: condition 1 and 5 not exercised).
- c1, b2, a1, a2 never set a mark (1773 not reached): they prove nothing about this function.

**Open.**
- Nothing exercised: asm goto, label address, inline CAS exit (-minline-atomics), the 16-round fallback, `jumpif_hops_jump` combined with a marked JUMP (1819-1822).
- Miscompiles met on the way, not in this function (`if(a>b){ if(a>2*b) ... }`, -O1 up; d2.c, e2.c, f1.c hit): the fused `lsl #1` of the inner CMP is ignored by ra:redundant_cmp (redundant-cmp-ignores-barrel-shift.md; f1.c is fixed by disabling it alone) and by ssa:vrp sv_try_fold_regreg (vrp-regreg-fold-ignores-barrel-shift.md; d2.c/e2.c need both passes off). g1.c has no main (judge: rejected).
- The earlier card was not read.

## `ir_codegen_fill_branch_targets`

- hash: cbf9682e32
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fills a per-IR-index count of JUMP/JUMPIF/switch-table branches naming it (255 everywhere under an IJUMP).

**Needs.**  1. every way into an index is counted (JUMP, JUMPIF, switch entries, IJUMP)
2. the buffer is as long as next_instruction_index at the time of the call
3. asm-goto / address-taken label entries are covered or the users guard them

**Checked by.**  1. 2234-2260 (IJUMP -> 2262 saturates all)
2. caller 4879 allocates next_instruction_index; the re-fill at 7727 follows cross_jump/branch_tidy, which only NOP/retarget (not grown)
3. NOTHING here; users test func_has_label_addr / func_has_asm_goto (1489, 1752, 5093)

**Tried.**  p1.c (loop, switch, EQ/NE compares) and p2.c (computed goto, 64-bit ==0): same.

**Open.**  Whether asm-goto targets are counted as JUMP targets in the IR; the open report codegen-drops-reload-at-address-taken-label covers a missing address-taken-label reset.

## `ir_codegen_cbz_form`

- hash: a26719f5c9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Chooses the JUMPIF form (inverted/threaded) a fused CBZ/CBNZ can take and its target, or returns 0.

**Needs.**  1. cond is EQ/NE (or ULE/UGT after CMP #0)
2. target is forward of the compare and in CBZ range
3. no other flag reader on any edge (j+1, fall, target)
4. an unthreaded form does not land on a dropped JUMP
5. loop-head alignment is not worsened

**Checked by.**  1. 2280
2. 2298, tcc_gen_machine_cbz_forward_ok 2300
3. 2298-2299
4. 2296
5. 2286-2293 (heuristic only, size not correctness)

**Tried.**  p1.c, p2.c ran 19-20 of 25 lines, same.

**Open.**  flags_read_at looks only at the next non-NOP op; a reader past a non-reader op (e.g. an identity move) is not seen. Not tried with a program. Lines 2281, 2290-2293, 2297 not reached.

## `demote_to_param_home`

- hash: d1f00d1eda
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when vreg is a PARAM with no incoming register (stack-passed).

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  out/c2.c (opus verification: 30 live volatile copies in a loop with stack-passed parameters live across it, the 413_scratch_demote_spill shape): 2 of 2 lines ran, `same`.

**Open.**  nothing

## `mop_fixup_subcomponent`

- hash: 62ab853f24
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Redirects a register-pair STACKOFF load/store source to r1 when its offset differs from the interval's base.

**Needs.**  1. only called for LOAD/STORE sources, not DP/ASSIGN
2. delta != 0 means the high half (delta not 4, or a non-pair field, would be wrong)

**Checked by.**  1. caller 3437 (spec.src1 == 2)
2. NOTHING: any non-zero delta picks r1

**Tried.**  Ran 3 of 14 lines only (p2); the delta path was not reached by any program.

**Open.**  A 64-bit pair accessed at a non-zero delta other than the high word is untested.

## `ir_reg_conflict`

- hash: da1f06332b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if another interval using reg (either half) overlaps [start, end].

**Needs.**  1. both r0 and r1 of other are compared
2. the skip vreg is excluded in its own pool
3. other intervals not allocated (PREG_NONE/spilled) never alias reg
4. closed-interval overlap

**Checked by.**  1. 2510
2. 2513-2521
3. 2510 compares uint8_t with reg; spilled values carry PREG_SPILLED bits so never equal a low reg
4. 2523

**Tried.**  p1.c, p2.c: same.

**Open.**  Callers pass li->end-1; intervals of different start for 64-bit pairs where only r1 is reused not run.

## `ir_codegen_allocated_regs`

- hash: 22a1888bab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Bitmask of core registers (<16) held by any interval's r0/r1.

**Needs.**  1. all three pools scanned
2. spilled/none excluded

**Checked by.**  1. 2648-2650
2. 2642, 2644

**Tried.**  Ran fully, same.

**Open.**  nothing

## `ir_codegen_recompute_dirty_from_allocations`

- hash: a589879f04
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Drops callee-saved dirty bits (r4-r11) no interval holds; keeps others and spare scratch.

**Needs.**  1. only callee-saved bits cleared
2. scratch regs the dry run needed are still saved

**Checked by.**  1. 2662-2664
2. spare_scratch_regs OR-ed at 2664

**Tried.**  Ran fully, same.

**Open.**  Whether callee-saved scratch pushed by try_demote_scratch_conflict is always in spare_scratch_regs; not examined.

## `ir_codegen_predicted_prolog_pushes`

- hash: f8169d0954
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Mask of callee-saved regs the prologue will push, less r7, r9 (data separation), static chain reg.

**Needs.**  1. matches what the prologue emits
2. spare scratch regs not counted (consistent with recompute?)

**Checked by.**  1. mirrors tcc_gen_machine_prolog filters (not checked line-by-line)
2. NOTHING: spare_scratch_regs are not ANDed with allocated, so the prediction omits a spare callee-saved scratch that recompute keeps

**Tried.**  Not reached by a program with a scratch callee-saved save; p1/p2 same.

**Open.**  A mismatch changes only a dry-run size estimate; the rehearsal/real passes would disagree on layout. Not demonstrated.

## `ir_codegen_record_scratch`

- hash: 8fd6f6138a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores the instruction's scratch counts/mask/exclude into the dry-run tables.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `ir_codegen_check_scratch`

- hash: 4ade1013b4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Debug-only mismatch print; otherwise a no-op.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `ir_codegen_track_scratch`

- hash: 22e6b088af
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Dispatches to record (dry run) or check (real run).

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `ir_codegen_pair_ok`

- hash: 5dfc55a415
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if next_i exists and neither instruction is a volatile access.

**Needs.**  1. volatile test covers both instructions

**Checked by.**  1. 2982-2983 via tcc_ir_instr_access_is_volatile

**Tried.**  Not run by p1/p2; out/c1.c (opus verification: `p[0] = a; p[1] = b;` and four stores through a pointer, the STRD peephole) ran 3 of 3 lines, `same`.

**Open.**  Whether volatile detection covers volatile struct members through pointers; belongs to volatile_access.c.

## `ir_codegen_next_nonnop_no_label`

- hash: 833aa7bdd5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Index of the next non-NOP after i, or -1 if none or a NOP in between is a branch target.

**Needs.**  1. NOP that is a target stops the scan
2. non-NOP target at the partner is checked by the caller

**Checked by.**  1. 2993 (is_jump_target or branch_target_reset)
2. callers 3091-3092 check the compare/jump themselves; 6183 checks the partner

**Tried.**  p1, p2: same.

**Open.**  With an IJUMP, reset is 255 everywhere so it returns -1 at any NOP: safe.

## `ir_codegen_is_identity_move`

- hash: 2bcba47860
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when an ASSIGN/LOAD is a register self-move that codegen elides.

**Needs.**  1. src and dst resolve to the same core reg, no deref
2. no flags or other side effects (no sym/llocal/lval)
3. matches what the assign/load emitter really elides

**Checked by.**  1. 3022-3024
2. 3014-3019
3. NOTHING: the emitter's elision condition is not visible from here (64-bit pair high halves are not compared: r1 ignored)

**Tried.**  p1, p2: same; 3015-3019 not reached.

**Open.**  A 64-bit move where r0 equal but r1 differs would be called identity and scanned over; the emitter would emit a MOV for r1 and clobber nothing flag-wise (MOV no S) so flags remain, only matters if the caller treats it as code-free for alignment. Not tried.

## `ir_codegen_vreg_in_reg_not_aliased`

- hash: 53ea33d7f8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True if vreg is not address-taken and sits in a core register with no stack offset.

**Needs.**  1. addrtaken flag complete
2. register for the whole interval (no split)

**Checked by.**  1. 3034 (tcc_ir_vreg_flag_addrtaken_get)
2. 3039-3040 allocation only; no check of interval splitting

**Tried.**  p1, p2: same.

**Open.**  Nested-function capture sets addrtaken per its doc; not tried.

## `ir_codegen_jump_hopped`

- hash: 5c10737908
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the JUMP/return-jump at k is the one a JUMPIF hops over (the first non-empty op before it is a hopping JUMPIF whose hopped op is k); gives the JUMPIF index and, when it was emitted inverted (bit 4), its target as the fall-through.

**Needs.**
1. k is a lone jump (JUMP, or in-place return emitted as a jump alone).
2. Walking back over code-free ops reaches exactly the JUMPIF that `ir_codegen_jumpif_hops_jump` pairs with k (the same empty-run definition).
3. If fall_to is wanted, that JUMPIF really was emitted inverted (rehearsal bit 4 set).
4. No other entry into (i, k] (hidden entry: label address, asm goto).

**Checked by.**
1. line 1524 (`ir_codegen_lone_jump_dest`).
2. lines 1527-1529: backward skip of `empty & 1` is the mirror of the forward skip at 1501; `ir_codegen_jumpif_hops_jump` re-verifies.
3. line 1535, only when fall_to is asked for.
4. `ir_codegen_jumpif_hops_jump` 1489 (label addr, asm goto) and 1511-1513 (branch targets).

**Tried.**  Programs p1-p5 (continue/break/return hops, 64-bit returns, goto joins) at all levels: same. Lines 1531-1539 never ran in p1-p3/p5, line 1537 in no program of p1-p5; p7.c (register-pressure loop) ran 1537 (fall_to of an inverted hop), 1536 never.

**Open.**  Whether an orphaned (bit 16) JUMP can sit between i and k: the forward walk stops at it as k, and `ir_codegen_orphan_unfed` clears its mark because the JUMPIF feeds it; not constructed.

## `ir_codegen_thread_target`

- hash: bffd1bc0b4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Follows a branch target through code-free ops and lone JUMPs (at most 8 hops) to the op where the branch can land directly; a lone return jump gives the epilogue index n.

**Needs.**
1. Skipped ops emit no code in the real pass.
2. A JUMP that is followed is really emitted as that single jump (not hopped, not fused).
3. The followed jump's own destination d is the right place (a JUMP, or an in-place return).
4. The loop terminates (hop limit, d == target).
5. Result is a valid index 0..n.

**Checked by.**
1. `empty & 1` at 1555.
2. line 1557 (jump_hopped stops the chase; its fall-through reaches the JUMPIF's target instead).
3. line 1559 (`lone_jump_dest`) and 1562 (return gives n).
4. loop bound 1552 and line 1560.
5. line 1564 (`d >= n` breaks), 1553 (target < n).

**Tried.**  p1-p5: threaded targets at -O1/-O2, loops with continue; same. Lines 1562-1564 and 1566 (return thread) ran in p3 (not in p4); 1565 (`d >= n`) never ran.

**Open.**  A chain that passes a JUMP dropped by a span: such a jump falls to d anyway, so follow is sound; not tested with a bit-16 orphan in the chain.

## `ir_codegen_jumpif_form`

- hash: 69d1a4cb27
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Computes condition and IR target of a JUMPIF in the inverted-over-hopped-jump and/or threaded form.

**Needs.**
1. Inversion only when the JUMPIF hops a jump, and the condition has an inverse.
2. The inverted target is the hopped jump's destination.
3. Threading only for in-range targets.
4. The flags/condition of the unhopped form are unchanged when not inverted.

**Checked by.**
1. `ir_codegen_jumpif_hops_jump` (line 1498 checks `invert_condition >= 0`).
2. line 1584.
3. line 1586.
4. lines 1577-1579 take the stored condition.

**Tried.**  p4: all 12 lines ran, same output.

**Open.**  A hopped return jump gives target n (epilogue); threading is skipped for n, correct.

## `ir_codegen_hop_target_fall_only`

- hash: ed376244ae
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the hopping JUMPIF at j is the only branch to its target L, so L is reached only by falling through once inverted. Only decides a pad (performance).

**Needs.**
1. j hops a jump.
2. No other branch target in (k, l) or at l (refs[l] == 1).
3. l is in range.

**Checked by.**
1. line 1597-1598.
2. lines 1603-1606.
3. line 1601.

**Tried.**  p4 reached it; the effect is a dropped 2-byte pad, never semantics.

**Open.**  A branch threaded to land on l is counted at its original target; refs counts the original jump dest, so it only errs on the safe side.

## `ir_codegen_pad_unneeded`

- hash: a53294ebe3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Real pass: the aligned op at l can lose its pad because it is the fall-through of an inverted hopping JUMPIF and nothing else branches there.

**Needs.**
1. The op before l (skipping code-free) is a hopped jump whose fall-through is l.
2. That JUMPIF is fall-only.
3. Only alignment is affected.

**Checked by.**
1. line 1620 (jump_hopped with fall_to == l).
2. `ir_codegen_hop_target_fall_only`.
3. Not applicable: wrong answer costs speed only.

**Tried.**  p4/p5: same.

**Open.**  nothing

## `ir_codegen_widen_ahead_plan`

- hash: 227c41bbbc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Plans, per op, which aligned join a straight-line block falls into, so the block can emit a wide instruction instead of a pad NOP.

**Needs.**
1. The block really falls into the join: its last op is not a branch/return, and nothing between is a first aligned op.
2. The plan stays inside one block: stops at branches and branch targets (including is_jump_target, label address).
3. Memory for the plan array (n ints).
4. Only a layout hint: a wrong plan widens an instruction needlessly.

**Checked by.**
1. lines 1644-1655.
2. lines 1665-1671.
3. tcc_malloc at 1658.
4. By design.

**Tried.**  p1-p5: same. No correctness impact found since a widened encoding is always valid.

**Open.**  Caller's use of widen_done not read.

## `ir_codegen_landing`

- hash: 453b3247db
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  First op at or after t not marked code-free, or n.

**Needs.**  none beyond the types (t >= 0 supplied by callers; `empty` non-null at the call sites).

**Checked by.**  callers: lands_on_orphan 1689, unmark_landing 1699, mark_orphaned_jumps 1812 (b+1 > 0).

**Tried.**  trivial.

**Open.**  nothing

## `ir_codegen_lands_on_orphan`

- hash: 1e1e8586a9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether a branch to t lands on a JUMP marked orphaned (bit 16). A "yes" only makes the caller keep a plainer form, so errors are conservative one way.

**Needs.**  none beyond the types.

**Checked by.**  line 1689 guards null and range.

**Tried.**  p4 reached the guard.

**Open.**  nothing

## `ir_codegen_unmark_landing`

- hash: 1605636e9a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Clears the orphan mark of the op a branch to t lands on and sets *changed.

**Needs.**
1. t in range.
2. `empty` non-null (the caller `mark_orphaned_jumps` checked it).
3. Called for every way into the marked JUMP (threaded, inverted, fall-through, switch table, CAS exit).

**Checked by.**
1. line 1699.
2. `ir_codegen_mark_orphaned_jumps` line 1738.
3. The call set in `ir_codegen_mark_orphaned_jumps` 1803-1823 (not in this function); the whole-function bail-outs for IJUMP, label_addr and asm goto cover hidden entries.

**Tried.**  p3 ran it (switch, loops): same.

**Open.**  Whether the caller covers a JUMPIF inverted over a return with a target past the return: covered by line 1814 (`k < t`).

## `ir_codegen_orphan_unfed`

- hash: 2e5b15b633
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether the marked JUMP at x may stay marked: the code before it never falls into it.

**Needs.**
1. x is not itself dropped as span-empty.
2. The previous real op (skipping code-free and marked JUMPs) is a return, or a JUMP that is emitted (not dropped) or that dropped-jumps past x.
3. A first-in-function JUMP is not an orphan (nothing before it).

**Checked by.**
1. line 1718.
2. lines 1726-1730.
3. line 1723 (returns 0, meaning clear).

**Tried.**  p3 ran 10 of 15 lines; same. Not hit: 1728-1730 (a JUMP predecessor).

**Open.**  A predecessor that is a JUMPIF falls into x and returns 0 at 1728 (correct). A hopped (fused-away) predecessor JUMP: spans_empty gives "dropped", target > x check applies. Not driven further.

## `ir_codegen_regs_freed_at`

- hash: 7f10099106
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Counts allocatable registers (R0-R6, R8-R12) live in orig_live and dead in live_now.

**Needs.**  none beyond the types (the mask 0x1F7F excludes R7, SP, LR, PC).

**Checked by.**  mask constant; bit 7 is clear and bits 13-15 are clear.

**Tried.**  p8.c (14 live values, a 64-bit global update in a loop: the scratch fixup path): same, 3 of 3 lines.

**Open.**  nothing

## `demote_ref_cache_build`

- hash: 96e373382b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Builds a per-instruction cache of dest/src1/src2 vregs, DEMOTE_REF_NONE for absent operands and NOPs.

**Needs.**
1. n_insns matches the instruction count (the allocation is n_insns*3).
2. Operand slots are read only for ops that have them.

**Checked by.**
1. callers pass the instruction count; not in this function.
2. lines 2086-2091 (`irop_config`).

**Tried.**  Not run by any program: p7.c, p8.c (register-pressure loops; p8.c reaches the fixup) and p9.c (gcc pr53645-2, vector division) never get a demotion attempt as far as the reference count. tcc_malloc of 0 for n_insns == 0 is harmless. Rework (Opus, 2026-12-10): out/p10.c and out/p11.c (a leaf loop keeping 10 / 12 loaded words live across global read-modify-writes, so the dry run saves a scratch register held by a plain TEMP interval) ran 15 of 15 lines (p10 builds the cache at -O1, p11 at -O2/-Os; checked with a breakpoint at its call in try_demote_scratch_conflict): same at every level.

**Open.**  Whether n_insns can be 0 at the caller (it cannot when a save was recorded: the loop at codegen.c:7444 runs over the instructions), and whether a vreg of -1 collides with DEMOTE_REF_NONE.

## `cg_word_align_start`

- hash: b70f984a9e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  At function start, pads 2 bytes (ARM) when ind is halfword-aligned only, at -O1+ without debug, and moves the function symbol to the new start.

**Needs.**
1. Padding happens before any code or symbol use of the old address.
2. Symbol value is moved with the padding.
3. `func_ind`/`func_align_pad` updated so later code accounts for the pad.

**Checked by.**
1. condition `ind != func_ind` at 2159.
2. lines 2164-2165.
3. lines 2162-2163.

**Tried.**  p1-p5 (3 of 8 lines run: the early return). Not driven: the padding itself (2161-2165).

**Open.**  Whether a function with a cached early reference to its own address (before the pad) exists.

## `cg_may_read_pool`

- hash: 621a797dff
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Whether a body may read a literal pool (over-answering is safe).

**Needs.**  none beyond the types; "no" may cost a missed fold only, per its own comment.

**Checked by.**  by design.

**Tried.**  p6.c (straight-line functions reading a global and wide constants: the dry run is skipped): same, 19 of 19 lines; p7.c, p9.c too.

**Open.**  nothing

## `ir_codegen_flags_read_at`

- hash: b0219eecc5
- status: draft
- report: redundant-cmp-deleted-flags-unprotected.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the first non-NOP op at `from` reads flags (JUMPIF, SETIF, SELECT), so a CBZ/CBNZ fusion must not drop the compare.

**Needs.**
1. `from` is the first op executed on the edge.
2. The flag reader is the first non-NOP op after `from`, no flag-preserving op in between.
3. -1 is treated as a reader.

**Checked by.**
1. callers 2298-2299 (j+1, fall, target).
2. NOTHING: only NOPs are skipped, so a flag-neutral op (a non-S ADD or a store) before a JUMPIF would hide the reader. Open report redundant-cmp-deleted-flags-unprotected.md covers a deleted CMP whose survivor feeds a later reader.
3. line 2214.

**Tried.**  p1, p2, p4, p5 had `x != 0` then `x > 0` shapes; all same. I did not look for a separate program beyond the known report.

**Open.**  Whether a flag-neutral op can legally sit between the edge start and the reader.

## `tcc_ir_codegen_backpatch_here`

- hash: a97b666104
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Forwards to tcc_ir_backpatch_to_here: patches the jump chain to the next instruction index and marks a basic-block start.

**Needs.**  none beyond the types

**Checked by.**  NOTHING to check: the wrapper has no caller in the tree (grep of source/: only its definition and the codegen.h prototype).

**Tried.**  (verifier, claude-opus-5-5) no program can run it: dead code, no caller in source/.

**Open.**  Whether the dead wrapper should be removed.

## `tcc_ir_codegen_backpatch_first`

- hash: 29f7de77e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Forwards to tcc_ir_backpatch_first.

**Needs.**  none beyond the types

**Checked by.**  NOTHING to check: the wrapper has no caller in the tree (grep of source/: only its definition and the codegen.h prototype).

**Tried.**  (verifier, claude-opus-5-5) no program can run it: dead code, no caller in source/.

**Open.**  Whether the dead wrapper should be removed.

## `tcc_ir_codegen_jump_append`

- hash: 941fffa850
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Forwards to tcc_ir_gjmp_append (joins two jump chains).

**Needs.**  none beyond the types

**Checked by.**  NOTHING to check: the wrapper has no caller in the tree (grep of source/: only its definition and the codegen.h prototype).

**Tried.**  (verifier, claude-opus-5-5) no program can run it: dead code, no caller in source/.

**Open.**  Whether the dead wrapper should be removed.

## `tcc_ir_codegen_cond_nonconst`

- hash: d8871e87b3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when vtop is a plain integer/pointer constant that carries VT_NONCONST (a folded call like x*0), so the condition is not treated as a compile-time constant.

**Needs.**  1. all other flags clear (not LVAL/SYM) and the type is a scalar integer kind, not a bitfield.
2. a false answer is safe: the caller then takes the constant-folding path.

**Checked by.**  1. line 1017-1019 tests it; 2. cond.c: condition_3way, a 'no' only falls to the old constant path.

**Tried.**  a1.c, a2.c, a4.c ran the function (conditions `(f(a),0) ? ..`) with no difference; the true branch (1017-1019) never ran in my programs.

**Open.**  The true branch was not reached.

## `tcc_ir_codegen_bb_start`

- hash: eb1856f696
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Sets ir->basic_block_start so the next instruction is not coalesced with the previous one.

**Needs.**  none beyond the types

**Checked by.**  the caller (trivial)

**Tried.**  (verifier, claude-opus-5-5) out/c_bb.c: `||`/`&&`/`!` turned into values (the VT_JMP and VT_CMP-with-chains paths at codegen.c 919/984), every level: same (4 of 4 lines).

**Open.**  nothing

## `tcc_ir_codegen_drop_return_of`

- hash: 1de15c998b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Drops the destination of the last call only when that call's dest vreg is `vr` (the discarded comma-operand value).

**Needs.**  1. the last emitted IR instruction is the call whose result is vr (not an unrelated earlier op).
2. vr < 0 or no instructions: nothing done.
3. the rest of the work (temp check, interval reset) is in drop_return.

**Checked by.**  1. line 1166 compares the last op and its dest vreg; 2. line 1163; 3. see drop_return.

**Tried.**  a1.c: `(void)f(a), r += b`, `(f(b), a+7)`, `f(i), r^=i`, `(f(x), f(y))` at all levels: same. Line 1164 (ir == NULL/empty) not reached; trivial.

**Open.**  A comma whose left side ends in a call but whose last IR op was moved (e.g. a patched jump after the call) was not tried.

## `tcc_ir_codegen_drop_return`

- hash: f0cf24cdd9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: rewrites

**Says.**  Turns the last FUNCCALLVAL's destination into 'none' (-1) when it is a temporary, and resets its live interval, so a discarded result takes no register.

**Needs.**  1. the last IR instruction is the discarded call, not a later op.
2. the dest is a TEMP vreg that nothing else uses (a VAR dest means the value is used).
3. the interval is reset only when the vreg is valid.
4. no other instruction reads the temp (e.g. a coalesced consumer).

**Checked by.**  1. line 1182-1184 look at the last instruction only; the caller (block.c:1604 statement-expression) calls it right after gexpr(), the call may not be the last op if the expression ends in other ops: NOTHING beyond the op check. 2. line 1190. 3. line 1192. 4. NOTHING (a temp that is only a call result is read only through the vstack, which the callers pop).

**Tried.**  a1.c and a3.c (call statements, comma operands, asm statements around) at -O0..-Os: same. A statement like `f();` after a call that was coalesced into a VAR was not found by me; 1175/1180 unreached (NULL/empty).

**Open.**  Whether a call dest with several uses (e.g. `(x = f()), 0` where x is a temp) could be dropped; guarded by the TEMP test.

## `tcc_ir_asm_inputs_from_ir`

- hash: 0f8b5585ce
- status: draft
- report: asm-memory-operand-read-forwarded-to-a-value.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Updates inline-asm input `SValue`s in `vals[]` from the preceding `TCCIR_OP_ASM_INPUT` markers in `ir` when passes folded or renamed them.

**Needs.**
1. Marker count immediately before `codegen_instruction_idx` (skipping `NOP`s) matches `nb_reads` in declaration order (outputs with `is_rw || addr_read`, then inputs).
2. Output operands (`i < ia->nb_outputs`) are left untouched so `is_rw` / `addr_read` write-backs keep their original destination `SValue`.
3. Memory-constraint inputs (`"mQoV<>"`) rebuild `vals[i]` only when `vals[i]` was a `TEMP` lvalue (`VT_LVAL`) whose marker changed to another direct object (`asm_input_memory_source`); they must not lose their object address when passes rewrite the marker to a value or `SYMREF`/spilled vreg.
4. Non-memory inputs rebuild `vals[i]` whenever the marker became an immediate, a symbol address (`!is_lval`), a `STACKOFF` (`Addr[StackLoc]`), or a different vreg (`vr != vals[i].vr`), preserving `vals[i].type`.

**Checked by.**
1. Lines 1284-1295 (`markers[]` walk; bails out if `nb_markers != nb_reads`).
2. Lines 1300-1301 (`if (i < ia->nb_outputs) continue;`).
3. Lines 1313-1333 (`vals[i].r & VT_LVAL` and `TCCIR_VREG_TYPE_TEMP`, calls `asm_input_memory_source`). Fails via `asm_input_memory_source` (see its new reports) and via `deref_indexed_fusion` (`asm-memory-operand-read-forwarded-to-a-value.md`). Also `VAR`/`PARAM` pointer base (`vals[i].vr` non-`TEMP`) is skipped at line 1327.
4. Line 1334 (`!is_imm && !is_sym_addr && (vr < 0 || vr == vals[i].vr)`) — NOTHING checks `irop_get_tag(mark) == IROP_TAG_STACKOFF` (`vr < 0` skips rebuilding if a pass folds `&local` into `ASM_INPUT`).

**Tried.**  `out/t04_asm_symref_and_stackoff.c` and `out/t13_asm_misc.c` (`same`, covering 37 of 41 lines: `&local` was not folded into `ASM_INPUT` `"r"` by current passes).

**Open.**  Whether any pass folds `Addr[StackLoc]` directly into a non-memory `ASM_INPUT` marker (making line 1334 skip it).

## `tcc_ir_codegen_inline_asm_ir`

- hash: 109f3b9b89
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decodes the asm payload id from the INLINE_ASM instruction operand and emits the asm.

**Needs.**  1. the id is in range and the payload present.

**Checked by.**  1. tcc_ir_codegen_inline_asm_by_id lines 1271-1276.

**Tried.**  -

**Open.**  nothing

## `ir_codegen_jump_spans_empty`

- hash: 912a4c4861
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the JUMP (or return jump) at i only jumps over code the rehearsal laid out as empty, so the real pass can drop it.

**Needs.**  1. rehearsal bits exist and i is in range.
2. a JUMP is forward (target > i, <= n) with a real destination.
3. every op between i and the target is bit 0 (zero bytes) or bit 4 (orphaned JUMP).
4. a return's jump falls to the epilogue, the next op after the last: all ops after it are empty.
5. nothing between is a branch target that expects a different layout: an empty op that is a label target stays valid (a jump to it lands on the same address).
6. the 'empty' bits of the rehearsal still hold in the real pass.

**Checked by.**  1. line 1404; 2. lines 1411-1415; 3. line 1422; 4. line 1418; 5. not needed: the address is the same; 6. caller (codegen.c rehearsal/real-pass agreement, 4840-4846); the real pass emits the same layout. The bit-4 orphan (ir_codegen_mark_orphaned_jumps) is trusted.

**Tried.**  a1.c, a2.c, a4.c: nested ifs, early returns in void and int functions, switch with returns, goto to a label at the end: same at all levels.

**Open.**  Bit 4 'orphan' relies on ir_codegen_mark_orphaned_jumps, outside this group. A return in a function with a different epilogue size (e.g. a stack-adjust epilogue after the last op) was not examined.

## `tcc_ir_codegen_jump_elidable`

- hash: 92c7fdfede
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wrapper for ir_codegen_jump_spans_empty.

**Needs.**  none beyond the types

**Checked by.**  the caller (trivial)

**Tried.**  -

**Open.**  nothing

## `tcc_ir_codegen_jump_may_drop`

- hash: 783ca6b66e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the real pass may drop the JUMP/return at i: spans empty, is an orphan, or is hopped by a JUMPIF other than the one being fused.

**Needs.**  1. the answer is an upper bound used for branch-range shrink estimates: wrongly 'true' makes an out-of-range branch estimate too short.
2. `hop != fused_jumpif`: the fused JUMPIF keeps its jump.
3. i is a valid index (line 1438 reads empty[i] for any i).

**Checked by.**  1. only used by arm-thumb-call.c:3716 as a shrink estimate (4 vs 2 bytes); 2. line 1439; 3. NOTHING: i comes from the caller's loop over ops, and the empty[] access at 1438 has no range check but the caller passes k < n.

**Tried.**  a1, a2, a4: branchy code at all levels: same. Not attacked at the range limit (a branch near +-1 KB/+-256 B).

**Open.**  Whether a too-optimistic shrink can leave a CBZ/B.N out of range; not reachable without a large function. Not tried.

## `ir_codegen_return_in_place`

- hash: fc07f1947d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when the return at k needs no move: void, or its value is an unmodified core register (pair) that is already r0 (r1).

**Needs.**  1. the operand is a plain vreg value: not lval, local, llocal, symbol, complex or float.
2. the allocation is r0 (and r1 for 64-bit), taken from the real allocation.
3. not a deref.

**Checked by.**  1. line 1452-1456; 2. line 1458-1459; 3. needs_deref at 1458.

**Tried.**  a2.c: int-returning functions with returns of parameters and locals at all levels: same (10 of 13 lines).

**Open.**  Small structs returned in r0/r1 and long long not tried here.

## `ir_codegen_lone_jump_dest`

- hash: a6db119c0f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  The destination a JUMP/return jump goes to if that jump is all the op emits: the JUMP target, or the epilogue index n for a return already in place; else -1.

**Needs.**  1. for a return: rehearsal bit 3 is set and the value is in place.
2. for a JUMP: the dest operand exists; the target is not range-checked (can be <= k or > n).
3. callers must range-check the target.

**Checked by.**  1. line 1470; 2. line 1475 only none-check; 3. callers jumpif_hops_jump line 1506 checks jdest > n and jdest < 0, jump_hopped passes through.

**Tried.**  a2.c, a4.c: hopped returns and jumps at all levels: same.

**Open.**  A backward jump target is accepted here; jumpif_hops_jump uses jdest only as destination of the inverted branch, so that is fine.

## `ir_codegen_jumpif_hops_jump`

- hash: 0bf3ce4569
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  If the JUMPIF at i is `B<c> L; B D; L:` with only code-free ops around, returns B's index so the real pass can emit `B<!c> D`; else -1.

**Needs.**  1. rehearsal data present, no address-taken label, no asm goto in the function.
2. the JUMPIF is forward, its condition is invertible.
3. the jump k is the first non-empty op after i and is not itself droppable.
4. its destination is valid (jdest <= n, and not a JUMP to the epilogue).
5. everything between k and L is empty or orphaned.
6. nothing branches into (i, k] (it would then fall through to L once B is gone).
7. L itself is at the target index so the fall-through is correct.
8. other entries into L, switch tables and setjmp re-entry do not matter because only (i, k] is checked.

**Checked by.**  1. line 1489; 2. lines 1492-1498; 3. lines 1500-1504; 4. line 1506; 5. 1508-1510; 6. 1511-1513 using codegen_branch_target_reset; 7. line 1497; 8. same.

**Tried.**  a2.c, a4.c: nested if/else with returns, goto into the middle of an if (h), switch cases at all levels: same (25 of 30 lines). Lines 1511-1514 (a target inside the hopped range) not reached by my programs, and the guards 1490/1496 neither.

**Open.**  Whether codegen_branch_target_reset counts every entry into (i,k] (switch table entries, setjmp) was not tested; the func_has_label_addr and asm_goto guards cover the other known ones.

## `ir_codegen_op_touches_volatile`

- hash: 45442c0da0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when some operand of the quad is a VAR or PARAM vreg whose interval is flagged volatile.

**Needs.**  1. Every operand slot the op has is examined (dest, src1, src2, MAC accumulator).
2. A volatile access that goes through a pointer (TEMP address, or a volatile array element reached by frame address) is also reported, because the callers use it as the only guard of the spill-cache and strldr resets.
3. Interval flag is_volatile is set for every volatile local/param.

**Checked by.**  1. lines 167-170 (has_* flags, tcc_ir_op_is_mac).
2. NOTHING: TEMP vregs are skipped at line 177; the comment says 'local slot' and the callers at 3256, 5608 and 5636 add tcc_ir_access_is_volatile for the lval operand, but 5174/5180 (strldr and spill-cache reset) rely on this function alone.
3. NOTHING here; set in the front end/vreg code, not read.

**Tried.**  2: volatile int a[3] local array loaded/stored in a loop and a volatile param (a2.c, b1.c) at -O0..-O2: same. A dropped or reused volatile load cannot be seen in host-comparable output, so no observable program was found.

**Open.**  Whether a pointer/array-element volatile access at -O0 can reuse a cached store (needs a memory-mapped or signal-modified location to observe). Line 180 (invalid vreg) never ran.

## `stack_param_home`

- hash: 6d343d556b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Resets a stack-passed parameter's allocation to 'caller's argument area' (r0/r1 none, offset 0) unless it keeps a core register or a nested-capture frame slot.

**Needs.**  1. A nested-captured param (nested_home) with a frame slot keeps it.
2. A param given a core register by linear scan with no spill slot keeps it (prologue loads it).
3. All other cases lose any register/slot.

**Checked by.**  1. line 199.
2. line 201.
3. lines 203-205.

**Tried.**  a1.c, c1.c (captured stack params, incl. 64-bit): same. Lines 201-205 ran in b1.c (same).

**Open.**  Callers' ordering with stack_param_keeps_register; only r0 is tested at 201, an r1 beyond 12 would not matter since r1 is 32-bit pair partner.

## `ls_gpr`

- hash: ccf925332a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for r0..r12.

**Needs.**  none beyond the types

**Checked by.**  none: trivial

**Tried.**  none

**Open.**  nothing

## `stack_param_keeps_register`

- hash: a709cca3f1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Decides whether a stack-passed param may stay in the core register(s) linear scan assigned it.

**Needs.**  1. The interval is not addrtaken, has no spill slot and r0 is a core register.
2. A 64-bit pair has two distinct core registers; a 32-bit value has no r1.
3. The IR interval is a plain scalar (no struct/complex/vfp/volatile) of matching width.
4. No other at-entry value (PARAM, static chain) with no stack location shares a register.

**Checked by.**  1. line 509.
2. lines 511-517 and 521.
3. lines 518-521.
4. lines 523-540.

**Tried.**  b1.c (32-bit and 64-bit stack params used in loops, -O0..-O2): same. Lines 514-517 and 537-539 never ran (no conflicting pairing found).

**Open.**  Whether an at-entry interval with stack_location != 0 but also register is a real case (skipped at 531); whether a non-param entry value (e.g. incoming register param copied to a callee-saved) can share a register.

## `tcc_ir_param_is_captured_by_nested`

- hash: d5d53f611c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when a nested function of the function being compiled captured this PARAM vreg.

**Needs.**  1. Only PARAM vregs count.
2. Only captures of nested functions whose parent is the current function count.
3. Captured_vregs is complete when it runs.

**Checked by.**  1. line 566.
2. line 571.
3. NOTHING here; filled during parsing of the nested function.

**Tried.**  3: a1.c, c1.c (two and three nesting levels capturing p0, p1, p4, 64-bit x/y): same.

**Open.**  Captures made by a nested function of a nested function against grand-parent params (deep captures p1 in c1.c: correct).

## `tcc_ir_frame_shared_with_nested`

- hash: 16cc394a4b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when this function's frame can be reached by a nested function (static chain, captured vars, or any nested function in the unit).

**Needs.**  1. Conservative: any nested-function presence yields 1.

**Checked by.**  1. line 587.

**Tried.**  none: a 'yes' answer is always safe for its callers (they bail out); covered by a1.c/c1.c.

**Open.**  nothing

## `tcc_ir_mark_nested_captured_params`

- hash: fa25caaf2d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets nested_home on each address-taken parameter interval that a nested function captures.

**Needs.**  1. addrtaken has already been cleared for fully inlined nested functions.
2. Runs before compute_stack_layout uses the flag.
3. All next_parameter params are visited.

**Checked by.**  1. regalloc.c: gen_function (clears addrtaken) per the comment.
2. regalloc.c: compute_stack_layout line 846 calls it first.
3. line 601.

**Tried.**  a1.c, c1.c: same.

**Open.**  Inlined nested function case not exercised.

## `try_reassign_scratch_conflict`

- hash: fe21fb0d30
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11; refreshed 2026-12-18
- kind: fact

**Says.**  For a register `r` that the dry run would have to push at instruction `insn_i`, it moves the single integer vreg interval holding `r` to the lowest free callee-saved register (patching the IR interval, the LS interval, the per-instruction live map and `dirty_registers`) and returns that register, or -1 if it cannot.

**Needs.**
1. The holder is a plain 32-bit integer interval: not float, 64-bit, complex or VFP, not address-taken, not spilled.
2. The vreg's register is not dictated by the ABI (parameter or call result) and not by identity-phi resolution (phi_pinned).
3. The interval is not part of a coalesced class (co_member), so the class is not split.
4. No other interval shares `r` over the holder's range (a copy dropped by move coalescing).
5. `new_r` is a callee-saved register that is not R7, not R9 under text_and_data_separation, not the static-chain register, and not the .rodata anchor.
6. `new_r` is free at every instruction of [start, end]. This depends on the live map being complete: every interval, including those with two registers or sharing a register, has its bits set.
7. After the move, `r`'s bit is cleared only where no other claimant is live, and `new_r`'s bit is set across the whole range.
8. `new_r` is saved in the prologue (dirty_registers) and is not handed out again later as a spare scratch or by the demote pass.
9. Nothing else keeps the old register: cached operands (mop cache) and scratch caches are discarded by the caller.
10. Registers that codegen uses or clobbers outside intervals (asm clobbers, fixed registers of lowerings, borrowed dead scratch) are not chosen as `new_r` while they are in use.

**Checked by.**
1. 1935 (float/double/llong/complex/vfp); tccls.c: tcc_ls_find_int_reg_holder (addrtaken, stack_location, r1)
2. 1941, 1945
3. 1949
4. 1954-1962
5. 1910-1922, 1976
6. 1969-1972, 1974, 1976 (the completeness of the map is the builder's job, tccls.c)
7. 2000-2005 with tcc_ls_reg_held_by_other
8. 2009 here; codegen.c 7570-7575 excludes dirty_registers from spares
9. codegen.c: caller, any_fixup -> tcc_ls_reset_scratch_cache and tcc_ir_mop_cache_free
10. NOTHING (no line in this function; I could not make an asm-clobber program reach the function: it was "missed")

**Tried.**
- 10-12 live unsigned values in a loop with global array stores (s1-s3, p3, p4): the function ran (48 of 56 lines), tcc -O1/-O2/-Os agrees with the hosts.
- The same with 16-bit and 8-bit global stores (s2, s3), and with a 64-bit division in the loop (uq2): same.
- Programs with an inline asm clobbering r4-r6, r8 and r1, r2, r5, r6 (a1, a2, a4), stated output: the function was never reached ("missed"), so condition 10 is untested.
- Programs with calls in the loop (s4, uq3), a block struct copy (uq1), phi/if-convert shapes (r1-r4): the function was not reached ("missed").

**Open.**
- Weak: the code hardly ran. Only one program shape (many live ints plus global array stores in a loop) reaches the main path; lines 1927, 1933, 1936, 1946, 1950 and 1962 (holder not found, phi_pinned, the second-claimant return) never ran, and 1915-1917 and 1921 (R9, static chain, rodata anchor) never ran either.
- The completeness of live_regs_by_instruction (6, 10) is not checked here; I did not read tccls.c: tcc_ls_build_live_regs_by_instruction.
- A vreg with more than one LS interval (a split range) would be changed through the shared IR interval only: not looked at.

## `ir_codegen_pre_patch_funcparam_allocations`

- hash: 8b9437e13c
- status: draft
- report: codegen-drops-reload-at-address-taken-label.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  For a LOAD/LOAD_INDEXED/LOAD_POSTINC/ASSIGN/SELECT/FUNCCALLVAL whose single-use 32-bit result feeds the very next FUNCPARAMVAL (param 0..3) of a call, it moves the result vreg's allocation to R<param_idx>, if no other interval holds that register at the same time.

**Needs.**
1. The FUNCPARAMVAL directly after the producer is the producer's only entry path (no other path reaches it without running the producer).
2. The vreg is read only by that FUNCPARAMVAL and by nothing else, and its interval is exactly [producer, call].
3. The call found is the call of that FUNCPARAMVAL, with only NOPs and FUNCPARAMVALs between.
4. Nothing else holds R<param_idx> during [producer, call-1]: any vreg half (r0 or r1), including params and 64-bit pairs.
5. The vreg is 32-bit (no pair), and the old allocation (spill slot, callee-saved register) leaves no stale state.
6. Param index is decoded correctly, and only idx <= 3 is taken (the target register equals the ABI register).
7. The operand read as the FUNCPARAMVAL source is the vreg itself, not a deref of it.
8. A producer with SELECT/FUNCCALLVAL, which has its own register constraints (flags, return in R0), still emits right in the new register.

**Checked by.**
1. 2571 (is_jump_target on j). Whether address-taken labels and asm goto set that flag: NOTHING (the c1 program hit the open report at -O0 only).
2. 2582 (not lval), 2579 (same vreg), 2603 (li->end == call_idx). Whether a double use such as f(x,x) extends the interval to the call: 2603 covers it only if end is extended to the call.
3. 2591-2604.
4. 2615 and ir_reg_conflict 2510-2524. Only allocations are checked, not codegen scratch use.
5. 2559 (needs_pair). The stale offset field is cleared at 2620. Whether r1 or a spill flag stays set: NOTHING.
6. 2607-2610.
7. 2582.
8. NOTHING (codegen elsewhere; the programs with SELECT and call results passed).

**Tried.**
- a1/a2/b1/b2/d1: producers (loads, indexed loads, ASSIGN, SELECT, call results) feeding params 0..3 and stack params, loops, int/char/short, 64-bit, struct, varargs, indirect calls, f(x,x): all same, 46-47 of 51 lines ran.
- c1: address-taken labels and switch fallthrough into the call: -O0 differs, which is the open report; -O1+ same.
- c2: loops, ifs, do-while around the producer: same.

**Open.**  The patched register against codegen scratch use (e.g. a division libcall or a param whose load needs a temporary) is not reached by adjacency: any op between the FUNCPARAMVALs stops the scan. 2574 never ran as a false branch in these programs, and 2617 is not code. The asm goto entry and R1-R3 clobber by codegen of FUNCCALLVAL are not tried. The code hardly broke: weak on hidden entries.

## `tcc_ir_mark_return_value_incoming_regs`

- hash: 034a31e6ef
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Sets `incoming_reg0 = 0` (and `incoming_reg1 = 1` for 64-bit `FUNCCALLVAL`) as a register-preference hint on non-`PARAM` vregs receiving call results or feeding `RETURNVALUE` at `-O1+`.

**Needs.**
1. Must never overwrite `incoming_reg0`/`incoming_reg1` on a `TCCIR_VREG_TYPE_PARAM` interval (where `incoming_reg0 < 0` is ABI state for stack-passed arguments).
2. `dest.vr` / `vr` is valid in `ir` before indexing `tcc_ir_vreg_live_interval`.
3. Consumers of `incoming_reg0` on non-`PARAM` intervals (`TEMP`/`VAR`) must treat it only as a soft preference within the matching register file (no ABI pinning or VFP/GPR cross-file swap).

**Checked by.**
1. Lines 420, 455, 475, 488 (`TCCIR_DECODE_VREG_TYPE(...) == TCCIR_VREG_TYPE_PARAM` skipped at `FUNCCALLVAL`, `RETURNVALUE`, and every `LOAD`/`ASSIGN` hop).
2. Lines 409, 453, 487 (`>= 0 && tcc_ir_vreg_is_valid(ir, ...)` and non-NULL `interval`).
3. `source/ir/regalloc.c:1229` checks `iv->reg_type == LS_REG_TYPE_INT`; `source/backend/generators/regalloc.c:684` checks `LS_IS_VFP_REG(wanted_reg) == LS_IS_VFP_REG(have_reg)` and skips `phi_pinned`.

**Tried.**  `out/t09_mark_retval_and_asm.c` (`same`, covering 52 of 57 lines including 9th stack parameter assigned from `callee32`, 64-bit `FUNCCALLVAL`, and depth-5 copy chain to `RETURNVALUE`).

**Open.**  Nothing.

## `asm_input_memory_source`

- hash: ccbeafcd73
- status: draft
- report: asm-input-memory-source-drops-symref.md, asm-input-memory-source-rejects-spilled-pointer.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Resolves an `"mQoV<>"` `ASM_INPUT` marker operand `cur` to a directly addressable object operand `*out` (`1` on success, `0` when none).

**Needs.**
1. Direct stack slot object (`IROP_TAG_STACKOFF && !irop_is_llocal(cur)`) is accepted as `*out = cur`.
2. Direct global/static symbol object (`IROP_TAG_SYMREF` with `cur.is_lval && irop_is_sym(cur)`) is accepted as `*out = cur`.
3. Pointer dereference through a vreg (`IROP_TAG_VREG`, `cur.is_lval`) is accepted whenever the vreg has a live allocation, whether in a register or spilled to a frame slot (since `arm-thumb-asm.c` lowers `VT_LLOCAL` `"m"` operands).
4. Materialized scalar value (`!cur.is_lval` defined by a single `LOAD`/`ASSIGN` from a non-llocal `IROP_TAG_STACKOFF`) resolves `*out` to that `STACKOFF` (and must not resolve a bare `Addr[StackLoc]` `!is_lval` source as a memory object).

**Checked by.**
1. Lines 1242-1246 (`IROP_TAG_STACKOFF && !irop_is_llocal(cur)`).
2. NOTHING — `IROP_TAG_SYMREF` reaches line 1248 (`irop_get_tag(cur) != IROP_TAG_VREG`) and returns `0`; `tcc_ir_asm_inputs_from_ir` keeps the dead saved `SValue` and reads `[r0]`.
3. Lines 1251-1258 — line 1254 rejects `(interval->allocation.r0 & PREG_SPILLED)`, returning `0` when the rewritten pointer vreg is spilled.
4. Lines 1260-1270 (`tcc_ir_find_defining_instruction` + `LOAD`/`ASSIGN` from `IROP_TAG_STACKOFF && !irop_is_llocal`); NOTHING checks `src.is_lval` on line 1267.

**Tried.**  `out/t03_f3.c` (`hit` at `-O1`, `-O2`, `-Os`: `"m"(*p)` with `p = &g` folded by `symref_prop`, `same` with `TCC_DISABLE_PASS=symref_prop`); `out/t05_asm_spilled_mem_addr.c` (`hit` at `-O1`, `-O2`, `-Os`: `"m"(*q)` with `T24` spilled across 8 calls).

**Open.**  Check whether `src.is_lval` at line 1267 can ever be `0` (`Addr[StackLoc]`).

## `tcc_ir_codegen_inline_asm_by_id`

- hash: 3a6798d529
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: reports

**Says.**  Materializes operands, register allocations, clobbers, and `reserved_regs` for `INLINE_ASM` payload `id`, then emits the statement via `tcc_asm_emit_inline`.

**Needs.**
1. `id` and operand/label counts are in bounds (`0 <= id < inline_asm_count`, `0 <= nb_operands + nb_labels <= MAX_ASM_OPERANDS`).
2. Inputs are synced with IR (`tcc_ir_asm_inputs_from_ir`) and all operands get their physical register/spill locations (`tcc_ir_fill_registers`).
3. `reserved_regs[]` contains every physical register (`r0` and `r1` if non-spilled `< NB_ASM_REGS`) of every interval live across `codegen_instruction_idx`, and un-reserves operand registers only when doing so cannot clobber a value live after the asm (either the register is `r4-r11` saved/restored by `asm_gen_code`, or the value is dead after the asm, and never for non-`regvar` lvalue address registers).

**Checked by.**
1. Lines 1348-1358, 1365 (`tcc_error` guards, `nb_operands + nb_labels > 0` check before `memcpy`).
2. Lines 1369-1376.
3. Lines 1387-1448 (intervals with `start <= asm_instr_idx <= end` mark `reserved_regs`; lines 1441-1447 skip `(vals[i].r & VT_LVAL) && !ops[i].regvar` and clear `pr0_reg`/`pr1_reg`). `source/ir/regalloc.c:213` (`ra_build_asm_prefix`) marks intervals crossing `INLINE_ASM` as crossing a call so live values are placed in `r4-r11` (which `asm_gen_code` saves/restores) rather than `r0-r3`.

**Tried.**  `out/t01_asm_live_input_clobber.c`, `out/t02_asm_temp_live_across.c`, `out/t09_mark_retval_and_asm.c`, `out/t13_asm_misc.c` (`same`, covering 48 of 59 lines).

**Open.**  `pr1_reg` clearing for 64-bit value operands (blocked at codegen by open `asm-input-int64-register-value-loses-high-word.md`).

## `ir_codegen_call_returns_flags`

- hash: 350507eb63
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Table lookup returning 1 when `q` is a `FUNCCALLVOID` to one of the four soft-float comparison helpers (`__aeabi_cfcmple`, `__aeabi_cfcmpeq`, `__aeabi_cdcmple`, `__aeabi_cdcmpeq`) that leave their result in CPSR flags.

**Needs.**  None beyond the types.

**Checked by.**  Lines 2752-2756; `out/t08_cmp0_fuses.c` (6 of 6 lines ran, `same`).

**Open.**  Nothing.

## `ir_codegen_cmp0_fuses`

- hash: ffab7eeead
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 with `*cmp_idx_out` when an `ADD`/`SUB`/`AND` writing `dest_ir` at `i` can emit `ADDS`/`SUBS`/`ANDS` and skip the following `CMP #0` / `TEST_ZERO` before a `JUMPIF EQ/NE`.

**Needs.**
1. The arithmetic op sets `Z` identically to `CMP dest_ir, #0` (32-bit operation, `dest_ir` is not a pointer deref `*p` where `dest_ir.vr` is the pointer rather than the sum, and `cmp_s1` has the same vreg and is not a pointer deref `*p` or volatile).
2. `nq` at `cmp_idx` is `CMP <dest>, #0` or `TEST_ZERO <dest>`, and the first non-`NOP`/non-identity-move after `cmp_idx` is `JUMPIF` with `TOK_EQ` (`0x94`) or `TOK_NE` (`0x95`).
3. Neither the fall-through nor the taken target of `JUMPIF` reads flags (`N, C, V` differ from `CMP #0`).
4. Nothing in `[i+1 .. next_jmpif_idx]` is a branch target (`is_jump_target` or `branch_target_reset[]`), and if `window` is set, only `NOP`/identity moves/plain `LOAD` (and `STORE` when `dest_ir` is an unaliased register) intervene without overwriting `dest_ir` or writing memory that `cmp_s1` re-reads.

**Checked by.**
1. Callers at `codegen.c:5604, 5877` check `!a.src1.is_64bit && !a.dest.is_64bit`; lines 3344-3347 check volatile and `!irop_is_vreg_value(cmp_s1)` on `cmp_s1`; line 3354 checks `irop_get_vreg(cmp_s1) == irop_get_vreg(dest_ir)`. NOTHING checks `irop_op_is_lval(dest_ir) && !irop_is_vreg_value(dest_ir)` on `dest_ir` itself (safe if `ADD`/`SUB`/`AND` dest is never a deref).
2. Lines 3300-3316, 3348-3353.
3. Lines 3317-3320 (`ir_codegen_flags_read_at` on `next_jmpif_idx + 1` and `jdest` — note `ir_codegen_flags_read_at` only skips `NOP`, not identity moves).
4. Lines 3294-3299 (`ir_codegen_flag_window_end`), 3327-3336 (`is_jump_target`, `branch_target_reset[]`, `STORE` + `is_lval(cmp_s1)`).

**Tried.**  `out/t08_cmp0_fuses.c`, `out/t15_cmp0_and_asm_edge.c` (`same`, covering 37 of 45 lines).

**Open.**  Nothing.
