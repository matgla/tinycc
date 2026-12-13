# `__alignof__` of an expression derived from an `_Alignas(16)` global (`&g`, `g.m0`, `ga + 0`) gives the object's alignment (16), not the expression's type's alignment (4, 1, 4)

**Status:** open · **Severity:** correctness (wrong value, front end, every level) · **Found:** 2026-12-13 (while fixing alignof-of-local-ignores-declared-alignment.md: the shapes its fix must keep) · **Reported by:** qwen4-35b-iq4_xs

## Summary
The VT_SYM branch of the `__alignof__` site takes the object's sym for ANY value that carries VT_SYM, including
expressions derived from the object: `&g` (gaddrof clears only VT_LVAL, keeping VT_SYM and the sym backpointer), a
member access `g.m0` (the offset arithmetic keeps VT_SYM), and pointer arithmetic `ga + 0`, `&ga[0]` on a global
array. Their types are `char *`, `char` and `char *`, whose alignments are 4, 1 and 4 on ARM; gcc and clang give
those. The object itself (`__alignof__(g)` == 16, `__alignof__(ga)` == 16) is correct and must stay. The local
counterparts are correct now (`&a` and `a.m0` give the type's alignment), since the fix of
alignof-of-local-ignores-declared-alignment.md added a type-matches-the-sym's-type guard to the local branch. The
same overreach hits a `static` local (it carries VT_SYM too).

## Reproducer
```c
#include <stdio.h>
_Alignas(16) char g;
struct S { char c; };
_Alignas(16) struct S gs;
_Alignas(16) char ga[8];
int main(void) {
    gs.c = 0;
    printf("%d %d %d %d %d\n", (int)__alignof__(g), (int)__alignof__(&g), (int)__alignof__(gs.c),
           (int)__alignof__(ga), (int)__alignof__(ga + 0));
    return gs.c;
}
```

| | output |
|---|---|
| gcc -m32, clang | `16 4 1 16 4` |
| tcc -O0, -O1, -O2, -Os (QEMU, mps2-an505) | `16 16 16 16 16` |

Pre-existing: the derived shapes gave the same values before the local fix (verified on the base compiler at -O0).
`sizeof(ga)` is 8 at the operand, so the bare array name keeps the array type (no decay in the sizeof/alignof
operand context) -- relevant to the fix below.

## Root cause
Pass: none (front end).
- source/frontend/gen/expr/primary.c:541: `if (vtop[1].r & VT_SYM) s = vtop[1].sym;` -- no check that the operand
  is the object itself.
- `&g`: source/frontend/gen/value/load.c:113-137 (gaddrof) clears VT_LVAL only (line 137) and keeps VT_SYM and the
  sym backpointer; the `&` handler gives the operand the pointer's type.
- `g.m0`: source/frontend/gen/expr/unary.c:828 (unary_member) builds the lvalue by adding the field offset to the
  global's address; VT_SYM survives, the type is the field's.
- `ga + 0`, `&ga[0]`: the same VT_SYM survives the subscript/offset arithmetic on the global.
Missing condition: take the sym only when the operand's type matches the sym's type (the object itself) -- the
same guard the local branch at the same site now has (primary.c:543-547).

## Regression lock
none

## Likely fix
Guard the VT_SYM branch the same way: `vtop[1].sym && vtop[1].type.t == vtop[1].sym->type.t &&
vtop[1].type.ref == vtop[1].sym->type.ref`. Verified against the shapes above: `g` and `ga` keep the object's type
(the bare array name keeps the array type, no decay) and stay 16; `&g`, `gs.c`, `ga + 0`, `&ga[0]` fall to
type_size (4, 1, 4, 4), matching gcc/clang. The fix task must check the other VT_SYM-shaped operands the branch
serves (a global read in a call argument, a `static` local) keep working.

**Fix complexity:** S