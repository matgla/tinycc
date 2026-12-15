# `__alignof__(s.m)` of a member declared `_Alignas(8)` / `aligned(8)` gives the type's alignment (1), not 8 (the struct's own alignment is right)

**Status:** ready to verify · **Severity:** correctness (wrong value, front end, every level) · **Found:** 2026-12-13 (while fixing alignof-of-local-ignores-declared-alignment.md: the shapes its fix must keep) · **Reported by:** qwen4-35b-iq4_xs

## Summary
`struct D { _Alignas(8) char m; char n; };` with a local `d`: `_Alignof(d)` is 8 in tcc (right), but
`__alignof__(d.m)` is 1, the member type's alignment; gcc and clang give 8, the member's declared alignment. The
member's declared alignment is parsed and stored on the field's sym (`f->a.aligned`, struct.c:233) and drives the
layout, but nothing carries it to the member-access expression, so the `__alignof__` site cannot see it. The
`aligned` attribute spelling behaves the same. This is the alignof side of member alignment; the layout side
(`aligned(N)` smaller than the natural alignment lowers it instead of only raising it) is
member-aligned-attribute-lowers-alignment.md, a separate defect.

## Reproducer
```c
#include <stdio.h>
struct D { _Alignas(8) char m; char n; };
int main(void) {
    struct D d; d.m = 0; d.n = 0;
    printf("%d %d\n", (int)__alignof__(d), (int)__alignof__(d.m));
    return d.m;
}
```

| | output |
|---|---|
| gcc -m32, clang | `8 8` |
| tcc -O0, -O1, -O2, -Os (QEMU, mps2-an505) | `8 1` |

The `__attribute__((aligned(8)))` spelling gives the same values. A member of a global struct behaves the same
(the member's declared alignment is ignored); when the global object itself is over-aligned, the VT_SYM overreach
of alignof-of-global-derived-expression-keeps-object-alignment.md adds on top: `gs.c` of an `_Alignas(16)` global
struct gives 16 (the object's alignment) where gcc gives 1.

## Root cause
Pass: none (front end).
- source/frontend/gen/decl/struct.c:233: the member's declared alignment goes into the field's sym
  (`f->a.aligned`); the layout applies it (struct.c:258-259), but the member's CType carries no alignment.
- source/frontend/gen/expr/unary.c:884: `unary_member` finds the field's sym (`find_field`) and uses it for the
  under-aligned tracking, but the resulting lvalue keeps none of the field's declared alignment.
- source/frontend/gen/expr/primary.c:539-549 (the `__alignof__` site): consults only the base object's sym, with
  the type-matches-the-sym's-type guard, which (correctly) rejects the member access -- the member's type is not
  the base object's type. The field's alignment is unreachable from there.
Missing condition: a member-access expression must report the field's declared alignment when it has one, else the
member type's alignment.

## Regression lock
none

## Likely fix
Record the field's declared alignment on the member lvalue the way `underaligned` is recorded (an SValue field set
by unary_member from `s->a.aligned`, unary.c:884ff), and let the `__alignof__` site consult it before the type's
alignment; or give type_size a way to see it. The fix must agree with
alignof-of-global-derived-expression-keeps-object-alignment.md on the final value: gcc gives the member's declared
alignment if it has one, else the member type's alignment -- for a global base, that means the VT_SYM overreach is
removed at the same time (`gs.m` of an `_Alignas(16)` global with `m` declared `aligned(8)` must give 8, not 16).

**Fix complexity:** M

## Fix (ready to verify)

- Problem: the `__alignof__` site (source/frontend/gen/expr/primary.c) consulted only the base object's sym, under
  a type-matches-the-sym's-type guard that a member access fails (its type is the member's, not the object's), so
  the member's declared alignment (`f->a.aligned`, parsed and stored on the field's sym but absent from its CType)
  was unreachable: `__alignof__(d.m)` gave the member type's alignment (1) instead of 8, local and global, both
  spellings; on an over-aligned global the VT_SYM branch leaked the object's own alignment into `ge.m` (16 instead
  of the member's declared 8).
- Change: new SValue field `member_align` (source/frontend/svalue.h): `unary_member` records the field's declared
  alignment (`1 << (s->a.aligned - 1)`, 0 when the member has none) on the member lvalue on every access
  (source/frontend/gen/expr/unary.c), `gaddrof` clears it (`&m` is a pointer, not the member) and
  `svalue_init`/`vsetc` zero it; the `__alignof__` site consults it before the object's sym, gated on the operand
  being an lvalue (VT_LVAL) so a converted rvalue copied from a member lvalue (the result of `m++`, a cast, an
  assignment) keeps its type's alignment, as gcc does. The VT_SYM branch is no longer reached for a member that
  has a declared alignment, so the global shape of this report (`ge.m` -> 8, not the object's 16) is fixed with
  it; the VT_SYM overreach for the non-member derived shapes stays (separate report, below).
- Test: tests/ir_tests/1012_alignof_aligned_member.c — the report's reproducer unchanged, plus the attribute
  spelling, a plain member, `&d.m` (the pointer's alignment) and the global/over-aligned-global members. Fails on
  the unfixed compiler at -O0, -O1, -O2 and -Os (line 1 `8 1` vs expected `8 8`); passes at all four after the
  fix.
- Code size: finish.py: -O1/-O2/-Os totals +0 bytes, "no function grew" (the one new function per level is the new
  test's own main() entering the corpus).
- Not covered: the VT_SYM overreach for the non-member global-derived shapes (`&g`, `ga + 0`) and for a global
  member without a declared alignment of an over-aligned global (`gs.c` -> 16, gcc 1):
  alignof-of-global-derived-expression-keeps-object-alignment.md (open). An array member with a declared
  alignment (`__alignof__(a.arr)` -> 1, gcc 8) is not covered: array members carry no VT_LVAL, so the gate cannot
  see their mark; reported as alignof-of-aligned-array-member-ignored.md (open).