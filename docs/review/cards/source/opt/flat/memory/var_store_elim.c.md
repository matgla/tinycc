# source/opt/flat/memory/var_store_elim.c

## `tcc_ir_opt_redundant_var_assign__timed`

- hash: fec478ddd9
- status: draft
- report: redundant-assign-deletes-builtin-setjmp.md
- by: Claude Sonnet 5.5 (high), 2026-12-04
- kind: rewrites

**Says.**  Walks the flat IR once; when a VAR gets a new value by an instruction with a VAR destination and the next write to the same VAR comes in the same straight-line stretch with no read between, the first instruction becomes a NOP (returns the count).

**Needs.**
1. The earlier writer A has no effect besides writing its destination (not volatile, not SETJMP, not another op that does something more than a def).
2. A and B (the later write) both write the whole variable: no partial write (half of a pair, field, narrow part) counts as B or A.
3. No instruction between A and B reads v, in any operand position: src1, src2, the fourth slot of MLA-like ops, the pointer in a STORE or STORE_INDEXED dest.
4. Every way out of the stretch between A and B is a flush: branch, call, return, switch table, computed goto, asm goto. No hidden exit (LONGJMP, NL_LONGJMP, BUILTIN_RETURN, TRAP).
5. v's address is not taken: nothing reads or writes the variable through a pointer between A and B.
6. A volatile variable is neither read nor written by removed instructions.
7. Only VARs are tracked (not PARAM or TEMP vregs), and the arrays sized by max_var cover every position that is used as index.
8. A jump target or label entering between A and B needs no flush (B overwrites v on every path; a read in between is a read in the linear order).

**Checked by.**
1. NOTHING for non-volatile effects (new bug, see report); lines 358-359 only for volatile accesses.
2. NOTHING: only the dest vreg is looked at (344-347); STORE with a VAR dest (334-340) is treated as a read and never as a def, which is safe.
3. 312-317 (src1), 318-323 (src2), 326-331 (MLA accum), 334-340 (STORE, STORE_INDEXED dest). Other 4-operand ops (UMAAL, SMLAxy, FMA, FMS, FNMS) are not listed; they are made by opt/ra/*_fusion.c after the last run of this pass.
4. 302-309 for JUMP, JUMPIF, calls, returns, FUNCPARAMVAL, SWITCH_TABLE, IJUMP, INLINE_ASM with asm goto. NOTHING for LONGJMP, NL_LONGJMP, BUILTIN_RETURN, TRAP.
5. 282-290 (a LEA or an ASSIGN of `&V` marks the VAR) and 358, 361-362 (such a VAR is never recorded).
6. 358-359 (volatile access of the instruction, volatile VAR as dest). A volatile VAR read as a source of A is not tested (see Open).
7. 250-256 and 40-41 (max_var from dest, src1, src2 of every instruction; reads of larger positions are ignored, and no write can have a larger one).
8. 299-300 flushes at jump targets, though not needed; 298 and 296 skip NOP instructions before that, which is also harmless.

**Tried.**
- 1 (SETJMP): g3.c is a hit: `r = __builtin_setjmp(jb); r = vg + 5;` loses the SETJMP, longjmp then crashes (O1, O2, Os). New bug.
- 1 (ASM_OUTPUT marker as A): a1.c, a2.c (early clobber output), a3.c (many live values): same. The asm output register is chosen by the backend, not by the marker.
- 1 (BUILTIN_APPLY, NL_SETJMP, INIT_CHAIN_SLOT with a VAR dest): not tried; clang has no `__builtin_apply`, the other two write a TEMP.
- 2: k1.c (signed char, unsigned short, long long with `(int)` and `>> 32` reads), e1.c (`__real__ z = c` on a `float _Complex`), c1.c (struct members, dumped only): same or StackLoc, not VAR. A scan of the IR of 75 files from tests/ir_tests found no instruction other than STORE with an lvalue dest.
- 3 (MLA accum): h1.c: MLA is made in the SSA stage (ssa:target_gens), so no flat run saw it; lines 326-331 did not run.
- 4: j1.c (`goto *tab[k & 1]` into the label between A and B), j2.c (dense switch with fall-through between writes of the same VAR): same. LONGJMP not tried (a non-volatile local read after the second return is undefined; a volatile one is not removed by 358).
- 5: d1.c (`int *p = &x; ... y = *p;` between the writes), d2.c (`g = &x`, read through `*g`): same; the LEA is present and the VAR is not recorded.
- 8: j1.c and j2.c as for 4.

**Open.**
- Lines 328-330 (MLA accum) never ran in my programs; 289 cannot run (a position of a LEA/ASSIGN source is never above max_var); the asm goto flush in line 305 was not tried.
- A read of a volatile local VAR as the source of A is deleted with A (the test at 358 looks at lvalue operands and at the dest). It can not be seen by the judge (no side effect on a host); not reported.
- The fourth slot of UMAAL, SMLAxy, FMA, FMS, FNMS is not read here. Safe today only because those ops appear later than the last run of this pass. `ra_cfg_cleanup` (regalloc_entry.c:722) runs the group at the entry of the SSA pipeline; I did not check every other place that could run a flat pass after the fusion passes.
- g1.c and g4.c are not usable: the hosts disagree (a local modified after `__builtin_setjmp`).
- Only the 88 lines of the function were reviewed; the helpers `ir_dce_addrof_var_pos` and `var_pos_in_range` were read, the volatile helpers too. About 17 generated programs.

## `tcc_ir_opt_dead_var_store_elim`

- hash: debc714f67
- status: draft
- report: none
- by: Antigravity, 2026-12-18 (updated from Sonnet 5.5)
- kind: rewrites

**Says.**  NOPs every "pure" instruction whose destination is a VAR that no operand scanned here reads, and returns how many.

**Needs.**
1. Every read of a VAR in src1/src2 is seen.
2. A VAR read through the fourth operand (every MAC op) is seen.
3. A VAR used as an address in a dest slot (deref STORE, ASSIGN or BLOCK_COPY dest, indexed/postinc base) counts as read.
4. A VAR reachable through a pointer or a nested function's chain keeps its stores.
5. A volatile VAR, or a volatile access by the removed instruction, is kept.
6. The removed instruction has no effect besides its destination (call, builtin_apply, setjmp, asm, MMIO load).
7. No later instruction consumes its flags (ADC_GEN/SUBC_GEN).
8. Removing a pure-helper call leaves no PARAM instructions that matter.
9. No control flow reaches code the operand scan cannot account for (computed goto).

**Checked by.**
1. var_store_elim.c:162-173.
2. var_store_elim.c:175 for MLA only. NOTHING for UMAAL, SMLAxy, FMA/FMS/FNMS (`tcc_ir_op_is_mac`); their fusions live in opt/ra and are assumed to run after this pass (not verified in the pipeline).
3. `var_store_elim.c:181-193`: `STORE_INDEXED`, `STORE_POSTINC`, deref stores `(dst.is_lval && !irop_is_local(dst))`, and `irop_is_llocal(dst)` count as reads of the pointer VAR.
4. var_store_elim.c:209-210 (a LEA also counts as a read at 162-167, so the `var_has_lea` half adds nothing).
5. var_store_elim.c:51, 148-150.
6. var_store_elim.c:54-103 for the listed ops. NOTHING for BUILTIN_APPLY and NL_SETJMP, which have a dest and fall to `default: return 1` (line 104).
7. NOTHING.
8. NOTHING.
9. var_store_elim.c:115.

**Tried.** All "same", so attacked, not guarded.
- 2: MLA with a local accumulator (j.c, c.c): the accumulator was copied to a TEMP, lines 177-179 never ran.
- 3: `*p = v`, `*p++`, struct copy, inlined setters, asm "=m" through a local pointer (a.c, b.c, g.c): no `V***DEREF***` dest in the dumps searched (a, b, d, e, g).
- 6: `r = __builtin_apply(...)` unused (h.c, dump only; clang lacks the builtin): the dest is a TEMP, stored to a stack slot, not a VAR.
- 7: 64-bit add/sub/div with unused results (b.c).
- 8: unused `__bswapsi2` results (e.c): line 214 did not run for that file.
- General: float, complex, union, va_list, volatile with setjmp, VLA, cleanup, asm (b.c, c.c, i.c).

**Open.**
- Weak on the rewrite's edge cases: 2, 3, 6 and 8 were never made false in the IR.
- NL_SETJMP and the SET_CHAIN path (line 158) not exercised: nested functions are rejected by the clang host.
- A function whose only VAR is V0 returns at line 140 (missed optimisation, not a bug).

## `ir_dce_addrof_var_pos`

- hash: 5203e42389
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the VAR position whose address an LEA, or an ASSIGN of a non-lvalue local, takes from src1; -1 otherwise.

**Needs.**
1. Every instruction that exposes the address of a VAR's slot is recognised (LEA, or ASSIGN with src1 local and not lval).
2. src1 is read only when the op has a src1 (checked) and the vreg is of type VAR.

**Checked by.**
1. Line 21 (op filter) and line 29 (ASSIGN local non-lval). Other address-forming shapes (ADD/FUNCPARAMVAL with a local non-lval src1) are not named: NOTHING beyond the frontend always emitting LEA/ASSIGN.
2. Lines 23, 26-27.

**Tried.**  Nothing broke it: a1.c (asm "+r", "=r" inputs), d1.c (switch fall-through, computed goto) ran lines 21-29 with no difference.

**Open.**  Whether some pass creates a non-LEA/ASSIGN op holding a VAR slot address; not found. Line 24 is dead for LEA/ASSIGN (both have src1).

## `var_pos_in_range`

- hash: 4cf70e26bb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the VAR position of an operand if its vreg is a VAR with position <= max_var, else -1.

**Needs.**  none beyond the types (a "-1" answer makes the caller skip a read, so the caller must pass every read operand; see the main function).

**Checked by.**  Lines 37, 40.

**Tried.**  a1.c, b1.c, d1.c ran 7 of 7 lines, same (c1.c did not reach it: the pass returns at max_var == 0 there; corrected in opus verify).

**Open.**  nothing

## `tcc_ir_opt_redundant_var_assign`

- hash: 6853a320c1
- status: draft
- report: redundant-assign-deletes-builtin-setjmp.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Timing wrapper that runs the real pass (`__timed`, the deciding body: NOPs a VAR def redefined in the same straight-line epoch with no read between) and returns its change count.

**Needs.**  none beyond the types for the wrapper. For the body (reviewed here since it is the only user of both helpers): every read of the VAR, every exit from the straight line, and every side effect of the pending def must be accounted for.

**Checked by.**  Reads: src1/src2 (312-323), MLA accum (326), STORE/STORE_INDEXED dest (334). Exits: jumps, calls, returns, switch, ijump, asm goto (302-310), jump targets (299). Address-taken and volatile VARs: 358. Side effect of the pending def (setjmp etc.): NOTHING (open report). Accumulator reads of UMAAL/FMA/FMS/FNMS/SMLA** are NOTHING in this function, but those ops are made by the ra: fusions after this pass.

**Tried.**  a1.c (asm outputs/inputs), b1.c (struct copy through pointer VAR: emitted as memcpy call, no BLOCK_COPY), c1.c (strcpy of pointer VAR: the fold needs a stack-offset dest, never a VAR; copy-prop removes the VAR so the pass returns at max_var==0), d1.c (switch fall-through, computed goto). All "same".

**Open.**  BLOCK_COPY has dest as a pointer read, which the pass would treat as a def; every producer found (block_copy_init.c, str_strcpy.c) uses a stack-offset dest so it is unreachable today. Not reproduced: LOAD_POSTINC (pointer write side effect) and the accumulator ops, if a future pass creates them before this pass.

## `ir_op_pure_for_dead_var_dest`

- hash: 9861dd2863
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns 1 iff `q` has no observable side effect other than defining its `dest` (safe for `tcc_ir_opt_dead_var_store_elim` to NOP when `dest` is an unread non-volatile `VAR`).

**Needs.**
1. Any volatile memory access returns 0.
2. Every IR opcode with side effects (branches, returns, stores to non-local memory, impure calls, inline asm, VLA ops, traps, `SETJMP`/`NL_SETJMP`, `LONGJMP`/`NL_LONGJMP`, `BUILTIN_APPLY`, `BUILTIN_RETURN`, `CMP`, `CALLSEQ_*`, `POSTINC` pointer updates) returns 0.
3. `LOAD` returns 1 only for pure sources (immediates, symbols, fixed regs, non-volatile local frame slots — not pointer dereferences that might fault/alias MMIO).
4. `STORE` returns 1 only when writing to a local slot (not dereferencing a pointer).
5. `FUNCCALLVAL`/`FUNCCALLVOID` returns 1 only for pure `__aeabi_*` helpers.

**Checked by.**
1. Lines 51-52 (`tcc_ir_instr_access_is_volatile`).
2. Lines 54-84, 104-105 (`default: return 1;`) — NOTHING excludes `TCCIR_OP_BUILTIN_APPLY` or `TCCIR_OP_NL_SETJMP` (both have `has_dest == 1` in `config.c` and hit `default: return 1;`).
3. Lines 85-92 (`LOAD`: `irop_is_immediate`, `irop_is_sym`, `v in [-9..-2]`, `STACKOFF && irop_is_local(s)` — NOTHING checks `!irop_is_llocal(s)`).
4. Lines 93-96 (`STORE`: `tcc_ir_op_dest_is_local(ir, q)` — NOTHING checks `!tcc_ir_op_dest_is_llocal(ir, q)` if `dest` is `*local_p`).
5. Lines 98-103 (`tcc_ir_is_pure_aeabi`).

**Tried.**
- `out/t04`, `out/t08`, `out/t09`, `out/t10`, `out/t12`, `out/t14`, `out/t15`, `out/t17`, `out/t18`, `out/t21`, `out/t23`, `out/t25`, `out/t32`, `out/t33`: `same`, covering 21/21 lines across the suite (`t33` hit line 52; `t04`..`t32` hit lines 93-102).
- `out/t16_var_store_apply.c` and `out/t20_nrvo_nl_setjmp.c`: `same` (`__builtin_apply` and `NL_SETJMP` wrote their results to `TEMP`s rather than directly to a `VAR`, so `dead_var_store` skipped them).

**Open.**
Missing `TCCIR_OP_BUILTIN_APPLY` and `TCCIR_OP_NL_SETJMP` cases in the switch (hitting `default: return 1;`), and missing `!irop_is_llocal` in `LOAD`/`STORE`, are latent on IR where `dest` is a `VAR`.
