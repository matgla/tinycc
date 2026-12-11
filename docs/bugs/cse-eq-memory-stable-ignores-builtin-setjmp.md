# cmp_expr_fold: a global read before `__builtin_setjmp` equals the read after it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `ir_opt_pure_def_equal`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The read after `__builtin_setjmp` runs again on the longjmp return, after memory has changed, but is folded equal to the read before the setjmp.

## Reproducer
`out/s1.c`:

```c
#include <stdio.h>
static void *jb[8];
int g = 4;
__attribute__((noinline)) void jump(void) { __builtin_longjmp(jb, 1); }
__attribute__((noinline)) int f(void)
{
  volatile int n = 0;
  int a = g ^ 5;
  __builtin_setjmp(jb);
  int b = g ^ 5;
  if (a != b) return 100 + n;
  if (n++ < 2) { g += 8; jump(); }
  return n;
}
int main(void) { printf("%d\n", f()); return 0; }
```

| run | output |
|---|---|
| hosts (expected) | `101` |
| tcc -O0 | `101` |
| tcc -O1, -O2, -Os | `3` |
| tcc -O1, TCC_DISABLE_PASS=cmp_expr_fold | `101` |


Pass: `cmp_expr_fold` (the caller of `ir_opt_pure_def_equal`); with `TCC_DISABLE_PASS=cmp_expr_fold` -O1 prints the expected value again (verified with tcc_run).

## Root cause
Pass: cmp_expr_fold (source/opt/flat/scalar/cmp_expr_fold.c:368 calls `ir_opt_pure_def_equal`).
IR at -O1 after the fold: `1: V1 <-- g***DEREF*** XOR #5; 2: T0 <-- SETJMP ...; 3: V2 <-- g***DEREF*** XOR #5; 4: NOP` (the `CMP V1,V2` / branch is gone).
From reading the code (inference): source/opt/util/expr_equal.c, `ir_opt_pure_def_memory_stable` lines 125-129: `IR_HZ_NONLOCAL` is in the `IR_LEGACY_GAP_HZ` list, so the SETJMP between the two reads is not a hazard.

Missing condition: no returns-twice instruction may lie between the two reads.

## Regression lock
none

## Likely fix
Remove `IR_HZ_NONLOCAL` from the gap list.

**Fix complexity:** S
