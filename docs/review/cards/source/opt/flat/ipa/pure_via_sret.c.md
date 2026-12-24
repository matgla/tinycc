# source/opt/flat/ipa/pure_via_sret.c

## `tcc_ir_analyze_pure_via_sret`

- hash: 4693ebccc9
- status: draft
- report: pure-via-sret-loaded-pointer-taken-for-result-buffer.md, pure-via-sret-one-derived-def-marks-pointer.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-08
- kind: fact

**Says.**  Sets `func_sym->a.pure_via_sret` when the body's only observable effect is its aggregate result, so that `dead_sret_call` may delete a call whose result buffer is dead.

**Needs.**
1. The body that runs is the body analysed (not weak, not replaced).
2. The return is an aggregate in a caller buffer or in r0/r1, and P0 / the func_vc slot is that buffer's address.
3. A pointer counts as the buffer only if it was copied or offset from the buffer address, not loaded from the buffer.
4. Every definition reaching a stored-through pointer is buffer-derived.
5. A STACKOFF destination is this function's own frame (not a parent's through the static chain, not a store through a spilled pointer).
6. No volatile access.
7. A callee accepted as pure writes nothing the caller of this function can see, including its own result buffer.
8. No asm, setjmp/longjmp, VLA, trap, block copy or other effectful op; no return-address read.
9. Names accepted as pure helpers are the library's.
10. An indirect call is never accepted.

**Checked by.**
1. pure_via_sret.c:33 (weak at the time of analysis only); a weak attribute or pragma added after the body: NOTHING.
2. pure_via_sret.c:40-41, 82-83.
3. NOTHING (line 114 follows a dereferencing source): report 1.
4. NOTHING (line 100, any definition marks): report 2.
5. pure_via_sret.c:151 tests only local + STACKOFF; static chain: NOTHING.
6. pure_via_sret.c:138.
7. pure_via_sret.c:170-174; where the callee's result buffer points: NOTHING.
8. pure_via_sret.c:188 with PURE_VIA_SRET_OP_HZ; stores 145-158; lvalue destinations 198-200.
9. purity.c: ir_opt_helper_table_name.
10. pure_via_sret.c:165-169 (`!callee`); a Sym that is a pointer variable relies on its f bits being clear.

**Tried.**
- 3: hit (pointer member at offset 0 read back from the result, store through it); also `r.p[0][1] = 9`.
- 4: hit (loop and if/else pointer choice).
- 5: nested struct-returning function adding to a parent local (judged with `#pragma yasc`): the store is `StackLoc[-32756] <-- T [STORE]`, which line 151 accepts. No miscompile: the parent copied the result with memmove, so the buffer was never dead.
- 7: `g = mk(x)` and `*p = mk(x)` inside an sret function: same, the result went through a local temporary and then stores or memmove.
- 10: call through a block-scope `static` const function pointer: same, not marked.
- 1: gnu_inline body then a real definition: tcc -O0 rejects it as a redefinition (valid GNU C that gcc accepts; front end, not judged hit/o0, not filed).
- 1: late weak not run (needs a second translation unit).

**Open.**
- Conditions 5 and 7 are unguarded in the analysis; only the shape of the caller's IR kept the tries correct. weak and volatile paths were not exercised (lines 34, 140-141 never ran).
- A plain discarded `f();` stays a FUNCCALLVAL with no vreg and is never deleted (dead_sret_call returns on `dest_vr < 0`); `struct R r = f();` is needed. Missed optimisation only.
- `dead_sret_call` itself was not reviewed.
