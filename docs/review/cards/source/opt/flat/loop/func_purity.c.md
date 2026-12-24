# source/opt/flat/loop/func_purity.c

## `tcc_ir_infer_func_purity`

- hash: 6045647acb
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-07
- kind: fact

**Says.**  Classifies a finished function body as IMPURE, PURE (writes nothing visible) or CONST (also reads nothing outside its frame).

**Needs.**
1. The body analysed is the one that runs (not replaceable).
2. No volatile access.
3. Every write to non-frame memory, by any op, gives IMPURE.
4. A STACKOFF destination or base is the frame slot itself, not a pointer held in it.
5. CONST: every read of outside memory, in any operand of any op, clears is_const (including llocal and STACKOFF bases).
6. Every call is to a callee whose verdict is that of the function actually called (not a variable or another function with the same token).
7. Callee attributes and table entries hold for this callee (including type Syms shared between declarations, and errno for libm).
8. Every op with an effect or a context-dependent result (asm, setjmp/longjmp, VLA, trap, return address, ...) gives IMPURE.
9. A function that may not terminate is not treated as removable or speculatable.

**Checked by.**
1. 221 (only weakness already seen at this point; a later `weak` is not seen)
2. 232
3. 244-253 for STORE ops, 270-333 for calls, 336-357 for others; other ops with a memory destination: NOTHING
4. NOTHING (195 accepts any STACKOFF, llocal included)
5. 238-240, 263 for src1/src2; a third or fourth operand (MLA etc.), llocal and STACKOFF-held pointers (213): NOTHING
6. 274, 312 (`!weak`), func_cache_token for nested functions; that `callee` is a function and not a variable: NOTHING
7. 281 (ir_opt_sym_is_library_helper); attributes at 294-304 are trusted as written; errno: NOTHING
8. 336-362
9. NOTHING

**Tried.**  All "same" or not judgeable: attacked, not guarded.
- 3: global writes from call result, 64-bit, double, float, struct return, indexed and through a pointer (w.c, d.c); no non-STORE memory destination appeared in w.c's dump (grep).
- 4: pointers held in local arrays and structs, stored through (c.c and e.c are o0, caused by their `st3`, see Open; with `int *q = &g` in st3 both match the hosts at -O0, so this
  condition was not shown to fail).
- 5: product plus load, local array of pointers, struct-held pointer, select of loads, wide multiply-add, in CONST-hoisting loops (f.c, g.c, i.c).
- 6: global function pointer (d.c); block-scope static pointer shadowing a pure function (a.c): the call was indirect.
- 7: `const` on one declaration of a shared function typedef (b.c): did not reach the other function; errno.c was rejected (header).
- 9: endless loop behind a guard, called in a loop that is zero-trip or skips the call (hang.c, hang2.c, hang3.c, dce.c); in hang2.c's dump the call stayed under its guard.
- 8: setjmp-free mix of volatile, VLA, return address, trap, va_arg, atomics, builtin memcpy (g.c, i.c).

**Open.**
- Never ran: 289 (AEABI helper as an IR call). setjmp, longjmp, asm, apply and computed-goto cases were not specifically attacked.
- 9: deleting an unused call to a `for(;;)` function cannot be judged by output (hosts hang too); not checked in generated code.
- Weak or gnu_inline redefinition after the body was analysed: not tried.
- Seen outside this function: o0st3.c, c.c, e.c (o0; also wrong at -O1/-O2): `int *q = x ? &g : &g;` emits
  `ite eq; ldreq r2, =g` and drops the second load, so the next `mov` becomes `movne`. Known bug
  docs/bugs/select-equal-slot-arms-drops-second-it-load.md (Second way: both arms the address of one symbol).

## `pure_table_lookup`

- hash: 8d11c73a31
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Binary-searches the sorted pure_func_table and returns its purity (2/3) or UNKNOWN.

**Needs.**  1. pure_func_table sorted in strcmp order, no duplicates.
2. name non-NULL.
3. Table entries describe only the library function (caller's job).

**Checked by.**  1. Debug-build sorted check at 108-110 (tcc_ice); I read the table by eye: sorted (`__tcc_*` < `abs` ... `toupper`).
2. func_purity.c: tcc_ir_infer_func_purity passes tok_name_tmp(callee->v) for an identifier token.
3. ir_opt_sym_is_library_helper(callee) at the call site.

**Tried.**  Calls of strlen/abs/user-named functions in judged programs (a1-c1); lo/hi arithmetic cannot overflow.

**Open.**  Condition 3 is the caller's; not examined.

## `purity_slot`

- hash: 7e27dbb0c6
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the index of func_token's slot, or the first empty slot of its probe sequence.

**Needs.**  1. func_purity_cache_cap is a power of two and > 0.
2. At least one empty slot exists (loop ends).
3. func_token != 0.

**Checked by.**  1. cache_cap is 0 or 64<<k (line 155); callers guard cap != 0 (146, 184).
2. load factor <= 1/2 (151).
3. func_token >= TOK_IDENT checked at 144 and 184.

**Tried.**  Nothing to try: no NOTHING line.

**Open.**  nothing

## `tcc_ir_cache_func_purity`

- hash: 4001565d28
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Records a function's inferred purity in the open-addressed cache, first verdict winning, growing and rehashing at half full.

**Needs.**  1. Token valid (> 0).
2. An existing entry is never overwritten.
3. Rehash into the new table with the new cap, old table freed afterwards.
4. Count bounded by FUNC_PURITY_CACHE_SIZE.
5. Verdict is correct for this TU's function (cache reset between units).

**Checked by.**  1. 144.
2. 146-147.
3. 155-160: purity_slot reads s->func_purity_cache/cap after they are replaced.
4. 148.
5. state.c: tcc_ir_reset_func_purity_cache at unit end; verdict itself comes from tcc_ir_infer_func_purity.

**Tried.**  c1.c: 300 static functions, a third impure, forced growths with rehash (lines 158-159 ran in c1.c only): same as hosts.

**Open.**  Lines 145-149 (the bad-token, first-verdict-wins and size-limit returns) are counted as not run by any program. If the size limit reaches 1 the table still grows to 64 (benign).

## `tcc_ir_reset_func_purity_cache`

- hash: 1a2c04630b
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Frees the cache and returns it to the empty state.

**Needs.**  1. Called between translation units.

**Checked by.**  1. state.c line 472.

**Tried.**  Nothing to try: no NOTHING line.

**Open.**  nothing

## `tcc_ir_lookup_func_purity`

- hash: d90171e163
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns the cached purity of a token, or -1 if absent.

**Needs.**  1. Token valid.
2. Table non-empty (cap != 0) so purity_slot terminates.

**Checked by.**  1. 184.
2. 184.

**Tried.**  Nothing to try: no NOTHING line.

**Open.**  nothing

## `is_stack_or_param_addr`

- hash: 66d4426f42
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  Returns 1 only for a STACKOFF operand, else 0 (conservative).

**Needs.**  1. A STACKOFF store destination writes only this function's frame or its by-value params.
2. A STACKOFF source read is frame memory (for CONST).
3. Every other tag answers 0 (always safe).

**Checked by.**  1. NOTHING in this function: it accepts a STACKOFF operand with is_lval or llocal set without looking at them, relying on the IR convention that STACKOFF names a slot, not a pointer held in it.
2. Same convention.
3. Lines 198-207.

**Tried.**  a1,a2,a3,b1,b2,b3: stores through a pointer whose address is taken, through struct-held pointers, through a double pointer local, with callers hoisting a loop read of the target: the callee was IMPURE or output agreed. Line 196 (the STACKOFF answer) ran in b1 only.

**Open.**  Whether an llocal STACKOFF store dest (pointer spilled in a slot) can reach the STORE after register allocation; no program got it.

## `reads_outside_frame`

- hash: 35d509f517
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-09
- kind: fact

**Says.**  True when a source operand is a memory lvalue that is neither llocal nor a STACKOFF slot, so a CONST verdict is lost.

**Needs.**  1. Every folded memory read is detected (else a PURE function is called CONST).
2. Answer true is always safe.

**Checked by.**  1. Lines 238-239 apply it to both sources of every op that has them; the dest is not examined (dest reads are not reads of CMP-like ops).
2. Over-reporting only downgrades CONST to PURE.

**Tried.**  Program b-series and c1 read globals through folded operands: functions were not treated as CONST.

**Open.**  Operands with llocal set but a pointer slot (read of *slot) count as frame; not tested separately.

## `tcc_ir_get_func_purity`

- hash: c4dd0e7ced
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Returns `TCC_FUNC_PURITY_{UNKNOWN,IMPURE,PURE,CONST}` for `sym` from its function type, `pure_func_table`, AEABI helper table, `noreturn`/`const`/`pure` attributes, and the TU's inferred-purity cache.

**Needs.**
1. `sym` is non-NULL and actually a function symbol (`(sym->type.t & VT_BTYPE) == VT_FUNC`), and `func_name` is valid without buffer aliasing.
2. `pure_func_table` and `tcc_ir_is_pure_aeabi` are consulted only when `sym` truly refers to the library/runtime function (`ir_opt_sym_is_library_helper`), not a user `static`/`inline` function of the same name or an `asm`-labeled alias to an impure symbol.
3. `noreturn` functions return `IMPURE` even if marked `pure`/`const` or present in a table.
4. Both `sym->f` and `sym->type.ref->f` are checked for `func_pure`, `func_const`, `func_noreturn`.
5. Inferred purity cache entries (`func_cache_token(sym)`) do not collide across distinct functions (e.g. GNU nested functions) and accurately reflect side effects (`volatile`, stores, calls, `weak`, `asm`, nonlocal control).

**Checked by.**
1. Lines 376-385 (`!sym`, `(sym->type.t & VT_BTYPE) != VT_FUNC`, `!func_name`).
2. Lines 403, 418 (`ir_opt_sym_is_library_helper(sym)` checks `VT_STATIC|VT_INLINE` and `SHN_UNDEF` / non-`__` name); NOTHING checks `sym->asm_label` on a library declaration, and math functions in `pure_func_table` (`sqrt`, `log`, etc.) are marked `CONST` ignoring `errno` writes on domain error.
3. Line 425 (`if (func_noreturn) return TCC_FUNC_PURITY_IMPURE;`), EXCEPT lines 404-422 return before line 425 if a library/AEABI entry matches.
4. Lines 388-397.
5. Line 446 (`func_cache_token(sym)` returns `0` for `nested_func`); `tcc_ir_infer_func_purity` checks `weak`, `IR_HZ_VOLATILE`, non-stack stores/reads, calls, inline asm, chain, setjmp/longjmp, block copy, VLA, return address, `ijump`.

**Tried.**  `out/p06_purity_infer_and_attrs.c` (`same`, 29/33 lines), `out/p23_purity_and_unroll_cov.c` (`same`), `out/p11_fph_restrict_and_writes.c` (`27/33` lines).

**Open.**  Lines 377, 385, 410, 433 did not execute in the judged tests (`abs` was lowered in frontend, `c_fn` inlined or checked via cache); math-`errno` (`sqrt(-1.0)`) could not be tested with `<errno.h>` under `judge` (forbidden header).
