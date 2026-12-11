# source/frontend/gen/sym/attr_merge.c

## `patch_type`

- hash: 91753b8093
- status: draft
- report: gnu89-extern-inline-replaced-body-still-inlined.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-11
- kind: reports

**Says.**  Merges a redeclaration `type` into the existing symbol `sym`: rejects redefinitions and incompatible types, completes array sizes, merges function attributes/static/inline, and keeps K&R, nonnull and c_api facts.

**Needs.**
1. A second real definition is an error, except a replaced gnu89 rewritten extern inline.
2. A replaced rewritten extern-inline definition leaves no trace of its body in the symbol (inline body).
3. Incompatible C types are an error.
4. Function attributes of both declarations are kept (noreturn, const, pure, noinline ...).
5. static/inline of the merged function are right (static from prototype, inline rule).
6. Array size from a later declaration is set without changing a shared typedef's type.
7. nonnull added by one declaration does not leak to other functions sharing a typedef'd type.
8. K&R definition and prototype keep the right parameter types for body and calls.
9. Asm-label symbol takes the C type, static only if both static.

**Checked by.**
1. attr_merge.c:378-393 (lines 386-387 reached only by e1.c)
2. NOTHING (e1.c hit)
3. attr_merge.c:420-429
4. NOTHING for attributes on a later extern declaration: 451-459 merge only for definitions, 460-471 drop the new declaration's func attrs (d2.c: const after definition lost; missed optimisation only, not a miscompile)
5. attr_merge.c:432-447, 462
6. attr_merge.c:511-518
7. attr_merge.c:241-249, 465-470
8. attr_merge.c:489-505
9. NOTHING (401-407 never ran)

**Tried.**
- a1, a3, a4, d1, d2, d4: attribute/static/inline merge across declaration orders: same.
- b1, b2: nonnull on one of two functions sharing a typedef'd type: same.
- c1: K&R definition vs prototype (char/short/float params), both orders: same.
- c3, c4: static/inline/non-static prototype mixtures: same.
- c2, b4, e3: array size completion: missed (18 of 78 lines; the array-completion lines 511-518 never ran). a2.c, e2.c: rejected (C99 extern-inline redefinition, non-static after static: tcc and asan refuse them, as they should).
- e1: gnu89 extern inline replaced by a definition: hit (the report).
- d3: asm label then C declaration: rejected by the host assembler, not tried further.

**Open.**  Lines 401-407 (asm label), 424-428 (c_api / yasc redeclaration), 439-440, 490-507 (K&R merge with knr_proto) never ran; yasc paths not reviewed.
