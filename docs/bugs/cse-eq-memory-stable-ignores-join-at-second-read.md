# cmp_expr_fold: a load before a do-while equals the load at the loop head although the loop stores to it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `ir_opt_pure_def_equal`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`ir_opt_pure_def_memory_stable` scans only the instructions strictly between the two reads. When the later read is itself the loop header, the store at the bottom of the loop is never seen.

## Reproducer
`out/p6.c`:

```c
#include <stdio.h>
int g = 4;
__attribute__((noinline)) int f(int n, int c, int i)
{
  int a = g ^ 5;
  do {
    int b = g ^ 5;
    if (a == b) c++;
    g += 3;
  } while (++i < n);
  return c;
}
int main(void) { printf("%d\n", f(5, 0, 0)); return 0; }
```

| run | output |
|---|---|
| hosts (expected) | `1` |
| tcc -O0 | `1` |
| tcc -O1, -O2, -Os | `5` |
| tcc -O1, TCC_DISABLE_PASS=cmp_expr_fold | `1` |


Pass: `cmp_expr_fold` (the caller of `ir_opt_pure_def_equal`); with `TCC_DISABLE_PASS=cmp_expr_fold` -O1 prints the expected value again (verified with tcc_run).

## Root cause
Pass: cmp_expr_fold (source/opt/flat/scalar/cmp_expr_fold.c:368 calls `ir_opt_pure_def_equal`).
IR before the fold (out/p6.ir): `0: V0 <-- g***DEREF*** XOR #5; 1: V1 <-- g***DEREF*** XOR #5; 2: CMP V0,V1; ... 8: g***DEREF*** <-- T2 [STORE]; ... 12: JMP to 1`: the second read (1) is the loop head, nothing lies strictly between 0 and 1, and the store at 8 reaches 1 by the back edge.
From reading the code (inference): source/opt/util/expr_equal.c, `ir_opt_pure_def_memory_stable` lines 125-137: `IR_HZ_JOIN_END` is dropped by the `IR_LEGACY_GAP_HZ` mask and the loop excludes `hi`, so a jump target at the later instruction is ignored.

Missing condition: no other path may enter at the later read (it must not be a jump target), or that path must be scanned too.

## Regression lock
none

## Likely fix
Return 0 when `ir->compact_instructions[hi].is_jump_target`.

**Fix complexity:** S
