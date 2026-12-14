# `const __typeof__(int[3]) x`: the qualifier stays on the array type, the element is not const

**Status:** open · **Severity:** correctness (wrong code at every level) · **Found:** 2026-12-07 (Sonnet review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A qualifier written before `__typeof__(T)` with an array `T` is already in `t` when the typeof type is merged at
`basic_type2` / `basic_type1` (`t = (t & ~VT_BTYPE) | u`), so it ends on the array's own type word and not on the
element (C 6.7.3p9). The typedef path splits the qualifiers off and calls `parse_btype_qualify`, so `const A3`
with `typedef int A3[3]` is right; a qualifier written after the typeof also goes through `parse_btype_qualify`.
`&x[0]` then has type `int *`: `_Generic` picks the wrong branch, and writes through it are not diagnosed.

## Reproducer
```c
#include <stdio.h>
typedef int A3[3];
int main(void)
{
  const __typeof__(int[3]) x = {1, 2, 3};
  const A3 y = {1, 2, 3};
  printf("%d %d\n", _Generic(&x[0], const int *: 1, int *: 2), _Generic(&y[0], const int *: 1, int *: 2));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang | `1 1` |
| tcc -O0, -O1, -O2, -Os | `2 1` |

Run on QEMU (mps2-an505, `tcc_run`); a global `const __typeof__(int[3])` gives `2` too. Seen first in the pack's
`out/c.c` (judge verdict `o0`), third line.

## Root cause
Pass: none (front end).
- source/frontend/gen/decl/btype.c:527-537: typeof goes to `basic_type2` (355), which sets `u = type1.t` and
  jumps to `basic_type1` (211-227): `t = (t & ~(VT_BTYPE | VT_LONG)) | u` keeps the earlier qualifiers in `t`.
- Compare btype.c:871-875 (typedef name): `u = t & ~(VT_CONSTANT | VT_VOLATILE), t ^= u; ... parse_btype_qualify(type, t)`.
Missing condition: when the merged type is an array, qualifiers already collected must be moved to its element
with `parse_btype_qualify`, as the typedef path does.

## Regression lock
none

## Likely fix
At `basic_type2`, if `type1.t & VT_ARRAY`, split VT_CONSTANT/VT_VOLATILE (and VT_ATOMIC) out of `t` and apply them
with `parse_btype_qualify` after the merge.

**Fix complexity:** S
