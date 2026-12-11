# Soft-float `_Complex float` division by a divisor held in r0:r1 loses the divisor's real part

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-11 (Sonnet review of `thumb_process_complex_div_mop`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification, cause)

## Summary
`thumb_process_complex_div_mop` stages all four operand words through R0 (`fp_mop_load_arg(R0, ...)` then a store to
the 16-byte area). When the divisor is a register pair that starts in R0 (typically the result of a previous complex
division, which comes back in R0:R1), loading the dividend's halves into R0 overwrites the divisor's real part before
it is stored. The division then uses the dividend's imaginary part as the divisor's real part.

## Reproducer
```c
#include <stdio.h>
#include <complex.h>
__attribute__((noinline)) float _Complex f(float _Complex a, float _Complex c, float _Complex d){ return a/(c/d); }
int main(void){ float _Complex r=f(3+4*I,2+1*I,1+1*I); printf("%g %g\n",(double)crealf(r),(double)cimagf(r)); return 0;}
```

| | output |
|---|---|
| gcc (host) | `1 3` |
| tcc -O0, -O1, -O2, -Os | `0.615385 1.07692` |

The reduced program is out/c1.c. The pack's out/b3.c (`(a/b)/(c/d)`, f3(3+4i, 1-2i, 2+1i, 1+1i)) is the judge's `o0` program: hosts `-1 1`, tcc
-O0/-O1/-O2/-Os `-0.705882 0.823529` (QEMU, `tcc_run`). The reduced program above was run on QEMU at every level.

## Root cause
Pass: none (backend lowering). source/backend/arch/arm/thumb/arm-thumb-fp.c, `thumb_process_complex_div_mop`, lines
1120-1127. Code of `f` at -O1 after the inner `__divsc3` call (c/d is in r0:r1):

```
ldr r0, [r7, #16]   @ a_real -> clobbers (c/d) real
str r0, [sp, #0]
ldr r0, [r7, #20]   @ a_imag
str r0, [sp, #4]
str r0, [sp, #8]    @ "b_real" = r0 = a_imag
mov r0, r1          @ b_imag
str r0, [sp, #12]
```

Missing condition: an operand of the complex float division that lives in R0 (src2 real here) is read before R0 is
used as the staging register for the other operand words.

(The pack's out/b1.c, b2.c, a1.c f2, a3.c m fail through the known bug complex-div-result-used-as-address.md: the
division result is used as the address of the next complex `+`. The first version of this report blamed SP-relative
operand addressing after `sub sp, #16`; that is false: any function with soft-float ops gets a frame pointer
(source/ir/codegen.c:4282-4286) and the operands are addressed off r7.)

## Regression lock
none

## Likely fix
Store the operand words that live in R0-R3 first (or stage through a register no operand occupies, e.g. R12 or the
one not used by either operand), or copy the four words in an order that reads src2 before R0 is written.
Check `thumb_process_complex_div_double_mop` for the same staging order.

**Fix complexity:** S
