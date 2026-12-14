# Multiplying a 64-bit value by INT64_MAX makes the compiler loop for ever

**Status:** open · **Severity:** compiler hang (every level, plain C) · **Found:** 2026-12-03 (second reading of `ubsan_fix`, random programs; not a fault of that function) · **Reported by:** claude-opus-5-5

## Summary
`x * 0x7fffffffffffffff` with a 64-bit `x`, signed or unsigned, operands in either order, never finishes compiling. -O0, -O1 and -O2 were run.
Only this constant: 0x7ffffffffffffffe, 0x3fffffffffffffff, 0x4000000000000001, -0x7fffffffffffffff and 0x8000000000000001 compile.

## Reproducer
Program: `out/s2_mul_llmax.c`
```c
#include <stdio.h>
__attribute__((noinline)) unsigned long long f(unsigned long long x) { return x * 0x7fffffffffffffffull; }
int main(void) { printf("%llx\n", f(3)); return 0; }
```
Judge: `error  tcc -O0: Compilation timed out after 60 seconds` (no "hit", the compiler gives no output). `-fsanitize` is not needed.

## Root cause
`source/backend/arch/arm/thumb/arm-thumb-alu.c`, the constant decomposition of `tcc_gen_machine_muldiv_mop`, the 2^n - 1 pattern:
```c
int64_t v = c + 1;                      /* INT64_MAX + 1: undefined */
if (v > 0 && (v & (v - 1)) == 0)
  while (v > 1) { n++; v >>= 1; }
```
A debugger stopped in `tcc_gen_machine_muldiv_mop`, called from `tcc_ir_codegen_generate`.
The rest is by reading, not from the machine code: from `c >= 7` gcc may conclude that `v > 0` holds, and with v = INT64_MIN the arithmetic shift ends at -1 and stays there.
A compiler built without that assumption may not hang.

Missing condition: `c < INT64_MAX` before `c + 1` is formed.

## Likely fix
`if (pattern == MUL_NONE && c >= 7 && c < INT64_MAX)`. The other patterns form `v + 1` only after shifting out at least one zero bit, so they cannot overflow.

**Fix complexity:** S
