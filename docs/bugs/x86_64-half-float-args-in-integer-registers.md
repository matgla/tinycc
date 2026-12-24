# x86_64: `_Float16` / `__bf16` arguments and results travel in integer registers, not in xmm

**Status:** open · **Severity:** ABI (wrong values across a call to or from gcc/clang code) · **Found:** 2026-12-24 (while giving the
x86_64 runtime its binary16 helpers) · **Reported by:** claude-opus-5-6

## Summary
The SysV ABI classes `_Float16` SSE: xmm0-7 for arguments, xmm0 for a result. x86_64-tcc passes the 16-bit image as an
integer (rdi, rsi, ... and eax). Code built by tcc alone agrees with itself; mixed with gcc's or clang's it does not.

## Reproducer
```c
/* a.c */
float add(_Float16 a, _Float16 b) { return (float)a + (float)b; }
_Float16 ret(float a) { return (_Float16)a; }
/* b.c */
#include <stdio.h>
float add(_Float16 a, _Float16 b);
_Float16 ret(float a);
int main(void) { printf("%f %f\n", add(1.5f16, 2.25f16), (float)ret(0.5f)); return 0; }
```
| a.c / b.c | output |
|---|---|
| gcc / gcc, tcc / tcc | `3.750000 0.500000` |
| tcc / gcc | `0.000000 0.000000` |
| gcc / tcc | `3.000000 0.000000` |

## Root cause
Pass: none (ABI). A half is an integer-typed value in the IR, so `arg_desc` (`source/backend/arch/x86_64/x86_64-gen.c`) and
the callee's descriptor (`source/ir/gen/params.c`, `is_float`) both say INTEGER, and `gfunc_sret`'s scalar return is eax.
`x86c_classify` (`x86_64.c`) has the same question for a struct or `_Complex` with a half member (not checked).

**Fix complexity:** M
