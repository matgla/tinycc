# Re-declared `aligned` attributes: the first declaration's wins instead of the largest

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (while fixing docs/bugs/aligned-attribute-repeated-last-wins.md, which flagged this merge as unchecked) · **Reported by:** Qwen4 35B-A3B UD-IQ4_XS (MTP)

## Summary
`__attribute__((aligned(4))) char q;` followed by `__attribute__((aligned(32))) char q;` gives alignment 4 in tcc;
GCC keeps the largest (32) across all declarations of one name. `merge_symattr` copies the incoming declaration's
alignment only when the symbol has none recorded yet, so the first declaration's alignment sticks even when a later
one is larger. Code that relies on the declared alignment (DMA buffers, `ldrd`/vector access, `_Alignof`) gets an
under-aligned object.

## Reproducer
```c
#include <stdio.h>
__attribute__((aligned(4))) char q;
__attribute__((aligned(32))) char q;
int main(void) { printf("%d\n", (int)__alignof__(q)); return 0; }
```

| | output |
|---|---|
| gcc | `32` |
| tcc -O0, -O1, -O2, -Os | `4` (front end; -O0 and -O2 checked on QEMU) |

Also checked against host gcc: `aligned(16)` then `aligned(4)` on one name stays 16 there and 16 in tcc (the first
happens to be the largest); `aligned(8)` then `aligned(2)` stays 8 in both. Only the raise-after-lower order differs.

## Root cause
Pass: none (front end).
source/frontend/gen/sym/attr_merge.c:29 (`merge_symattr`): `if (sa1->aligned && !sa->aligned) sa->aligned = sa1->aligned;`
copies the incoming alignment only when none is recorded, so the first declaration's value wins.
Missing condition: the incoming alignment replaces the recorded one when it is larger (keep the maximum), as
`parse_attribute` now does within one declaration (docs/bugs/aligned-attribute-repeated-last-wins.md).

## Regression lock
none

## Likely fix
`if (sa1->aligned > sa->aligned) sa->aligned = sa1->aligned;`

**Fix complexity:** S