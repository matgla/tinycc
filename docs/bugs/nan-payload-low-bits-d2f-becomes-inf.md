# Soft-float `(float)d` turns a NaN whose payload is only in the low 29 mantissa bits into Infinity

**Status:** open · **Severity:** correctness (wrong result, every level) · **Found:** 2026-12-11 (Sonnet review of `__aeabi_d2f`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The runtime's `__aeabi_d2f` (lib/fp/soft/dconv.c) builds the result for exponent 0x7FF as
`0x7F800000 | (mant >> 29)`. A NaN double whose set mantissa bits all lie below bit 29 gets a zero float mantissa,
which is Infinity. The quiet bit is never set either (a signalling NaN with high payload stays signalling).

## Reproducer
```c
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
__attribute__((noinline)) float cv(double d){ return (float)d; }
__attribute__((noinline)) double mk(uint32_t hi, uint32_t lo){ uint64_t u=((uint64_t)hi<<32)|lo; double d; memcpy(&d,&u,8); return d; }
int main(void){
  uint32_t his[]={0x7ff00000,0x7ff00000,0x7ff00000,0xfff00000,0x7ff80000,0x7ff00001,0x7ff00000,0x7ff1ffff};
  uint32_t los[]={1,0xffffffff,0x1fffffff,5,0,0,0x20000000,0};
  for(unsigned i=0;i<8;i++){ float f=cv(mk(his[i],los[i])); printf("%d %d\n",(int)isnan(f),(int)isinf(f)); }
  return 0;
}
```
(out/a2.c; prints `isnan isinf` per input.)

| | output (8 lines) |
|---|---|
| gcc, clang | `1 0` on every line |
| tcc -O0, -O1, -O2, -Os | `0 1` on lines 1, 3, 4 (0x7ff00000_00000001, 0x7ff00000_1fffffff, 0xfff00000_00000005), `1 0` on the rest |

Judge verdict `o0`; -O1/-O2/-Os run on QEMU with `tcc_run` (same output: the fault is in the runtime routine, not in
the user code's optimisation).

## Root cause
Pass: none (soft-float runtime). lib/fp/soft/dconv.c:243-247, `__aeabi_d2f`:
`ur.u = (sign << 31) | 0x7F800000U | ((uint32_t)__aeabi_llsr(mant, 29) & FLOAT_MANT_MASK);` is used for both Inf and
NaN. For `mant != 0` with `mant >> 29 == 0` the result is Inf.
Missing condition: a NaN input (mant != 0) gives a float with a non-zero mantissa (the quiet bit 0x400000 set).

## Regression lock
none

## Likely fix
In the `exp == 0x7FF` branch: `fm = mant ? ((uint32_t)(mant >> 29) | 0x400000U) : 0;`.

**Fix complexity:** S
