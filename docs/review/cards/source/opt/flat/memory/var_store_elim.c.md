# source/opt/flat/memory/var_store_elim.c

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
