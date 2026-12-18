# `aligned(M)` on a variable of an `aligned(N)` typedef is ignored when `M < N`

**Status:** open · **Severity:** correctness (wrong alignment / ABI) · **Found:** 2026-12-16 (review of `merge_symattr`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When a variable is declared with a typedef carrying `__attribute__((aligned(N)))` and an explicit `__attribute__((aligned(M)))` with `M < N` (either before or after the typedef name), GCC and Clang let the variable's `aligned(M)` override the typedef's alignment. TinyCC keeps `N` (`16` instead of `4` or `1`).

## Reproducer
`out/m6_clean.c` (judge verdict `o0`):
```c
#include <stdio.h>

typedef int A16 __attribute__((aligned(16)));
A16 g_after __attribute__((aligned(4))) = 7;
__attribute__((aligned(4))) A16 g_before = 9;
A16 g_a1 __attribute__((aligned(1))) = 11;

int main(void) {
    printf("%d %d %d %d %d %d\n",
           (int)__alignof__(g_after), g_after,
           (int)__alignof__(g_before), g_before,
           (int)__alignof__(g_a1), g_a1);
    return 0;
}
```
| compiler | output |
|---|---|
| clang (ASan+UBSan, -O2), gcc (-O2) | `4 7 4 9 1 11` |
| tcc -O0 | `16 7 16 9 16 11` |

## Root cause
Pass: none (front end).
- `source/frontend/gen/decl/btype.c:898` (`parse_btype_body` -> `sym_to_attr` at `btype.c:28`) calls `merge_symattr(&ad->a, &s->a)` (`source/frontend/gen/sym/attr_merge.c:31-32`), which takes `sa1->aligned > sa->aligned`, overwriting any earlier `aligned(M)` (`g_before`) and setting `ad->a.aligned` to `16`.
- Then `source/frontend/gen/decl/attribute.c:745` (`if (a > ad->a.aligned)`) refuses to lower `ad->a.aligned` to a trailing `aligned(4)` or `aligned(1)` (`g_after`, `g_a1`).
- Missing condition: an explicit `aligned(M)` on a variable declaration must override (including lowering) the alignment inherited from a typedef rather than taking the maximum with the typedef's `aligned`.

## Regression lock
None.

## Likely fix
Keep the typedef's `aligned` separate from the declaration's own `aligned` in `AttributeDef` (as needed for `typedef-aligned-applies-to-pointer.md`) so an explicit `aligned(M)` on a variable declaration overrides the typedef's alignment, while redeclarations of the same variable continue to take the maximum.

**Fix complexity:** M
