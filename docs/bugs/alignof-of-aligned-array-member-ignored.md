# `__alignof__(a.arr)` of an array member declared `_Alignas(8)` gives the element type's alignment (1), not 8

**Status:** open · **Severity:** correctness (wrong value, front end, every level) · **Found:** 2026-12-15 (while fixing alignof-of-aligned-member-ignored.md: a shape that fix's VT_LVAL gate cannot cover) · **Reported by:** qwen4-35b-a3b-q8_0

## Summary
The fix of alignof-of-aligned-member-ignored.md records a field's declared alignment on the member lvalue
(SValue `member_align`, set by unary_member from `s->a.aligned`) and the `__alignof__` site consults it only when
the operand is an lvalue (VT_LVAL), which keeps converted rvalues (`m++`, casts) on their type's alignment.  An
array member is never an lvalue (unary_member skips `vtop->r |= VT_LVAL` for VT_ARRAY/VT_VLA types), so its mark
is never consulted: `__alignof__(a.arr)` gives the element type's alignment (1 for `char`), where gcc and clang
give the member's declared alignment (8).  The scalar member shape is fixed; this is the array-member shape the
report does not show.

## Reproducer
```c
#include <stdio.h>
struct A { _Alignas(8) char arr[4]; char n; };
int main(void) {
    struct A a; a.n = 0;
    printf("%d %d %d\n", (int)__alignof__(a.arr), (int)__alignof__(a.n), (int)__alignof__(a));
    return a.n;
}
```

| | output |
|---|---|
| gcc -m32, clang | `8 1 8` |
| tcc -O0, -O1, -O2, -Os (QEMU, mps2-an505) | `1 1 8` |

The `aligned(8)` attribute spelling gives the same values.  The struct's own alignment (8) is right.

## Root cause
Pass: none (front end).
- source/frontend/gen/expr/unary.c:1062: unary_member does not set VT_LVAL on an array-typed member, and the
  `member_align` mark set next to it is only read under a VT_LVAL gate.
- source/frontend/gen/expr/primary.c (the `__alignof__` site): the gate `(vtop[1].r & VT_LVAL) && member_align`
  excludes the array member, so the site falls back to `type_size` -- the element type's alignment.
Missing condition: an array member's declared alignment must be reported too.  The VT_LVAL gate cannot simply be
dropped: a converted rvalue copied from a member lvalue (the result of `m++`, a cast, an assignment result) must
keep its type's alignment (verified against gcc: `__alignof__(d.m++)` is 1, not 8).

## Regression lock
none (the scalar shapes are pinned by tests/ir_tests/1012_alignof_aligned_member.c)

## Likely fix
Let the site see the mark without the lvalue requirement in the one case that cannot be a converted rvalue: a
bare array name keeps the array type in the sizeof/alignof operand context (no decay -- noted in
alignof-of-global-derived-expression-keeps-object-alignment.md), so consulting `member_align` when the operand's
type is an array (VT_ARRAY/VT_VLA) cannot confuse the shape with a pointer.  Alternatively record the member
access itself rather than the lvalue-ness.  A decayed array (`a.arr + 0`, passed as `char *`) must keep the
pointer's alignment, as gcc does.

**Fix complexity:** S