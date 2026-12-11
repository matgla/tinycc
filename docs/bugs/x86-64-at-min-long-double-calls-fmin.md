# x86_64: `@min` / `@max` on `long double` call `fmin` / `fmax` with x87 arguments: the result is garbage (NaN)

**Status:** open · **Severity:** correctness (miscompile, x86_64, every level) · **Found:** 2026-12-10 (Sonnet review of `tcc_get_abi_softcall_name`) · **Reported by:** claude-opus-5-5 (program, verification; the suspicion is Sonnet 5.5's card)

## Summary
`@min(a, b)` / `@max(a, b)` on floating operands put `TCCIR_OP_FMIN` / `FMAX` (source/frontend/gen/builtin/misc.c:351-360,
`is_double = BTYPE != VT_FLOAT`, so a `long double` operand keeps its type). x86_64 does not inline them; the softcall
name comes from `tcc_get_abi_softcall_name` (source/backend/arch/x86_64/x86_64.c:326), which maps `VT_LDOUBLE` to the
double helpers `fmin` / `fmax`. The call is built with the long double ABI (80-bit operands in memory on the stack,
result taken from x87 `st(0)` with `fstpt`), but `fmin` takes two doubles in xmm0/xmm1 and returns in xmm0: what comes
back is whatever is in `st(0)`, a NaN here.

## Reproducer
```c
#include <stdio.h>
// expect: 1.500000
__attribute__((noinline)) long double lo(long double a, long double b) { return @min(a, b); }
int main(void) { printf("%f\n", (double)lo(1.5L, 4.5L)); return 0; }
```

| | output |
|---|---|
| stated (`@min` has no host compiler) | `1.500000` |
| x86_64-tcc -O0, -O1, -O2, -Os | `-nan` |

The pack's `out/fminmax_ld.c` (float, double and long double forms) is judged `o0`: the float and double lines are
right, the `long double` line prints `-nan -nan` instead of `1.500000 4.500000`.

x86_64-tcc -O1, `lo`: the two operands are copied as 16-byte x87 values to `(%rsp)` and `0x10(%rsp)`, then
`call fmin`, then `fstpt` of `st(0)`: the long double calling convention, aimed at a double function.

## Root cause
Pass: none (softcall lowering, ir/gen/softfloat.c through the target hook).
source/backend/arch/x86_64/x86_64.c:326, `tcc_get_abi_softcall_name`: `dbl` is true for `VT_DOUBLE` and
`VT_LDOUBLE` alike, so a long double FMIN/FMAX gets `"fmin"` / `"fmax"`.
Missing condition: a `VT_LDOUBLE` operand on x86_64 (LDOUBLE_SIZE 16, x87) must call `fminl` / `fmaxl`.
(`__builtin_fminl` is not affected: fp2.c calls `__fminl` itself on LDOUBLE_SIZE 16.)

## Regression lock
none

## Likely fix
In `tcc_get_abi_softcall_name` return `"fminl"` / `"fmaxl"` (or the runtime's `__fminl` / `__fmaxl`, as fp2.c does)
when the operand is `VT_LDOUBLE`; the call shape tcc already builds (x87 operands in memory, result in `st(0)`) is
the one `fminl` expects.

**Fix complexity:** S
