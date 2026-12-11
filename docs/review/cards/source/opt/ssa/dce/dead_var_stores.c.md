# source/opt/ssa/dce/dead_var_stores.c

## `dce_dead_var_stores`

- hash: c00539e160
- status: draft
- report: none
- by: GLM-5.4 (low), 2026-12-03
- kind: rewrites

**Says.**  NOPs every STORE into a frame VAR (TCCIR_VREG_TYPE_VAR) that is never read and whose address never escapes, any other effect-free instruction with such a VAR as dest, and the `LEA/ASSIGN T = &x` whose temp T is used only as the destination of stores (those stores included).

**Needs.**
1. The function has no nested function reading its VARs through the static chain (otherwise a VAR read invisibly is taken for unread).
2. Every read of a VAR is seen: all operand slots (src1, src2, accum of every op that has a third operand, a STORE/STORE_INDEXED dest that is read as a pointer, condition operands of SELECT-like ops).
3. Every escape of a VAR's address is seen: an address-form operand (local && !is_lval) of any op, not only LEA.
4. An escape is "safe" only if the temp that receives the address is really only written through: all its uses (every kind, including phi and non-STORE uses) are STORE/STORE_INDEXED with that temp as dest, and the temp has no other definition that carries another address.
5. A VAR written through such a write-only temp is never read by any other route (otherwise its direct stores would still be superfluous, but the stores through the temp must stay).
6. A volatile access is never removed: the VAR's is_volatile bit is found for every VAR (the interval table covers all VARs), and the store instruction's own volatile flag is honoured, for the direct stores and for the stores through the temp.
7. Only STORE is removed as a store; every other op with a dead VAR as dest is removed only if it has no side effect (calls, asm, VLA, setjmp, flags, pointer update); the op must not read its dest.
8. STORE to a dead VAR with is_lval && !is_local (the pointer VAR is read, not written) is kept; STORE_INDEXED with a VAR as base is kept.
9. Use lists (ssa_opt_vinfo) are complete and current when consulted: an operand used but not in the list is an unseen read or escape; a NOP'd instruction's uses are skipped consistently.
10. What is deleted does not feed a later pass with stale facts: after NOPs the use lists of the sources are updated (ssa_opt_nop_instr), and the temp's remaining dead code is cleaned by dce_temp_worklist in the caller.
11. Instructions reached only by computed goto / asm goto count like any other (the scan is linear, no CFG).

**Checked by.**
1. line 51-55 (SET_CHAIN / INIT_CHAIN_SLOT present anywhere) — but an already NOP'd chain op (line 67 is not skipped there; op is read raw, fine) — and no check for a nested function whose chain ops were all removed by inlining before this pass: NOTHING for that case. Tried: out/b2_nested.c (bailed at line 54: chain ops present, pass never ran).
2. src1/src2: line 70-99. MLA accum: line 102-109. STORE/STORE_INDEXED dest read as pointer: line 113-120. LOAD/ASSIGN/FUNCPARAMVAL src: 138-153 (redundant with 70-99). SELECT condition (pool[+3]), SMLABB/SMLAT*/FMA/FMS/FNMS accum, UMAAL addends: NOTHING. Tried: out/b1_select.c, out/b4_select.c (SELECT with a VAR condition), out/b4_accum.c (MLA, 64-bit multiply-add, float FMA, UMAAL shape with an address-taken accumulator): all same.
3. line 84-95 for every op with src1/src2; line 123-135 for LEA. Ops with an address-form operand in the dest slot (BLOCK_COPY dest, SETJMP's save-area operand): NOTHING; those ops keep the VAR alive only because they have side effects and the VAR is then "unused", which is right only if they write it. Not tried.
4. var_addr_is_write_only (18-38): phi and any non-STORE use refuse; uses with dest != temp refuse. "No other definition of the temp": NOTHING. Tried: out/b2_merge.c, out/b2_merge2.c, out/b3_f1..f5.c (`p = c ? &x : &g`, `if/else`, `goto`, `for`, `switch`): same for all but b3_f3, whose hit is another pass (below).
5. by construction of 4 (a read through any temp makes the temp not write-only, so x becomes addrtaken). Nothing to check beyond 4.
6. line 61-63 (is_volatile, capped by variables_live_intervals_size) and line 176 (dce_instr_reads_volatile on the store) for direct stores; line 211-216 for the stores through the temp. Tried: out/b1_addr.c g()/h() (volatile local, store through `(volatile int *)&x`): same.
7. line 167 (ssa_opt_has_side_effects). The exclusion of LOAD_POSTINC from side effects (engine/rewrite.c:19) would delete the pointer update of a dead load: not reachable, LOAD_POSTINC is created only in ir/regalloc_post.c:1853, after this pass. Checked by reading.
8. line 113-120: STORE_INDEXED dest VAR always "used"; STORE with dest is_lval && !is_local "used". Tried: out/b4_select.c k()/m() (pointer VAR written through `int **pp`, then read as an indexed base): same.
9. NOTHING beyond the use of the list: ssa_opt_vinfo use lists are built elsewhere. Tried through 4 and 8.
10. ssa_opt_nop_instr (engine/rewrite.c:22) removes the use; caller dce.c:34-36 runs dce_temp_worklist after a change. Checked by reading.
11. the loops at 65, 157, 183 scan all instructions: nothing depends on the CFG. Checked by reading.

**Tried.**
- out/b1_postinc.c, b1_select.c, b1_accum.c: "missed" (7 lines: no VAR left when the pass runs, everything promoted); out/b2_nested.c: missed (chain ops).
- out/b1_addr.c, b2_merge.c, b4_accum.c, b4_select.c, b3_f1, f2, f4, f5: same, 55-116 of 151 lines ran; the third loop (183-228) ran in b2_merge/b3 only.
- out/b2_misc.c: unclean (my setjmp test changes a non-volatile local between setjmp and longjmp; the hosts disagree): not a compiler bug, dropped.
- out/b3_f3.c: hit at -O2/-Os, fault not in this function: `T3 <-- T4` (phi copy of a pointer diamond in a loop) is NOP'd after regalloc in the backend's jump-threading window (tcc_ir_opt_post_ra_forward_diamond, if_convert.c:832); report: post-ra-forward-diamond-drops-live-pointer-copy.md in this directory. Found while attacking need 4; this pass leaves the IR right.
- TCC_DISABLE_PASS has no effect in this build (dump identical with ssa:sccp / ssa:licm disabled), so no pass could be switched off to bisect.

**Open.**
- Need 1 for a nested function whose chain ops were all NOP'd before this pass (inlined callee): not reached, the bail at line 54 fired every time.
- Needs 2 (SELECT condition, SMLA*/FMA accum) only tried, the IR dump does not show whether those ops ever carry a VAR in the extra operand at this point of the pipeline.
- Need 4, "no other definition of the temp": at this point of the pipeline pointers to locals sit in VARs, so a shared temp was never produced; not attacked successfully.
- The third loop (dead address of a never-read local) ran only in a handful of shapes; a weak point is the write-only test trusting the use list of a temp with several LEA definitions.
