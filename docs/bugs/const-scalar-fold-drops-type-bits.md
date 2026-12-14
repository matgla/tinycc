# A folded `const` scalar loses `signed` and `_BitInt(N)` from its type

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (review of `unary_primary`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Reading a `const signed char` global yields a type that is neither `signed char` nor `char` nor `unsigned char` to `_Generic` (only `default` matches); reading `const unsigned _BitInt(8)` yields `unsigned char`, which promotes to `int`, so `u + u` is 400 and not 144.

## Reproducer
`out/f2.c`, judged `o0` (every level run on QEMU with `tcc_run`).
```c
#include <stdio.h>
const signed char sc = 1;
const int al __attribute__((aligned(16))) = 3;
const unsigned _BitInt(8) u = 200;
int main(void){
  printf("gen %d\n", _Generic(sc, signed char: 1, char: 2, unsigned char: 3, default: 4));
  printf("align %d\n", (int)__alignof__(al));
  printf("bit %d %d\n", (int)sizeof(u + u), (int)(u + u));
  return 0; }
```

| | output |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2) | `gen 1 / align 16 / bit 1 144` |
| tcc -O0, -O1, -O2, -Os | `gen 4 / align 4 / bit 4 400` |

`out/bits.c` (judge `o0`, same at every level): `const unsigned _BitInt(40) w` of all ones, `w + 1uwb == 0` is 0 (hosts 1);
`__auto_type b = sc;` and `__typeof__(sc)` are not `signed char` / `const signed char` either (`_Generic` on `&b` and on
`(__typeof__(sc) *)0` takes `default`).

## Root cause
Pass: none (front end).
source/frontend/gen/expr/primary.c (`unary_primary`): lines 2241, 2261 and 2277 rebuild the type as `s->type.t & (VT_BTYPE | VT_UNSIGNED | VT_LONG)` (or bare `VT_LLONG`), dropping `VT_DEFSIGN`, `VT_BITINT`, the width and, for `__typeof__`, the qualifier. (The `align` line of the output is `alignof-of-folded-const-global-ignores-aligned.md`.)
Missing condition: the folded constant has the object's type, only unqualified (and `__typeof__(g)` sees the declared one).

## Regression lock
none

## Likely fix
`vtop->type.t = s->type.t & ~(VT_CONSTANT | VT_VOLATILE | VT_STORAGE)` in every branch.

**Fix complexity:** S
