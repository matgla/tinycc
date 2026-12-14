# ssa:loop_unroll deletes a user branch on the counter before an unrolled loop

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-05 (review of `unroll_init_read_before_loop`) · **Reported by:** Kimi-K3.1-Pro

## Summary

Between the IV initialization and a constant-trip loop, a user-written `CMP iv` + `JUMPIF` is treated as the loop's dead zero-trip guard without checking its limit, condition, or target. The unroller deletes that branch and the initialization, so a path that should skip the loop executes it. Wrong at -O2 and -Os in plain C.

## Reproducer

```c
#include <stdio.h>
#define NI __attribute__((noinline))

NI int f(int k, int *a)
{
  int i = 0;
  int r = 1;
  if (i < k)
    goto out;
  for (; i < 4; i++)
    a[i] = 10 + i;
  r = 2;
out:
  return r;
}

int main(void)
{
  int a[4] = {0, 0, 0, 0};
  int r = f(5, a);
  printf("%d\n", r);
  printf("%d\n", a[0]);
  r = f(-5, a);
  printf("%d\n", r);
  printf("%d\n", a[0]);
  return 0;
}
```

The stores keep `try_eliminate_loop` from handling this loop first. `DIR/judge` reports `hit`, with `irexec` naming `ssa:loop_unroll`.

| hosts and tcc level | output |
|---|---|
| clang ASan/UBSan, clang -O2, gcc -O2, tcc -O0 and -O1 | `1\n0\n2\n10\n` |
| tcc -O2 and -Os | `2\n10\n2\n10\n` |

After `ssa:loop_unroll`, instructions 0 (the init), 2 (the user CMP), and 3 (its JUMPIF) are all NOP; the four stores execute unconditionally. The similar open report `loop-elim-deletes-init-and-compare-before-loop.md` concerns `try_eliminate_loop` in `loop_eliminate.c`; this reproducer reaches the distinct full-unroll path in `loop_unroll.c` because its body contains stores.

## Root cause

`source/opt/flat/loop/loop_unroll.c:unroll_init_read_before_loop`, lines 171-173, excludes every adjacent `CMP iv; JUMPIF` from the reads that preserve the init. `try_unroll_loop_ivs`, lines 450-466, then NOPs every such pair. Neither path checks that the pair is the pre-loop zero-trip guard rather than user control flow.

Missing condition: **a pre-loop CMP/JUMPIF may be ignored for init liveness and deleted only when it is the loop's actual dead zero-trip guard, with the same operands, condition, and exit target.**

**Same missing condition elsewhere** (one fix may want a shared helper that recognises the real zero-trip guard): `try_eliminate_loop` (loop-elim-deletes-init-and-compare-before-loop.md), `ptr_iv_exit_subst_loop` and `lcs_fold_region` (ptr-iv-exit-subst-deletes-user-guard-on-counter.md).

## Regression lock

None.

## Likely fix

Identify the actual pre-loop guard and use that identity in both places. Conservatively retaining pre-loop CMP/JUMPIF pairs and preserving the init when one reads the IV is also correct; later dead-code elimination can remove the real guard.

**Fix complexity:** M
