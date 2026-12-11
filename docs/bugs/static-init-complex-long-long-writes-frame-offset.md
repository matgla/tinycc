# `static _Complex long long z = 5;` stores -16 as the real part

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `init_putv`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A static `_Complex long long` (16 bytes) initialized from a scalar constant gets real part -16 and imaginary part 0,
whatever the value: `= 0`, `= 5`, `= 5LL`, `= 0x100000005LL`, `= 5 + 7i` all give the same bytes. `_Complex short`,
`_Complex int`, `_Complex float`, `_Complex double` in the same program are right.

## Reproducer
```c
#include <stdio.h>
static _Complex double z = 3;
static _Complex float zf = 4;
static _Complex short zs = 70000 - 69999;
static _Complex long long zl = 5;
int main(void) {
  printf("%f %f %f %f\n", __real__ z, __imag__ z, __real__ zf, __imag__ zf);
  printf("%d %d %lld %lld\n", __real__ zs, __imag__ zs, __real__ zl, __imag__ zl); return 0; }
```

| | output (second line) |
|---|---|
| gcc, clang (ASan, UBSan) | `1 0 5 0` |
| tcc -O0, -O1 | `1 0 -16 0` |

Judge verdict `o0` (out/j.c); -O0 and -O1 run on QEMU through `tcc_run`. The object's `.data` bytes
(`arm-none-eabi-objdump -s`) are `f0ffffff ffffffff 00000000 00000000` for each of the five initializers above.

## Root cause
Pass: none (front end, static initializers, every level).
source/frontend/gen/init/initializer.c:init_putv, the `VT_COMPLEX` branch 1229-1238: for a 16-byte complex it does
`memcpy(ptr, &vtop->c, complex_size)` without checking that vtop is a constant. Inference (not traced): the cast at
1112 (`gen_assign_cast`) of a constant to `_Complex long long`, which has no register-pair form, leaves the value in a
frame temporary, so `vtop->c.i` is that temporary's frame offset (-16), and the imaginary half is the zeroed rest of
the CValue. The constant value is the same -16 for every initializer, which fits a frame offset, not a value.

Missing condition: the complex branch writes `vtop->c` only when vtop is a `VT_CONST` without `VT_LVAL`; a 16-byte
integer complex constant must keep both halves in the CValue (as `cplx[2]` does for `_Complex double`).

## Regression lock
none

## Likely fix
Fold the conversion of a constant to `_Complex long long` into the CValue (real in bytes 0-7, imaginary in 8-15)
instead of a frame temporary, and make init_putv reject a non-constant complex value ("initializer element is not
constant") instead of copying its CValue.

**Fix complexity:** M
