# source/opt/flat/fusion/pack64_tautology.c

## `tcc_ir_opt_pack64_tautology`

- hash: b9be970613
- status: draft
- report: pack64-tautology-ignores-store-through-address.md
- by: GLM-5.4 (low), 2026-12-04
- kind: rewrites

**Says.**  Returns the number of `PACK64(lo, hi)` rewritten to `ASSIGN dest = X` when `lo` traces back through copies to a read of the 64-bit X and `hi` to `X SHR #32` of the same X; it then replaces later same-block uses of the dest by X.

**Needs.**
1. The def/use tables cover every vreg position (arrays sized by the maximum position of each kind).
2. Only real definitions count as defs (STORE, STORE_INDEXED, FUNCPARAMVAL are not); a multiply-defined vreg stops the trace.
3. The lo chain root is an ASSIGN/LOAD whose source is a read of X.
4. The hi chain root is exactly `X SHR #32` with the immediate 32 (logical shift; SAR is refused).
5. Both endpoints read the same X (vreg equal) with the same access mode (`is_lval` equal).
6. X is 64-bit (`is_llong` or `is_double`), so `X >> 32` is the true high half.
7. X has the same value at the first read and at the PACK64: no redefinition of X and no label between.
8. The rewritten `ASSIGN dest = lo_src` has the width of dest (dest not an lvalue, line 170).
9. Forward substitution: a later use of dest is replaced by X only while dest and X are unchanged and no label / control-flow op lies between.
10. The rewritten instruction and the substituted operands keep types consistent with the use (dest 64-bit, X 64-bit).

**Checked by.**
1. lines 89-112 (maximum over all dests; TEMP and VAR separately)
2. lines 145-161, trace_back lines 60, 75
3. lines 198-203
4. lines 188-192
5. lines 208-212
6. lines 215-217
7. lines 221-233 — only an instruction whose dest vreg is X (NOTHING for a store / call / asm writing X through its address)
8. NOTHING (relies on lo_src's operand type being 64-bit because X is 64-bit)
9. lines 248-277 — labels and control-flow ops; a redefinition only as a has_dest with dest vreg == dest or X (NOTHING for a store / call / asm writing X through its address)
10. NOTHING

**Tried.**
- 7: `out/b1_b.c` (store through `&x` between the read and the PACK64), `out/b2_a.c` (a call that writes `*p`): hit at -O1/-O2/-Os, IR change at ZZ2_p64t shown by dump. Report 1.
- 7, direct redefinition `x = v` with the address taken (`out/b3_a.c`), a guarded store skipped by `goto` to a label (`out/b3_b.c`): same, line 227 runs.
- 9: `out/b1_c.c`, `out/b2_d.c` (call), `out/b2_e.c` (narrow store `*(unsigned *)p = 1`): hit. Report 2.
- 9, store under an `if` (label between, `out/b2_f.c`): same, lines 263-269 run.
- 4, signed shift (`long long`, `out/b3_c.c`): same, the SHR test refuses; line 190-195 not run.
- 3/5/6: `out/b1_a.c`: the rewrite runs (105 lines) and is right.
- 1, 2, 8, 10: not attacked; only `b1_a.c`, `b1_d.c` ran them without a difference.

**Open.**
- 6 with `is_double`: no program found where a double-typed X reaches the rewrite; the ASSIGN's width is not checked (condition 8).
- Inline asm writing X through its address between the reads: not judged (my program used an x86-only mnemonic and was rejected); the code treats it like a store, so it is expected to fail the same way as report 1.
- X a local variable (not a parameter) whose address is taken (`out/b2_c.c`): the PACK64 loop body never ran there (62 lines); the pass looks unused for that shape.
- Programs in `out/` that stop the compiler: none.
- 2026-12-04 (Claude Opus 5.5): b1_b, b1_c, b2_a, b2_e judged `hit` (irexec ZZ2_p64t); GLM's two reports merged into pack64-tautology-ignores-store-through-address.md (one root cause, one fix).

## `p64taut_trace_back`

- hash: 0a86ac1114
- status: draft
- report: p64taut-trace-back-ignores-intermediate-var-writes.md, pack64-tautology-ignores-store-through-address.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Walks `ASSIGN`/`LOAD` value-copy chains backwards up to 32 hops through `temp_def_idx` and `var_def_idx`, returning the first non-copy defining instruction index (or the last copy index when the root vreg has no def).

**Needs.**
1. Every hop `vreg` in `TEMP`/`VAR` has `pos` within `max_temp_pos`/`max_var_pos` and `< 32` hops, and stops at non-copy ops or non-value copies (derefs/symrefs/immediates).
2. Every copy `q` traversed must preserve the low 32 bits unchanged (no narrowing `INT8`/`INT16` truncation or width change).
3. Every intermediate `VAR` traversed must not be multiply-defined (including `STORE`s whose dest defines the `VAR`), must not be modified through its address (`LEA` + call/store/asm) between its defining copy and the consumer, and must be defined before its read.
4. When `didx < 0` because a slot is multiply-defined (`-2`), returning `prev_didx` must not make a multiply-defined intermediate `VAR` look single-defined at `prev_didx`.

**Checked by.**
1. `pack64_tautology.c:38-79`.
2. **NOTHING** checks operand `btype` on `q` (`ASSIGN`/`LOAD`); narrow `uint8_t`/`uint16_t` casts in practice lower via `SHL`/`SHR`/`AND`, stopping the trace.
3. **NOTHING** checks `TCCIR_OP_LEA`/calls/stores on intermediate `VAR`s, and caller `pack64_tautology.c:145` skips all `TCCIR_OP_STORE`s (even `V0 <-- T1 [STORE]`). **Confirmed bug** (`p64taut-trace-back-ignores-intermediate-var-writes.md`).
4. `pack64_tautology.c:60-61` returns `prev_didx` whenever `didx < 0` (conflating `-1` no-def with `-2` multiply-defined).

**Tried.**  `out/p64taut_interm_call.c` (`hit` at -O1/-O2/-Os, `"irexec": "ZZ2_p64t"`, intermediate `y` written via `write_u64(&y, z)` while `x` is untouched); `out/p64taut_store_opaque.c` (`hit` at -O1/-O2/-Os, `"irexec": "ZZ2_p64t"`, intermediate `y` written via `V0 <-- T1 [STORE]`); `out/p64taut_narrow_store.c`, `out/p64taut_store_y.c`, `out/p64taut_hit_test.c`, `out/p64taut_extra_cases.c` (`same`, 28/31 lines ran).

**Open.**  none
