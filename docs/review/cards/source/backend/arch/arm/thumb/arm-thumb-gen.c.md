# source/backend/arch/arm/thumb/arm-thumb-gen.c

## `mach_ensure_in_reg`

- hash: bfea5fa443
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: fact

**Says.**  Returns a GPR holding the 32-bit (or narrower, extended) value of `op`: its own register, or a fresh scratch it loads.

**Needs.**
1. A returned scratch is none of the registers in `excl` and none holding another live value.
2. A 64-bit operand is split by the caller first; only one word is produced.
3. SPILL: a narrow VAR or local slot is read at its width and signedness, a TEMP/PARAM slot as a word.
4. REG, SPILL, IMM and SYMBOL with `needs_deref` are read through exactly once more than without it.
5. PARAM_STACK never stands for `*param` (a dereference of the pointer a stack parameter holds), since one load is done whatever `needs_deref` says.
6. PARAM_STACK and CHAIN_REL never stand for an address (`&param`, `&captured` with `needs_deref` 0), since the value is loaded.
7. CHAIN_REL never stands for a double indirection (llocal captured).
8. SP-relative offsets include pushes made by this instruction's own scratch allocations.
9. The chain base scratch survives until the load, and its restore does not overwrite the result.
10. SYMBOL: `validate_sym_for_reloc` returning NULL does not happen for a symbol that needs a relocation.
11. SYMBOL/PARAM/CHAIN offsets out of immediate range are handled without clobbering the base.
12. VFP_REG is a single-precision value without `needs_deref`.
13. NONE occurs only where the value is never used.

**Checked by.**
1. `excl`: every scratch is taken with it (560, 568, 578, 587, 596, 598, 609, 611, 615, 623, 635, 642, 643, 658, 673).
   The result is kept off the address register it is read through: 578 (pointer in `u.reg.r0`), 598 (`ptr_r`), 611
   (`addr_r`), 673 (chain base). SYMBOL with `needs_deref` takes them the other way round: the result `r` first (642),
   then the base excluding `r` (643). Other live values: arm-thumb-gen.c: get_scratch_reg_with_save (picker and
   liveness not reviewed).
2. NOTHING here; callers (known gap for inline asm: asm-input-int64-register-value-loses-high-word.md).
3. 588 (mach_load_slot, line 507).
4. 574, 584, 605, 632.
5. NOTHING (machine_op.c sets needs_deref=1 for a non-local PARAM operand with `is_lvalue`/`is_lval`; not shown that such a parameter always gets a register or spill home).
6. NOTHING.
7. NOTHING.
8. No line of this function tests it; the callees do. The bias is added at line 182 (fp_adjust_local_offset) and line 196 (param_frame_offset), counted by arm-thumb-gen.c:1030 scratch_push_sp_bias. Reached from 588 (mach_load_slot: line 513, or 510 via arm-thumb-emit.c: tcc_machine_load_spill_slot), 597 (same callee), 624 (arm-thumb-emit.c: tcc_machine_addr_of_stack_slot) and 659.
9. 673 (base excluded), 678-679.
10. NOTHING.
11. arm-thumb-emit.c: load_from_base (not reviewed).
12. NOTHING (machine_op.c sets needs_deref=false for VFP_REG).
13. NOTHING.

**Tried.** "same" is attacked, not guarded; "missed" proves nothing.
- 1, 3: b1.c, c1.c, d1.c, e1.c, e2.c, g1.c, g2.c (register pressure, narrow globals and spills): same. b2.c missed, d2.c unclean.
- 2: c2.c, e1.c, g1.c, g2.c (64-bit values): same. b3.c was "o0": not a bug, the program's plain `char big[]` holds -1 (unsigned on ARM: 255, signed on the x86 hosts); tcc -O0/-O1 print 5261, and with `signed char` both print the hosts' 5005 (verifier, QEMU). It shows nothing about other levels.
- 5, 6: h1.c (stack-passed pointer dereferenced, `&param` compared and stored; lines 652-664 ran): same. a1.c, b4.c, e6.c missed.
- 6, captured variables: n1.c disassembly only (`&captured` computed as sl-N).
- 7, 9: m1.c disassembly only (depth-2 captures: loads look correct). The judge's clang rejects nested functions.
- 8: e1.c, e2.c, g1.c, g2.c: same, but in the -O1 code of f in e1, g1, g2 I saw no push inside the body, so a load inside a push window was not shown to be exercised.
- 10: e3.c (weak, absent weak, static, local static, function and string symbols): same.
- 11: e5.c (symbol offsets above 4095 and negative, 6000-byte frame): same.
- 12: not tried; the judge builds soft-float, so no VFP_REG operand arises there.
- 13: e4.c (variable assigned and read only under one condition): missed, lines 555-562 did not run.

**Open.**
- Weak: the code hardly ran. Best judged coverage was 32 of 76 lines (c1.c). Lines 555-570, 596-600, 609-613, 667-684 ran in no judged program.
- Suspected bug outside this function, with no judge verdict (the program reads absolute addresses, which the host cannot do), so no report file:
  `int k(int a){ return *(volatile int *)0x40000000 * a; }` compiles to `lsls r0, r0, #30` at -O1/-O2 (-O0 also shifts): the read is lost
  and the address is the factor. `*(volatile int *)7 * a` becomes `(a<<3)-a`. Program out/m2.c (built with `-w -std=c11`).
  arm-thumb-alu.c: thumb_try_mul_by_const_mop tests `kind == MACH_OP_IMM` without `!needs_deref`. Not run on QEMU.
- load_from_base and the scratch pickers were not reviewed.

## `th_literal_pool_generate`

- hash: 7eaa97f3c8
- status: draft
- report: literal-pool-ldrd-shares-4-byte-entry.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: reports

**Says.**  Emits the pending literals at `ind` (inside a function, behind a B.W that skips them), patches every pending
PC-relative load to its word and empties the window; in a dry run it only advances `ind` by the same amount.

**Needs.**
1. A shared entry's original holds at least as many bytes as the sharing load reads.
2. A shared entry's original is in the same window, at a lower index, with the same symbol, value and relocation.
3. Literals start on a 4-byte address at run time (section offset and section alignment).
4. The patched offset is relative to Align(PC,4) and fits the encoding.
5. Every pending load is close enough: the flush comes in time for all bytes emitted after it.
6. No flush lands inside an IT block.
7. No flush lands inside a sequence that depends on adjacency (table preamble, narrowed forward branch, outlined window).
8. Falling through the pool is skipped by a branch that lands right after it.
9. Dry run and real pass advance `ind` equally.
10. A dry run touches no section bytes, relocations or mapping symbols.
11. A literal that holds an address gets its relocation at the literal's own offset.

**Checked by.**
1. NOTHING. Broken: see the report.
2. Not in this function; its helpers. Same window: `th_literal_pool_flushed` (called on a flush) empties the hash and
   the lookup cache at 3614-3615, so no later lookup finds an entry of a flushed window. Lower index and same symbol and
   value: arm-thumb-emit.c: `th_literal_pool_find_or_allocate` shares only with an index found by
   `literal_pool_lookup_cache_find` / `literal_pool_hash_find` on (sym, imm) (1889-1893); only originals are inserted
   (1904), each before any load can share it. Relocation is not compared; it follows from the symbol as long as the
   symbol's section does not change inside the window (NOTHING for that).
3. 3652, 3661 for the offset in the section; section alignment: NOTHING seen here.
4. 3792, 3816, 3818.
5. `arm-thumb-emit.c: ot` and `tcc_gen_machine_reserve_pool_bytes` for code going through `ot`; NOTHING for inline asm
   bytes (3818 turns the overrun into an internal error).
6. `arm-thumb-emit.c: ot` (`pool_flush_it_pending`). The one raw-`o()` IT, `tcc_machine_load_cmp_result`, has no caller.
7. 3622; `tcc_gen_machine_reserve_pool_bytes` and `th_literal_pool_would_flush_for` (callers not audited).
8. 3654-3659, 3770-3777.
9. 3667-3681 against 3706-3753; both count unique entries by `data_size`.
10. 3667-3685, 3716, 3770, 3797; `map_sym_d`/`map_sym_t`.
11. 3716-3728.

**Tried.**
- 1: `out/ldrd_share_inl.c` hit (O1, O2, Os); `out/ldrd_share.c` o0 (tcc -O0 differs from the host): the same bug at -O0 too, docs/bugs/literal-pool-ldrld-width-dedup.md (confirmed at -O0 and -O1).
- 2 (relocation): no program. The judge builds -fno-pic, where the choice this depends on is not made.
- 3: `out/secbig.c` (500 literals in a named section): same.
- 5: `out/asmbig.c` (700 nops of inline asm after a global load): verdict "error", internal error "literal pool out of
  range" at -O0. Not a "hit", so no report.

Guarded conditions that were also attacked, all "same" (attacked, not proved):
- 4, 8: `out/ldrdmany.c` (LDRD patch 3831-3838 ran); `out/ldrdbig.c` (180 PC-relative LDRD in one function at -O0, seen
  in disassembly; none at -O1/-Os).
- 5, 6, 8, 9: `out/big.c`, `out/itbig.c` (long functions with selects; whether a flush fell next to an IT is not known).
- 7: `out/swbig.c` (switches and forward branches among mid-body flushes), `out/outl.c` (repeated code, address
  literals). Neither shows that a flush met a table preamble, a CBZ or an outlined window.

**Open.**
- The inline-asm overrun (`out/asmbig.c`) is a compile failure of a valid program, not filed.
- Aliased symbols in one pool: the only program with one was "unclean" (hosts disagreed) and the alias was removed.
- PIC and text/data separation (2, 11) are untested. Callers behind condition 7 were not audited.
- 10 and the dry-run branch (3667-3685) have no program aimed at them.

## `get_scratch_reg_with_save`

- hash: fafde52e90
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Returns a core register the current instruction may overwrite: a dead one, else LR if the prologue saved it,
else one it saves first (STR into the reserved area, or PUSH), noting which in `saved`.

**Needs.**
1. A register returned as free holds no value that is live at this instruction.
2. It is not in `exclude_regs`, the global exclusions or the reserved set, and is never SP or PC.
3. A pre-pushed callee-saved register is used only if this function's prologue pushed it.
4. LR is used without a save only if this function's prologue saves it and nothing live is in it.
5. The dry run and the real run make the same decision, so the frame and code sizes agree.
6. A register saved by the function is not given to a second holder while the first still uses it.
7. After a PUSH, every SP-relative access until the POP accounts for the 4 bytes.
8. The save slot is inside the reserved area and in STR range.
9. Saves are restored in LIFO order.

**Checked by.**
1. 2071 (`tccls.c: tcc_ls_find_free_scratch_reg`) and 2105 (2020-2023). Doubtful: `tccls.c:308 ls_interval_live_mask`
   counts only INT and LLONG intervals, not DOUBLE_SOFT or COMPLEX_FLOAT; the bitmap omits intervals with a stack slot.
2. 2067, 2075-2078, 2017-2024, 2130, 2144, 2151, 2156, 2166.
3. 2033 for the real run; 2047 for the dry run.
4. NOTHING. 2123 reads `pushed_registers` with no dry-run gate (unlike 2033), so the dry run of a function sees the
   previous function's value. 2130 also does not test whether LR is live in a non-leaf function.
5. NOTHING for the LR path (see 4); 2033/2047 for the callee-saved path.
6. NOTHING here: 2238-2240 deliberately leaves the pushed register unexcluded. `tcc_machine_acquire_scratch` excludes
   its first register itself; `mach_alloc_scratch` does not.
7. NOTHING here. `arm-thumb-emit.c:667-673` and `scratch_push_sp_bias()` users (gen.c 182, 196) cover some paths.
8. 2202, 2205.
9. 2229-2233 records the order; `restore_scratch_reg` and `restore_all_pushed_scratch_regs` follow it.

**Tried.**  (all judged "same" or "missed"; no miscompile found)
- 4/5: variadic non-leaf function directly before a high-pressure leaf. Confirmed with gdb that `pushed_registers`
  is 0x40f0 (LR set, from the variadic) on entry to calls made while compiling the leaf. The leaf's code changes with
  the predecessor (out/lr1.c against out/lr1n.c: frame 40 against 48 bytes, and `push {r0}` in the loop body): the
  save area is lost and line 2222 runs. Output stayed right (lr1-lr3).
- 5, branch ranges after the unmodelled PUSH bytes: out/brz13, brz14, bro13, bro14: same.
- 7: stack params, local arrays, address of locals, long long, struct by value, bitfields and division, MLA, compares
  after that predecessor (sp*, arr*, ll*, st*, mla*, bf*, cmp*, ad*): same or missed; the spill offsets read in lr1
  were biased correctly.
- 6: no nested `push` in the disassembly of bf15, bf26, brz14, lr1, mla15, mla26, st14.
- 1: loop-carried double under pressure (out/dbl4, dbl9): missed, so it proves nothing.
- cp14, cp18 (struct copies), idx15, idx26: no push reached; same or missed.

**Open.**
- The stale read at 2123 is a real defect in the decision (output depends on the preceding function), but no wrong
  behaviour was shown, so there is no bug report. Likely fix: ignore `pushed_registers` when DRY_RUN_MODELLING (S);
  check the effect on dry-run LR discovery in leaf functions.
- The judge's coverage lists 2222-2241 as not run even for lr1, where gdb shows `th_push` called from this function.
  Do not rely on that coverage line for the PUSH path.
- Not attacked: VLA_SP_SAVE (`arm-thumb-emit.c:1045`, `mov scratch, sp` after a PUSH would be 4 low), nested
  functions, inline asm, text-and-data separation, frames over 4 KB, the R4-R11 save fallback (2164-2169).

## `th_t16_to_t32`

- hash: 2e0aa85e0d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  For a supported 16-bit Thumb halfword, returns 1 and the two halfwords of a 32-bit instruction with the same effect outside an IT block; otherwise returns 0.

**Needs.**
1. Each accepted halfword and its 32-bit result have the same operation, registers, immediate and S bit.
2. The input is one whole 16-bit instruction, not data and not half of a 32-bit one.
3. It does not execute inside an IT block (there the 16-bit data-processing forms set no flags).
4. Nothing PC-relative is accepted, except a branch whose target is unchanged by widening.
5. No result is UNPREDICTABLE as a 32-bit form (SP/PC operands, register lists with fewer than two registers, POP with PC).
6. No relocation or later patcher still treats the instruction as 16 bits.
7. No branch lands on the second halfword of the new instruction.

**Checked by.**
1. Lines 1091-1245; checked exhaustively on the host (see Tried).
2. arm-thumb-gen.c: th_widen_last_insn (size == 2, bytes equal th_last_insn.opcode); th_widen_armed_apply (op->size != 2 returns).
3. th_widen_last_insn (conditional, *_it_pending, raw-IT scan of 16 bytes); th_widen_armed_apply (same tests).
4. Lines 1091-1246 match no LDR literal, ADR or B.N; 1169 rejects PC. B<c>.N with offset 0 and B<c>.W with offset 0 both mean pos+4 (line 1240).
5. Lines 1169, 1232, 1234. Rd/Rn/Rm in the other forms are r0-r7 or a literal SP base.
6. th_widen_last_insn (last reloc offset test); th_patch_call and decbranch decode B<c>.W; th_widen_armed_apply returns on 0xd/0x1c halfwords.
7. th_widen_last_insn (th_branch_in_range_targets); th_patch_call (th_widened_contains_mid, ICE).

**Tried.**  No condition is NOTHING. Extra checks:
- Condition 1: the function was compiled on the host and run on all halfwords below 0xE800; all 41398 accepted ones were assembled in both widths and objdump text compared after normalising syntax (out/enc.c, out/cmp2.py): 0 differences. For the 14 branches the comparison covered the mnemonic; targets pos+4 were checked by reading the encoding and a sample of the disassembly.
- out/ops0.c, ops1.c, ops2.c: ALU and shift ops before aligned loop heads: same (27 of 99 lines ran).
- out/mem.c: loads and stores before loop heads: missed (23 of 99 lines).

**Open.**
- Execution coverage through the judge is weak; condition 1 rests on the disassembly comparison, not on running widened code.
- The callers' guards (conditions 2, 3, 6, 7) were read, not attacked. The raw-IT scan and the last-relocation-only test belong to the callers' own review.

## `mach_release_all`

- hash: 7cdffa68ea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Pops/restores every scratch recorded in ctx in reverse order and resets n_scratch.

**Needs.**  1. Scratches were recorded in allocation order, so reverse order matches the push stack (LIFO).
2. A scratch deferred by restore_scratch_reg (out of order) is still popped later.

**Checked by.**  1. arm-thumb-gen.c:452 reverse loop.
2. NOTHING here: restore_scratch_reg returns early with saved still 1 (l.2311); the later pop is restore_all_pushed_scratch_regs (not in this group).

**Tried.**  Probe p1.c (narrow VAR slots under pressure, release ran 5/5 lines): same. Did not construct an out-of-order release.

**Open.**  Out-of-order deferral path not examined; chain_scratch/rr scratches released outside ctx may interleave with ctx ones.

## `mach_is_narrow_local_slot`

- hash: 814126795c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Predicate: a plain (no deref) SPILL operand with vreg<0 and btype INT8/INT16.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing

**Open.**  nothing

## `mach_var_owns_spill_slot`

- hash: db2a9c48f1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns 1 for a VAR vreg whose interval is not addrtaken/lvalue/volatile/struct, i.e. owns a whole-word spill slot.

**Needs.**  1. Interval flags describe every use of the VAR, including uses after allocation.
2. li is the interval of this vreg (not stale).

**Checked by.**  1. tcc_ir_get_live_interval flags (ir code, not in this group).
2. Line 489.

**Tried.**  p1.c, a1.c, a4.c, v1.c, v2.c, v3.c did not run it (narrow VAR defs are ops, not STOREs). Rework 3 2026-12-10: out/rw3a.c (tests/ir_tests/906_narrow_local_probe.c's functions with printed results) runs 4 of 5 lines, `same`: in metadata_used, `memset(&t0, 0, 1)` on an address-taken uint8_t local is folded to `V0 <-- #0 [STORE]` (INT8, a VAR vreg), which -O0 lowers through tcc_gen_machine_store_mop's MACH_OP_SPILL arm (arm-thumb-mem.c:632-633), so the function is called and returns 0 at line 490 (addrtaken): the narrow store stays narrow and the result matches the hosts. A coverage sweep of tests/ir_tests + tests2 at -O0..-Os found 8 calls (509, 906, 963, bug_bf16_type, bug_half_float_types, bug_pack64_stack_stores_at_join), 7 reaching line 490.

**Open.**  The return-1 case (a STORE into a spilled VAR that is not address-taken) was not produced: such VARs are written by ops, and the folded memset/store paths seen all go to address-taken VARs. Need 1 (flags still valid after allocation) not tested beyond that.

## `mach_load_slot`

- hash: 67ffaa3a9c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Loads a SPILL slot into dest_reg: narrow at btype for a local slot or a VAR, otherwise as a word.

**Needs.**  1. Width/extension equals what the store wrote (mach_store_slot / mach_slot_load_width).
2. Offset is adjusted for scratch push bias at the moment of load.

**Checked by.**  1. NOTHING for VAR vreg>=0 with narrow btype: store is a word (extended) when var owns slot, narrow when address-taken; little-endian makes the narrow read exact either way, extension by op->is_unsigned.
2. fp_adjust_local_offset (l.513) adds bias; the word path goes through tcc_machine_load_spill_slot (not in group).

**Tried.**  Not reached by p1.c. a1.c and a4.c (verifier, many live values, narrow locals): same, lines 507, 510-511 ran (the word path); the narrow path 513-516 did not run. Reasoned: little-endian narrow load of a word-stored extended value is exact.

**Open.**  Inconsistent operand is_unsigned vs the def's extension for a VAR not checked by a program.

## `mach_slot_load_width`

- hash: 40051be601
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns bytes mach_load_slot reads: 1/2 under the same condition, else 4.

**Needs.**  1. Condition mirrors mach_load_slot exactly.

**Checked by.**  1. Lines 523-524 are textually identical to 507-508.

**Tried.**  a1.c, a4.c (verifier): same, the word answer (523, 525) ran, 526 did not.

**Open.**  Duplicated condition; drift risk only.

## `mach_slot_store_width`

- hash: c6e16dd0cf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns bytes mach_store_slot writes: 1/2 for a narrow local slot, else 4.

**Needs.**  1. Mirrors mach_store_slot's use of mach_is_narrow_local_slot.

**Checked by.**  1. Line 530 same predicate as 538.

**Tried.**  a1.c, a4.c (verifier): same, the word answer ran (532 not).

**Open.**  nothing

## `mach_store_slot`

- hash: 0153fc7649
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores src_reg into a SPILL slot: narrow for a narrow local slot, word otherwise.

**Needs.**  1. Narrow store only where the slot holds an object of btype width.
2. Offset uses the push bias.
3. A vreg>=0 narrow slot is read back narrow, so a word store is consistent.

**Checked by.**  1. l.538 via predicate.
2. l.543 fp_adjust_local_offset.
3. little endian.

**Tried.**  p1.c reached the word path only (not 543-549). Narrow path not run.

**Open.**  Narrow store path unexercised by my programs.

## `mach_reg_excl`

- hash: 1687dfa35c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Bitmask of hardware registers a REG operand occupies (r0, and r1 if 64-bit).

**Needs.**  1. Every register the operand reads is in the mask (needs_deref base counts too; 64-bit uses r1).

**Checked by.**  1. l.700-703. NOTHING for a VFP operand (kind != REG returns 0; VFP regs are not GPR so correct).

**Tried.**  a4.c (verifier: `*p++ = v`, `*q++ = (long long)...` post-increment stores): same, 7 of 9 lines (not 698, 703).

**Open.**  Callers' use of a 64-bit op with is_64bit unset not checked.

## `mach_ensure_imm_or_reg`

- hash: 29a761b1e5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits the immediate form (direct or complementary) if encodable, else materialises op in a register.

**Needs.**  1. Immediate used only for a non-deref IMM.
2. Complementary form legal for the flags requested.
3. imm_handler failure emits nothing.

**Checked by.**  1. l.716.
2. thumb_call_imm_handler_alt (flags guard l.345-359; not in group).
3. ot() of a size-0 opcode emits nothing.

**Tried.**  p1.c ran all 10 lines; same.

**Open.**  64-bit imm (high word) not considered: only low 32 bits used (imm_val cast); callers presumably split.

## `mach_get_dest_reg`

- hash: a9b68786b5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the destination register: the operand's own register, or a fresh scratch.

**Needs.**  1. A scratch is not one of excl (registers the sources read).
2. Caller writes back for non-REG kinds.

**Checked by.**  1. mach_alloc_scratch(excl) l.746/755.
2. callers (not in group).

**Tried.**  p1.c ran 8/12 lines; same.

**Open.**  Whether callers pass excl covering source regs when dest reg is assigned equal to a source not examined.

## `tcc_gen_mach_store_from_reg`

- hash: c704211f07
- status: draft
- report: asm-output-narrow-lvalue-stored-as-word.md, asm-output-store-scratch-clobbers-pending-output.md, asm-input-int64-register-value-loses-high-word.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Trivial 1-line forwarding wrapper that calls `mach_writeback_dest(op, src_reg)` to store `src_reg` back to `op`.

**Needs.** None beyond the types (its callers in `arm-thumb-asm.c` and callee `mach_writeback_dest` have open reports listed above).

**Checked by.** `arm-thumb-gen.c: mach_writeback_dest`.

**Tried.** Exercised in `out/t3_asm_all_kinds.c`, `out/t4_asm_large_frame_param.c`, `out/t21_movw_and_lda_stl.c`, `out/t27_load_to_reg_cov.c` (`same`, 3/3 lines).

**Open.** Nothing.

## `tcc_gen_machine_dry_run_set_rehearsal`

- hash: 2c3a8a885d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Setter for the dry_run_rehearsal flag.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing

**Open.**  nothing

## `map_sym_d`

- hash: 723308878a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits a data mapping symbol unless in dry run or nocode_wanted.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing

**Open.**  nothing

## `map_sym_t`

- hash: 3547035c0d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits a Thumb mapping symbol unless in dry run or nocode_wanted.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing

**Open.**  nothing

## `scratch_push_sp_bias`

- hash: 4bb510bb0b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Bytes SP has moved below its frame base from helper calls, pending call args, asm save, and live pushed scratches.

**Needs.**  1. Counts exactly the pushes live at the access (type-1 pushes only; type 2 are slot saves).
2. In dry run, scratch pushes are not counted, so offsets may differ in size only.

**Checked by.**  1. l.1035-1037 loop over scratch_push_type.
2. l.1033 (dry run returns early; the rehearsal mode exists for size faithfulness).

**Tried.**  p1.c ran 6/8 lines; same.

**Open.**  Dry-run vs real offset-size divergence relies on rehearsal pass.

## `decode_strd_ldrd_imm`

- hash: 22be06a3eb
- status: draft
- report: strexb-decoded-as-strd-bogus-cache-entry.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 and the (is_str, Rn, signed byte offset) of a 32-bit LDRD/STRD immediate opcode, else 0.

**Needs.**  1. The opcode is 4 bytes.
2. It is really LDRD/STRD imm: high half 1110 100P U1W L Rn with P=1 or W=1.
3. Rn is not PC (literal form).
4. imm8 word-scaled, sign from U.

**Checked by.**  1. line 3193.
2. NOTHING: the mask 0xFE40 (line 3196) ignores P and W, so STREX (0xE840), STREXB/H, STLEX* (0xE8C0) match.
3. line 3199.
4. lines 3202, 3205.

**Tried.**  2: strexb_record.c (out/), judged hit: `strexb r3,r1,[r0]` decoded as STRD, caller arm-thumb-emit.c:395 records `r1 holds [r0+268]`, the later `ldr r1,[r0,#268]` is elided; -O1/-O2/-Os print 10, want 123463.

**Open.**  STREX proper (U=0, negative decoded offset) invalidates the wrong range for a non-zero imm; only the assembler emits that and it bypasses ot(). Not tried.

## `ot_check_ldr_imm`

- hash: d87ab480d8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits LDR Rt,[Rn,#imm] unless the STR/LDR cache says Rt already holds that word; returns 0 when elided.

**Needs.**  1. Only a plain puw==6, 4-byte access is elided.
2. The cache entry is true (Rt holds [Rn+imm] now).
3. Not inside an IT block.

**Checked by.**  1. line 3217 and strldr_cache_try_match_ldr line 3020.
2. NOTHING here: trusts ot() in arm-thumb-emit.c, which records entries (a wrong record from decode_strd_ldrd_imm is the new bug).
3. strldr_cache_try_match_ldr line 3038.

**Tried.**  2: the strexb program reaches the elision (through the generic load path). out/cov2.c (verifier: post-increment word loads, soft complex multiply/divide spills) ran 5 of 6 lines: same.

**Open.**  The elided-return line 3223 did not run in cov2.c.

## `ot_check_str_imm`

- hash: 21ca910194
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits STR Rt,[Rn,#imm] unless the cache says Rt already holds that word.

**Needs.**  1. Same entry rules as the reload.
2. The cache entry is true.

**Checked by.**  1. strldr_cache_str_is_redundant line 3060 (puw 6, size!=0) and the IT guard in try_match.
2. NOTHING here, same as ot_check_ldr_imm: a bogus entry would also elide a store.

**Tried.**  2: no separate program; same entry source as the strexb bug. out/cov2.c (verifier) ran 4 of 5 lines: same.

**Open.**  A store elided on a bogus entry was not built (line 3236 did not run).

## `mapcc`

- hash: da6d7e05cd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Maps a TOK_* comparison or an ARM condition nibble 0..13 to the ARM condition field; errors otherwise.

**Needs.**  1. Every TOK value that reaches it is in the switch or a nibble.
2. A TOK value is not mistaken for a nibble.

**Checked by.**  1. tcc_error at line 3275.
2. line 3245 (TOK values are above 0xD).

**Tried.**  out/cov2.c (verifier: <, unsigned >=, 64-bit ==0 and == materialised): same, 13 of 29 lines.

**Open.**  The other TOK cases and the error line 3275 did not run.

## `default_elfinterp`

- hash: c09ab0bf6e
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the dynamic loader path for the float ABI.

**Needs.**  none beyond the types

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `th_literal_pool_init`

- hash: f1a2b65326
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Resets the literal pool, its hash and the window state at the start of a unit.

**Needs.**  1. Old pool freed and every window field reset.
2. Hash capacity covers the pool.

**Checked by.**  1. lines 3295-3314.
2. lines 3304-3307.

**Tried.**  none

**Open.**  Ran in the judge (16 of 18 lines); nothing probed further.

## `arm_fpu_type_to_mfpu_str`

- hash: cf4808447f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Names an FPU type for -mfpu text.

**Needs.**  none beyond the types

**Checked by.**  trivial (NULL for unknown)

**Tried.**  none

**Open.**  nothing

## `arm_determine_fpu_config`

- hash: b910df7a96
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Picks the FP capability table; soft table for no FPU, soft ABI, or -mfp-inline=none.

**Needs.**  1. Whenever FP ops are calls, the soft table is returned (the has_* bits drive both the soft-call and the clobber model).
2. Unknown type is rejected.

**Checked by.**  1. lines 3361, 3378, 3392.
2. line 3408.

**Tried.**  none

**Open.**  Only the soft path ran (4 of 19 lines); the hard paths were not tried.

## `arm_get_eabi_attrs`

- hash: a10f5977c8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fills the EABI build attributes (CPU, FP arch, HardFP use, VFP args) from the options.

**Needs.**  1. Soft ABI advertises no FP.
2. SP-only units set hardfp_use.
3. vfp_args only for hard ABI.

**Checked by.**  1. line 3434.
2. lines 3442, 3449, 3458.
3. line 3462.

**Tried.**  none

**Open.**  Not compared against readelf output; 9 of 30 lines ran.

## `arm_deinit`

- hash: 70af312b77
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the pools, hash, call sites and widened-position table, and resets the state.

**Needs.**  1. Each freed pointer is nulled.
2. Reinit afterwards is safe.

**Checked by.**  1. lines 3535-3536, 3549.
2. state fields reset 3537-3546.

**Tried.**  none

**Open.**  Ran fully in the judge; double deinit not tried.

## `o`

- hash: 6f963d1a15
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Writes one 16-bit Thumb halfword at ind (or only advances ind in dry run / drops it under nocode_wanted).

**Needs.**  1. The section is large enough.
2. ind advances in the dry run and not under nocode_wanted.

**Checked by.**  1. line 3579.
2. lines 3564-3573.

**Tried.**  none

**Open.**  The error branch (3576) was not run.

## `th_literal_pool_check_sym`

- hash: f44dbf639f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: reports

**Says.**  Warns and drops a pool entry's symbol that looks invalid.

**Needs.**  none beyond the types (diagnostic only; a bad sym only becomes NULL)

**Checked by.**  trivial

**Tried.**  none

**Open.**  nothing

## `th_literal_pool_flushed`

- hash: ad8a083cf3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Empties the pending pool window and hash after a flush.

**Needs.**  1. All window counters and the hash/lookup cache reset.

**Checked by.**  1. lines 3609-3615.

**Tried.**  none

**Open.**  Ran 8 of 8 lines; nothing probed.

## `th_pool_span_after`

- hash: fe93565d0f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Projected bytes from the first pending literal load to the end of the pool if flushed after upcoming_bytes more code (0 if no entries).

**Needs.**  1. Uses the pool count of the active pass (dry or real).
2. Includes B.W, alignment and pool bytes.

**Checked by.**  1. line 3875.
2. line 3878.

**Tried.**  none

**Open.**  It reads pool_window_first and pool_bytes of the real state in both passes; whether the dry pass keeps them equal was not compared.

## `th_literal_pool_note_entry`

- hash: d5f49cb832
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Folds a new entry into pool_window_first and pool_bytes.

**Needs.**  1. window_first is the minimum patch position.
2. Only unshared entries add bytes (8 for a 64-bit literal, else 4).

**Checked by.**  1. line 3887.
2. lines 3889-3890.

**Tried.**  none

**Open.**  Width-based sharing is the open report literal-pool-ldrld-width-dedup.md (not retried).

## `tcc_gen_machine_abi_assign_call_args`

- hash: 26cec0919f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Fills out_layout->locs with the AAPCS register/stack location of each argument and returns the stack size and alignment; -1 on bad pointers.

**Needs.**
1. locs holds argc entries.
2. classify_argument follows AAPCS (core regs, VFP bank, 8-byte alignment).

**Checked by.**
1. arm-thumb-callsite.c: caller callocs argc locs (line 310); line 64 checks pointers.
2. NOTHING here: delegated to tcc_abi_classify_argument (not in this group).

**Tried.**  p3.c (mixed int/double/struct/char/long long/float args, variadic): same at all levels.

**Open.**  Classifier body itself not reviewed; hard_float/variadic copy is by assignment only.

## `flags_safe`

- hash: b00967dbd9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns BLOCK when codegen_flags_live is set, else NOT_IMPORTANT.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `validate_sym_for_reloc`

- hash: f55c4a7d18
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns sym unless it is NULL, a SYM_FIELD or has c<0.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `fp_adjust_local_offset`

- hash: 614d6ed53a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Converts a negative IR local offset into a base-relative offset (allocated_stack_size + off, plus SP push bias without frame pointer); params and positive offsets pass through.

**Needs.**
1. allocated_stack_size is final when called (also in dry run).
2. The SP bias equals the pushes live in this instruction.

**Checked by.**
1. Frame layout fixed before body emission (arm-thumb-frame.c prologue); not independently verified.
2. scratch_push_sp_bias (helper), which accounts for dry runs.

**Tried.**  p1.c and p3.c exercise it (5-6 of 7 lines), same at all levels.

**Open.**  Pushes under asm_save_sp_bias not tried.

## `param_frame_offset`

- hash: 63fbce5abc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns offset of an incoming stack parameter from FP/SP: param_off + offset_to_args (+ SP push bias).

**Needs.**
1. offset_to_args is set for this function's pushed registers.
2. The bias counts every SP movement in effect.

**Checked by.**
1. Set by prologue before body emission; not independently verified.
2. scratch_push_sp_bias.

**Tried.**  p3.c (stack params at -O levels): same.

**Open.**  Variadic functions with va_start save area not tried.

## `scratch_exclude_baseline`

- hash: 72e141d328
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns mask of registers no scratch picker may use: R9 (GOT), rodata anchor, static chain reg.

**Needs.**
1. Every register with an interval-less live value is in the mask.
2. Mask is read after has_static_chain/emits_set_chain are final.

**Checked by.**
1. R9, anchor and chain reg are covered by lines 218-223.
2. NOTHING here: depends on the IR scan setting emits_set_chain before codegen.

**Tried.**  p1.c (nested functions, depth 3) ran line 223: same.

**Open.**  Nested function with a call via function pointer and no SET_CHAIN not tried.

## `resolve_chain_base`

- hash: fca194fa17
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns R10 for depth 1, else a scratch register holding the ancestor's frame top after depth-1 LDR [r,#-4] hops.

**Needs.**
1. Scratch is not an operand/dest register.
2. Chain slot is at -4 of each frame top.
3. Caller restores the scratch.

**Checked by.**
1. exclude_regs from the caller (mem.c 248: dest_reg; 540: excl).
2. CHAIN_SLOT_OFFSET convention, also used by the frame prologue.
3. mem.c 253-254 restores when used_scratch.

**Tried.**  p1.c: three-level nested access via f3 reading x, y, a (depth 1 to 3), all lines ran, output matches gcc (stated expect).

**Open.**  Store path with 64-bit captures at depth >2 not tried.

## `thumb_call_imm_handler`

- hash: 10b4976548
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Dispatches by pointer comparison to the matching th_*_imm handler, falling back to an indirect call.

**Needs.**
1. Each handler gets the same arguments as fn would.

**Checked by.**
1. Lines 298-327: each branch forwards unchanged.

**Tried.**  Ran 3-23 of 30 lines in p1-p3: same.

**Open.**  Handler not in table falls to the indirect call (the workaround's own bug class).

## `thumb_call_imm_handler_alt`

- hash: c782c12ccc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Re-encodes an immediate op with its complementary form (ADD/SUB, CMP/CMN, ADC/SBC always; ORR/ORN, AND/BIC only without flags); size 0 if none.

**Needs.**
1. k is neither 0 nor INT_MIN for ADD/SUB/CMP.
2. ADC/SBC carry semantics equal.
3. ORN/BIC only when flags are not set.

**Checked by.**
1. Line 345.
2. Lines 354-357 (ADC k = SBC ~k, same sum and carry).
3. Line 358.

**Tried.**  p2.c: 64-bit add/sub with 0xFFFFFF00, -32768, cmp against -70000, masks: same at all levels.

**Open.**  FLAGS_BEHAVIOUR_BLOCK with ORR/AND takes the non-S path, which is intended.

## `insn_note_scratch`

- hash: 98bff024ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records the count, picked mask, exclusion mask and save mask of a scratch allocation for the phase-3 fixup.

**Needs.**
1. alloc.reg in 0..15 when would_save.
2. Bookkeeping identical in dry and real runs.

**Checked by.**
1. Line 392 shifts by alloc.reg without the range test used on 388: NOTHING (reg is always valid from get_scratch_reg_with_save).
2. Only reads state both passes keep.

**Tried.**  p1-p3: ran, same (392-393 never ran: would_save path).

**Open.**  would_save path never reached in my programs.

## `is_vfp_reg`

- hash: 5aacc2df1c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Macro wrapper: whether r is a VFP register id.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  n/a

**Open.**  nothing

## `vfp_num`

- hash: a105c64a83
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Macro wrapper: VFP register number of r.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  out/p5.c (Opus; `#pragma comment(option, "-mfloat-abi=hard")`, a double and a float parameter whose addresses are taken, so the prologue stores the incoming s/d registers): same, the function ran.

**Open.**  nothing

## `mach_alloc_scratch`

- hash: 02653cfcbf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Allocates a scratch via get_scratch_reg_with_save, stores it in ctx, notes it.

**Needs.**
1. n_scratch < MACH_CTX_MAX_SCRATCH.
2. excl covers operands.

**Checked by.**
1. Line 404 (ICE on overflow).
2. Callers (arm-thumb-mem.c) pass operand masks.

**Tried.**  p1-p3 ran: same.

**Open.**  excl_in is computed before the picker updates scratch_global_exclude, as intended.

## `mach_alloc_scratch_for_sym`

- hash: 87dc73a79b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Same as mach_alloc_scratch but picks a register already holding &sym+imm if free.

**Needs.**
1. Limit check.
2. The reused register is not an operand.

**Checked by.**
1. Line 423.
2. excl passed down (try_scratch_reg_for_sym_addr, not in group).

**Tried.**  Not reached by my programs. out/p4.c (Opus; globals of int, long long, short and char passed as register and stack call arguments): same, 9 of 10 lines ran (not the limit ICE).

**Open.**  No program targeted sym reuse.

## `mach_alloc_scratch_for_const`

- hash: 7b2cff1a30
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Same for plain integer constants via get_scratch_reg_for_const.

**Needs.**
1. Limit check.
2. Register reused only if it holds value and is dead.

**Checked by.**
1. Line 438.
2. get_scratch_reg_for_const (live mask, line 2694-2709).

**Tried.**  p3.c ran 7 of 8 lines: same.

**Open.**  Register-saturated code with a repeated literal not tried.

## `tcc_gen_machine_peepholes_set_enabled`

- hash: 3c5a912c91
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Stores the per-function peephole flag (codegen.c:3997 passes cg_peep).

**Needs.**  none beyond the types

**Checked by.**  none beyond the types (trivial)

**Tried.**  n/a

**Open.**  nothing

## `tcc_ir_spill_cache_record`

- hash: 83305fa2c4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Adds (reg, offset) to the spill cache, evicting entry 0 when full; no-op with peepholes off.

**Needs.**  1. reg and offset are valid and any later write to reg or to the slot invalidates the entry (callers' duty).
2. Cache is cleared at function start and every join.

**Checked by.**  1. NOTHING in this function; the only caller is tcc_ir_stack_spill_cache_record (stack.c:460), which no other file calls (grep), so the path is dead.
2. codegen.c: tcc_ir_spill_cache_clear (4053, 4790, 5012, 5181, 5875, 5892).

**Tried.**  1. Program p1 (judge): did not run any spill-cache function; no live path to attack.

**Open.**  Never run (verifier, 2026-12-09): dead code. The tcc_ir_stack_spill_cache_* wrappers (ir/stack.c:460-480) have no caller anywhere in source/, so no program can reach this function.

## `tcc_ir_spill_cache_lookup`

- hash: 08e957e172
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the register holding the slot at offset, or -1.

**Needs.**  Entries are current (see record).

**Checked by.**  Same as record: dead path, no caller of the wrapper.

**Tried.**  none (not reached by p1).

**Open.**  Never run: dead code, no caller of tcc_ir_stack_spill_cache_lookup in source/.

## `tcc_ir_spill_cache_invalidate_reg`

- hash: 43e24d3fc1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks every entry that names reg invalid.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types (trivial)

**Tried.**  n/a

**Open.**  Never run: its only callers are tcc_ir_spill_cache_record (dead) and the dead tcc_ir_stack_spill_cache_invalidate_* wrapper.

## `tcc_ir_spill_cache_invalidate_offset`

- hash: 18709d64b9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Marks every entry that names offset invalid.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types (trivial)

**Tried.**  n/a

**Open.**  Never run: its only callers are tcc_ir_spill_cache_record (dead) and the dead tcc_ir_stack_spill_cache_invalidate_* wrapper.

## `gen_fill_nops`

- hash: a0383af118
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Emits bytes/2 16-bit NOPs; ICE if bytes is odd.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types (trivial)

**Tried.**  v1.c (verifier: functions with aligned(16)/aligned(32)): same; the function ran (function.c:993) but with bytes 0, the NOP loop 2544-2545 did not run.

**Open.**  nothing

## `imm_cache_reset_all`

- hash: b18ff14b94
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Invalidates all 16 imm_cache entries.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types (trivial)

**Tried.**  n/a

**Open.**  nothing

## `imm_cache_invalidate_reg`

- hash: f09af0bd21
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Invalidates imm_cache[reg] if reg is 0..15.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types (trivial)

**Tried.**  n/a

**Open.**  nothing

## `try_scratch_reg_for_sym_addr`

- hash: d6b735d607
- status: draft
- report: imm-cache-survives-function-end-after-tail-call.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Picks a scratch register for &sym+imm: a free register already caching it, else the highest free of R0-R3; returns 0 to fall back.

**Needs.**  1. The chosen register is not live at this instruction and not excluded (live set built 2618-2633).
2. A reused register really holds &sym+imm (imm_cache validity maintained by every writer, incl. function boundaries and IT blocks).
3. Cached entries are for the same Sym object, not just the same address (aliases).
4. R0-R3 need no save (caller-saved).

**Checked by.**  1. 2618-2633 (exclude, global exclude, SP/PC, LR in leaf, per-insn bitmap, interval scan), 2637 and 2649.
2. NOTHING here: imm_cache writers elsewhere; open report imm-cache-survives-function-end-after-tail-call.md covers function end.
3. 2637 compares Sym pointer only: NOTHING for alias symbols.
4. R0-R3 are scratch by AAPCS.

**Tried.**  2. p1 ran 26 of 33 lines (miss path), reuse branch 2638-2644 not reached; no difference at any level.
3. Not tried (reuse branch not reached).

**Open.**  Reuse branch and alias-symbol case with the same address under two Sym objects (that is a missed share, not a wrong one, as different Syms never match). IT-block writers to imm_cache not read.

## `get_scratch_reg_for_sym_addr`

- hash: 32d9b29fd9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Wrapper: try_scratch_reg_for_sym_addr, else get_scratch_reg_with_save.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types (trivial)

**Tried.**  n/a

**Open.**  nothing

## `get_scratch_reg_for_const`

- hash: 0e53426289
- status: draft
- report: imm-cache-survives-function-end-after-tail-call.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Picks a free register already caching constant value, else falls back to get_scratch_reg_with_save.

**Needs.**  1. The register is not live/excluded here.
2. imm_cache[r] with sym==NULL truly holds value (full 64-bit value vs. the 32-bit that is loaded).
3. The caller's load elides the move (tcc_machine_load_constant early-out) consistently in dry and real runs.

**Checked by.**  1. 2694-2709 and 2712.
2. NOTHING here: writers of imm_cache; open report imm-cache-survives-function-end-after-tail-call.md.
3. Claimed by the comment (2687-2688); not checked.

**Tried.**  2. p1 ran 17 of 24 lines (reuse branch 2713-2718 not reached), same at all levels.

**Open.**  Reuse branch not reached; 64-bit value vs 32-bit cache entry not examined.

## `mov_equiv_reset_all`

- hash: 82dfe8372a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Makes every register its own class and clears the IT counter.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types (trivial)

**Tried.**  n/a

**Open.**  nothing

## `mov_equiv_it_block_length`

- hash: 22eadd6fe0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Decodes an IT opcode and returns 1-4 conditional instructions that follow, else 0.

**Needs.**  1. size 2, high byte 0xBF.
2. mask nonzero (0 is a hint); lowest set bit gives the length.

**Checked by.**  1. 2737, 2740.
2. 2743-2751 (bit0 -> 4, bit1 -> 3, bit2 -> 2, bit3 -> 1) which matches the Thumb IT encoding.

**Tried.**  none: branches 2742-2751 not reached by p1; decode checked by reading.

**Open.**  Whether callers feed it every emitted opcode (not read).

## `mov_equiv_invalidate_reg`

- hash: 789497fd7c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Gives reg its own class and re-roots registers whose representative was reg.

**Needs.**  1. Registers equal to reg through its class are detached or re-rooted.
2. Representative scheme: mov_equiv[i]==rep for all class members, rep maps to itself.

**Checked by.**  1. 2761-2767: members of old_rep's class other than reg get themselves as rep, which splits the whole class, not only reg; conservative.
2. Invariant kept by record_mov (2781 copies rm's rep).

**Tried.**  p1 ran 8 of 10 lines; conservative splitting cannot give a wrong merge.

**Open.**  Does not consider IT pending (mov_equiv_it_pending); callers' duty.

## `mov_equiv_record_mov`

- hash: 3a0d85fb5d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records rd := rm in the equivalence classes (rd joins rm's class), or resets all on an out-of-range register.

**Needs.**  1. rd leaves its old class before joining.
2. rd==rm is harmless.
3. A mov inside an IT block must not be recorded as unconditional.

**Checked by.**  1. 2780.
2. invalidate_reg(rd) then mov_equiv[rd]=mov_equiv[rm]; if rd==rm and rm was the rep, the class is split and rd is its own rep, so rd==rm is correct (rep[rm] re-read after invalidate).
3. NOTHING here: relies on callers checking mov_equiv_it_pending (comment 2569-2572).

**Tried.**  3. p1 reached 5 of 8 lines; no IT-sensitive program written (callers of record_mov not read).

**Open.**  IT-pending guard in callers.

## `literal_pool_hash_clear`

- hash: ab1d544106
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Empties the literal-pool chained hash (forwards to tcc_chained_hash_clear).

**Needs.**
1. Every bucket that may be non-zero is reached by the dirty range (each inserted index e has hashes[e] set at insert).
2. Called at every point where the pool index space restarts or changes pass (dry start/end, init, flush).

**Checked by.**
1. tcc-chained-hash.h: insert_head widens dirty_lo/dirty_hi and writes hashes[e]; stale in-range hashes only re-zero a masked (in-range) bucket.
2. arm-thumb-gen.c: tcc_gen_machine_dry_run_start (1792), dry_run_end (1822), th_literal_pool_flushed (3613), init (3313).

**Tried.**  pool1.c: a 300-conditional function with ~1 KB+ of repeating literals (flushes, dry/real passes), 4 levels agree (judge: same, all lines ran).

**Open.**  Not looked at: rebuild interaction (tcc_chained_hash_rebuild) with the dirty range; outside this group.

## `literal_pool_lookup_cache_clear`

- hash: 34f37338ce
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Zeroes the one-level direct-mapped lookup cache.

**Needs.**
1. Cleared whenever hash is cleared or pool indices are re-based, else a cached index points at a different entry.

**Checked by.**
1. Every literal_pool_hash_clear site (dry start/end, init, th_literal_pool_flushed 3614) is paired with this call.

**Tried.**  pool1.c same.

**Open.**  nothing.

## `literal_pool_lookup_cache_find`

- hash: 860740d45d
- status: draft
- report: literal-pool-ldrld-width-dedup.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the cached pool index for (sym, imm) at the hash's slot, else -1.

**Needs.**
1. A hit implies the cached index is a live entry of the current window/pass.
2. Match is on sym and imm only; the entry must also be wide enough for the load (4 vs 8 byte).

**Checked by.**
1. Cache cleared with the hash (see clear).
2. NOTHING (known: literal-pool-ldrld-width-dedup.md).

**Tried.**  2: known report covers it; not reproduced.

**Open.**  Width not in key, same as report.

## `literal_pool_lookup_cache_insert`

- hash: eadcd7a9ab
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stores (sym, imm, index) in the cache slot, overwriting the previous one.

**Needs.**
1. pool_index refers to the entry that owns the literal (the shared target, not the new sharing entry).

**Checked by.**
1. th_literal_pool_find_or_allocate (arm-thumb-emit.c:1907) passes found_index, which is the original owner in both branches.

**Tried.**  pool1.c same.

**Open.**  nothing.

## `literal_pool_hash_find`

- hash: 35ee69c81e
- status: draft
- report: literal-pool-ldrld-width-dedup.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Walks the chain for full_hash and returns the first pool index whose hash, sym and imm match, else -1.

**Needs.**
1. pool[] is the array the indices were inserted against (dry vs real).
2. pool[i].sym/imm are already set when later lookups run.
3. Width/kind of the entry compatible with the new load.

**Checked by.**
1. find_or_allocate picks pool by dry_run_state.active.
2. emit.c:2130-2135 sets entry->sym/imm right after allocation, before any later lookup.
3. NOTHING (known report literal-pool-ldrld-width-dedup.md).

**Tried.**  3: known.

**Open.**  relocation kind not in the key; sym and pic are fixed per compile so equal keys get equal relocations.

## `literal_pool_hash_insert`

- hash: 8930d5b3dd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records pool_index under full_hash (forwards to insert_head).

**Needs.**
1. pool_index < capacity reserved in hashes/next (tcc_chained_hash_reserve on allocate).

**Checked by.**
1. th_literal_pool_allocate reserves (emit.c:1836, 1852) before insert.

**Tried.**  pool1.c same.

**Open.**  nothing.

## `dry_run_init`

- hash: c55004ff5a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Zeroes dry_run_state.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing needed.

**Open.**  nothing.

## `dry_run_record_push`

- hash: 26128e41e4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Records that reg would be pushed in dry-run state (mask bit, counts).

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  push1.c (opus verification): leaf function, all registers live, 6 KB frame; 5 of 6 lines ran, judge same.

**Open.**  nothing.

## `thumb_gen_state_snapshot_save`

- hash: 00730ad03c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies the fields dry-run clobbers (code size, pool window, cached global, call-site table pointer/size) into snap.

**Needs.**
1. Covers every field the dry run changes and restore does not reset.

**Checked by.**
1. Fields reviewed against dry_run_start (1797-1806): all reset fields are saved; the pool array and call-site pointers saved.

**Tried.**  pool1.c same.

**Open.**  Fields modified outside the list during dry-run were not enumerated exhaustively.

## `thumb_gen_state_snapshot_restore`

- hash: 2d81a7c761
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Puts the saved fields back and frees pool/call-site tables the dry run reallocated.

**Needs.**
1. A table saved non-NULL is not realloc'd (and so freed) by the dry run, else the saved pointer dangles.
2. Call-site argument lists in a dry-run table are freed.

**Checked by.**
1. Dry run starts with call_sites_by_id NULL (restored to NULL each time), so realloc cannot free a saved non-NULL pointer; real pool is untouched in dry run (dry pool separate).
2. NOTHING: tcc_free of the table skips cs->function_argument_list (leak only, no miscompile).

**Tried.**  2: leak, no wrong code; not pursued.

**Open.**  Only a leak; the dangling case needs a non-NULL table before dry run, not found.

## `branch_fits_t1`

- hash: a6d5ded619
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when offset is even and in [-256,254].

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing needed.

**Open.**  nothing.

## `branch_fits_t2`

- hash: fbd61890b8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when offset is even and in [-2048,2046].

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing needed.

**Open.**  nothing.

## `branch_opt_init`

- hash: a27f6e3613
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Resets branch-opt state with the analysis disabled.

**Needs.**
1. optimization_enabled stays 0 so analyze is a no-op and no branches array is needed.

**Checked by.**
1. Line 1612-1613 sets it 0; analyze returns on line 1625 when disabled.

**Tried.**  pool1.c same (analyze reached, returns early).

**Open.**  Dead path: branch_opt_analyze body can never run, not checked.

## `tcc_gen_machine_branch_opt_analyze`

- hash: addc689d7f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to branch_opt_analyze (no-op while disabled).

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing needed.

**Open.**  nothing.

## `tcc_gen_machine_branch_opt_init`

- hash: 3bf383f0eb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forwards to branch_opt_init.

**Needs.**  none beyond the types.

**Checked by.**  n/a (trivial).

**Tried.**  nothing needed.

**Open.**  nothing.

## `ot_check_mov_reg`

- hash: ce2e90c1b6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits `MOV rd,rm` through ot_check, except when the register-equivalence cache says rd already equals rm (or rd == rm), then emits nothing.

**Needs.**
1. Elision only for a plain MOV: flags not SET, no shift.
2. Never elided inside an IT block (in_it or pool_flush_it_pending).
3. mov_equiv[] is valid at this point (reset at every merge/label/asm/setjmp, invalidated on every write to a register).
4. Only inside a function body; rd, rm < 16 index the table.
5. Skipping a MOV with flags NOT_IMPORTANT / BLOCK is harmless (no reader of its flags).

**Checked by.**
1. line 2816 `flags != FLAGS_BEHAVIOUR_SET`, 2817 `shift.type == THUMB_SHIFT_NONE`.
2. line 2816 `!in_it && pool_flush_it_pending == 0`.
3. arm-thumb-emit.c: ot (mov_equiv_invalidate_reg / mov_equiv_record_mov), codegen_internal_merge_point, codegen.c jump-target resets. Not re-proved here.
4. lines 2817-2818.
5. NOTHING in this function; the callers pass flags_safe(), which is assumed to say "no flag reader".

**Tried.**  5: a1.c a2.c a3.c (register shuffles, 64-bit pairs, bool materialisation): same at every level.

**Open.**  mov_equiv correctness is established in ot(), not here. Caller flags_safe() not read.

## `decode_mov_reg_plain`

- hash: fc596bab30
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Recognises T1 `MOV Rd,Rm` (0x46xx) and T2 `MOV.W` (EA4F 0000-form, no shift, S=0) and returns Rd and Rm.

**Needs.**
1. Only non-flag-setting, unshifted register moves match (no MOVS, no RRX/LSL #n).
2. Rd/Rm fields are extracted from the right bits.
3. Nothing that writes a register differently is mistaken for a move (and vice versa a plain move missed makes the caller treat it as generic dest write: safe).

**Checked by.**
1. T1: mask 0xFF00==0x4600 (0x4600 is MOV high-reg; MOVS low is 0x00xx, not matched). T2: hi==0xEA4F fixes S=0, lo&0x70F0 clears imm3, imm2, type (type 11 = RRX excluded).
2. lines 2841-2842 (D:Rd3, Rm4), 2859-2860.
3. exact mask compare; bit 15 of lo is not tested but is 0 in every encoding the emitter produces.

**Tried.**  Nothing broke: T2 lines 2859-2863 not reached by the judge programs (the emitter picks T1 for these).

**Open.**  T2 path never exercised by my programs; bit 15 of `lo` unchecked (only matters for non-emitted encodings).

## `tcc_gen_machine_strldr_cache_reset`

- hash: 6a8d983db4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Forgets every STR/LDR cache entry and the pending frame-word pair.

**Needs.**  none beyond the types (clearing is always safe).

**Checked by.**  n/a

**Tried.**  trivial.

**Open.**  Whether every merge point calls it is the callers' duty.

## `tcc_gen_machine_str_elide_set_enabled`

- hash: 824d3d22d7
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Setter of the str-elide knob.

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  trivial.

**Open.**  nothing.

## `tcc_gen_machine_slot_self_copy_set_enabled`

- hash: a270bb86e9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Setter of the slot-self-copy knob.

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  trivial.

**Open.**  nothing.

## `tcc_gen_machine_strldr_cache_set_enabled`

- hash: 2fe5dad572
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets the cache knob and empties the cache (so a re-enable starts clean).

**Needs.**  none beyond the types.

**Checked by.**  n/a

**Tried.**  trivial.

**Open.**  Does not clear frame_word_last (the sibling reset does); the pair tracker is separate and has its own knob use.

## `codegen_internal_merge_point`

- hash: 883ee720c1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Resets the mov-equivalence, STR/LDR and immediate caches at a backend-internal branch target.

**Needs.**
1. It is called at every backend-internal label (the comment says three: one gsym, two setjmp resumes).
2. All three caches that can carry facts across are reset.

**Checked by.**
1. NOTHING in this function (callers: emit.c:2529 bool materialisation; the others are not shown in code.md).
2. lines 2920-2922. Not reset: frame_word_last is cleared via strldr_cache_reset; pool_flush_it_pending not touched (correct at a label outside IT).

**Tried.**  1: a1.c, a2.c, a3.c (bool materialisation, a setjmp function): same, but merge_point did not run in any of them. a4.c (verifier: `__builtin_setjmp` / `__builtin_longjmp` with live values across the resume label, `&&`/`||` results kept in a variable): same at every level, all 5 lines of merge_point ran (the setjmp resume label, arm-thumb-call.c:5385).

**Open.**  Other gsym users that are backend-internal were not enumerated.

## `tcc_gen_machine_imm_cache_reset`

- hash: 8cac6c37a3
- status: draft
- report: imm-cache-survives-function-end-after-tail-call.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Clears the immediate cache.

**Needs.**  none beyond the types. (The open report is about a caller that fails to call it at function start.)

**Checked by.**  n/a

**Tried.**  trivial.

**Open.**  nothing.

## `tcc_gen_machine_imm_cache_invalidate_live`

- hash: cca025e871
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Drops immediate-cache entries for registers in live_mask.

**Needs.**  none beyond the types (invalidating more is safe; the mask content is the caller's).

**Checked by.**  n/a

**Tried.**  trivial.

**Open.**  Mask correctness is codegen.c's.

## `strldr_cache_invalidate_reg`

- hash: 43c663503b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Invalidates every entry that has `reg` as value register or base register.

**Needs.**  none beyond the types. (The caller must call it for every register write; that is emit.c's.)

**Checked by.**  n/a

**Tried.**  trivial.

**Open.**  Callers invalidating for multi-register writes (POP, LDM, LDRD second register) not examined.

## `strldr_cache_invalidate_mem`

- hash: 90900ccf86
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Drops every entry that a write of `width` bytes at [rn+imm] might touch: any entry on another base, and same-base entries whose ranges overlap.

**Needs.**
1. Entries on a different base register are always dropped (alias).
2. Same-base disjointness uses the right byte ranges; entry end = imm+width.
3. "Same base" means same address: every write to rn invalidates entries with that rn.
4. Calls and unknown writes (non-puw-6, memcpy, calls) reset the cache elsewhere.

**Checked by.**
1. line 2966 only skips when `e->rn == rn`.
2. line 2966 `e->imm + e->width <= imm || imm + width <= e->imm`.
3. strldr_cache_invalidate_reg (emit.c lines 274, 291), see that function.
4. NOTHING here: callers' duty (record_access, emit.c:380 for STRD).

**Tried.**  4: a1.c (pointer into frame array written between spill store and reload, 64-bit pointer store, sub-word union stores): same. Wraparound of imm + width not possible for small imm.

**Open.**  Negative imm (sign forms are puw 4 and reset anyway). Stores via a non-decoded opcode (STM, VSTR, atomic) are the emit.c decoder's.

## `strldr_cache_record_access`

- hash: 6fb4025271
- status: draft
- report: strexb-decoded-as-strd-bogus-cache-entry.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  After a decoded LDR/STR, kills what a store overwrote and records "rt holds [rn+imm]" for 4-byte plain-offset accesses.

**Needs.**
1. Only puw==6 (no writeback, positive offset) is recorded; anything else resets everything.
2. A store invalidates overlapping entries before recording.
3. Only word-width accesses are recorded.
4. A load with rt == rn is not recorded.
5. Prior entries naming rt as value register are already dropped (the caller invalidates dest before calling).
6. Overflow resets, then records.

**Checked by.**
1. 2984-2988. 2. 2989-2990. 3. 2991. 4. 2998.
5. emit.c lines 291/274 (caller), NOT checked here: a load `ldr r1,[sp,#8]` leaves older "r1 holds [sp,#4]" entries only if the caller forgot.
6. 3000-3003.

**Tried.**  5: a1/a2/a3: same. The reported STREXB-as-STRD bogus entry is a decoder bug in emit.c, known.

**Open.**  Condition 5 depends on call order in ot().

## `strldr_cache_try_match_ldr`

- hash: a7b77fe5e6
- status: draft
- report: select-equal-slot-arms-drops-second-it-load.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when a valid entry says rt already holds [rn+imm] with the same encoding size, so the load/store may be dropped.

**Needs.**
1. Cache enabled, puw 6, word width.
2. Not inside an IT block (an elided op shifts the block).
3. Entry exact match on rt, rn, imm, puw, size, width.
4. Entry is still true: nothing wrote rt, rn or the slot since, no merge in between, volatile functions have the cache off.

**Checked by.**
1. 3020. 2. 3038 (pool_flush_it_pending). 3. 3045-3046.
4. invalidate_reg / invalidate_mem / resets, and codegen.c strldr_cache_set_enabled with func_has_volatile_access (line 5031 as shown in code.md). Not re-proved here.

**Tried.**  2: the open report is the missing condition on a path where the IT pending counter is zero when the load is emitted (SELECT arms); I did not reproduce it (told not to).

**Open.**  The pending counter is only non-zero once ot() has emitted the IT itself; a query made before the IT opcode is emitted sees 0 (that is the open report's path).

## `strldr_cache_str_is_redundant`

- hash: 5cc8ef1a35
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  A word STR of rt to [rn+imm] is redundant when the cache says rt already holds that slot.

**Needs.**
1. Knob on, inside a function, plain puw 6, encodable (size != 0).
2. Same conditions as try_match_ldr (IT, volatile, entry fresh).
3. The memory really holds what the register holds: a load entry means memory == reg, a store entry too.

**Checked by.**
1. line 3060. 2. delegates to try_match_ldr (3062). 3. record_access records after the access and invalidate_mem clears on any aliasing write.

**Tried.**  3: a1.c a2.c (copies between slots, pointer writes between): same.

**Open.**  Memory-mapped / volatile slots rely on the function-level cache-off flag; a volatile access in a function that has no `func_has_volatile_access` flag (asm with memory clobber writing the slot) not tried.

## `strldr_cache_ldrd_is_redundant`

- hash: 067271694c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when both words of an LDRD at [rn+imm] already sit in rt and rt2 according to the cache.

**Needs.**
1. puw 6, in a function.
2. Neither destination is the base.
3. rt != rt2 (otherwise the pair entries could both be matched by a single register).
4. Both halves match (4-byte entries at imm and imm+4), not in an IT block.

**Checked by.**
1. 3072. 2. 3074. 3. callers: emit.c 1272 `lo_reg == hi_reg` returns 0; the call at emit.c:2584 does not show an rt==rt2 check in code.md (the guard `r != ir_high` at 2581 covers it). 4. 3076-3077 via try_match_ldr.

**Tried.**  a1.c reached line 3075 but not the match lines 3075-3077; the redundant case did not get exercised.

**Open.**  Whole-pair match path never run by my programs.

## `tcc_gen_machine_mov_coalesce_reset`

- hash: c07376008b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Clears the GPR mov-equivalence cache (and IT-pending flag) and the STR->LDR cache plus pending frame-word pair.

**Needs.**
1. Called wherever control can arrive from elsewhere or state diverges (pass start).
2. mov_equiv_reset_all also clears mov_equiv_it_pending, so no stale IT state survives.

**Checked by.**
1. codegen.c:7365 before the real pass (reset before real pass after dry run); jump targets use the narrower mov_equiv_reset (codegen.c:5190) plus strldr reset via strldr_barrier (5175).
2. arm-thumb-gen.c:2728.

**Tried.**  read callers; no program (the function itself is two unconditional resets). out/g1.c, g2.c (Opus verification) ran all its lines: same.

**Open.**  Whether every non-IR-boundary entry (backend labels) resets; not traced.

## `tcc_gen_machine_mov_equiv_reset`

- hash: 657cd047c5
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Clears only the register mov-equivalence cache, used at IR jump targets.

**Needs.**
1. Must be called at every point another path can arrive or registers change without ot(): jump targets, backward-branch targets, inline asm.
2. Every emitted instruction invalidates its destination through ot(); non-ot writes (asm bodies, literal data) need an explicit reset.

**Checked by.**
1. codegen.c:5190 (is_jump_target || branch_target_reset[i]); codegen.c:7240 after inline asm.
2. arm-thumb-emit.c:230 ot() updater (not re-verified line by line); asm: codegen.c:7240.

**Tried.**  read the call sites and comments; did not run programs (no new miscompile pursued). out/g1.c, g2.c (Opus verification) ran all its lines: same.

**Open.**  Does the equivalence cache survive a pass-through of a conditional IT-block store or a literal-pool flush branch? Left to ot() reviewers; strldr cache is deliberately NOT reset here, so cross-IR strldr safety rests on strldr_barrier alone.

## `tcc_gen_machine_dry_run_init`

- hash: b20ae7e437
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Zeroes dry_run_state and snapshots the last-insn record emitted by the prologue.

**Needs.**
1. Called once per function before the passes, after the prolog is emitted (th_last_insn valid).
2. Its caller's comment claims init/start reset the mov-equiv and strldr caches; this function does not.

**Checked by.**
1. codegen.c:4999.
2. NOTHING in init/start; the reset comes from frame.c:319 (prologue) and codegen.c:7365 for the real pass.

**Tried.**  read; the first dry pass starts from the cache state after the prologue, same as the real pass start (reset at 7365 only after prologue too), so they agree. out/g1.c, g2.c (Opus verification) ran all its lines: same.

**Open.**  The codegen.c:7362 comment is inaccurate about init/start resetting the caches; harmless as far as seen. A second rehearsal pass starting with the first pass's equivalences not checked.

## `tcc_gen_machine_dry_run_start`

- hash: 1ef734d7df
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Activates dry-run mode, resets literal pool bookkeeping and hash, saves thumb_gen_state, zeroes code size/pool counters and the imm cache.

**Needs.**
1. Every field dry_run_end restores is saved here (code_size, pool, cached_global, arg count, call_sites).
2. State not saved (mov_equiv, strldr cache, rodata_anchor_sites) is reset or irrelevant before the next pass.
3. Dry pool allocated before use.

**Checked by.**
1. thumb_gen_state_snapshot_save/restore symmetric (gen.c:1551/1567).
2. mov_equiv/strldr: codegen.c:7365 before real pass; imm_cache: start/end both reset.
3. lines 1784-1788.

**Tried.**  read both ends; dry_run_state.rodata_anchor_sites is cleared only by dry_run_init memset, so a second dry pass accumulates sites without re-init: benign (only byte-size heuristic; claim runs once). out/g1.c, g2.c (Opus verification) ran all its lines: same.

**Open.**  Multiple dry passes with start but no init not traced.

## `tcc_gen_machine_dry_run_end`

- hash: f6a961c448
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Deactivates dry-run, restores the saved gen state, frees dry-run-grown literal pool/call-site arrays, clears imm cache and literal hash.

**Needs.**
1. Snapshot was taken by start.
2. Arrays freed only if reallocated away from the snapshot pointer.
3. No pointer into the freed arrays is kept.

**Checked by.**
1. start at gen.c:1795.
2. gen.c:1571, 1584.
3. NOTHING verified; call_sites_by_id pointers cached elsewhere (e.g. thumb_gen_state users) not traced.

**Tried.**  read only. out/g1.c, g2.c (Opus verification) ran all its lines: same.

**Open.**  Possible stale pointer into freed call_sites_by_id/literal_pool if the dry pass reallocated and someone cached the pointer; not checked.

## `tcc_gen_machine_dry_run_get_lr_push_count`

- hash: 077bd04d46
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns dry_run_state.lr_push_count.
**Needs.**  none beyond the types.
**Checked by.**  NOTHING needed (trivial).
**Tried.**  nothing; trivial. out/g1.c (Opus verification) ran it: same.
**Open.**  nothing.

## `tcc_gen_machine_dry_run_get_scratch_regs_pushed`

- hash: 15fc9c2559
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the bitmap of scratch registers pushed during the dry run.
**Needs.**  none beyond the types.
**Checked by.**  NOTHING needed (trivial).
**Tried.**  nothing; trivial. out/g1.c, g2.c (Opus verification) ran all its lines: same.
**Open.**  nothing.

## `tcc_gen_machine_dry_run_get_scratch_push_count`

- hash: 7ef940d6de
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, card reworked 2026-12-10
- kind: fact

**Says.**  Returns the count of every save the discovery run made.
**Needs.**  none beyond the types.
**Checked by.**  NOTHING needed (trivial).
**Tried.**  nothing; trivial. Not reached by out/g1.c or out/g2.c (Opus verification): codegen.c:7646 calls it only when the discovery run pushed a scratch register. Rework 2026-12-10: out/g3.c (ten live values, a stack slot past 4095 bytes, global stores; a 64-bit variant) and out/g4.c (four r0-r3 parameters live across constant and indexed global stores, a 64-bit and a six-argument variant): same, did not run. Corpus scratch tests judged as is (ir_tests 263, 792, 471, 413, 187, 236, 548; not kept in out/): did not run either. (ir_tests/222 gave o0 only through plain `char` 0x8f, signed on the hosts: not a bug.)
- Rework 3 (2026-12-10): codegen.c:7646 needs a dry (discovery) pass (a body with a forward branch or a loop: straight-line bodies skip it, can_skip_dry_run at codegen.c:4646) whose scratch bitmap is set while max_scratch_depth is 0, i.e. no per-instruction save left. A sweep of tests/ir_tests + tests2 with the coverage compiler found 549_copy_stub_calls.c (INIT, N = 12) reaching it. out/g5.c (a leaf with a loop copying a 12-word initialiser image into a local): the BLOCK_COPY is expanded inline (LDM/STM through r0, r3, ip, lr) and k (r0) is saved to the scratch area around it (`str r0,[sp]` / `ldr r0,[sp]`); BLOCK_COPY (codegen.c:7243-7251) has no ir_codegen_track_scratch, so no instruction records the save (7449 never ran), the bitmap does: 7646 ran and 7648-7650 sized the area from the bitmap. Judge: same, 2 of 2 lines of tcc_gen_machine_dry_run_get_scratch_push_count ran.
**Open.**  Ran (g5.c). The other operand (count > attributed saves after every instruction save was freed by the fixup, 7549) was not met together with it.

## `tcc_gen_machine_dry_run_set_prolog_pushes`

- hash: fd26a2ef83
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Stores regs masked to R4-R11 (0x0FF0) as the callee-saved registers the prologue will push.

**Needs.**
1. Only R4-R11 are meaningful (masks out R0-R3, R12-R15).
2. Called before the discovery run with the real prologue list, and after with the used-as-scratch set.

**Checked by.**
1. mask 0x0FF0 at line 1848.
2. codegen.c callers (not re-traced).

**Tried.**  read; mask is right for callee-saved set. out/g1.c, g2.c (Opus verification) ran all its lines: same.

**Open.**  LR/R12 pushes are excluded by design; whether prologue ever pushes R12 not checked.

## `tcc_gen_machine_dry_run_get_prolog_pushes_used`

- hash: a9424c1065
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the callee-saved registers the dry run used as scratch.
**Needs.**  none beyond the types.
**Checked by.**  NOTHING needed (trivial).
**Tried.**  nothing; trivial. out/g1.c, g2.c (Opus verification) ran all its lines: same.
**Open.**  nothing.

## `tcc_gen_machine_dry_run_get_max_nested_saves`

- hash: 7f1f1be26f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the max nested-call save slots used in the dry run.
**Needs.**  none beyond the types.
**Checked by.**  NOTHING needed (trivial).
**Tried.**  nothing; trivial. out/g1.c, g2.c (Opus verification) ran all its lines: same.
**Open.**  nothing.

## `tcc_gen_machine_rodata_anchor_reset`

- hash: ee3247faf2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Sets rodata_anchor_reg to -1 (none claimed).
**Needs.**  none beyond the types.
**Checked by.**  NOTHING needed (trivial).
**Tried.**  nothing; trivial. out/g1.c, g2.c (Opus verification) ran all its lines: same.
**Open.**  nothing.

## `tcc_gen_machine_rodata_anchor_get`

- hash: c717dd5d66
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the claimed anchor register or -1.
**Needs.**  none beyond the types.
**Checked by.**  NOTHING needed (trivial).
**Tried.**  nothing; trivial. out/g1.c, g2.c (Opus verification) ran all its lines: same.
**Open.**  nothing.

## `tcc_gen_machine_rodata_anchor_claim`

- hash: e979d75fee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Picks a free callee-saved register (R4,R5,R6,R8) as .rodata base for the function, makes it sticky in scratch_global_exclude, and returns its prologue push mask (0 if none).

**Needs.**
1. Only with share_rodata and text/data separation, >=2 reference sites, non-naked, no inline asm.
2. Chosen register not in used_registers and not already excluded (R9, static chain).
3. R7 frame base, R10 chain, R11/R12 scratch never chosen.
4. Register is pushed in the prologue and kept out of all scratch pickers for both passes.
5. rodata_anchor_reg reset between functions.
6. used_registers covers all allocator uses including 64-bit pair halves and registers the dry run borrowed as dead scratch.

**Checked by.**
1. lines 1903-1923.
2. 1933-1938.
3. candidates array line 1932.
4. returns 1u<<r (1944) which codegen.c:7400 ORs into extra_prologue_regs; exclusion via 1943 and scratch_exclude_baseline (gen.c:219).
5. codegen.c:4004 rodata_anchor_reset.
6. caller passes ir->ls.dirty_registers (codegen.c:7400); the dry run's borrowed scratch set (prolog_pushes_used) is NOT merged in, which only means the real pass excludes the anchor from scratch use (bytes at worst).

**Tried.**  read only; no program run. Tried to find a path where an anchor-reading function's real pass uses the register: all pickers use the baseline mask, sticky (1943). out/g1.c, g2.c (Opus verification) ran only the early return at 1905-1906: the judge builds with -fno-pic, which clears share_rodata and text_and_data_separation (libtcc.c TCC_OPTION_fno_pic), so the claim body is unreachable under the judge; same.

**Open.**  The uint64 -> uint32 cast of used_registers drops bits 32+ (VFP), harmless for R4-R8. Whether a nested function's or a setjmp function's longjmp restore of R4-R8 interacts with the anchor (callee-saved value restored by setjmp is old, anchor reloaded?) is not examined: after longjmp the anchor register holds the value from the setjmp time, which equals the same function's anchor, so fine.

## `tcc_gen_machine_dry_run_is_active`

- hash: 6850f7259c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns dry_run_state.active.
**Needs.**  none beyond the types.
**Checked by.**  NOTHING needed (trivial).
**Tried.**  nothing; trivial. out/g1.c, g2.c (Opus verification) ran all its lines: same.
**Open.**  nothing.

## `tcc_gen_machine_reset_scratch_state`

- hash: 0902324c10
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Resets the scratch allocator's global state (exclude mask to the baseline, push count, save slot, push stacks, push-detected flag) between passes.

**Needs.**
1. Baseline exclude (R9 GOT base, rodata anchor, static chain reg) must be current when called, since scratch_exclude_baseline reads ir flags and rodata_anchor_reg.
2. No scratch is outstanding (pushed) when called, else the pops are forgotten.

**Checked by.**
1. scratch_exclude_baseline() is evaluated at call time; callers codegen.c:4788,5010,7355,7702 sit at pass starts.
2. caller: codegen.c pass boundaries; restore_all_pushed_scratch_regs runs per IR instruction so push_count is already 0.

**Tried.**  Read callers only; the emptiness of the push stack at pass boundaries follows from per-instruction restore. sc1.c (verifier, 2026-12-10: register pressure, 64-bit ops, offsets past 4 KiB): 8 of 8 lines ran, same.

**Open.**  nothing found.

## `tcc_gen_machine_real_run_had_scratch_push`

- hash: 7ce99a7d31
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the flag set when a real-run scratch PUSH was emitted.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  Not runnable: no caller in the tree (grep finds only the definition and its prototype).

**Open.**  nothing

## `tcc_gen_machine_insn_scratch_reset`

- hash: dbd5b61147
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Zeroes the per-instruction scratch statistics.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing needed (trivial)

**Open.**  nothing

## `tcc_gen_machine_insn_scratch_save_count`

- hash: 6d9806e4de
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the number of saving scratch allocations of the last instruction.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing needed (trivial)

**Open.**  nothing

## `tcc_gen_machine_insn_scratch_exclude`

- hash: 5e6d2b12a2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the exclusion mask recorded for the last instruction.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing needed (trivial)

**Open.**  nothing

## `tcc_gen_machine_insn_scratch_count`

- hash: 853ed1c2d2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the number of scratch allocations of the last instruction.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing needed (trivial)

**Open.**  nothing

## `tcc_gen_machine_insn_scratch_saves_mask`

- hash: 4b7e72dbb8
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the mask of registers saved in the last instruction.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing needed (trivial)

**Open.**  nothing

## `scratch_dead_reg_in`

- hash: a42e314d52
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the lowest register of pushed&mask that is dead at the current instruction and not excluded/reserved, else PREG_NONE.

**Needs.**
1. Liveness (interval sweep plus live_regs_by_instruction) covers every register holding a value at this instruction.
2. Registers holding values with no interval (R9, rodata anchor, static chain, FP) are reserved.
3. Operand/hand-held registers of the instruction are in exclude_regs.

**Checked by.**
1. tcc_ls_compute_live_regs and live_regs_by_instruction at lines 2020-2023.
2. reserved at 2017-2019 (baseline + R_FP + R9).
3. callers' exclude_regs (get_scratch_reg_with_save, OR'd with scratch_global_exclude).

**Tried.**  sc1.c (verifier): 9 of 10 lines ran (not 2019), same. Chain/anchor/R9 are covered by the baseline helper.

**Open.**  nothing found.

## `scratch_pushed_dead_reg`

- hash: bb8b40c138
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Real run only: a prolog-pushed dead register from mask, else PREG_NONE.

**Needs.**
1. pushed_registers is valid (real run) and the clobber is undone by the epilog.

**Checked by.**
1. Line 2033 returns NONE in dry run or when pushed_registers is 0.

**Tried.**  sc1.c (verifier): 4 of 4 lines ran, same.

**Open.**  nothing found.

## `scratch_dry_pushed_dead_reg`

- hash: 1af00d3eea
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Dry-run model of the pushed-dead fallback; marks the register as to be forced into the push list.

**Needs.**
1. The register it takes is really pushed in the real pass (prolog_pushes_used forced in).
2. Same liveness answer as the real pass.

**Checked by.**
1. Line 2051 records prolog_pushes_used; the forcing is done by the dry-run finaliser (not in this function).
2. Same scratch_dead_reg_in.

**Tried.**  sc1.c (verifier): 7 of 7 lines ran, same; the finalisation of prolog_pushes_used is outside this group.

**Open.**  nothing found.

## `restore_all_pushed_scratch_regs`

- hash: 786559436a
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  At the end of an IR instruction pops/reloads all still-outstanding scratch saves in reverse order and resets the exclude mask.

**Needs.**
1. Every outstanding entry is restored in LIFO order with matching type (1=PUSH, 2=STR slot).
2. scratch_save_slot stays in step with type-2 entries.
3. Sp bias is correct while LDRs are emitted (count trimmed per entry).

**Checked by.**
1. Loop 2339-2361 walks the stack downward trimming scratch_push_count (2344).
2. 2349-2350 decrements slot per type-2 entry.
3. 2352 uses scratch_push_sp_bias after the trim.

**Tried.**  sc1.c (verifier): 9 of 21 lines ran (no outstanding scratch save, so the restore loop 2341-2354 did not), same; the dry-run branch resets tracking without emitting, matching dry_run semantics.

**Open.**  nothing found.

## `tcc_machine_acquire_scratch`

- hash: 100aa753df
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Acquires one or two scratch registers into a TCCMachineScratchRegs, with a saved mask.

**Needs.**
1. saved_mask records the save KIND, since release rebuilds alloc.saved from the bit.
2. Caller must exist: otherwise this is unreachable.

**Checked by.**
1. NOTHING for the kind: lines 2397-2398 and 2413-2414 store the bit for saved==2 (STR slot) as 1, so release_scratch calls restore_scratch_reg with saved==1 and POPs a value that was STR'd (SP corruption).
2. grep: no caller of tcc_machine_acquire_scratch in the tree (only the tccmachine.c compat hooks, which dispatch through a function pointer not set to this).

**Tried.**  Searched for callers (none), so no program can reach it; no program run.

**Open.**  Latent: if the function ever gets a caller, saved_mask must carry the kind (saved==2).

## `tcc_machine_release_scratch`

- hash: 08b385b189
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Releases the acquired scratch regs in reverse order via restore_scratch_reg.

**Needs.**
1. alloc.saved must reproduce the kind (1 PUSH, 2 STR slot) returned by acquire.

**Checked by.**
1. NOTHING: line 2437 yields only 0/1; see acquire (latent, no callers).

**Tried.**  Same as acquire; no caller.

**Open.**  Latent: if the function ever gets a caller, saved_mask must carry the kind (saved==2).

## `ot_check`

- hash: 9eb683ca19
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Emits op after checking size is 2 or 4, else internal error.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing needed (trivial)

**Open.**  nothing

## `tcc_ir_spill_cache_clear`

- hash: e942425f5f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Invalidates all spill cache entries and clears the last-emit record.

**Needs.**  none beyond the types

**Checked by.**  n/a

**Tried.**  nothing needed (trivial)

**Open.**  nothing

## `th_literal_pool_dry_reset`

- hash: e8aeee1011
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Zeroes the dry-run pool counters.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing needed

**Open.**  nothing

## `tcc_gen_machine_pool_flushes_total`

- hash: d28b418c0b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the per-function pool flush count.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing needed

**Open.**  nothing

## `tcc_gen_machine_pool_entries_total`

- hash: f0a3014cdb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the per-function pool entry count.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing needed

**Open.**  nothing

## `th_branch_in_range_targets`

- hash: 29833a6baf
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Whether any B<c>.N, B.N, CBZ/CBNZ, B<c>.W or B.W decoded at any halfword in [from,end) lands on target.

**Needs.**  1. Every branch of the previous op that will land on `ind` is seen (a miss makes the widening put the pad address mid-instruction).
2. Decoding of each encoding is right (offset sign, J1/J2, cond<14).
3. False hits only keep the NOP.

**Checked by.**  1. Partly: patched branches decode exactly (encodings checked field by field against the ARM ARM, lines 1261-1286). A still-unpatched placeholder decodes as offset 0, so a placeholder patched later to `ind` is missed; th_patch_call then ICEs (arm-thumb-emit.c: th_patch_call via th_widened_contains_mid) instead of miscompiling, and codegen.c: instruction loop makes IR-level targets (branch_target_reset) refuse.
2. 1261-1286.
3. by design (comment 1250-1253).

**Tried.**  w1,w4,x1-x4 (24 loops preceded by select, ternary, ext, 64-bit, switch, if/else ops, with widening taken): same, no ICE. 1262-1268, 1271-1285 never ran (no branch right before a pad).

**Open.**  Cannot tell whether any op leaves a placeholder pending across its end to its own end-label; no such op found.

## `th_widened_reset`

- hash: 42cf68a9ee
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Empties the widened-position list.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  nothing needed

**Open.**  nothing

## `th_widened_contains_mid`

- hash: e60ae69a73
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Binary search: whether addr is the middle (pos+2) of a recorded widened instruction.

**Needs.**  1. th_widened_pos is ascending (binary search).
2. The list is complete for the current function.

**Checked by.**  1. th_widened_record pops entries >= pos before appending (1323-1324).
2. th_widened_reset at function start (arm-thumb-frame.c); recorded in th_widen_last_insn 1394 and th_widen_armed_apply 1470 only. A function's real pass runs after dry passes which do not record.

**Tried.**  nothing needed

**Open.**  Line 1316 (greater branch) ran in x1, x3, w7; line 1312 (the hit: a branch target in the middle of a widened instruction) never ran in any program.

## `th_widened_record`

- hash: 89e7b583cd
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Appends pos to the widened list, dropping entries >= pos first.

**Needs.**  1. List stays ascending.
2. pos is the position of an actual widening that is kept.

**Checked by.**  1. 1323-1324.
2. NOTHING: if an armed op is widened and the code is later re-emitted at a lower ind the pop handles it; if re-emitted but not widened the stale entry is popped only at the next record, so a stale entry above ind could cause a false ICE.

**Tried.**  Not constructed; the real pass does not re-emit code below ind except via outline/rehearsal which resets per function.

**Open.**  Whether outlining (-Os) re-emission can leave a stale entry above the new ind.

## `th_scan_floor`

- hash: 9eaa4f0c11
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Lowest offset the IT back-scan may read: split function start, else 0.

**Needs.**  1. When text is split, bytes before split_func_start are another function's.

**Checked by.**  1. tcc_state->text_split_pending && split_func_start (1346). A false positive from foreign bytes only keeps the NOP, so lower floors are safe.

**Tried.**  nothing needed

**Open.**  nothing

## `th_widen_last_insn`

- hash: 1bedc45b9c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Rewrites the final 16-bit instruction into its 32-bit form in place of an alignment NOP and returns 1.

**Needs.**  1. Emitting for real, in a function, outside outline suppression.
2. Last insn is the 16-bit unconditional one ending at ind and unchanged in memory.
3. Not inside any IT block, including raw o() ITs.
4. No relocation on it.
5. No branch (existing or later patched) lands on ind or mid-insn.
6. th_t16_to_t32 gives an identical flag/semantic encoding.

**Checked by.**  1. 1357-1360.
2. 1361, 1367.
3. 1363, 1373-1378 (16 byte back scan).
4. 1379-1385 (only the last reloc).
5. caller codegen.c: instruction loop (widen_from, branch_target_reset, label addr), 1389 for decoded branches; later patches: th_patch_call ICE guard. Unpatched placeholders targeting ind are only guarded by the ICE.
6. th_t16_to_t32 (outside the group; the encodings of the forms were checked by hand).

**Tried.**  w1-w4,x1-x4: 32 loops with widening (up to 27 of 38 lines); output same at all levels.

**Open.**  Pending-placeholder case (5); a relocation earlier than the last one is irrelevant since relocs are ascending.

## `tcc_gen_machine_align_branch_target`

- hash: e2de5a61b1
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Pads ind to a multiple of align with NOPs, widening the previous instruction when ind&2.

**Needs.**  1. widen_from/caller guarantees as for th_widen_last_insn.
2. align_pad_max tracks the pad.

**Checked by.**  1. codegen.c: instruction loop. 2. 1408-1409.

**Tried.**  w1-w4,x1-x4 same.

**Open.**  nothing

## `tcc_gen_machine_pad_could_widen`

- hash: 04383f538d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Estimates whether the pad before the next op could be widened (dry or real).

**Needs.**  none beyond the types (an estimate; a wrong 'yes' costs only size planning)

**Checked by.**  Estimate only; the rehearsal bookkeeping (codegen.c: rehearsal_fixed_tail) uses it as a hint.

**Tried.**  Ran in x1-x4, no mismatch.

**Open.**  Whether a wrong 'yes' mis-sizes narrowed branches: a wrong 'no' is safe.

## `tcc_gen_machine_widen_next_op`

- hash: a8012d05ec
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Arms the widening of the next op's first instruction.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  w7.c (8 loops after an `if` join with a 32-bit `mov.w` before the aligned loop head, judged same) ran it (4 of 4 lines); w1-w6, x1-x4 never armed a widening.

**Open.**  nothing

## `tcc_gen_machine_widen_next_op_done`

- hash: e4a0dbfa32
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Disarms and returns whether the widening happened.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  w7.c (8 loops after an `if` join with a 32-bit `mov.w` before the aligned loop head, judged same) ran it (3 of 3 lines).

**Open.**  nothing

## `th_widen_armed_apply`

- hash: 7a28538b5c
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Replaces the first 16-bit instruction of an armed op by its 32-bit form.

**Needs.**  1. Real pass, not in IT (including raw ITs), not a branch.
2. th_t16_to_t32 exists.
3. op->size = 4 consistent with later offsets in the op.

**Checked by.**  1. 1449-1466 (op_in_it_block is not read, but the 16-byte back scan sees any ot()-emitted IT).
2. 1468.
3. Caller codegen.c plan: only the first instruction of the op.

**Tried.**  w7.c (8 loops after an `if` join with a 32-bit `mov.w` before the aligned loop head, judged same): 17 of 22 lines ran (the widening applied); not 1453-1455 (outline / IT pending), 1458 (branch), 1465 (raw IT), 1469.

**Open.**  The early-outs at 1453-1458 and 1465 (an armed op that starts in an IT block or with a branch) were not driven.

## `literal_pool_hash_func`

- hash: 20beeead25
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  32-bit hash of (sym, imm).

**Needs.**  none beyond the types

**Checked by.**  none: collisions only cost lookup time (lookup compares sym and imm)

**Tried.**  nothing needed

**Open.**  nothing

## `th_literal_pool_reserve_upcoming_bytes`

- hash: 96502336cf
- status: draft
- report: asm-literal-pool-not-flushed-before-large-inline-asm.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Flushes the pending literal pool now if the window span plus `upcoming_bytes` would reach the range limit minus slack.

**Needs.**
1. The span estimate (th_pool_span_after) covers every byte between the oldest pending load and the pool end.
2. `upcoming_bytes` is at least what the caller emits before its next flush check.
3. A flush is legal at this point (not in an IT block, not inside an outlined window).
4. The limit minus slack is under the LDR T1 reach (1020 B) / LDR.W reach (4095 B) for every pending load.

**Checked by.**
1. arm-thumb-gen.c: th_pool_span_after (uses `ind`, pool_bytes, +4 B.W, +2 align).
2. NOTHING in this function; callers pass sizes (arm-thumb-emit.c: tcc_gen_machine_reserve_pool_bytes). The open asm report is this gap.
3. arm-thumb-gen.c:3622 th_literal_pool_generate (outline suppress); IT guard in ot().
4. Backstop: tcc_ice at 3819 turns a miss into a build failure, not a miscompile.

**Tried.**  p3.c: 420 multiply-add steps with 32-bit constants and a switch: ran, same. Line 3898 (the flush) not reached by this program.

**Open.**  Callers' `upcoming_bytes` values not audited. Known report: inline asm bodies over 1 KB.

## `th_literal_pool_would_flush_for`

- hash: 081d8c054d
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 if a flush would happen for `upcoming_bytes`, same test as the reserve function; 0 outside a function.

**Needs.**
1. Same threshold expression as th_literal_pool_reserve_upcoming_bytes (the two must agree).
2. Same `ind`-based span.

**Checked by.**
1. arm-thumb-gen.c:3905 vs 3897: textually identical condition.
2. th_pool_span_after, shared.

**Tried.**  p3.c ran the function, same output.

**Open.**  Callers that act on a 0 and then emit more than they asked about were not audited.

## `is_valid_opcode`

- hash: a22f56e8f4
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if the opcode has size 2 or 4.

**Needs.**  none beyond the types.

**Checked by.**  trivial.

**Tried.**  nothing needed.

**Open.**  nothing.

## `thumb_op_is_plain_branch`

- hash: 7fe079c461
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True if the opcode is B T1/T2/T3/T4 or CBZ/CBNZ, which write no GPR and no memory (callers keep the mov/ldr/imm caches across it).

**Needs.**
1. 16-bit: B T1 excludes cond 0xE/0xF; B T2, CBZ/CBNZ masks exact. Holds (3932-3942).
2. 32-bit: B T3 requires cond (hi[9:6]) != 111x; B T4 has no such condition.
3. The 32-bit test must not accept other "branches and miscellaneous control" encodings with lo[15]=1, lo[14]=0: NOP.W/hints, DMB/DSB/ISB, MRS, MSR, CPS.W, UDF.W (T2).

**Checked by.**
1. lines 3932-3942.
2. NOTHING. Line 3953 tests only lo[15,14,12]; the T3 cond field in `hi` is never looked at, whereas the 16-bit T1 case does check it.
3. NOTHING. Any T3-looking opcode with cond 1110/1111 returns 1: NOP.W (0xF3AF8000), DMB/DSB/ISB (0xF3BF8F5x), MRS (0xF3EF8xxx), MSR (0xF38x8xxx). MRS writes a GPR and DMB orders memory, yet ot() keeps all caches across them.

**Tried.**  p1.c, p2.c: `asm("mrs %0, apsr")` (arm-thumb-call.c:3064, which goes through ot_check) with an earlier constant in a register, hoping the imm/mov cache would survive and elide a later reload: same, the allocator did not put the mrs result in the cached register. DMB across a cached load is not observable without a second thread. No program reached a hit, so no bug file. Verifier: confirmed both ot() cache paths (arm-thumb-emit.c 281, 406) test plain_branch before thumb_decode_dest_reg, so an MRS via the machine call (arm-thumb-call.c 3061-3064) keeps its destination's cache entries; two more shapes (an imm-7 store around `mrs primask`, a -O0 spill across it) did not reuse the stale register (disassembly), still no hit.

**Open.**  A latent missing condition (cond 111x for B T3). A miscompile needs an mrs destination register that holds a cached immediate/mov-equivalent, and a later elided reload of it. Fix is S: add `((hi >> 6) & 0xF) < 0xE` to the T3 branch. The known STREX/STRD report concerns another decoder.

## `thumb_op_is_pure_flag_setter`

- hash: 5c38fdcbd9
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True for CMP/CMN/TST/TEQ encodings that write only flags (16-bit CMP imm, CMP reg, TST reg, high-reg CMP; 32-bit forms with Rd=PC).

**Needs.**
1. 16-bit patterns are exactly flag-only instructions: 0x2800 (CMP imm), 0x4280 (CMP), 0x4200 (TST), 0x4500 (CMP high). Holds; CMN T1 (0x42C0) is left out, which is safe.
2. 32-bit: lo[11:8]==0xF in the data-processing groups means flag-only only with S=1; with S=0 it is UNPREDICTABLE and the generator never emits it.
3. The generator never emits a 32-bit data-processing opcode with Rd=PC that writes a register (the plain-binary-immediate test at 3990 matches no flag-setter at all, ADDW/MOVW/BFI etc. are not flag-only, so it is dead but harmless).

**Checked by.**
1. lines 3966-3976.
2. NOTHING in the function: S (hi bit 4) is not tested. Safe only because the encoders never produce Rd=PC otherwise.
3. NOTHING; relies on the encoders (thop_*).

**Tried.**  p1/p2/p3 ran the 16-bit paths and a CMP.W in p3: same.

**Open.**  Whether any encoder or inline-asm path can emit Rd=PC with S=0 (asm bypasses ot via gen_le16, so no).

## `thumb_decode_dest_reg`

- hash: cdb987882b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Returns the one GPR a 16- or 32-bit Thumb opcode writes (0..15), or -1 for "none or unknown". The callers (arm-thumb-emit.c: ot) treat -1 as "reset every cache", so -1 is always safe. Only a wrong or incomplete non-negative result is a bug.

**Needs.**
1. A non-negative result is the register the opcode really writes, taken from the right field.
2. An opcode that writes a second GPR (LDR/LDRB/LDRH write-back, whose base register changes) is not returned as a single dest. Otherwise the second register's caches go stale.
3. An opcode that writes memory (any store, including write-back stores) returns -1, so the store cache is dropped.
4. An opcode that writes no GPR (CMP, CMN, TST, TEQ, branches) either returns -1 or is filtered out before the call. The wrong answer is harmless but loses the optimisation.
5. A dest of R9 is returned only for an opcode that really writes R9 (the GOT-pointer check in ot, CONFIG_TCC_CHECKS only).
6. The masks do not catch a different instruction class (bit 15 of the low halfword, the bit 9 and bit 4 tests).

**Checked by.**
1. 4012-4093: I decoded each mask against the ARMv7-M encodings by hand (shifts, add/sub, imm8, data-processing, high-register MOV/ADD, LDR literal and SP, ADR, extends, modified immediate, plain binary immediate, MOVW/MOVT, shifted register). Every Rd field was right. The 16-bit data-processing form excludes TST/CMP/CMN (4030). The shifted-register form excludes Rd=PC (4100).
2. arm-thumb-emit.c: ot (line 317) and decode_str_ldr_imm (arm-thumb-gen.c:3083-3170). Outside an IT block the write-back LDR forms (T4, PUW at lo[10:8]) are decoded first and Rn is invalidated. In the IT-block path (emit.c:283-294) thumb_decode_dest_reg runs without that pre-decode, so 4082-4085 returns only Rt for a conditional write-back load. NOTHING in this function guards that case. It only does not arise if the codegen never emits a conditional write-back load.
3. 4080-4085: L=0 falls through to `return -1` at 4106. 16-bit stores (0x6000, 0x9000, 0x5000 register forms) give -1 at 4063.
4. arm-thumb-emit.c: ot calls thumb_op_is_pure_flag_setter before this function on both paths. Inside the function, 4097-4102 and 4030 handle the Rd=PC and TST/CMP/CMN cases. NOTHING covers modified-immediate TST/TEQ/CMN/CMP (Rd=1111): 4072 returns 15. This is harmless, because the invalidate_reg(15) calls only drop state for a register that no cache tracks.
5. 4038, 4041, 4073, 4101: the register comes from the right bit fields. The 16-bit ADD/MOV high-register form builds D:Rd3 correctly.
6. 4072/4076 test lo bit 15 = 0, which excludes branches, MSR and MRS (those fall to -1). 4080 includes F9xx signed loads and PLD/PLI (Rt=15, never emitted).

**Tried.**
- Loop with a post-increment pointer load, conditional select and compare against a constant (out/dd1.c): same, 34 of 51 lines ran.
- 64-bit shift, rotate, mask with 0xff00ff, byte extends and compares (out/dd2.c): same, 35 of 51 lines ran.
- Condition 2 on the IT path is attacked, not guarded. I did not build a program that forces a conditional write-back load, and I did not find that the generator ever emits one.

**Open.**  Weak: two programs ran. The 32-bit load branches (4082-4093) and the extend, high-register ADD and TST/CMN branches (4021, 4029-4032, 4041, 4059, 4077, 4102) did not run. In the non-IT path the 32-bit load branch is dead because decode_str_ldr_imm takes those opcodes first. In the IT path, writing a program that reaches a conditional LDR with write-back or a conditional PLD would need a lowering that emits one. No bug found.

## `branch_opt_analyze`

- hash: 01d53b9e85
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: fact

**Says.**  Meant to pick 16-bit or 32-bit encodings for recorded branches by iterative relaxation over the dry-run address map. It returns at the first line today, because nothing enables it.

**Needs.**
1. The function must run only when branches have been recorded: `branches` is allocated, and `branch_count` and `optimization_enabled` are consistent.
2. Each branch's `source_addr` must be in ascending order, as the cumulative_shrink running total assumes.
3. `target_addr` must come from the same dry-run mapping as `source_addr`: the mapping must have been taken with every branch at 32 bits, and `target_ir` must be in range.
4. Shrinking a branch must never lengthen another offset. Alignment padding, literal pools, and data in code move by 2 bytes, so the offset can change by 4 or more. The "monotonic" claim in the comment holds only if nothing in between is alignment-sensitive.
5. The offset must be computed against the final layout: the branch's own shrink, the pool and veneer positions, and the pool flush points must all be counted.
6. The ranges in branch_fits_t1 and branch_fits_t2 must match the real encodings: T1 is -256..254, T2 is -2048..2046, and the offset is relative to PC+4.
7. The result (`encoding`) must be consumed by the emitter in the real pass with the same layout as the analysis assumed.
8. If MAX_ITERATIONS stops the loop early, the encodings chosen so far must still be valid. They are, because each conversion was checked against an overestimate.

**Checked by.**
1. arm-thumb-gen.c:1625 and :1612. `optimization_enabled` is set to 0 in branch_opt_init and never set anywhere else. `branches` is never allocated or written (grep over the tree), and `branch_count` is only ever set to 0 (:1611). The function always returns at :1625.
2. NOTHING. Nothing records a branch, so this is untestable.
3. NOTHING. The caller is ir/codegen.c:7381 (branch_opt_init via ir/codegen.c:4794 and :5007), but the analysis is disabled, so nothing guarantees the dry run was all-32-bit.
4. NOTHING. The comment at :1656 is a claim only. Alignment and pool padding are not modelled in the loop.
5. NOTHING. The loop models only 2 bytes per converted branch. It does not model pool flushes or padding.
6. :1596-1606. The ranges match the Thumb-2 T1 and T2 encodings. The `& 1` test is redundant.
7. NOTHING. No consumer of `encoding` exists in the tree.
8. :1697-1706. A branch changes only when the offset fits, and the fit uses an overestimate of the forward offset. The own-shrink is not counted at :1683, because the branch is still 32-bit at that time. The overestimate is conservative. The `& 1` fit is exact for backward branches. The branch's own conversion does not matter for a backward target.

**Tried.**
- Conditions 2, 3, 4, 5, 7: no program was run. The function is unreachable: `optimization_enabled` is always 0 and there is no writer of `branches`. A judge run would give "missed" for it and prove nothing, so I did not spend programs on it.
- Real branch narrowing lives elsewhere, as the comment at :1613 says ("real-time backward branch narrowing"). It was not reviewed.

**Open.**
- Weak: the code never ran. The whole function (1623-1732) was read, not exercised. If someone turns `optimization_enabled` on and adds a recorder, conditions 2-5 and 7 need review, mainly alignment and literal-pool padding against the "monotonic convergence" claim.
- Not reviewed: the real-time backward-branch narrowing and the emitter's branch code (it is outside this function).
- Dead state: `branch_opt_state.branches` is never allocated, so enabling the flag without a recorder would dereference NULL only if `branch_count` > 0. It is 0 now, so it is not reachable.

## `tcc_gen_mach_load_to_reg`

- hash: 2b7aa79ece
- status: draft
- report: asm-input-load-scratch-clobbers-earlier-input.md, asm-vfp-input-scratch-clobbers-earlier-input.md, asm-input-int64-register-value-loses-high-word.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Emits Thumb-2 instructions to materialize `op` into the specific physical register `dest_reg` for inline-asm input loading and `store_mop`'s register-dest fast path.

**Needs.**
1. Loading `op` into `dest_reg` must not overwrite any other live register without saving and restoring it (in `asm_gen_code`, IR liveness does not track earlier-loaded or pending asm input registers).
2. A 64-bit value operand must have both 32-bit halves loaded (or be split by callers into lo/hi halves before calling `tcc_gen_mach_load_to_reg`).
3. A `MACH_OP_SPILL` operand must read at `op->btype`/`op->is_unsigned` for `VAR` homes (or dereference the slot pointer first for `needs_deref` / `VT_LLOCAL`), and as a 32-bit word for `TEMP`/`PARAM` slots.
4. A `MACH_OP_SYMBOL` operand must validate `sym` via `validate_sym_for_reloc`, negate negative addends without signed overflow, and dereference `[base + addend]` when `op->needs_deref` is set.
5. A `MACH_OP_PARAM_STACK` operand must include `offset_to_args` and `scratch_push_sp_bias()` (including `asm_save_sp_bias`) when FP is omitted.
6. `MACH_OP_IMM` with `needs_deref` must load the immediate address and dereference it; `MACH_OP_REG` without `needs_deref` must emit `MOV` only when `r0 != dest_reg`.

**Checked by.**
1. NOTHING for `MACH_OP_SYMBOL` (`needs_deref`, line 931 calls `get_scratch_reg_for_sym_addr(sym, 0, 1u << dest_reg)`), `MACH_OP_CHAIN_REL` (`chain_depth > 1`, line 956 calls `resolve_chain_base`), `load_from_base` offsets > 4095 (lines 904, 911, 934, 947, 960 -> `arm-thumb-emit.c:2645` `th_offset_to_reg_ex`), and `default:` (`MACH_OP_VFP_REG`, line 970 `mach_ensure_in_reg`; covered by `asm-vfp-input-scratch-clobbers-earlier-input.md`).
2. `arm-thumb-mem.c: tcc_gen_machine_store_mop` (handles `is_64bit` before line 568); NOTHING for `arm-thumb-asm.c: asm_gen_code` (line 580 splits only `op->reg_pair` 64-bit constants; covered by `asm-input-int64-register-value-loses-high-word.md`).
3. `arm-thumb-gen.c: mach_load_slot` (lines 507-516) and lines 900-905.
4. Line 920 (`validate_sym_for_reloc`), lines 921-937; NOTHING for `addend == INT32_MIN` (`-addend` signed overflow at line 935).
5. Line 943 (`param_frame_offset`) and `arm-thumb-gen.c: scratch_push_sp_bias` (lines 1030-1039).
6. Lines 909-911 (`op->needs_deref`) and line 884 (`op->u.reg.r0 != dest_reg`).

**Tried.**
- Condition 1 failed in `out/t1_asm_sym_clobber.c` (`o0`, `MACH_OP_SYMBOL` deref clobbered earlier `"r"` input), `out/t2_asm_chain_clobber.c` (`o0`, `MACH_OP_CHAIN_REL` depth 2 clobbered earlier `"r"` input), and `out/t26_asm_large_frame_clobber.c` (`o0`, `MACH_OP_PARAM_STACK` > 4095 via `load_from_base` clobbered `p0` in `r0`); filed `asm-input-load-scratch-clobbers-earlier-input.md`.
- `out/t3_asm_all_kinds.c`, `out/t4_asm_large_frame_param.c`, and `out/t27_load_to_reg_cov.c` ran `MACH_OP_REG`, `MACH_OP_IMM`, `MACH_OP_FRAME_ADDR`, `MACH_OP_SPILL`, and `MACH_OP_PARAM_STACK` (`same`).
- Condition 4 (`addend == INT32_MIN`): not reachable for valid C objects.

**Open.** Nothing.

## `restore_scratch_reg`

- hash: e595679075
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Releases a scratch register allocation, restoring its previous value from the stack (`PUSH`/`POP` when `saved == 1`, or FP-omitted scratch save slot when `saved == 2`) in LIFO order and clearing `scratch_global_exclude` and `imm_cache`.

**Needs.**
1. `alloc` must be non-null, with `alloc->reg` in `0..15` whenever `alloc->saved != 0`.
2. In `DRY_RUN_MODELLING`, `scratch_push_count` and `scratch_global_exclude` updates must mirror real-run tracking so dry/real code sizes agree.
3. Any saved restore (`saved != 0`) must invalidate `imm_cache` for `alloc->reg` before returning.
4. `saved == 1` (`POP`) must pop strictly in LIFO order matching `scratch_push_stack[scratch_push_count - 1]`, or defer to `restore_all_pushed_scratch_regs` without corrupting SP.
5. `saved == 2` (scratch-area `LDR`) must restore strictly in LIFO order so `scratch_save_slot` matches the slot written by `get_scratch_reg_with_save`, and `sp_offset` must include `scratch_push_sp_bias()` for any active `saved == 1` pushes.
6. `scratch_global_exclude` must be cleared for `alloc->reg` on release (unless deferred).

**Checked by.**
1. NOTHING for `alloc != NULL` (all callers pass `&local_var`); `get_scratch_reg_with_save` ensures `reg` in `0..14`.
2. Lines 2250-2267 (`DRY_RUN_MODELLING` branch).
3. Lines 2247-2248 (`imm_cache_invalidate_reg(alloc->reg)`), plus `ot()` invalidation in `th_pop` / `load_word_from_base`.
4. Lines 2292-2312 (checks top of `scratch_push_stack`, defers otherwise).
5. Lines 2275-2276 (`scratch_push_sp_bias()` included in `sp_offset`); NOTHING checks `scratch_push_stack[scratch_push_count - 1] == alloc->reg` before decrementing `scratch_save_slot` on `saved == 2` (all current callers restore in LIFO order).
6. Lines 2264, 2282, 2297, 2318.

**Tried.**
- `out/t13_restore_scratch_no_fp_pic.c` and `out/t18_restore_scratch_large_no_fp.c` exercised `saved == 2` under `-fomit-frame-pointer` and high register pressure (`same`, 22/33 lines).
- `out/t20_restore_scratch_pop_saved1.c` exercised `saved == 1` (`PUSH`/`POP`) with VLA (`need_frame_pointer == 1`) and 64-bit register pressure (`same`, 17/33 lines).

**Open.** Nothing.

## `decode_str_ldr_imm`

- hash: ec193bf4f3
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Decodes 16-bit T1/T2 and 32-bit T3/T4 immediate-offset and indexed `STR`/`LDR` Thumb opcodes for `ot()`'s register-equivalence, immediate, and redundant-load/store caches, excluding PC-relative literal loads.

**Needs.**
1. It must return 0 for non-immediate/non-STR/LDR opcodes, undefined `ss == 3` / `P=0,W=0` encodings, `PLI`/`PLD` (`Rt == 0xF` / `0xF90x`), and PC-relative literal forms (`rn == 0xF` or 16-bit `0x4800`), and must not match `LDRD`/`STRD`/`LDREX`/`STREX` (`0xE8xx`).
2. `*is_str_out`, `*rt_out`, `*rn_out`, `*imm_out`, `*puw_out`, and `*width_out` must match ARM Thumb-2 semantics (including word/halfword/byte scaling in T1/T2 and `width = 1 << ss` in T3/T4).
3. Writeback instructions (`puw & 1`) must set `*puw_out` with bit 0 set and `!= 6` so `ot()` (`arm-thumb-emit.c:331-341`) resets `strldr_cache` and invalidates `Rn` in `mov_equiv`/`imm_cache`.
4. Pair with `ot()` / `thumb_decode_dest_reg`: `LDRSB.W`/`LDRSH.W` imm12 (`0xF99x`/`0xF9Bx`) skipped by `decode_str_ldr_imm` must still have their destination register invalidated by `thumb_decode_dest_reg`.

**Checked by.**
1. Lines 3090-3135 (exact 16-bit T1/T2 masks), lines 3148/3172 (`rn == 0xF` -> `return 0`), line 3168 (`(hi & 0xFE80) == 0xF800 && (lo & 0x0800)`); NOTHING rejects `ss == 3`, `lo[11:8] == 0x8`/`0xA`, or `Rt == 0xF` (`PLD`/`PLI`), though TCC codegen never emits those opcodes through `ot()`.
2. Lines 3092-3133, 3146-3155, 3170-3179.
3. Line 3178 (`*puw_out = (lo >> 8) & 0x7`), paired with `arm-thumb-emit.c:331-341` (`if (sl_puw & 1)`).
4. `arm-thumb-gen.c: thumb_decode_dest_reg` (lines 4080-4085 match `(hi & 0xFE00) == 0xF800` and `L=1`, covering `0xF99x`/`0xF9Bx`).

**Tried.**
- `out/t6_postinc_widths.c`, `out/t14_decode_ldrsb_ldrsh_cache.c`, `out/t16_postinc_32_and_255.c`, `out/t20_restore_scratch_pop_saved1.c` exercised T1, T2 (SP-relative), T3 (imm12), T4 (postinc and negative-offset, plus `LDRSB`/`LDRSH` forms) (`same`, 64/67 lines; only `rn == 0xF` and final `return 0` unreachable via `th_ldr_imm` paths).

**Open.** Nothing.

## `arm_init`

- hash: c958149401
- status: draft
- report: pragma-float-abi-soft-after-hard-fpu-ops-become-unmodelled-calls.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.** Initializes the ARMv8-M backend target tables, floating-point types, integer and VFP allocator register masks, caller-saved set, literal pool, and call-site table from `TCCState`.

**Needs.**
1. Reserved registers (`R7` FP, `R13` SP, `R15` PC, and `R9` when `pic || text_and_data_separation`) must stay excluded from `s->registers_map_for_allocator`, and `R9` must be in `caller_saved_registers` when `text_and_data_separation` is set.
2. When `float_abi == ARM_HARD_FLOAT`, `s->float_registers_map_for_allocator` must hold `reg_count` VFP registers minus `VFP_SCRATCH0`/`VFP_SCRATCH1` (`s14`/`s15`), with `reg_count < 64` to avoid UB in `1ull << reg_count`; when soft float, both float fields must be 0.
3. `architecture_config.fpu` and `float_abi` must stay consistent throughout compilation of the unit.
4. `s->fpu_type` must be a known `ARM_FPU_*` enum, and symbol tables must be initialized before `sym_push`.

**Checked by.**
1. Lines 3484-3486, 3494-3495, 3515-3518.
2. Lines 3499-3513 (`fpv5-*` and `rp2350` configs all set `reg_count = 16`).
3. NOTHING if `#pragma comment(option, "-mfloat-abi=soft")` (or `-mfpu=`) changes `s->float_abi` mid-file after `arm_init` ran (known bug: `pragma-float-abi-soft-after-hard-fpu-ops-become-unmodelled-calls.md`).
4. `arm-thumb-gen.c: arm_determine_fpu_config` (lines 3359-3412) and `tcc_new` initialization.

**Tried.**
- `out/t11_arm_init_hardfp_inline_none.c` and `out/t12_arm_init_hardfp_cfi.c` (`// float-abi: hard`, `same`, 30/32 lines), `out/t13_restore_scratch_no_fp_pic.c` (`-fpic`, `same`, 29/32 lines).
- Tested `armv8m-tcc -mfloat-abi=hard -mfpu=fpv5-sp-d16 -mfp-inline=none -c` directly on `t11`: sets `float_registers_for_allocator = 0`, saves `s0-s3`/`d0-d2` to GPRs at entry, calls `__aeabi_*`, and moves result back to `s0`.

**Open.** `s->text_and_data_separation` (`R9` in `caller_saved_registers` at line 3495) was not run in `judge` (not in allowed `// flags:`).

## `mach_writeback_dest`

- hash: a82ee5d2cc
- status: draft
- report: asm-output-narrow-lvalue-stored-as-word.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Stores the 32-bit result register `reg` back to any destination `MachineOperand` (`VFP_REG`, `REG`, `SPILL`, `FRAME_ADDR`, `PARAM_STACK`, `CHAIN_REL`, `SYMBOL`).

**Needs.**
1. Stores to narrow lvalues (`char`, `short`, bit-fields) via `MACH_OP_REG` (`needs_deref`), `CHAIN_REL`, or `SYMBOL` use the lvalue's width instead of a 32-bit word store.
2. `MACH_OP_FRAME_ADDR` stores at the slot's own width (`INT8`/`INT16` vs 32-bit).
3. Scratch registers allocated for `CHAIN_REL` base, `SYMBOL` address, and large offsets exclude `reg` and base registers and restore cleanly.
4. `MACH_OP_REG` (`needs_deref`) fallback at 790-794 uses offset 0 if `store_word_to_base` ever fails.

**Checked by.**
1. NOTHING for `REG` (`needs_deref`), `CHAIN_REL`, `SYMBOL` — covered by `docs/bugs/asm-output-narrow-lvalue-stored-as-word.md` (open).
2. `arm-thumb-gen.c:803-811` (`mach_store_slot`).
3. `arm-thumb-gen.c:822, 829, 841-842, 849, 852-854`.
4. NOTHING initializes `rr.reg` to 0 in unreachable fallback `790-794` (`store_word_to_base(..., 0, 0)` always succeeds for valid `reg`/`base`).

**Tried.**  `out/writeback_kinds.c` (`same`, 42/63 lines ran: `REG`, `SPILL`, `PARAM_STACK`, `CHAIN_REL` with large offset, `SYMBOL` with large addend), `out/aeabi_fp16_bf16.c` (`VFP_REG`).

**Open.**  `MACH_OP_FRAME_ADDR` (803-811) was not reached directly because `_Complex char` lowered via `STORE` rather than `mach_writeback_dest`.
