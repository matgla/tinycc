# source/frontend/gen/gen_priv.h

## `diag_stack_site`

- hash: 08fbc5f2b3
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Returns 1 when a -Wvla/-Walloca site may be reported: not inside an inline expansion and not in a system header (skipping ':'-named pseudo files to the real file).

**Needs.**
1. `file` valid or NULL; pseudo-file chain ends at a real file or NULL.
2. Pseudo files (name starting ':') have a `prev`; otherwise the loop stops on the pseudo file itself.

**Checked by.**
1. line 1315 `!f ||` handles NULL.
2. line 1313 `&& f->prev` stops the walk; a bare pseudo file then uses its own `sys`.

**Tried.**  d1.c (`// diag: -Wvla -Walloca`, a VLA and a __builtin_alloca in a plain function): both warnings at -O0 and every level, judged same (5 of 7 lines; the pseudo-file walk 1312-1314 did not run).

**Open.**  The pseudo-file walk and the system-header / inline-expansion silences were not driven.

## `cplx_const_get`

- hash: 41e34e513b
- status: draft
- report: complex-const-cast-to-integer-type-wrong.md, const-complex-global-read-folds-to-real-part.md
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Unpacks a constant floating complex into two long doubles according to the element type.

**Needs.**
1. `bt` is the element base type (not the complex type word, not an integer type).
2. The CValue holds the layout cplx_const_set writes: float packed in c.i, otherwise doubles at 0 and 8 (or long doubles when LDOUBLE_SIZE 16).
3. The value was really a constant, not an lvalue / frame offset.

**Checked by.**
1. NOTHING (callers pass base type; integer types fall into the double branch).
2. Writers in primary.c / op/complex.c, same layout.
3. NOTHING in the function; callers test VT_CONST.

**Tried.**  c1.c (folds of float/double/long double complex constants, all 9 lines ran) and c6.c: same. c2.c / c3.c / c4.c / c5.c (o0) found a zero imaginary part when a `const` complex global is read: the front end's const-scalar read fold (expr/primary.c:2194) takes the first element and drops VT_COMPLEX; not this function (static-const-complex-imag-zero.md).

**Open.**  1 for integer element types is the known report.

## `cplx_const_set`

- hash: 671b585239
- status: draft
- report: none
- by: Sonnet 5.5 (Claude Code), verified by claude-opus-5-5, 2026-12-10
- kind: fact

**Says.**  Packs two long double parts into a CValue in the layout of the element type (float pair in c.i, double pair at 0 and 8, long double pair).

**Needs.**
1. `bt` is the element base type.
2. Parts are representable in the element type (narrowing is the intended rounding).
3. The caller writes into a CValue that is a constant, not an lvalue.

**Checked by.**
1. NOTHING (callers pass the base type).
2. The casts on lines 1352 and 1361 round.
3. NOTHING in the function; the callers are the fold sites.

**Tried.**  c6.c (non-const global initializers folded from float / double / long double complex products and sums, judged same): 9 of 9 lines ran. c2.c folds (o0) are wrong only through the const-variable read fold (static-const-complex-imag-zero.md), not through this function.

**Open.**  Division fold is shadowed by a known report (complex-double-division-static-initializer-not-constant.md).
