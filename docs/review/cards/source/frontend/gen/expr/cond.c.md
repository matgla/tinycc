# source/frontend/gen/expr/cond.c

## `expr_landor`

- hash: 80cdeef95c
- status: draft
- report: expr-landor-neg-zero-float-read-as-truthy.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites

**Says.**  Parses the rest of an `a && b && ...` / `a || b || ...` chain and leaves on the vstack either a constant 0/1, or a VT_JMP/VT_JMPI jump chain, or (last operand a runtime value) a VT_CMP with the chain appended.

**Needs.**
1. An operand that decides the result (false for &&, true for ||) sets f, and the later operands generate no code (nocode_wanted restored per operand, `-= f` at the end).
2. Every runtime operand before the last gets a test jump on the right sense (`i`), chained from -1 in IR mode, so the chain never contains instruction 0.
3. A constant operand is treated as neutral only when its logical value equals i (for floats the normalised value, not the raw bits).
4. When the last operand is a constant and earlier ones were runtime, the result is decided by the chain alone (VT_JMP for ||, VT_JMPI for &&), with no reading of stale flags.
5. When the last operand is a runtime value, it becomes a VT_CMP and the chain joins the matching jfalse/jtrue.
6. Weak-symbol and VT_NONCONST constants are not folded.
7. A jump chain left on the vstack is resolved on every consumer path (value, void, condition).
8. The nocode_wanted counter is balanced, and CODE_OFF is cleared at the merge.

**Checked by.**
1. 65 (f = 1), 58 (c = i when f), 97 (nocode_wanted -= f)
2. 52-53 (t = -1), 71 (test_gen)
3. 120 only for integers: for -0.0f the raw bits are non-zero, so it fails (the known report); condition_3way at 38 is correct
4. 99-125
5. 135 (gvtst_set); the 135 path ran only partly in my programs
6. 34 (weak), cond_nonconst at 32
7. NOTHING in this function: it depends on vpop (vstack.c:116) and on each consumer. Not seen failing.
8. 77-81, 97; backpatch_to_here clears the bit (jump.c:76)

**Tried.**
- 7: the chain result in value, void, if/while/for/switch, cast, sizeof, comma and ?: contexts (out/a1.c, b1.c, b2.c): same.
- 4 and 5: preceding operands of every compare kind (int, unsigned, float, double, long long, pointer, `!x`, `&`) with a trailing constant 0 or 1, in && and || (a1.c, b3.c, c4.c): same.
- 1: dead operands with side effects, labels in statement expressions, assignments (b1.c, b2.c): same.
- 6: weak data and function symbols, string literals, NaN, 0.0, 0.5f, 4294967296LL, (unsigned char)256 (b1.c, c4.c): same.
- Parentheses and -Warray-bounds in loops (c1.c, c3.c): same.
- c2.c (`// diag: -Warray-bounds=2`, `a && arr[5 - a] && 1` with a a parameter): verdict `o0` because tcc gives no warning where the program expects one. Not a bug (verification): the index 5-a is outside `int[4]` only for a == 1, and docs/checks.md level 2 reports only an access whose every offset is outside the object; gcc -O2 and clang -O2 do not warn either. The program's expectation is wrong.

**Open.**
- Lines 47, 80, 129-130 and, in some programs, 95 and 135 did not run. 129-130 says "not reached" and I found no program that reaches it. I could not make `objsize_ab_watch` (line 47) fire, so the loop-branchy mark was not tested.
- I did not test the non-IR (classic) path at line 91, and I did not read the earlier card.
- The `-Warray-bounds` diagnostics through && in loops were checked only for absence of false warnings.
- 40 programs allowed, 8 used.

## `expr_cond_ternary`

- hash: 185ea795d7
- status: draft
- report: ternary-false-arm-assignment-clobbered.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: rewrites+reports

**Says.**  Parses the arms of `c ? a : b` after `?`, converts both to the common type, merges them in one vreg (jump chain for non-constant c, only the live arm for constant c), turns struct arms into a pointer plus a copy to a temp.

**Needs.**
1. For constant c, the dead arm emits no code and the live arm alone gives the value (nocode_wanted balanced on every path).
2. For non-constant c, both arms end in the same vreg, and that vreg is a temporary no source variable names.
3. Both arms are converted to the combined type before the merge (usual conversions, sign, long long, float, pointer/array decay).
4. Array and function arms decay to pointers before gen_cast, local and global alike.
5. A struct result is an rvalue copy; a store to the result or an address taken must not touch the originals.
6. `c ?: b` evaluates c once and yields it unchanged when true.
7. The `a<b ? x<y : z||w` shortcut keeps the jump chains of both arms and cast to the type.
8. Side effects of the arm not taken do not run; those of the taken arm run once.
9. Size/strlen facts recorded for the merge vreg hold on both arms.

**Checked by.**
1. 198-199, 229-232, 334-335 (counter balanced); out/d1.c ran the constant paths.
2. NOTHING (ternary-false-arm-assignment-clobbered.md, met in b1.c g13: `c ? x : (b = y)` with c true gives b = y)
3. 248 combine_types, 296/318/354 gen_cast
4. 286-295, 313-317, 344-353
5. 297-303, 405-428
6. 187-196
7. 251-267 (ran in a1.c, c1.c, e1.c per the judge's line data; same)
8. 176-186, 221-225, 329-331
9. 327-328, 366-367, 396-398 (guard exists; open report objsize-vreg-facts-survive-ir-free.md)

**Tried.**
- 1: constant conditions with arrays, structs, long long, double, void, assignments in arms (d1.c): same.
- 3: mixed char/short/uint/long long/float/double arms, bitfields, bool (a1, b1, c1, f1): same.
- 4: local/global/static arrays, string literals as arms, array indexed result (a2, c1, f1): same.
- 5: struct arms by value/pointer, array-in-struct, nested ternary of structs (a1, b1, f1): same.
- 6: `?:` on int, long long, float, double, side-effecting c (b1, c1, d1): same.
- 8: calls, ++/-- and assignments in arms, void arms (a2, b1, c1): same except 2.
- 7: if/while/for/do/&&/!/nested with `f ? a<b : c||d` (e1.c, also a1.c, c1.c): same; lines 256-266 ran (verification: the judge lists them as run in a1, c1, e1).

**Open.**  Complex, objsize and yasc/format paths (206, 210-213, 241-246, 430-435) not exercised. Struct-arm temp slot reuse and the complex cases are known reports.

## `condition_3way`

- hash: 94cc2ecbbc
- status: draft
- report: const-complex-bool-cast-and-condition-3way.md
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Deciding: classifies `vtop` for `&&`, `||`, and `?:` as statically false (`0`), statically true (`1`), or runtime (`-1`), materializing non-constant-folded IR constants first.

**Needs.**
1. `VT_NONCONST` constants (from `const_eval` or optimizer folds) must be materialized so raw-IR checks see both arms and `condition_3way` returns `-1`.
2. Only true compile-time constants (`VT_CONST`, non-lvalue) may fold, and symbol addresses (`VT_SYM`) only when non-weak.
3. Constant conversion via `gen_cast_s(VT_BOOL)` must test the full C truth value (including `-0.0` as `0`, NaN as `1`, and `_Complex` as `re != 0 || im != 0`) and leave strictly `0` or `1` as an integer in `vtop->c.i`.
4. Value stack depth must remain unchanged (`vdup` + `vpop`).

**Checked by.**
1. Line 32 (`tcc_ir_codegen_cond_nonconst()`) checks integer/pointer non-bitfield types; NOTHING for `VT_NONCONST` float/complex/bitfield constants.
2. Line 34 checks `(vtop->r & (VT_VALMASK | VT_LVAL)) == VT_CONST && (!(vtop->r & VT_SYM) || !vtop->sym->a.weak)`.
3. NOTHING: `gen_cast_s(VT_BOOL)` (`cast.c:823-832, 913-925`) ignores `_Complex` imaginary part, writes `vtop->c.ld` (IEEE double bits) for floating `_Complex` so `1.0 + 0.0i` reads as `0`, and leaves integer `_Complex` real part un-normalized (so `2 + 0i` returns `2`, breaking `expr_landor` and evaluating both arms of `?:`).
4. Lines 36-39 (`vdup`, `gen_cast_s`, `vpop`).

**Tried.**  `out/c3w_repro.c`, `out/c3w_complex.c`, `out/c3w_complex2.c` hit `o0` (see `const-complex-bool-cast-and-condition-3way.md`). `out/gfp_va_more.c` covered 10 of 10 lines (`same`).

**Open.**  `tcc_ir_codegen_cond_nonconst()` with `VT_NONCONST` floating/bitfield constants (if reachable from `const_eval`); also `weakref` / `expr-landor-neg-zero-float-read-as-truthy.md` in `expr_landor`.

## `is_cond_bool`

- hash: bd36720b5f
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True only when sv is a pending comparison result (r == VT_CMP).

**Needs.**
Trivial predicate: "no" is always safe (the caller then takes the generic path).

**Checked by.**
none beyond the types

**Tried.**  out/c.c ran the nested-compare ternary path: same as hosts.

**Open.**  nothing

## `cond_owned_result`

- hash: 3d3b48d0c2
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  True when an arm of `?:` is an owned yasc value that is not an lvalue and not a borrowed conditional.

**Needs.**
1. The arm's type carries YASC_OWNED.
2. It is not an lvalue.
3. It is not the borrowed value recorded by the last conditional (same vreg).

**Checked by.**
1. type_yasc at line 157.
2. `!(sv->r & VT_LVAL)` line 157.
3. yasc_cond_borrowed (assign_check.c 204); vr == -1 or yasc_cond_borrow_at unset answer 'not borrowed'.

**Tried.**  d.c (verifier, 2026-12-10): yasc `k ? make(1) : make(2)` (owned results) and `k > 1 ? a : nullptr` (owned variable, view): 2 of 2 lines ran, same as the stated output.

**Open.**  Whether a moved/cast value with a changed vreg is wrongly seen as owned (yasc_cond_borrowed compares vr only) was not examined; diagnostics only, no codegen effect.
