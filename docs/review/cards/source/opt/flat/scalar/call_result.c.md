# source/opt/flat/scalar/call_result.c

## `dead_call_result`

- hash: 1c1af7b08e
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Three FUNCCALLVAL rewrites of the flat pipeline (source/opt/flat/scalar/call_result.c, table call_result_gens): dead_call_result turns a call whose result nothing uses into FUNCCALLVOID; dead_sret_call (as callval and callvoid) deletes a call to a pure_via_sret callee whose stack buffer nothing can read afterwards; fold_call_result_store makes a call whose result goes call -> stack temp -> LOAD -> STORE *p write straight into *p.

**Needs.**
1. dead_call_result: the dest vreg has no use anywhere in the function (a store through it, an lval dest and an MLA accumulator count as uses); a PARAM dest is never treated as dead.
2. dead_call_result, stack temp dest (vreg -2..-9, not in the DU table): no later instruction names it, accumulator slot included.
8. The DU snapshot (use counts) built once per run is not stale for the rewrites done earlier in the same run.

**Checked by.**
1. call_result.c:91 (ir_opt_du_uses); du_chains.c ir_opt_du_build_mode counts lval dest as a use and the MLA accumulator; call_result.c:87 for PARAM.
2. call_result.c:95-111 (scan of all later operands plus the accumulator).
8. NOTHING: run_gens.c builds DU once before the loop; the rewrites only remove uses, so it is conservative in this table (reasoned, not tested).

**Tried.**
- dead_call_result shapes with used/unused results, loops, goto, asm input, 64-bit and double results, MLA accumulator (out/a2.c, c2.c): same.

**Open.**
- Weak: the code hardly ran. DIR/judge shows "0 of 0 lines" for this macro, and TCC_DISABLE_PASS does not name these generators (it is checked only for passes and groups, pipeline_run.c:192/217), so I could not show by a diff that any of the three rewrites acted. An unused struct-return call `mk(x);` stayed a call at -O1 and -O2 (its FUNCCALLVAL dest is the none vreg, so dead_sret_callval returns at line 130): a missed optimisation, not a miscompile.
- Not reviewed: ipa/pure_via_sret.c (the purity proof), sret_nrvo.c tcc_ir_sret_dealias, the other OPT_GEN_FLAT passes in the code.md callers list (pair_reorder, disp, indexed_chain, symaddr_*), which are not part of call_result.c.
- No known bug from docs/bugs hit.
- Split 2026-12-03 from the whole-file `OPT_GEN_FLAT` card (numbers as there): the judge counted no lines of the macro then, and the generator could not be switched off; now `--func source/opt/flat/scalar/call_result.c:dead_call_result` and `TCC_DISABLE_PASS=gen:dead_call_result` work, so the "same" verdicts above can be re-judged per generator.

## `dead_sret_call`

- hash: 0a6e955a6f
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Three FUNCCALLVAL rewrites of the flat pipeline (source/opt/flat/scalar/call_result.c, table call_result_gens): dead_call_result turns a call whose result nothing uses into FUNCCALLVOID; dead_sret_call (as callval and callvoid) deletes a call to a pure_via_sret callee whose stack buffer nothing can read afterwards; fold_call_result_store makes a call whose result goes call -> stack temp -> LOAD -> STORE *p write straight into *p.

**Needs.**
3. dead_sret_call: the callee is really pure (flag set only by the analysis, never for a weak or redefined function); the buffer size is the size the caller really passed.
4. dead_sret_call: no instruction that can run after the call (the whole loop around it, everything when a computed goto, switch table or asm goto is present) touches the buffer bytes.
5. dead_sret_call: no pointer to the buffer escaped (stored to memory, copied to a vreg used before the call only) so the bytes cannot be read after the call through memory.
8. The DU snapshot (use counts) built once per run is not stale for the rewrites done earlier in the same run.

**Checked by.**
3. call_result.c:139 (pure_via_sret flag; analysis ipa/pure_via_sret.c not reviewed, weak excluded there). Buffer size: NOTHING (line 154-159 takes it from the callee's declared return type).
4. call_result.c:164-177 with call_result_region_start (45-68): loop head found by fixpoint, IJUMP / SWITCH_TABLE / MAY_BRANCH give 0.
5. call_result.c:179-206 follows only vreg copies of the address whose def is before the loop head and whose use is inside the region; a pointer stored to memory before the call and read after is NOT tracked here. The caller side guarantee is sret_nrvo.c tcc_ir_sret_dealias (comment says an escaped destination gets a fresh temp copied out): not verified.
8. NOTHING: run_gens.c builds DU once before the loop; the rewrites only remove uses, so it is conservative in this table (reasoned, not tested).

**Tried.**
- 3 narrow call results (signed char, unsigned char, short) stored through int/long pointers (out/a1.c): same, but the fold never fired: no IR in any program or in 120 tests/ir_tests files has a call with a stack-slot dest, the frontend always gives FUNCCALLVAL a temp vreg dest (call.c:3367). Needs 6 and 7 and the TEMP_LOCAL branch of Need 2 are attacked, not guarded, and look unreachable from C today.
- escaped sret buffer through a global pointer (out/a3.c, b1.c, b2.c): same, the buffer is dealiased by nrvo to a temp copied out, so the call is never dead; needs 5 not reached.
- loop-carried sret reads, do-while, goto loop, switch, pointer read in the loop test (out/a4.c, c1.c, d1.c): same (the known fixed shape of tests/ir_tests/bug_dead_sret_call_loop_carried.c is not a new bug).

**Open.**
- Weak: the code hardly ran. DIR/judge shows "0 of 0 lines" for this macro, and TCC_DISABLE_PASS does not name these generators (it is checked only for passes and groups, pipeline_run.c:192/217), so I could not show by a diff that any of the three rewrites acted. An unused struct-return call `mk(x);` stayed a call at -O1 and -O2 (its FUNCCALLVAL dest is the none vreg, so dead_sret_callval returns at line 130): a missed optimisation, not a miscompile.
- Not reviewed: ipa/pure_via_sret.c (the purity proof), sret_nrvo.c tcc_ir_sret_dealias, the other OPT_GEN_FLAT passes in the code.md callers list (pair_reorder, disp, indexed_chain, symaddr_*), which are not part of call_result.c.
- No known bug from docs/bugs hit.
- Split 2026-12-03 from the whole-file `OPT_GEN_FLAT` card (numbers as there): the judge counted no lines of the macro then, and the generator could not be switched off; now `--func source/opt/flat/scalar/call_result.c:dead_sret_call` and `TCC_DISABLE_PASS=gen:dead_sret_call` work, so the "same" verdicts above can be re-judged per generator.

## `fold_call_result_store`

- hash: c5d3cd51b7
- status: draft
- report: none
- by: claude-sonnet-5-5, 2026-12-03
- kind: rewrites

**Says.**  Three FUNCCALLVAL rewrites of the flat pipeline (source/opt/flat/scalar/call_result.c, table call_result_gens): dead_call_result turns a call whose result nothing uses into FUNCCALLVOID; dead_sret_call (as callval and callvoid) deletes a call to a pure_via_sret callee whose stack buffer nothing can read afterwards; fold_call_result_store makes a call whose result goes call -> stack temp -> LOAD -> STORE *p write straight into *p.

**Needs.**
6. fold_call_result_store: the call result is used once, by a LOAD of the same width and the same extension that the call delivers (a narrow return leaves r0's upper bits unspecified), and that load's value only by one STORE.
7. fold_call_result_store: the store's address vreg has the same value at the call as at the store (no redefinition between them), and nothing between them reads or writes *store address.
8. The DU snapshot (use counts) built once per run is not stale for the rewrites done earlier in the same run.

**Checked by.**
6. NOTHING for width and extension: line 253 compares only irop_is_64bit; use-once is checked by 232-262 and 266-287.
7. NOTHING: avail_at_call (299-330) only finds the first definition of the store address vreg and takes any k < i as proof; no check for a redefinition or a memory write between the call and the store.
8. NOTHING: run_gens.c builds DU once before the loop; the rewrites only remove uses, so it is conservative in this table (reasoned, not tested).

**Tried.**
- nothing for this generator alone

**Open.**
- Weak: the code hardly ran. DIR/judge shows "0 of 0 lines" for this macro, and TCC_DISABLE_PASS does not name these generators (it is checked only for passes and groups, pipeline_run.c:192/217), so I could not show by a diff that any of the three rewrites acted. An unused struct-return call `mk(x);` stayed a call at -O1 and -O2 (its FUNCCALLVAL dest is the none vreg, so dead_sret_callval returns at line 130): a missed optimisation, not a miscompile.
- Not reviewed: ipa/pure_via_sret.c (the purity proof), sret_nrvo.c tcc_ir_sret_dealias, the other OPT_GEN_FLAT passes in the code.md callers list (pair_reorder, disp, indexed_chain, symaddr_*), which are not part of call_result.c.
- No known bug from docs/bugs hit.
- Split 2026-12-03 from the whole-file `OPT_GEN_FLAT` card (numbers as there): the judge counted no lines of the macro then, and the generator could not be switched off; now `--func source/opt/flat/scalar/call_result.c:fold_call_result_store` and `TCC_DISABLE_PASS=gen:fold_call_result_store` work, so the "same" verdicts above can be re-judged per generator.

## `call_result_ops3`

- hash: b0782d85f0
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Copies dest/src1/src2 of an instruction into ops[3], a zeroed operand for an absent slot.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  Trivial; no program.

**Open.**  A zeroed IROperand is not IROP_NONE (the comment says vreg -1). Callers compare vregs and STACKOFF tags of it: wrong only if vreg 0 / tag 0 is meaningful. Not examined.

## `call_result_stackoff_in_range`

- hash: 94c433c694
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when op is a STACKOFF operand whose start offset lies in [base, base+size).

**Needs.**
1. An access to the buffer starts inside [base, base+size); an operand starting below base but covering part of it (address of an enclosing object) is not seen.
2. Operands that reach the buffer through a vreg holding its address are not seen here.

**Checked by.**
1. NOTHING in this function. call_result.c: dead_sret_call line 148 accepts only a param0 that is exactly a STACKOFF, so the buffer is a whole local at that offset; a member or element (Addr + ADD) is rejected.
2. call_result.c: dead_sret_call lines 179-206 (address_escaped scan).

**Tried.**  1: p4 (member of a struct as buffer, read through the enclosing struct) and p5 (array element): judge "missed", the pass leaves before the helper because param0 is T = Addr ADD #4, not a STACKOFF. The condition could not be exercised.

**Open.**  Whether some earlier pass folds Addr+const into a STACKOFF at a nonzero offset inside a larger local before dead_sret_call runs; not found.

## `call_result_region_start`

- hash: 849d6bd8dc
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns the first instruction that may run again after i (head of the outermost loop around it, by backward JUMP/JUMPIF to a fixpoint), or 0 on IJUMP, SWITCH_TABLE or asm goto.

**Needs.**
1. Every way back to an earlier instruction is a backward JUMP/JUMPIF or an op that returns 0.
2. A jump before lo cannot run after i unless a jump at or after lo leads back, which lowers lo.
3. A setjmp re-entry (RETURNS_TWICE) also runs earlier code after i.

**Checked by.**
1. lines 55-58, plus the op set in op_props.h (only JUMP, JUMPIF, IJUMP, SWITCH_TABLE, asm).
2. the fixpoint loop, lines 49-66.
3. NOTHING: no IROP_A_RETURNS_TWICE test.

**Tried.**  3: a program needs a non-volatile automatic changed between setjmp and longjmp, which is undefined, so no valid program; not run. p6 (nested loops, buffer read at the top and written by the call at the bottom): judge "missed", the call was not the matched shape. p3 (plain dead result) ran 11 of 16 lines: verdict same.

**Open.**  Whether tcc turns the optimizer off in functions that call setjmp (would make 3 moot): not checked.

## `call_result_is_own_param`

- hash: 0daf5a3c44
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when p is a FUNCPARAMVAL/VOID whose call id equals call_id.

**Needs.**  none beyond the types

**Checked by.**  none beyond the types

**Tried.**  Trivial; no program.

**Open.**  Relies on call ids being unique in the function after inlining; not checked.
