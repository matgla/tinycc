# source/opt/ssa/scalar/cprop.c

## `cprop_assign`

- hash: 875beed37d
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  cprop_assign: for `Td <- Ts` (TEMP, TEMP) replaces every use of Td by Ts. cprop_load_redundant: turns a LOAD into `Tn <- Tprior` when an earlier LOAD of the same location in the same basic block produced Tprior. cprop_symref_cse: turns `Tn <- &sym+a` into a copy of an earlier same-block `Tprior <- &sym+a`.

**Needs.**
1. cprop_assign: Ts holds, at every use of Td, the value it held at the copy: Ts has one definition (no in-place STORE, no PHI + STORE).
2. cprop_assign: Td has one definition, and no use is a PHI operand (lost-copy at out-of-SSA).
3. cprop_assign: the copy changes no bits: same width and signedness, no extension or truncation hidden in the ASSIGN.
4. cprop_assign: the use operands keep their own lval/width marks when the vreg is swapped.

**Checked by.**
1. cprop.c:56-58 (ssa_opt_def_total of the source; fuzz seed 2513, test 414).
2. cprop.c:39-40 (def_total of dest) and 62-66 (PHI use).
3. cprop.c:33 (btype equal) plus the frontend: it emits explicit SBFX/UBFX ops before an ASSIGN between narrow types (dump of i1.c: `T12 <-- T2 SBFX`, then plain ASSIGN); is_unsigned of the ASSIGN is not compared, so the guarantee is the frontend, not a line here.
4. rewrite.c: ssa_opt_replace_all_uses (outside this file); not reviewed.

**Tried.**
- 1,2: b3.c, e1.c, f2.c, h2.c: copy chains over promoted locals, loop-carried copies, with the pass seen firing (i1.c dump: T4 <- T12 folded); same.
- 3: i1.c, i2.c: signed char -> unsigned char, short -> unsigned short, through ASSIGN, around if/else and a loop; same. The frontend inserts SBFX/UBFX, so the gap in the line check cannot be reached from C that I tried.

**Open.**
- 7 and 10 (Tprior redefined in place) are attacked, not guarded: needs a TEMP with a LOAD/`&sym` first def and an in-place STORE def inside one block; the fuzz shape that made cprop_assign fail (test 414) came from an empty if/else shell. Not reproduced.
- 4: ssa_opt_replace_all_uses / ssa_opt_can_replace_all_uses were not reviewed.
- The judge gives "0 of 0 lines" for this file; the evidence is the dumps. TCC_DISABLE_PASS only works with the whole name `ssa:cprop`, not with cprop_assign / cprop_load_redundant.
- The hand-written passes of the file (cprop_imm, copy_param, copy_var_stackoff, store_copy, symref operand cse, var_forward, ...) are not OPT_GEN_SSA and not covered. k2.c lives in out/ as a witness for the known param_home_fwd bug.
- Split 2026-12-03 from the whole-file `OPT_GEN_SSA` card (numbers as there): the judge counted no lines of the macro then, and the generator could not be switched off; now `--func source/opt/ssa/scalar/cprop.c:cprop_assign` and `TCC_DISABLE_PASS=gen:cprop_assign` work, so the "same" verdicts above can be re-judged per generator.

## `cprop_load_redundant`

- hash: 6a305c0805
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  cprop_assign: for `Td <- Ts` (TEMP, TEMP) replaces every use of Td by Ts. cprop_load_redundant: turns a LOAD into `Tn <- Tprior` when an earlier LOAD of the same location in the same basic block produced Tprior. cprop_symref_cse: turns `Tn <- &sym+a` into a copy of an earlier same-block `Tprior <- &sym+a`.

**Needs.**
5. load_redundant: the memory or register read (VAR, PARAM, `*p`, struct-param slot) is unchanged between the two LOADs: no STORE*, BLOCK_COPY, call, asm, VLA, setjmp, no def of the pointer vreg, no def of an address-taken VAR/PARAM.
6. load_redundant: both loads read with the same width, extension, type class, struct type; the later one is not volatile.
7. load_redundant: Tprior still holds the loaded value at the later LOAD (Tprior not redefined in place between).
8. load_redundant: the instruction index lies inside the CFG block map; the two loads are in one block.

**Checked by.**
5. cprop.c:263 (call barrier), 264-267 (STORE/STORE_INDEXED/STORE_POSTINC when the source is an lval), 273-291 (def of the pointer, address-taken VAR/PARAM). BLOCK_COPY is not tested: NOTHING (see Tried 5).
6. cprop.c:240-246 (volatile), 206-215 (ssa_cprop_load_same_access), 295-303.
7. NOTHING. Only src_vr is checked against intervening defs; prior_dest_vr is not (no def_total test on it).
8. Block: cprop.c:248-251, 256. Index inside the map: NOTHING (the driver visits instructions appended after the CFG build; ssa_opt_symref_operand_cse in the same file has the `i >= cfg->num_instrs` test, these two passes do not).

**Tried.**
- 5, BLOCK_COPY: b1.c (struct copy of 256 bytes becomes a memcpy call, a barrier), b4.c (no BLOCK_COPY appears). BLOCK_COPY is made only from a local's initialiser (memset 0 + constant stores) and writes a local that is initialised once, so a read of the same object before it in the same block needs a dangling pointer: no valid program found.
- 5, STACKOFF source: c1.c, j1.c, j2.c: in these the STACKOFF slots have no vreg, the guard `vreg(src1) >= 0` stops the pass, so the two loads are never merged (dump); same.
- 5, struct parameter slot: k2.c is a hit (2099 vs 2002) but the fault is param_home_fwd, which already turned the second read into P1 before cprop (dump after param_home_fwd). Known: docs/bugs/param-home-fwd-ignores-derived-pointer-store.md (that report shows STORE_INDEXED; this one a plain STORE through the derived pointer; same cause, a derived pointer is not seen as a write to the word). Not new.
- 5, ordinary deref loads with intervening STORE, call, pointer redefinition, narrow/float/struct loads: l1.c (the CSE fired: `T24 <- T22`), b1.c, f1.c; same.
- 7, 10: f1.c, h1.c, h2.c, e1.c: promoted local first defined by a LOAD or `&sym` ASSIGN, then redefined by a store through its address (`T <-- x [STORE]` exists in those dumps, 182 and 308 times), then the same load or `&sym` again. Same: earlier passes (store forwarding, ptr_local_fwd) turn the shapes into straight values before ssa:cprop, so no multi-def LOAD or symref TEMP reached the pass.
- 8: not tried; no way found to append instructions between the CFG build and ssa:cprop from C.

**Open.**
- 7 and 10 (Tprior redefined in place) are attacked, not guarded: needs a TEMP with a LOAD/`&sym` first def and an in-place STORE def inside one block; the fuzz shape that made cprop_assign fail (test 414) came from an empty if/else shell. Not reproduced.
- 8: possible out-of-range read of cfg->instr_to_block for appended instructions in cprop_load_redundant and cprop_symref_cse. Not shown.
- The hand-written passes of the file (cprop_imm, copy_param, copy_var_stackoff, store_copy, symref operand cse, var_forward, ...) are not OPT_GEN_SSA and not covered. k2.c lives in out/ as a witness for the known param_home_fwd bug.
- Split 2026-12-03 from the whole-file `OPT_GEN_SSA` card (numbers as there): the judge counted no lines of the macro then, and the generator could not be switched off; now `--func source/opt/ssa/scalar/cprop.c:cprop_load_redundant` and `TCC_DISABLE_PASS=gen:cprop_load_redundant` work, so the "same" verdicts above can be re-judged per generator.

## `cprop_symref_cse`

- hash: 8ff421266c
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: fact

**Says.**  cprop_assign: for `Td <- Ts` (TEMP, TEMP) replaces every use of Td by Ts. cprop_load_redundant: turns a LOAD into `Tn <- Tprior` when an earlier LOAD of the same location in the same basic block produced Tprior. cprop_symref_cse: turns `Tn <- &sym+a` into a copy of an earlier same-block `Tprior <- &sym+a`.

**Needs.**
9. symref_cse: same symbol, same addend, same pool flags (not lval, not local); no call/asm/VLA between.
10. symref_cse: Tprior is not redefined in place between the two ASSIGNs; the instruction index lies inside the CFG block map.

**Checked by.**
9. cprop.c:361-377, 380-385 (flags: only the LVAL/LOCAL bits through irop_is_local/irop_is_lval; other pool flags are not compared, there are none besides these two).
10. NOTHING for both (same gap as 7, and as 8 for the index).

**Tried.**
- 7, 10: f1.c, h1.c, h2.c, e1.c: promoted local first defined by a LOAD or `&sym` ASSIGN, then redefined by a store through its address (`T <-- x [STORE]` exists in those dumps, 182 and 308 times), then the same load or `&sym` again. Same: earlier passes (store forwarding, ptr_local_fwd) turn the shapes into straight values before ssa:cprop, so no multi-def LOAD or symref TEMP reached the pass.

**Open.**
- The hand-written passes of the file (cprop_imm, copy_param, copy_var_stackoff, store_copy, symref operand cse, var_forward, ...) are not OPT_GEN_SSA and not covered. k2.c lives in out/ as a witness for the known param_home_fwd bug.
- Split 2026-12-03 from the whole-file `OPT_GEN_SSA` card (numbers as there): the judge counted no lines of the macro then, and the generator could not be switched off; now `--func source/opt/ssa/scalar/cprop.c:cprop_symref_cse` and `TCC_DISABLE_PASS=gen:cprop_symref_cse` work, so the "same" verdicts above can be re-judged per generator.

## `ssa_gen_cprop_imm`

- hash: a7d695fe81
- status: draft
- report: asm-input-int64-immediate-loses-high-word.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  For `T <-- #imm [ASSIGN]` (TEMP dest, IMM32/F32 source) it rewrites every instruction use of `T` (src1, src2, MLA accum) into the immediate, with the btype and signedness of the use, turns a copy-`LOAD` use into an `ASSIGN`, and NOPs the `ASSIGN` once no use is left (a phi use keeps it).

**Needs.**  Every condition that must hold for the result to be right, one per line, numbered.

1. The instruction is an `ASSIGN` of a non-lval immediate to a TEMP.
2. `T` has exactly one definition in total (instruction defs, a phi def and an in-place `STORE` all count), so that every use sees `#imm`.
3. The use list is complete: every reader of `T` is a recorded use, because the `ASSIGN` is deleted when the recorded ones are gone (readers outside the operand slots: inline-asm saved values, switch tables, the 4th pool operand).
4. Every use can take a value instead of a register: not a deref (lval), not a stack slot / llocal, not the base or pointer of a store, not a barrel-shifted operand.
5. The consumer takes an immediate in that slot at the use's width: a compare or boolean op needs the other side constant; an inline-asm marker, an indexed access, a call argument, a select arm, a conversion... must be able to load or encode it, including an `INT64` immediate (both words).
6. The immediate means the same value at the use: btype, signedness and extension of the use operand (narrow, 64-bit IMM32 sign/zero extension, float bits) match what the `ASSIGN` produced.
7. The `ASSIGN` is removed only when no use remains, phi uses included.
8. A `LOAD` use that becomes an `ASSIGN` keeps its meaning (width conversion of the copy).
9. An instruction that uses `T` twice is handled in one visit; the second use-list entry must not leave a wrong state behind.

**Checked by.**  For each number: the line that tests it, or the caller that guarantees it (`file.c: function`), or
NOTHING.

1. cprop.c lines 83, 86-90; dispatcher `ssa_gen_cprop_assign_any` (cprop.c:738-739) picks the function by tag IMM32/F32.
2. Line 94 `vi->def_count > 1`. This is the instruction-def count only: ssa.h's `ssa_opt_def_total` (def_count + phi def) is not used. An in-place `STORE` is an instruction def, so ASSIGN + STORE is rejected. A phi def plus this `ASSIGN` as the only instruction def is NOTHING (could not build it: see Tried).
3. use_def.c `ssa_opt_scan_instr_uses` records src1, src2, MLA accum and STORE dests; SLOT3 of LOAD/STORE_INDEXED (scale) and SELECT (cond) hold immediates only. The inline-asm saved values are not recorded; codegen.c:1254 `tcc_ir_asm_inputs_from_ir` rebuilds the operand from the marker (works for 32-bit, see 5).
4. Lines 104 (barrel shift), 111 and 125 and 136 (lval / local / llocal), 141-146 (store dest), 147-148 (a use found in no recognised slot).
5. Lines 113-118 and 127-129 for CMP, BOOL_AND, BOOL_OR only. For every other consumer: NOTHING in this function (the backend must cope). Found wrong for an `ASM_INPUT` marker of an `INT64` immediate: the asm loader writes one register (report above).
6. Lines 169, 176, 183 through `ssa_cprop_imm_for_use` (ssa_opt_helpers.h:90): btype and is_unsigned are taken from the use operand; the value is not touched, so an IMM32 of `INT64` btype is extended by the use's own signedness. Nothing checks that this equals the def's meaning; it held in every program tried.
7. Lines 199-200 (`use_count == 0`; PHI uses stay in `use_count`).
8. Lines 189-192: NOTHING that was run (the branch never executed; see Open).
9. Lines 98-150 and 159-196 (second entry rewrites nothing, `rewrote` stays 0, the entry stays in the list: only a retained `ASSIGN`, not a wrong value).

**Tried.**  For each NOTHING without a report: what was run and did not break it.

- 2 (phi def + this ASSIGN as the only instruction def): read `ssa_rename_block_instrs` (ir/ssa.c:1064-1130): only a `STORE` keeps a name in place, every other def gets a fresh name, so the phi name never meets an `ASSIGN`. Dumps of out/c1.c (narrow vars in a loop), out/i1.c (structs, bitfields, 64-bit): no phi dest with an instruction def that is an ASSIGN. Not built; attacked, not guarded.
- 5, imm as src1/src2 of SUB DIV IMOD SHL SHR SAR UDIV UMOD (b1.c, p1.c: 28 constants incl. INT_MIN, -1, 0x7fffffff, 0xffffffff-like, x 15 inputs): same.
- 5, CMP / TEST_ZERO / BOOL_AND / BOOL_OR / SETIF with the constant on either side (b2.c, s1.c): same.
- 5, LOAD_INDEXED / STORE_INDEXED with an immediate index, scale 1/2/4/8, offsets beyond 4095, negative, LDRD range, byte/half/word/dword/double (g2.c): same.
- 5, MLA accumulator, BFI source: only seen in dumps (h1.c, k1.c): `mla` with an immediate accumulator and `bfi` from an immediate encode correctly; the judge runs of k1 were not made.
- 5, FP: F32 into FADD FSUB FMUL FDIV FCMP FNEG, float stores, calls, `(int)`/`(unsigned)` conversions, soft double conversions, returns (b4.c, h2.c, d1.c, e9.c): same.
- 5/6, 64-bit consumers of an INT64 IMM32 (call args on registers and stack, stores, indexed stores, compares, mul/div/mod, shifts, select, PACK64, signed and unsigned extension) (c3.c, j1.c): same.
- 5/6, narrow values: char/short/bool arguments, returns, locals with out-of-range constants (c2.c, e9.c, q1.c): same.
- 5, SELECT arms that are immediates, big constants, constants reused after the IT block (m1.c, n1.c): same.
- 5, switch on a constant, VLA / alloca size, `goto *p` with a constant index, bswap / clz / ctz / popcount / ffs / parity / rotate of constants (m1.c, r1.c): same.
- 5, inline asm tied inputs that are 8/16/32-bit and float (e9.c): same. 64-bit: hit, reported.
- 8 (LOAD use): never ran. No `T <-- T [LOAD]` with a TEMP source was found in the IR dumps of out/ programs or of 4 groups of tests/tests2 (0*-3*); no program made.
- 3 for the `ASM_INPUT` saved value when the markers are not adjacent: could not make a pass put an instruction between them.

**Open.**  What was not looked at or is not clear; or nothing.

- Weak: the function was exercised well (at most 83 of 98 lines ran in one program), but lines 84, 87-89, 95, 105, 134-138, 143-145, 181-184 and 190-191 never ran: the guards for non-TEMP / non-immediate / unused / multi-def dest (hit only by the dispatcher or never), the MLA accumulator path, the STORE-dest bail-out and the `LOAD -> ASSIGN` conversion. 112 and 115-118 / 126-129 (the returns for a CMP or boolean op with a non-constant other side) ran only in part.
- Condition 2 for a phi def: no program; if some pass can leave a phi dest redefined by an ASSIGN, line 94 lets it through (use `ssa_opt_def_total`).
- Condition 5 for consumers that cannot be tested on the hosts: an immediate base of `LOAD_INDEXED` / `LOAD_POSTINC` (a constant address, not valid on the hosts), `CALL` through a constant, `IJUMP` of a constant.
- The same forward is made by `ssa:const_prop_tmp` (disabling `ssa:cprop` alone leaves the asm miscompile); that function was not reviewed.
- Dispatcher: I64 / F64 tagged immediates are not forwarded by this function (tag test at cprop.c:738); not reviewed whether that is only a missed optimisation.
- Whole function (129 lines) was read; no line range left out.

## `ssa_gen_cprop_copy_var_stackoff`

- hash: 7728582265
- status: draft
- report: cprop-var-stackoff-forwards-narrow-slot-read.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  For `T <-- [V] ASSIGN` (a read of the address-taken local VAR V through its stack slot, T a single-def TEMP) it makes every use of T, all in the same block after the copy, read the vreg V instead and deletes the copy.

**Needs.**
1. The instruction is an ASSIGN whose source is a local, non-llocal, non-symbol STACKOFF lvalue of a VAR vreg, and the dest is a TEMP.
2. Reading V as a register operand gives the value the slot read gave: same btype and signedness, and for a byte or halfword slot the extension of the load is not lost (the slot's upper bytes need not hold it).
3. T has exactly one def and at least one use.
4. Every use of T is an instruction use in the copy's block, after the copy (no phi use, no use in another block).
5. Every use of T is known to the SSA use list and is rewritten by `ssa_opt_replace_all_uses` (src1, src2, MLA accumulator, store dest); a use in another operand slot would be left reading a deleted copy.
6. V's slot keeps its value from the copy to the last use: no def of V before the last use, no call or asm, and no store that can alias an address-taken V (deref, indexed, post-inc, and any other memory writer).
7. "V is address-taken" is decided right: the flag `addrtaken` is not stale-false while a pointer to V is live.
8. No entry into the block between the copy and the last use (a label of `goto *p`, `asm goto`, a switch table) that the CFG does not count as a block start.
9. A use that dereferences T (`*T`) is forwarded to `*V` only when V does not hold a stack address (the 20000605-2 case): the definition that reaches the copy is the one the check examines.
10. A `volatile` V is read as often, and in the same order against other volatile accesses, as before.

**Checked by.**
1. cprop.c 606 (op), 612-625 (tag, lval/local/llocal/sym, VAR, TEMP dest).
2. cprop.c 629-636 for btype (INT32/STRUCT pair allowed) and `is_unsigned`; NOTHING for the narrow slot: no INT8/INT16 test (cprop_copy_param has one at 554-556, this variant none). REPORT: cprop-var-stackoff-forwards-narrow-slot-read.md.
3. cprop.c 640 (`def_count != 1 || use_count == 0`).
4. cprop.c 420-423 in `cprop_copy_uses_after_in_block` (`kind != SSA_USE_INSTR`, other block, `use.idx <= idx`).
5. use_def.c: `ssa_opt_scan_instr_uses` and rewrite.c: `ssa_opt_rewrite_operand` handle the same four places; cprop.c 713 only checks that some use was replaced. The function adds no line of its own.
6. cprop.c 441 (call, asm), 445-452 (STORE with lval dest, STORE_INDEXED, STORE_POSTINC when addrtaken), 459-460 (def of V, `k < max_use_idx` lets the last use redefine V). BLOCK_COPY and other memory-writing ops are not in the list.
7. cprop.c 704-705 reads `src_li->addrtaken`; NOTHING decides that it is current (other passes clear it: const_var_prop.c, addrof_const_fold.c, body_essential.c).
8. cprop.c 422 uses `cfg->instr_to_block`; no line of this function looks at labels. The CFG builder is the guarantee (not read for this card).
9. cprop.c 654-695: the scan walks back in linear order to the first def of V's position and tests only src1 of that def (687-692); a def in another block, or `V <-- V ADD #k` after `V <-- &x`, is not followed.
10. NOTHING.

**Tried.**
- 2: found, report above (n4.c `signed char c = -1; put8(&c,k); switch (c)`, n2.c `short`, m2.c): -O1/-O2/-Os `ldr` for `ldrsb`. An unsigned narrow slot (m3.c, n5.c) agrees: the upper bytes stay zero there.
- 5: no program reached a use outside the four places (BLOCK_COPY dest is lowered to STORE/STORE_INDEXED before SSA for structs under 64 bytes, a larger one is a memcpy call, j1.c): same.
- 6 (alias store, direct redef): o1.c (`*pp = b` between `q = p` and the use), o2.c (`p = b`), k1.c, k2.c, l1.c-l4.c (two reads of p around `p = b`, loop with `p` changed): same. The alias guard line 445 and the redef line 459 ran.
- 7: not attacked (no program found that makes a pass clear `addrtaken` of a V that is still aliased).
- 8: not attacked: T lives across a label only if an earlier pass has merged copies, which is that pass's fault.
- 9: h1.c (loop, `p = &x` after the use), h3.c, h4.c (`p` is `c ? &x : q`), h2.c (`&a[i]`), p1.c, p2.c (`p++` after `p = a`, store to `a[1]` before `*p`): same; the forward and the stack-address bail ran (lines 675-693 ran in p1/p2).
- 10: not attacked: a changed number or order of volatile reads cannot be seen by the judge.
- 1, 3, 4: not attacked separately; a1-c4, f1, i1, j1 showed which source shapes produce the ASSIGN (a pointer var read through `*p`, a `switch` on an address-taken variable); a plain read is a LOAD and never reaches this function.

**Open.**
- Weak coverage of the shapes: only an address-taken pointer var (`indir`, `p->f`, `*p`) and a `switch` operand produce `T <-- V [ASSIGN]` at this stage; other producers (sl_forward, sra, ptr_local_fwd rewrites of an ASSIGN) were not reproduced.
- Lines 666-669 (a STORE or STORE_INDEXED whose dest base is T as the deref use) never ran in my programs: the store-through-T form of a use was not tried (an addrtaken V bails earlier at line 451 in that shape, so it needs a non-addrtaken V).
- The same missing guard is in `ssa_phi_opt` and `ssa:guard_collapse` (they forward the same ASSIGN into CMP); those functions are not reviewed here.
- The CFG builder (condition 8) and the vinfo accuracy (condition 5) were not read.
- Parts of cprop_copy_redef_scan and cprop_copy_uses_after_in_block were read as helpers of this card; the rest of cprop.c was not.

## `ssa_opt_var_forward`

- hash: 82efa75c0a
- status: draft
- report: var-forward-param-written-through-address.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  In the fallback SSA schedule (function has no promotable VAR: computed goto, `asm goto`, `__builtin_setjmp`), rewrites a copy `Ty <- Vn [LOAD|ASSIGN]` of a single-def, non-address-taken VAR into `Ty <- stored_val [ASSIGN]`, where `Vn <- stored_val` is its one def, if the def dominates the use and no call lies between them in instruction order.

**Needs.**
1. Every write to `Vn` is an IR instruction with `Vn` as destination, so def_count == 1 means one write (no write through a static chain, inline asm, ...).
2. `Vn` is not address-taken and not volatile.
3. The def runs before the use on every path (dominance, with the edges of computed goto, `asm goto` and switch tables in the CFG).
4. No call that can write `Vn` (nested function) runs between def and use on any path, also not around a loop back edge.
5. `stored_val` still has the value it had at the def when the use runs, on every path: a PARAM is not address-taken and not stored to; a TEMP is not redefined.
6. `stored_val` has the width and signedness that a read of `Vn` gives (narrow VAR).
7. The use reads the whole slot of `Vn` as a value: not a deref through the pointer in `Vn`, not another offset or width of `Vn`.
8. The rewritten instruction is a plain ASSIGN: a LOAD becomes ASSIGN with src2 cleared; an lvalue `stored_val` is not copied in.
9. The def is a live instruction and the use has a block (CFG built for that index).

**Checked by.**
1. 962-978 count defs with a VAR destination (used at 1231); static-chain writes: NOTHING (no `SET_CHAIN` bail as in `ssa_opt_var_to_param_forward` 1146-1150; `variables_live_intervals[v].addrtaken`, set by nested.c:954 for captured variables, is not read; only `is_volatile` at 1019-1021). Report (second manifestation, not judged: clang rejects nested functions).
2. 991-992 (`&V`), 1007-1015 (LEA), 1017-1021 (volatile), 1233.
3. 1237 (def index below use), 1242-1257 (idom walk); cfg.c: tcc_ir_cfg_build 278-292 (every label a leader once an IJUMP exists) and cfg_build_edges (IJUMP, `asm goto`, switch edges).
4. 1259-1269 look at the instruction index range only: NOTHING for a call that runs between def and use by way of a loop edge but stands after the use (`g1.c` hits with a call writing the PARAM that way). Report.
5. NOTHING beyond 1276 (not an lvalue) and 1279-1280 (not a VAR). A PARAM whose address is taken passes. Report: `j1.c`, `j4.c`, `j5.c`, `g1.c`, `g2.c`, `g3.c`, `f1.c`, `l1.c` all `hit`.
6. NOTHING in this function; the front end puts an explicit UBFX/SBFX before the store of a narrow value (seen in the IR of `k1`-`k3`).
7. NOTHING: 1224-1228 take only the vreg of src1; `bad_use` filled by `var_collect_facts` (995-996) is ignored by this caller, and neither `is_lval` nor an offset of the use is tested.
8. 1272 (def is STORE or ASSIGN), 1276, 1282-1284.
9. 958 (NOP defs are not counted, so def_idx is live), 1221 (use appended after the CFG), 1237.

**Tried.**
- 6: `k1.c`, `k2.c`, `k3.c`: `unsigned char`, `signed char`, `short` parameter of an inlined helper bound from an int `p` (300, 70000, -129) and read in a loop: `same`, 68 of 80 lines ran; the IR has the UBFX/SBFX before the bind.
- 7: `i1.c`: inlined helper `*a` read in a loop through a pointer parameter, the forward fires twice, but the front end reads the pointee through a TEMP copy (`T <- V ASSIGN; T***DEREF***`), so the rewritten use is a pure copy: fine. `c1.c`, `c2.c`: struct locals are split by SRA before this pass, so no use at another offset reached it. Weak: no direct `LOAD V***DEREF***` form ever arrived here, so the ignored `bad_use` is attacked, not guarded.
- 3: `h1.c` (loop closed by `goto *t[1]`, a label entered by computed goto after the def): `same`, the forward did not fire (58 of 80 lines ran). Lines 1251-1252 and 1255 (the not-dominated `continue`) were never reached by any program; `l1.c` (def in an `if`, uses after the join) hit through the PARAM bug, not through dominance.

**Open.**
- Whole function (lines 1188-1299) read. Lines never run by any judged program: 1193, 1222, 1234, 1238, 1251-1252, 1255, 1265, 1268 (the has_call `continue` and the not-dominated `continue`), so those two guards are untested by a program.
- Static-chain variant (condition 1/4): `out/b2.c` is wrong on `x86_64-tcc -O1/-O2/-Os` (`40 20` against `76 26` of gcc and -O0) and right with `TCC_DISABLE_PASS=ssa:var_forward`; the judge cannot give a verdict because clang does not accept nested functions. Described in the report as a second manifestation.
- `ssa_opt_var_to_param_forward` (promoted path) has the same stored_val checks (`v2v_is_safe_value`); `j3.c` (no computed goto) is right on `x86_64-tcc` -O0/-O1/-O2, because the PARAM was copied to a TEMP first. Not judged, since the judge reports `missed` for this function.
- Weak coverage in the corpus: the function forwards in only 1 of 1325 files of tests/ir_tests (812_fuzz_hazard_profile_seed233); the pass fires rarely, so its behaviour on real code is weakly exercised. A TEMP `stored_val` with two defs (ternary arms) was argued safe from dominance, not attacked by a program.
- The bug reproduces only with a fallback-schedule function; the promoted path is not affected in the programs tried.

## `ssa_cprop_load_same_access`

- hash: 0109fcdb4f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 when two LOAD sources name the same access: same btype, same is_complex, for INT8/INT16 the same is_unsigned, for STRUCT the same ctype_idx; the caller (cprop load_redundant, cprop.c:309) has already matched the location.

**Needs.**  none beyond the types (answer "no" is always safe).

**Checked by.** lines 208-213; the location itself is the caller's.

**Tried.**  out/lq2.c (byte and word loads of `p` either side of a store through `q`): same, lines 208-210 ran.

**Open.**  Only the three compared fields are known; whether a LOAD source carries any other width-decoding field (scale/offset bits for a symref source) was not looked at.

## `cprop_copy_uses_after_in_block`

- hash: d89c2d5502
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 and the index of the last use when every use of single-def TEMP `dvi` is an instruction use in block `copy_blk` strictly after `idx`; 0 otherwise.

**Needs.**
1. `dvi->uses` lists every use of the TEMP (otherwise one outside the list is rewritten by `ssa_opt_replace_all_uses`, which walks the same list, or not at all).
2. A use index is an instruction index in the same numbering as `cfg->instr_to_block`.
3. "Same block, after idx" implies "executed after the copy on every path" (no entry into the block between the two).

**Checked by.**
1. `engine/use_def.c: ssa_opt_build_chains`; `ssa_opt_replace_all_uses` reads only this list.
2. `cfg/` CFG builder (instr_to_block); `cprop.c: ssa_gen_cprop_copy_param` rejects `copy_blk < 0`.
3. NOTHING (blocks have one entry by CFG construction; not verified that a label in straight-line code always starts a block).

**Tried.**  (3): out/postinc_param.c, out/v2pf_mix.c (copies followed by stores and other instructions in one block): same; lines 424-428 ran (phi use returns 0 in v2pf_mix).

**Open.**  Lines 421-423 (non-INSTR use kind) ran in no program.

## `cprop_copy_redef_scan`

- hash: 08f0189bf8
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05; refreshed 2026-12-18
- kind: fact

**Says.**  Returns 1 when nothing in (idx, max_use_idx] invalidates forwarding `src_vr`: no call/asm barrier, for an address-taken src no store at all, no defining instruction of `src_vr` before the last use.

**Needs.**
1. Every op that may change memory or registers the value depends on is a barrier (`ssa_op_is_call_barrier`, `ssa_op_is_asm_operand`).
2. Every op that names `src_vr` as a plain dest defines it (`dest_defines`).
3. When src is address-taken, every store through a pointer is caught (STORE / STORE_INDEXED / STORE_POSTINC, lval dest).
4. A redef at `k == max_use_idx` is harmless because that instruction reads before it writes.
5. `src_addrtaken` is right at this point of the pipeline.

**Checked by.**
1. line 441; list of ops in `ssa_opt_helpers.h`.
2. lines 453-460.
3. lines 445-451.
4. NOTHING.
5. `cprop.c: ssa_gen_cprop_copy_param` / `ssa_gen_cprop_copy_var_stackoff` (`tcc_ir_vreg_live_interval()->addrtaken`).

**Tried.**  (4): `int t = p; p = t + 1; return t;` cannot put the redef and the last use on one instruction (the ADD is a separate instruction), read from the IR, no program; out/postinc_param.c, out/postinc_var.c: `*p++ = 1` is lowered to ASSIGN + ADD, the Add redefines P0 and is caught: same. Lines 442, 446-451 (barrier and aliasing store inside the range) ran in no program; `STORE_POSTINC` is not produced by the C front end here.

**Open.**  `cprop_params_scan` skips `STORE_POSTINC` as "through the value" while this scan treats it as through too, but the instruction also updates its base; if any generator emits STORE_POSTINC with a PARAM/VAR base between copy and use, the updated base is forwarded. Not reachable from the programs tried.

## `cprop_params_scan`

- hash: cbf6260bf2
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Fills the static table `cprop_param_written[pos]` for every PARAM an instruction defines (or all of it on inline asm), which `cprop_param_constant` then reads.

**Needs.**
1. Every write to a PARAM is an instruction with a VAR/PARAM-typed dest (asm: all flagged).
2. A write through `&param` is not needed here: caught by the addrtaken test in `cprop_param_constant`.
3. PARAM positions compared against `parameters_count` (positions beyond it are simply refused).
4. The table is valid for the whole `ssa_opt_run_gens` run (cprop only NOPs copies, adds no writes).

**Checked by.**
1. lines 486-496.
2. `cprop.c: cprop_param_constant` line 511.
3. line 495 and `cprop_param_constant` line 507.
4. `cprop.c: ssa_opt_cprop` (scan at 895, gens at 896, free at 898).

**Tried.**  out/paramaddr_v2pf.c (`*q = 5` with `q = &p`, read of the copy in another block): same, `cprop_param_constant` line 509 refused. out/chain_param.c (tcc nested function assigns the parent's parameter; the parent copies it to a VAR first): same, not forwarded.

**Open.**  Lines 483-484 (inline asm marks every PARAM written) ran in no program. A nested function writing a PARAM that stays a PARAM (not copied to a VAR) was not reached.

## `cprop_param_constant`

- hash: 3c15d2956f
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 when `src_vr` is a PARAM inside the table that no instruction wrote and whose address is not taken: its value is the arrival value everywhere, so a copy of it may be forwarded across blocks and calls.

**Needs.**
1. Type is PARAM and position is inside `cprop_param_written`.
2. No instruction defines it (table).
3. Address not taken (`li->addrtaken`), so no store through a pointer or callee can write it.
4. The value cannot change on a second return of a returns-twice call: it is restored with the registers, or the write would be an instruction def.
5. No static-chain write (a nested function assigning the parent's PARAM shows no def here).

**Checked by.**
1. line 507.
2. line 507-508; `cprop.c: cprop_params_scan`.
3. line 511.
4. NOTHING.
5. NOTHING (cprop.c: ssa_opt_var_to_param_forward has the SET_CHAIN bail at 1148, this path has none).

**Tried.**  out/chain_param.c (nested function writes the parameter, copy's use in another block): the parameter is first copied into a VAR (`V0 <-- P0`), so the copy is VAR-sourced and this function returns 0 at line 507: same. out/paramaddr_v2pf.c: address-taken guard refused at 511: same.

**Open.**  (4)/(5): a program where the forwarded source is still the PARAM and a nested function writes it was not found; the nested-function check of var_to_param_forward is not shared here.

## `ssa_gen_cprop_assign_any`

- hash: 576b57bbbc
- status: draft
- report: cprop-var-stackoff-forwards-narrow-slot-read.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Chain dispatcher for ASSIGN: TEMP source to the DSL assign generator, other VREG to `ssa_gen_cprop_copy_param`, STACKOFF to `ssa_gen_cprop_copy_var_stackoff`, SYMREF to symref CSE, immediate to `ssa_gen_cprop_imm`, anything else refused.

**Needs.**  Only that each leaf re-checks its own preconditions (the dispatcher checks none).

**Checked by.**  each leaf: `cprop.c: ssa_gen_cprop_copy_param` (530-556), `ssa_gen_cprop_copy_var_stackoff` (612-637), `ssa_gen_cprop_imm` (86-95).

**Tried.**  none needed beyond the leaves' programs (out/v2pf_mix.c, out/postinc_var.c): same.

**Open.**  Lines 735-740 (STACKOFF, SYMREF, immediate sources) ran in no program of this group; the open report covers the STACKOFF leaf.

## `ssa_gen_cprop_load_any`

- hash: f9c44e588d
- status: draft
- report: cprop-load-redundant-over-store-through-param-address.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  LOAD dispatcher: a value read of a PARAM/VAR register goes to `ssa_gen_cprop_copy_param` first; if that refuses, or the source is a deref/slot, the LOAD goes to the DSL redundant-load generator.

**Needs.**  Only that the two leaves are safe on their own; the dispatcher's own test (`!is_lval && !is_local && !is_llocal`, PARAM or VAR type) only chooses.

**Checked by.**  `cprop.c: ssa_gen_cprop_copy_param` (530-556 incl. the narrow-LOAD refusal); the redundant-load generator for the rest.

**Tried.**  out/lq1.c (`a = *p; *q = 5; b = *p` with `q == p`): same, the two loads are not joined over a store. out/paramaddr_v2pf.c, out/lq2.c: same.

**Open.**  The open report is in the redundant-load generator reached from here; its path was not reproduced again.

## `ssa_gen_cprop_store_copy`

- hash: 1a0b6aee9e
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.**  For `STORE TEMP <- TEMP` (the spelling ssa_rename gives an inlined `V3 <- V2`) with one def on each side and no phi use, replaces every use of dest by src and leaves the STORE for NOP; returns 1, else 0.

**Needs.**
1. Both operands are register TEMPs, not deref/slot (`is_lval`, is_local, is_llocal all clear).
2. Same width: btype and 64-bit-ness equal (the copy carries no truncation/extension).
3. Each of dest and src has exactly one definition, so src has the same value at every use of dest.
4. dest has no phi use (lost copy at the phi).
5. No use of dest needs its identity (barrel-shift src2): `ssa_opt_replace_all_uses` refuses.
6. `is_unsigned` need not match: a copy preserves bits and each use extends by its own flag.

**Checked by.**
1. lines 775-777.
2. line 779.
3. lines 782, 786.
4. lines 788-790.
5. `engine/rewrite.c: ssa_opt_replace_all_uses` (`ssa_opt_can_replace_all_uses`).
6. NOTHING.

**Tried.**  out/store_copy2.c (tests/539 shape: `twice`, `narrow_sum`, `chain` with inlined `cast8`/`low8`/`low16s`): same; in that IR the copies came out as `T3 <-- T2 [ASSIGN]`, so lines 777-791 did not run. No program of the group produced the STORE spelling; the function's rewrite was not exercised.

**Open.**  (6) untested: an INT8/INT16 pair with different `is_unsigned` in the STORE spelling. Whether the front end emits `STORE TEMP <- TEMP` on this target at all was not settled (test 539 is in the x86_64 baseline).

## `ssa_opt_symref_operand_cse_rewrite_one`

- hash: de36e38c26
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Rewrites a deref symref operand `*&sym` to `*Tn` when an earlier ASSIGN `Tn = &sym` (same symbol and addend, no call barrier between, same block) exists; records the new use; returns 1.

**Needs.**
1. Operand is a lval symref of a non-local, non-llocal symbol.
2. The candidate is an ASSIGN of the same symbol+addend as a value, into a TEMP that is still live (single def in SSA, no call between).
3. The rewritten operand keeps everything codegen reads for the access: btype, `is_unsigned`, `is_complex`, STRUCT `ctype_idx`.
4. The new use is recorded in the TEMP's use list (or the TEMP has no vinfo and codegen does not rely on the list).
5. The address stays valid across whatever is between (global/static object).

**Checked by.**
1. lines 808-811.
2. lines 821-838.
3. line 844 keeps btype only; `is_unsigned`, `is_complex`, `ctype_idx`: NOTHING (cleared by line 841).
4. lines 848-850.
5. lines 810 (local refused); asm is not a barrier here but cannot move a global.

**Tried.**  (3) out/symref_unsigned.c: HIT. `unsigned char` load through `g` after `T = &g` becomes a sign-extending load: hosts and tcc -O0 print 198, tcc -O1/-O2/-Os print -58. Filed as symref-cse-drops-unsigned.md. out/symref_struct.c (word loads of a struct via `&s`): same, STRUCT is loaded word-wise here.

**Open.**  `is_complex` and STRUCT `ctype_idx` paths: complex assignment goes through calls in this IR, no operand reached the rewrite with them set (out/symref_cplx.c was not a valid program).

## `ssa_opt_symref_operand_cse`

- hash: 4920943f63
- status: draft
- report: symref-cse-drops-unsigned.md
- by: GLM-5.4 (low), 2026-12-05
- kind: rewrites

**Says.**  For every non-NOP instruction with a CFG block, offers src1 and then src2 to `ssa_opt_symref_operand_cse_rewrite_one` and stores the rewritten operand back; returns the number of rewrites.

**Needs.**
1. Instructions without a block map are skipped.
2. Only src1/src2 are offered, and only slots the op has.
3. Each rewrite is correct (the leaf's needs).

**Checked by.**
1. lines 868-872.
2. lines 875, 887.
3. `cprop.c: ssa_opt_symref_operand_cse_rewrite_one` — fails on the unsigned flag (see that section).

**Tried.**  out/symref_unsigned.c (hit, attributed to the leaf), out/symref_struct.c, out/v2pf_mix.c: lines 878-886 ran.

**Open.**  Lines 861 (no CFG), 869 (index beyond `num_instrs`) ran in no program.

## `ssa_opt_cprop`

- hash: e5c98dd240
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  One run of the pass: build the PARAM-written table, run the ASSIGN/STORE/LOAD generators over every instruction, free the table, then the symref operand CSE; returns the sum of changes.

**Needs.**  The table is alive for exactly the generator run and freed after, also when a generator returns early (no early return in `ssa_opt_run_gens`).

**Checked by.**  lines 895-899; `engine/driver.c: ssa_opt_run_gens` (plain loop).

**Tried.**  out/symref_unsigned.c, out/v2pf_mix.c: lines 895-901 ran.

**Open.**  nothing.

## `v2v_dominates`

- hash: d966a87fee
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 when `def_blk` is `use_blk` or an ancestor of it in the idom tree (walks idoms, stops on self-idom); "no" is always safe.

**Needs.**  none beyond the types.

**Checked by.**  lines 913-924.

**Tried.**  not reached: no program made `v2pf_forward_one` call it (the function did not run).

**Open.**  `use_blk` from `cfg->instr_to_block[j]` may be -1 for an appended instruction; the caller (`v2pf_forward_one` line 1061) passes it unchecked, `blocks[-1]` would be read. Not reached.

## `v2v_is_safe_value`

- hash: cac814575c
- status: draft
- report: var-forward-param-written-through-address.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Returns 1 when `stored_val` may replace several reads of a VAR: not a deref, not llocal, not the address of a local (`Addr[StackLoc]`).

**Needs.**
1. Not a deref operand (would duplicate the load).
2. Not a local stack address (SCCP stack-load aliasing).
3. The value does not change between the def and any use: a PARAM stored value is not address-taken/written through a pointer; a SYMREF value is not volatile (each forwarded use is one more access).

**Checked by.**
1. line 930.
2. line 933.
3. NOTHING here; `cprop.c: var_collect_facts` marks volatile VARs, not volatile globals or address-taken PARAMs; `v2pf_forward_one` checks only TEMP sources.

**Tried.**  out/paramaddr_v2pf.c (`int v = p; if (c) *q = 5` with `q = &p`): the def came out as `V0 <-- P0 [LOAD]` or the copy was refused earlier: same. Not reached through this function.

**Open.**  The open report names `ssa_opt_var_forward`; `v2pf_forward_one` shares the predicate and has the same gap for an address-taken PARAM or a volatile global as stored value. No program reached it (see next section).

## `ssa_opt_var_to_param_forward`

- hash: 8a5a27709b
- status: draft
- report: var-forward-param-written-through-address.md
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  For every VAR with exactly one def, not address-taken and without a bad use, forwards the stored value into its dominated value uses (`v2pf_forward_one`) and NOPs the def; refuses the whole function if it sets up a static chain.

**Needs.**
1. Functions with a static chain are refused (a nested function may write the VAR).
2. `def_count == 1` and `def_instr` is that def.
3. The VAR is not address-taken (incl. volatile) and has no deref use.
4. `var_collect_facts` sees every def and every `&V`.
5. `v2pf_forward_one` is sound (def dominates each use, barrier for TEMP values, width kept on STORE_INDEXED).

**Checked by.**
1. lines 1146-1150.
2. line 1167.
3. line 1169.
4. `cprop.c: var_collect_facts` (950-1025).
5. `cprop.c: v2pf_forward_one` (1026-1131), `v2v_dominates`, `v2v_is_safe_value`.

**Tried.**  out/v2pf_mix.c (immediate, global, TEMP, long long, double, narrow char and indexed stores), out/symref_struct.c, out/store_copy2.c, out/v2pf_cov.c (computed goto keeps VARs): same; lines 1172-1173 ran but no VAR had a STORE/ASSIGN def accepted, so `v2v_dominates`, `v2v_is_safe_value` and the forward body did not run.

**Open.**  On this target the def of a scalar local is almost always promoted or spelled `V <-- x [LOAD]/flat op`, which `v2pf_forward_one` refuses (lines 1032-1033); the STORE/ASSIGN spelling reached by tests 539/609 (inlining) was not reproduced, so the forwarding body is untested by this group.

## `ssa_opt_const_prop_tmp`

- hash: e8c2d7a30a
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-05
- kind: fact

**Says.**  Runs the flat block-local constant propagator on the SSA IR and, if it changed anything, rebuilds the use chains and prunes phi operands of blocks the branch folding made unreachable; returns the change count.

**Needs.**  The rebuild follows any change (branch folds invalidate CFG/phi facts); the pruning is the contract of `ssa_opt_prune_unreachable_phis`.

**Checked by.**  lines 1312-1314; `cfg/branch.c: ssa_opt_prune_unreachable_phis`.

**Tried.**  out/v2pf_mix.c: lines 1311-1314 ran, same.

**Open.**  The core (`opt/flat/scalar/const_prop_tmp.c`) is outside the group.

## `ssa_gen_cprop_copy_param`

- hash: 6d3bb28fd2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  For `T <- P|V` (ASSIGN or LOAD, single-def TEMP T) it replaces every use of T with the PARAM/VAR and nops the copy, either when all uses follow in the same block with no redefinition, or when the source is a never-written, not address-taken PARAM.

**Needs.**
1. The copy converts nothing (same width, signedness, no lost sub-word extension).
2. The instruction at idx is the only def of T, and it defines T (it is not a store through T).
3. T has no phi use when the source is forwarded.
4. Same-block path: no instruction writes the source vreg between the copy and the last read of it.
5. Same-block path: no call or asm lies in that range.
6. Same-block path, address-taken source: no memory write of any opcode lies in that range.
7. A call argument (FUNCPARAMVAL use) is still unchanged at the CALL, where the argument is actually placed.
8. No instruction updates the source as a side operand (LOAD_POSTINC / STORE_POSTINC pointer).
9. Whole-function path: the PARAM is written nowhere, including through its address, by asm or by a nested function.
10. Whole-function path: the copy dominates every use.
11. A rewritten use keeps its meaning (deref stays a deref, fused barrel shift keeps its vreg).

**Checked by.**
1. 547-548, 554-555
2. Single def: 558. Not a store through T (`dest.is_lval`): NOTHING.
3. 420-421 (same block), 579-581 (whole function)
4. 459
5. 441
6. 445-450, STORE, STORE_INDEXED and STORE_POSTINC only. BLOCK_COPY, or another op with an lval dest: NOTHING (the barrier mask at ssa_opt_helpers.h:28 drops MEM_WRITE).
7. NOTHING (the scan ends at max_use_idx, 437)
8. NOTHING (457 and cprop_params_scan:489 treat STORE_POSTINC as no def; a LOAD_POSTINC source is not looked at)
9. 507-511 and cprop_params_scan (`cprop.c`). For a nested function's write, `addrtaken`: the IR dump of `out/nn.c` kept the copy.
10. SSA form of T (single def, 558)
11. `rewrite.c`: ssa_opt_replace_all_uses / ssa_opt_can_replace_all_uses

**Tried.**
- 2: no ASSIGN with an lval TEMP dest was seen in the dumps read; no program was built for it.
- 6: `out/m.c` (memcpy/memset into an address-taken long long, int and double, struct copy): same. `out/s.c` (strcpy through the address): dump has no BLOCK_COPY; judged unclean (overflow in my program), not re-run. strcpy_prepare in `str_strcpy.c` wants a stack-offset destination.
- 7: `out/a.c` was rejected as unsequenced. A valid C program seems to need an unspecified evaluation order; nothing was judged.
- 8: `out/b.c` g5 (`t = p++` loop): same. A grep for `op = TCCIR_OP_*_POSTINC` under `source/` found no creator; other creation forms were not searched.
- Other conditions, attacked: `out/c.c`, `out/k.c`, `out/g.c`, `out/v.c` (loops, narrow and 64-bit params, asm output and asm goto, varargs, setjmp): same.

**Open.**
- `out/b.c` and `out/b4.c` are hits, but the wrong rewrite is in cprop_load_redundant (open report cprop-load-redundant-over-store-through-param-address.md).
- Nested functions cannot be judged (clang rejects them): only the dump was read.
- Lines 581 and 588 never ran in the judged programs (phi use, nothing replaced).

## `v2pf_forward_one`

- hash: ef4603afb6
- status: draft
- report: var-to-param-forward-param-written-through-address.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: rewrites

**Says.**  Replaces the value reads of a single-def VAR with the source of its STORE/ASSIGN definition and NOPs that definition.

**Needs.**
1. The def writes the whole of V as a value (not through V's pointer).
2. The source is a value, not a memory read or a stack address.
3. The source has the same value at every use as at the def: no redefinition and no store to its home, on any path.
4. The source survives calls, asm and setjmp between def and use, including through back edges.
5. Every read of V is rewritten (also reads at a lower index than the def), since the def is NOPed.
6. Every read is dominated by the def.
7. The value forwarded has V's width, signedness and type at each use (the def's truncation is not lost).
8. A use with a barrel shift does not receive the new value.
9. V is not volatile, not address-taken, and not read through a static chain.
10. A write-back of V (LOAD_POSTINC base) counts as a def.
11. STORE_INDEXED keeps its access width.

**Checked by.**
1. 1032; `cprop.c: var_collect_facts` (bad_use)
2. 1036, 1046
3. NOTHING (report; 1040 excludes only a VAR source)
4. 1071-1076, only over the linear range def..last use
5. NOTHING (the scan starts at def_idx + 1)
6. 1061, for the reads after def_idx only
7. NOTHING (1075 and `tcc_ir_set_src1` cover STORE_INDEXED/POSTINC only)
8. 1060
9. `cprop.c: var_collect_facts`, `ssa_opt_var_to_param_forward` (1146-1150, 1169)
10. NOTHING
11. 1095-1096

**Tried.**
- 3, direct write to a PARAM source (a.c, e.g. `v = p; p++`): the function never ran; `float v = p` is a LOAD def. m.c ran it with inlined returns: same.
- 3, write through `&p` in an inlined helper, or through a global pointer set to `&p` (k.c, i.c): hit, the report.
- 5: goto layouts with a read above the def (b.c): never ran.
- 7: narrow locals and inlined narrow params/returns (b.c, c.c, l.c): never ran, the front end converts before the def. j.c (double, struct, float): same.
- 4: loops with writes through `&p` (n.c): same, probably because the soft-float calls trip the barrier.
- 10: not tried.

**Open.**  Weak coverage: most programs never reached the function, because ssa:dom_def promotes most single-def VARs. What
reached it was mainly `float`/`double`/struct bindings of inlined parameters. Needs 5, 7 and 10 are attacked or untried, not
guarded. Setjmp and computed-goto functions were not tried.
