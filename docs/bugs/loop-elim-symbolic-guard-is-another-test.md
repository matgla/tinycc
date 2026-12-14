# ssa:loop_unroll takes `if (i < n >> 2)` or a test of an older n for the loop's own zero-trip test

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (verification of the card of `try_eliminate_loop_symbolic`) · **Reported by:** claude-opus-5-5

## Summary

The guard in front of the loop is recognised by the vreg of its limit. It may compare a shifted limit (a fused barrel shift), and the
limit may be assigned between the guard and the loop. The closed form is then computed from the wrong value. Wrong code at -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
#define NI __attribute__((noinline))
NI int a(int n) { int i = 0, s = 0; if (i < (n >> 2)) do { s += 3; i++; } while (i < n); return s; }
NI int b(int n) { int i = 0, s = 0; if (i < n) { n = n + 5; do { s += 3; i++; } while (i < n); } return s; }
int main(void) { printf("%d %d\n", a(2), b(10)); return 0; }
```

`0 45` in clang (`-fsanitize=undefined,address`, silent), -O0 and -O1; **`6 30`** at -O2 and -Os. Right with
`TCC_DISABLE_PASS=ssa:loop_unroll`.

`b` after the pass: the MUL stands where the guard was, before the limit's new value.

```
0000: CMP P0,#0
0002: V1 <-- P0 MUL #3
0003: V1 <-- V1 SELECT #0 [cond=0x9f]
0004: P0 <-- P0 ADD #5
```

## Root cause

`source/opt/flat/loop/loop_eliminate.c`, `try_eliminate_loop_symbolic`, 140-161. Line 46 refuses a barrel shift on the loop's CMP; the
guard's CMP is not asked. Line 148 compares vregs, not values.

Missing conditions: **the guard's CMP has no barrel shift**, and **nothing writes the limit between the guard and the loop**.

## Regression lock

None.

## Likely fix

As in [the compare report](loop-elim-symbolic-compare-too-early.md): keep the guard, and write `s = n * step` into the emptied body. `b` is
then right. `a` is too, but only for a guard that implies n > 0; another guard needs the refusal.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: try_eliminate_loop_symbolic in loop_eliminate.c needs the barrel-shift refusal it has for the loop CMP on the guard CMP too, plus a check that the limit is not written between guard and loop (or keep the guard).)
