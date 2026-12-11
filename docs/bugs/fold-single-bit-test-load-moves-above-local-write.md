# ssa:fold `fold_single_bit_test` moves a load through a pointer above a direct write to an address-taken local

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-11 (Sonnet review of `ir_range_safe`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`fold_single_bit_test` (source/opt/ssa/scalar/fold.c) rewrites `d = *p AND (1 << n)` into `d = (*p >> n) AND 1`,
putting the shift at the SHL's position, so the load of `*p` moves up from the AND to the SHL. `fbt_load_movable`
checks the range with `ir_range_safe(ir, at, use, IR_HZ_ALL & ~(IR_HZ_MEM_READ | IR_HZ_SRC_LVAL))`. A direct write
`x = v` between them, to a local whose address is taken, has no hazard bit (its destination is the VAR vreg of `x`),
so when `p` points to `x` the moved load reads the old value. Wrong code at -O1, -O2 and -Os. The same missing hazard
as docs/bugs/deref-indexed-load-moves-above-local-write.md, in another pass and caller.

## Reproducer
```c
#include <stdio.h>
#define N __attribute__((noinline))
N int h(int n, int v) {
  int x = 0; int *volatile k = &x; int *p = k;
  unsigned m = 1u << n;
  x = v;
  if (*p & m) return 5;
  return 6;
}
int main(void) {
  printf("%d\n", h(2, 4));
  printf("%d\n", h(1, 4));
  return 0;
}
```

| | output |
|---|---|
| gcc -m32 -O2, clang (judge hosts) | `5 6` |
| tcc -O0 | `5 6` |
| tcc -O1, -O2, -Os | `6 6` |

Judge verdict `hit`, irexec names `ssa:fold` (also for the `while (*p & m)` form, pack program sb1.c `h`).

## Root cause
Pass: ssa:fold (`fold_single_bit_test`, no TCC_DISABLE_PASS name).
-O1 IR, before and after ssa:fold:
```
0002: T3 <-- V1 [LOAD]                  0002: T3 <-- V1 [LOAD]
0003: T4 <-- #1 SHL P0                  0003: T4 <-- T3***DEREF*** SHR P0
0004: V0 <-- P1 [LOAD]       x = v      0004: V0 <-- P1 [LOAD]       x = v
0006: T1 <-- T3***DEREF*** AND T4       0006: T1 <-- T4 AND #1
```
source/opt/ssa/scalar/fold.c:1155 `fbt_load_movable` (the check at 1165): the range (SHL, AND) goes to `ir_range_safe`
(source/opt/include/opt_range.h:44), whose hazards (`IR_HZ_MEM_WRITE`, `IR_HZ_DEST_LVAL`, `IR_HZ_DEST_STACKOFF`) do not
include a write to an address-taken VAR vreg (`V0 <-- P1`).
Missing condition: no instruction between the SHL and the AND writes a variable that a pointer can name.

## Regression lock
none

## Likely fix
In `fbt_load_movable` refuse when an instruction in (at, use) defines an address-taken vreg (the live interval's
`addrtaken`); or give `ir_range_first_hazard` a hazard for "writes an address-taken variable", included in IR_HZ_ALL,
so this caller and `di_try` (deref-indexed-load-moves-above-local-write.md) both get it.

**Fix complexity:** S
