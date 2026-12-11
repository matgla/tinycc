# ssa:loop_unroll_midexit takes a volatile local's initial value as known: volatile reads replaced, loop fully unrolled

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `mx_walk`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The mid-exit unroller simulates the loop from the constants assigned before it (`mx_entry_state`) and never asks
whether the variable is volatile. A `volatile int k = 1` used as an index has its reads in the unrolled copies
replaced by `#1`, and a `volatile int n = 3` used as the bound fixes the number of copies at 4 with no back edge, so
a value of `n` changed behind the program (device, debugger, signal handler) is ignored. C makes every volatile
read an observable access that must happen and return the object's current value.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int g(int *a) {
  volatile int k = 1; volatile int n = 3; int s = 0, i = 0;
  while (1) { if (i >= n) break; s += a[k]; i++; }
  return s;
}
int main(void) { int a[4] = {5, 7, 9, 11}; printf("%d\n", g(a)); return 0; }
```

The output is the same everywhere (`21`; nothing changes the volatiles in this program, so the judge says `same`). The
defect is in the code, `armv8m-tcc -ccompat -w -O2 -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -c`:

| | `g` |
|---|---|
| tcc -O1 | a loop: each iteration loads `n` (`ldr r3,[sp,#0]`) and `k` (`ldr.w ip,[sp,#4]`) |
| tcc -O2, -Os | four straight copies, no back edge; copies 1-3 use `movs r2,#1` for `k` (no load of `k`), only the 4th copy loads `k`; after the 4th copy control leaves whatever `n` reads |
| tcc -O2, `TCC_DISABLE_PASS=ssa:loop_unroll_midexit` | same loop as -O1 |

## Root cause
Pass: `ssa:loop_unroll_midexit` (source/opt/ssa/loop/loop_unroll.c, `mx_unroll` -> `mx_walk`).
- `mx_entry_state` (lines 725-736) records an `ASSIGN #imm` into a vreg as a known entry value without a volatile test.
- `mx_read` (lines 637-665) returns that value for a VREG or STACKOFF operand without a volatile test; `mx_walk` uses
  it to decide the exit branches (trip count, lines 795-797) and, with `rewrite`, to replace a LOAD_INDEXED index by an
  immediate (lines 817-823; the ADD/SUB src2 rewrite at 828-834 is the same). The only volatile test is on a SETIF dest (line 804).
Missing condition: a volatile variable is never known; its reads are neither simulated nor replaced.
(The pass is shown by the disabling run; the lines are read from the source.)

## Regression lock
none

## Likely fix
Return 0 from `mx_read` when `tcc_ir_operand_names_volatile_var(ir, o)` (or `tcc_ir_access_is_volatile` for an lval)
holds, and record such a dest as unknown in `mx_entry_state`.

**Fix complexity:** S
