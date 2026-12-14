# A member's `aligned(N)` smaller than its natural alignment lowers it (GCC only raises it unless packed)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `struct_layout`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In `struct { char c; int x __attribute__((aligned(2))); }` GCC (x86 and ARM) keeps `x` 4-aligned: without
`packed`, `aligned` can only increase alignment. tcc sets the member's alignment to exactly N
(source/frontend/gen/decl/struct.c:250-251), so `x` lands at offset 2 and the struct is 6 bytes, align 2. The layout
differs from every other compiler: an ABI mismatch with code built by GCC, and wrong `sizeof`/`offsetof`.

## Reproducer
```c
#include <stdio.h>
#include <stddef.h>
struct A { char c; int x __attribute__((aligned(2))); };
struct A1 { char c; int x __attribute__((aligned(1))); };
int main(void){ printf("%u %u %u %u %u\n",(unsigned)sizeof(struct A),(unsigned)offsetof(struct A,x),
  (unsigned)_Alignof(struct A),(unsigned)sizeof(struct A1),(unsigned)offsetof(struct A1,x)); return 0; }
```

| | output |
|---|---|
| gcc (host) | `8 4 4 8 4` |
| tcc -O0, -O1, -O2, -Os | `6 2 2 5 1` |

The pack's out/b.c (first line, `8 4` vs `6 2`) got the judge verdict `o0` (hosts agree); the program above was run
on QEMU (`tcc_run`) at each level. arm-none-eabi-gcc (cortex-m33) gives offsetof(A, x) == 4 (static assert).

## Root cause
Pass: none (front end, record layout).
- source/frontend/gen/decl/struct.c:250-251: `if (a) align = a;` overwrites the natural (or packed) alignment.
- Missing condition: without a packed attribute or pragma pack on the member, `align = max(align, a)`.

## Regression lock
none

## Likely fix
`if (a && (a > align || packed)) align = a;` (packed as computed at 236-245). The record-level attribute
(366-368) already takes the maximum.

**Fix complexity:** S
