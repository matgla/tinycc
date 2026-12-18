# source/frontend/gen/expr/primary.c

## `unary_primary`

- hash: 9133247577
- status: draft
- report: extension-prefix-op-stale-copies.md, const-scalar-fold-reads-unrelocated-address.md, const-scalar-fold-drops-type-bits.md, cimag-builtin-through-pointer-reads-real.md, creal-cimag-conj-builtin-argument-not-converted.md, builtin-expect-arguments-not-converted-to-long.md, string-builtin-args-not-converted.md, nested-captured-array-decays-early.md, constant-p-of-address-answers-1.md, types-compatible-p-array-element-qualifiers.md, enum-tag-before-colon-taken-for-underlying-type.md, const-complex-global-read-folds-to-real-part.md, imag-of-complex-float-rvalue-shifts-int.md, abs-builtin-volatile-operand-read-twice.md, va-start-extra-arguments-evaluated.md, va-arg-struct-alignment-differs-from-caller.md, alignof-of-local-ignores-declared-alignment.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-13
- kind: rewrites+reports

**Says.**  Parses one primary expression (constant, string, name, builtin, or an operator reached through `__extension__`) and leaves its value on vtop; returns 1 only for a `sizeof (type)` operand.

**Needs.**
1. An operator after `__extension__` behaves as without it.
2. A constant has the type and value of its token.
3. A const global is folded only if its bytes are its final value.
4. A folded read keeps the object's type (unqualified) and what `__alignof__` and `&` need from its symbol.
5. A builtin's arguments are converted to its parameter types, and its result has the declared type.
6. A builtin evaluates each operand exactly as often as C says.
7. A part of a `_Complex` value is read from the right place for every form of vtop.
8. `__builtin_constant_p` answers 1 only for a compile-time value.
9. `__builtin_types_compatible_p` ignores top-level qualifiers.
10. An address-taken object is marked before anything relies on its value.
11. A name binds to the right symbol, captures included, and keeps its array type.
12. va_arg steps and aligns as the caller placed the argument.

**Checked by.**
1. NOTHING (broken: stale copies, lines 249-342, 1942-1968).
2. lines 65-182; bit-precise width 151-153. Imaginary integers: known report.
3. lines 2212-2214 (const, not volatile, not tentative): NOTHING for relocations, `_Complex`, weak or alias.
4. line 270 (`&`) only; NOTHING for type bits (2241-2277) and alignment (541).
5. lines 573, 607, 990, 1036, 1053-1056, 1740, 1911; NOTHING for expect, creal/cimag/conj, string builtins.
6. lines 568, 601; volatile abs: known report; va_start: known report.
7. lines 431-466 for `__imag__`; NOTHING for the builtin copy (1144-1148).
8. lines 657, 701-703: NOTHING for symbol addresses and volatile.
9. lines 616-617 (outer type only).
10. lines 281-283 (dead unless through `__extension__`; live `&` is `unary.c: unary_take_address`).
11. lines 2083-2093, 2105-2142; NOTHING for the early decay (2196).
12. lines 1573-1575, 1593; known report for packed structs.

**Tried.**
- 3, weak const overridden by another unit: not run, the judge takes one unit per program. Alias `const` of a writable object (`out/f1.c`): hosts disagree (gcc folds too), dropped.
- 8, the vreg scan (lines 705-729) with a param or local set on one path (`out/g2.c`, `out/g3.c`): coverage "missed"; in g3 the write is `STORE`, and the scan accepts only `ASSIGN`, so line 724 did not run.
- `out/pr.c` (verification): choose_expr, classify_type, clz/ctz/popcount, ilogb, bswap, prefetch, clear_padding, string, wide and character literals, `__func__`, `&&label`: no difference (verdict `missed`, 271 of 1096 lines).

**Open.**
- Coverage is partial: the programs each ran about a tenth of the function. clear_padding, prefetch, choose_expr, classify_type, ilogb, clz/ctz, string literals and `&&label` ran once each with one operand (pr.c). Not attacked: setjmp/longjmp, frame/return address, atomics, va_copy, builtin_complex refusals, undeclared-name lookup, capture lookup beyond `out/n1.c`, `out/n2.c`.
- Non-ARM arms (lines 1300-1466, 1607-1681) were not reviewed.
- The reported programs were run at every level: the fault is the same at each (n2.c only at -O0 and -O1). No program was `same`, so no pass-dependent behaviour was compared.
- Found beside this function: `enum TAG :` in `_Generic` and unnamed bit-fields (`out/en.c`, `out/en2.c`, struct.c).

## `complex_rvalue_imag`

- hash: 85a509e093
- status: draft
- report: none
- by: Antigravity, 2026-12-16
- kind: fact

**Says.**  Trivial: spills a non-lvalue `_Complex` operand wider than 8 bytes to a held local temporary via `vstore()` and pushes an lvalue pointing at its imaginary component (`+elem_size`).

**Needs.**  none beyond the types

**Checked by.**  Lines 35-46 allocate `get_temp_local_var(2 * elem_size, elem_size >= 16 ? 16 : 8, &t.vr)`, store `vtop`, advance `t.c.i += elem_size`, and keep `t.vr` so the temp slot stays reserved on `vstack`.

**Tried.**  Not reached at runtime without hitting `cond-complex-double-loses-imaginary-part.md` (`out/cplx_imag2.c`), because non-ternary `_Complex double`/`long long` producers (`cplx_imag.c`, `cplx_imag3.c`, `pbp_cov2.c`) return `VT_LVAL` and take `primary.c:431` or `439` instead.

**Open.**  none
