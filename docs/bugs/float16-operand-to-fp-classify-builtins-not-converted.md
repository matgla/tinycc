# `_Float16` operands of signbit / isinf / isnan / islessgreater reach the float and double paths unconverted

**Status:** open · **Severity:** correctness (wrong code at every level; the cause is in the front end) · **Found:** 2026-12-13 (Sonnet review of `unary_builtin_fp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The runtime paths convert an operand only when its type is `VT_FLOAT` (or, for isinff/isnanf/signbitf, to float).
A `_Float16` (`VT_HALF`) operand is passed as its 16-bit image to `isinf(double)` / `isnan(double)`, stored in a
double-sized temp for signbit (the word at +4 is then tested), or given raw to `__aeabi_fcmpun` / `__aeabi_fcmpeq`.

## Reproducer
`out/j.c` (hosts use `float` for the type):
```c
#include <stdio.h>
#ifdef __TINYC__
typedef _Float16 H;
#else
typedef float H;
#endif
__attribute__((noinline)) int nn(H h) { return __builtin_isnan(h) != 0; }
__attribute__((noinline)) int ii(H h) { return __builtin_isinf(h) != 0; }
__attribute__((noinline)) int ss(H h) { return __builtin_signbit(h) != 0; }
__attribute__((noinline)) int uu(H h) { return __builtin_isunordered(h, h) != 0; }
int main(void) {
  volatile float z = 0.0f;
  H nanv = (H)(z / z), inf = (H)(1.0f / z), m = (H)-2.0f, p = (H)2.0f;
  printf("%d\n", nn(nanv));
  printf("%d\n", nn(p));
  printf("%d\n", ii(inf));
  printf("%d\n", ii(p));
  printf("%d\n", ss(m));
  printf("%d\n", ss(p));
  printf("%d\n", uu(nanv));
  return 0;
}
```
| | output (nn nn ii ii ss ss uu) |
|---|---|
| hosts | `1 0 1 0 1 0 1` |
| tcc, every level | `0 0 0 0 0 0 1` |

`out/n.c` (same typedef), `islessgreater(n, one)` with `n` a NaN:
```c
__attribute__((noinline)) int lg(H a, H b) { return __builtin_islessgreater(a, b); }
/* lg(one, two), lg(one, one), lg(n, one) */
```
| | output |
|---|---|
| hosts | `1 0 0` |
| tcc, every level | `1 0 1` |

Judge: `o0` for both; -O1, -O2 and -Os give the same (run on QEMU, `tcc_run`). arm-none-eabi-gcc (`-mfp16-format=ieee`) calls
`__gnu_h2f_ieee` on the operand before the compare for `isnan`, `isinf` and `islessgreater`.

The `islessgreater` cast is the one that islessgreater-integer-operand-not-converted.md misses for an integer operand; one fix
(convert both operands to the common real type) covers both.

## Root cause
Pass: none (front end). source/frontend/gen/builtin/fp.c, `unary_builtin_fp`:
- signbit: lines 274-312 choose 8 bytes and cast only `VT_FLOAT`.
- isinf: lines 425-448; isnan: lines 578-592: no cast for `VT_HALF`.
- islessgreater: lines 876-895: `VT_HALF` is neither float nor double and is not cast.

isunordered (lines 794-816) is right: it casts every operand that is not double.

Missing condition: an operand whose type is not the type the helper (or temp) expects must be converted to it,
whatever that type is.

## Regression lock
none

## Likely fix
Cast a `VT_HALF` operand to float (or double) right after `parse_builtin_params`, or test "is not the target type"
instead of "is float", as isunordered does.

**Fix complexity:** S
