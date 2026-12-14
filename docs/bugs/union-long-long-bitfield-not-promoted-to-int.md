# A `long long` bit-field of at most 32 bits in a union keeps type `long long` (in a struct it becomes `int`)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `struct_layout`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For GCC compatibility tcc gives a `long long` bit-field of width <= 32 the type `int`
(source/frontend/gen/decl/struct.c:304-305), so it promotes to `int` like GCC and clang do. That conversion sits in the
struct bit-field branch only; the union branch (253-259) skips it. In a union, `u->x - 21` with
`unsigned long long x:20` is computed as unsigned 64-bit: `1 - 21 < 0` is false in tcc, true in GCC/clang.

## Reproducer
```c
#include <stdio.h>
union U { unsigned long long x:20; int i; };
__attribute__((noinline)) int fu(union U *u){ return u->x - 21 < 0; }
int main(void){ union U u; u.i=0; u.x=1; printf("%d %u\n",fu(&u),(unsigned)sizeof(u.x - 21)); return 0; }
```

| | output |
|---|---|
| gcc, clang (host) | `1 4` |
| tcc -O0, -O1, -O2, -Os | `0 8` |

The pack's out/b.c (same union, plus the struct form which tcc gets right) got the judge verdict `o0`; the program
above was run on QEMU (`tcc_run`) at each level. arm-none-eabi-gcc (cortex-m33) also gives sizeof(u.x - 21) == 4.

## Root cause
Pass: none (front end, record layout).
- source/frontend/gen/decl/struct.c:253-259 (union member) never reaches 304-305, which rewrites the bit-field's type
  to `VT_INT` only in the PCC struct bit-field path.
- Missing condition: the `size == 8 && bit_size <= 32` promotion must apply to union bit-fields too.

## Regression lock
none

## Likely fix
Do the `long long` -> `int` rewrite (in pcc mode, `bit_size >= 0`) before the union/struct split.

**Fix complexity:** S
