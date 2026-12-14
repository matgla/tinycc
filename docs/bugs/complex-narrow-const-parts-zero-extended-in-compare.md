# `==`/`!=` with a constant `_Complex short`/`char` operand compares the zero-extended part with the signed one

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `gen_opic`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification, cause)

## Summary
`gen_complex_int_cmp` unpacks a constant complex operand into its parts with a mask and pushes each part as an
`int` constant, without sign extension. A negative part of a signed `_Complex short` / `_Complex signed char`
constant becomes 65535 / 255 and is compared with the other operand's part, which is loaded or converted as a signed
value (-1). `z == (_Complex short)-1` is false for `z = -1`.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) void s(_Complex short z){
  printf("rt %d %d\n", z == -1, z == (_Complex short)-1);
}
int main(void){
  s(-1);
  printf("c1 %d\n", (_Complex short)-1 == -1);
  printf("c2 %d\n", (_Complex short)(-1 + 0i) == (_Complex int)-1);
  printf("c3 %d\n", (_Complex signed char)(-1 + 0i) == -1);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `rt 1 1` / `c1 1` / `c2 1` / `c3 1` |
| tcc -O0, -O1, -O2, -Os | `rt 1 0` / `c1 0` / `c2 0` / `c3 0` |

The stored constant is right: `_Complex short a = (_Complex short)-1;` prints parts `-1 0`, and `a == c` with a
non-constant `c` is right. `out/d.c` (`sint`) and the last line of `out/a.c` show the same.

## Root cause
Pass: none (front end).
source/frontend/gen/op/complex.c:55-68 (`gen_complex_int_cmp`): `r_real_c = vtop[0].c.i & mask` (and imag, and the
lhs) with `mask = (1 << elem*8) - 1`, no sign extension for a signed element; complex.c:83, 95, 116, 133 push them
with `vpush64(VT_INT, ...)`. A non-constant operand is loaded with its narrow signed type (sign-extended). In the
all-constant case the `int` side (op.c:1002-1003 masks a real `int` constant to 32 bits) keeps -1 while the
`short` side becomes 65535.
Missing condition: a constant part of a signed narrow element must be sign-extended from the element width before it
is compared.

## Regression lock
none

## Likely fix
In complex.c:55-68 sign-extend `*_real_c` / `*_imag_c` from `elem*8` bits when the operand's type is not
`VT_UNSIGNED` (or push them with the element type instead of `VT_INT`).

**Fix complexity:** S
