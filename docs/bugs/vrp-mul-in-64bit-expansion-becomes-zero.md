# ssa:vrp replaces the MUL of a 64-bit multiplication by 0

Found by the IR interpreter (`docs/ir_checks.md`) on `gcc.dg/pr105533.c and pr90838.c`. Wrong code, -O1 up.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) long long f(long long x, long long y)
{
  return ((x < 0) & (y != 0)) * (-__LONG_LONG_MAX__ - 1);
}
static const char table[64] = {0, 1, 12, 2, 13, 22, 17, 3, 14, 33, 23, 36, 18, 58, 28, 4, 62, 15, 34, 26, 24, 48,
                               50, 37, 19, 55, 59, 52, 29, 44, 39, 5, 63, 11, 21, 16, 32, 35, 57, 27, 61, 25, 47,
                               49, 54, 51, 43, 38, 10, 20, 31, 56, 60, 46, 53, 42, 9, 30, 45, 41, 8, 40, 7, 6};
__attribute__((noinline)) int ctz(unsigned long x) { return table[((x & -x) * 0x03f08c5392f756cdULL) >> 58]; }
int main(void) { printf("%llx %d %d\n", f(-1, 1), ctz(8), ctz(0x80000000u)); return 0; }
```

Expected `8000000000000000 3 31`; prints **`0 0 34`**.

## What happens

```
T5 <-- T4 UMULL #lo
T9 <-- T4 MUL #-2147483648            the high word of the constant: replaced by #0
T10 <-- T7 ADD T9
```

## The condition that is missing

The MUL is the cross product of a 64-bit multiplication: modulo 2^32, unsigned. A range or known-bits fact about it must not assume "no signed overflow", nor take a bit fact of the 64-bit operand for the 32-bit one. Not traced further: start from the rule that proves the MUL 0 (`sv_operand_range` and the MUL case of the range code in `source/opt/ssa/cfg/vrp.c`). Both examples have one operand with few set bits (0/1, `x & -x`).

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: Cause not isolated: the MUL range rule and sv_operand_range in opt/ssa/cfg/vrp.c must treat cross products of a 64-bit expansion as modulo 2^32 unsigned, which is a new fact about the IR.)
