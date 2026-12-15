# `__alignof__` of a local array declared `_Alignas(16)` gives the element's alignment (1), not 16 (the global array gives 16)

**Status:** ready to verify · **Severity:** correctness (wrong value, front end, every level) · **Found:** 2026-12-13 (while fixing alignof-of-local-ignores-declared-alignment.md: the shapes its fix must keep) · **Reported by:** qwen4-35b-iq4_xs

## Summary
`_Alignas(16) char la[4];` gives `__alignof__(la)` == 1 in tcc, 16 in gcc and clang. The same declaration at file
scope gives 16 (the VT_SYM branch of the `__alignof__` site), so tcc disagrees with itself. The local's declared
alignment is on its sym (`a.aligned`, copied from the AttributeDef by decl_initializer_alloc), but the local-object
branch of the `__alignof__` site (added by the fix of alignof-of-local-ignores-declared-alignment.md) requires a
VT_LOCAL **lvalue** (VT_LVAL set), and a local array's value is VT_LOCAL without VT_LVAL: decl.c gives arrays none
(the comment at source/frontend/gen/init/alloc.c:802 says so). The operand keeps the array type --
`sizeof(_Alignas(16) char la[8])` is 8, the array's size, not the pointer's -- so `type_size` returns the element's
alignment, 1.

## Reproducer
```c
#include <stdio.h>
_Alignas(16) char ga[4];
int main(void) {
    _Alignas(16) char la[4];
    la[0] = 0;
    printf("%d %d\n", (int)__alignof__(ga), (int)__alignof__(la));
    return la[0];
}
```

| | output |
|---|---|
| gcc -m32, clang | `16 16` |
| tcc -O0, -O1, -O2, -Os (QEMU, mps2-an505) | `16 1` |

## Root cause
Pass: none (front end).
- source/frontend/gen/expr/primary.c:2201: the array-to-pointer decay at the identifier runs only for an lvalue
  array (`(vtop->type.t & VT_ARRAY) && (vtop->r & VT_LVAL)`); a local array has no VT_LVAL, so the operand keeps
  `char[4]`.
- source/frontend/gen/expr/primary.c:543-547 (the `__alignof__` site): the local-object branch requires
  `(r & (VT_VALMASK | VT_LVAL)) == (VT_LOCAL | VT_LVAL)`; the array's VT_LOCAL (no VT_LVAL) does not match, so the
  sym's `a.aligned` is never consulted and `type_size(&char[4], &align)` gives the element's alignment.
Missing condition: an operand that IS the declared object (its type matches the sym's type) must give the sym's
declared alignment whether or not VT_LVAL is set -- an array is a declared object too.

## Regression lock
none

## Likely fix
Widen the local branch at the `__alignof__` site to VT_LOCAL values with or without VT_LVAL, keeping the
type-matches-the-sym's-type guard. What else is VT_LOCAL without VT_LVAL: a non-array local's address value
(load.c:181, "VT_LOCAL without VT_LVAL means address of local variable"; under nocode_wanted gaddrof returns at
load.c:178 keeping that shape). Those are excluded by the type guard: the `&` handler gives the operand the
pointer's type -- verified with the current fix, `__alignof__(&a)` is 4, the pointer's alignment, not the object's
16. A member or element access is the member's type. The fix task must still confirm the guard holds for the
`&la` (address of the local array) and `&p` (parameter) shapes: both end up the pointer's type, so they stay out.

**Fix complexity:** S

## Fix (ready to verify)

- Problem: the local-object branch of the `__alignof__` site (source/frontend/gen/expr/primary.c, TOK_ALIGNOF)
  required `(r & (VT_VALMASK | VT_LVAL)) == (VT_LOCAL | VT_LVAL)`; a local array's value is VT_LOCAL without
  VT_LVAL (the array-to-pointer decay at the identifier only runs for an lvalue array), so the sym's declared
  alignment was never consulted and `type_size` gave the element's alignment.
- Change: widened the branch to `(r & VT_VALMASK) == VT_LOCAL` (with or without VT_LVAL), keeping the
  type-matches-the-sym's-type guard. The guard still excludes address values (gaddrof's VT_LOCAL-without-VT_LVAL
  shape carries the pointer's type) and member/element accesses (the member's type), verified by the test:
  `__alignof__(&la)` and `__alignof__(lp)` stay the pointer's alignment, `__alignof__(la[0])` stays 1.
- Test: tests/ir_tests/1012_alignof_local_array_declared.c (fails on the unfixed compiler at -O0, -O1, -O2 and -Os
  with `16 1`, passes everywhere after the fix; the report's reproducer is unchanged in it).
- Code size: finish.py: -O1 7299166 -> 7299166 (+0), -O2 6224494 -> 6224494 (+0), -Os 6063688 -> 6063688 (+0);
  no function grew (the change is one frontend constant-folding condition, no codegen effect).
- Not covered: nothing known. Related reported shapes stay separate: alignof-of-global-derived-expression-keeps-object-alignment.md,
  alignof-of-aligned-member-ignored.md, aligned-attribute-on-parameter-ignored.md (all already in docs/bugs, untouched here).