# YasOS libc printf: `%e` is not implemented and shifts the arguments; `%.17g` is not exact

**Status:** open · **Severity:** correctness (wrong output, every later argument read wrong) · **Found:** 2026-12-24 (qemu_gate:
1130_bitint_wide_signed_widening, 1139_copysign_float_first_arg, bug_fabs_converts_const_operand) · **Reported by:** claude-opus-5-6

## Reproducer
On the device:
```c
#include <stdio.h>
int main(void) { printf("%e|%g|%.17g|%.17g|%f|%.3e|%G\n", -1.045370e+26, 1.5e10, 0.1, 3.6300000262260426, 1e22, 12345.678, 1e-10); }
```
prints `e|-1.04537e+26|15000000000|0.1|3.630000|e|1E+22`; C asks for
`-1.045370e+26|1.5e+10|0.10000000000000001|3.6300000262260426|10000000000000000000000.000000|1.235e+04|1E-10`.

## Root cause
libs/libc `stdio/stream.c`: the conversion switch has `g`, `G` and `f`, no `e`, `E`, `a`, `A`. An unknown conversion prints its
letter and takes no argument. `%g` scales in double arithmetic, so its digits past the 15th are off.

## Likely fix
`%e`/`%a` beside `%g`, with the digits from the exact big-integer value; `stdlib/conv.yc` (`struct big`) has the arithmetic,
written for `strtod`.

**Fix complexity:** M
