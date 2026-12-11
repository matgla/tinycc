# licm reads a `volatile` struct member, array element or cast access once, before the loop

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (review of `tcc_ir_hoist_invariant_global_loads`) · **Reported by:** claude-sonnet-5-5

## Summary

Only the type of the symbol is tested for `volatile`. A loop that waits for an interrupt to change a `volatile` member never sees it.

## Reproducer

```c
#include <stdio.h>
struct { volatile int n; } ticks;
static void tick(void) { ticks.n++; }
#define REG(a) (*(volatile unsigned *)(a))
static unsigned vt[128] __attribute__((aligned(512)));
__attribute__((noinline)) int f(void) { int i = 0; do { i++; } while (ticks.n < 3 && i < 20000000); return i < 20000000; }
int main(void) {
  unsigned old = REG(0xE000ED08);
  for (int i = 0; i < 128; i++) vt[i] = ((unsigned *)old)[i];
  vt[15] = (unsigned)tick;
  REG(0xE000ED08) = (unsigned)vt;
  REG(0xE000E014) = 10000; REG(0xE000E018) = 0; REG(0xE000E010) = 7;
  int r = f(); REG(0xE000E010) = 0;
  printf("%d\n", r); return 0;
}
```

The program puts its own vector table in place, because `SysTick_Handler` of the test's boot code spins. It runs on QEMU only, so
there is no clang run. tcc -O0 prints `1` (the loop saw the change); -O1, -O2 and -Os print `0` (the loop ran all 20000000 trips on the
old value). `1` at -O2 with `TCC_DISABLE_PASS=licm_global_load,licm_global_load_post`.

The IR after `ssa:licm`, here with the earlier `return ticks.n >= 3;`:

```
0001: T2 <-- GlobalSym(ticks)***DEREF*** [LOAD]
0002: T0 <-- V0 [ASSIGN]
0003: V0 <-- T0 ADD #1
0004: CMP T2,#3
...
0007: JMP to 2  if "<S"
```

The dump shows the same hoist, not run for its effect, for `volatile int a[2];` read as `a[1]`, and for
`*(volatile int *)&plain`.

## Root cause

`source/opt/flat/loop/licm.c`, `tcc_ir_hoist_invariant_global_loads` (402): the candidate test (465) looks at `ref->sym->type.t & VT_VOLATILE`. For a member, an element or a cast the
qualifier is on the access, not on the symbol.

Missing condition: **the access itself is not volatile**.

## Regression lock

None.

## Likely fix

Refuse `tcc_ir_access_is_volatile(ir, op)` at 465 and in the rewrite loop (a plain read of the same bytes may be the candidate while
another read of them is volatile).

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: tcc_ir_hoist_invariant_global_loads in opt/flat/loop/licm.c only needs tcc_ir_access_is_volatile(ir, op) at the candidate test (~465) and in the rewrite loop.)
