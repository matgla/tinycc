# Repeated `aligned` attributes: the last one wins instead of the largest

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `parse_attribute`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`__attribute__((aligned(16), aligned(4)))` on a variable gives alignment 4 in tcc; GCC and Clang keep the largest
(16). Code that relies on the declared alignment (DMA buffers, `ldrd`/vector access, `_Alignof`) gets an
under-aligned object.

## Reproducer
```c
#include <stdio.h>
__attribute__((aligned(16), aligned(4))) char v;
int main(void) { printf("%d\n", (int)__alignof__(v)); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `16` |
| tcc -O0, -O1, -O2, -Os | `4` |

## Root cause
Pass: none (front end).
source/frontend/gen/decl/attribute.c:736 (`parse_attribute`, case TOK_ALIGNED1/2): `ad->a.aligned = exact_log2p1(n);`
overwrites any alignment recorded earlier in the same or a previous attribute list.
Missing condition: on a declaration a later `aligned(n)` may only raise the recorded alignment (keep the maximum).
(Whether `attr_merge.c` has the same overwrite when the attributes come from two declarations was not checked.)

## Regression lock
none

## Likely fix
`int a = exact_log2p1(n); if (a > ad->a.aligned) ad->a.aligned = a;` (typedefs may lower alignment in GCC only with
a single attribute; keep that case if it is supported).

**Fix complexity:** S
