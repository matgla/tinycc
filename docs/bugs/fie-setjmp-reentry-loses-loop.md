# ssa:first_iter_exit deletes a loop that a longjmp re-enters with a changed local

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `fie_try_candidate`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A `setjmp` before the loop returns twice. The pass proves the exit from the values of the first pass only and deletes
the loop, although after `longjmp` the (volatile) local differs and the loop must run.

## Reproducer
```c
#include <stdio.h>
#include <setjmp.h>
static jmp_buf buf;
__attribute__((noinline)) void f(int k) {
  volatile int n = 0;
  setjmp(buf);
  while (n == 1) { printf("body\n"); n = 2; }
  if (n == 0) { n = k; longjmp(buf, 1); }
  printf("n=%d\n", (int)n);
}
int main(void) { f(1); return 0; }
```
Expected (hosts, tcc -O0): `body` / `n=2`. -O1/-O2/-Os: `n=1` (`out/a.c`). `out/h.c` is a second form (longjmp from a
callee): hosts and -O0 `n=3`, -O1/-O2/-Os `n=2`.
With `TCC_DISABLE_PASS=ssa:first_iter_exit` the difference is gone (a.c and h.c, -O1 and -O2).

## Root cause
`source/opt/ssa/loop/first_iter_exit.c: fie_try_candidate` (lines 382-388, 427) and `ld_step` (lines 131-153): a call
only clears address-taken locals, so a `setjmp` in the walked prefix is passed over. The CFG has no edge for the
second return (inference from the code, not traced in a dump), so the header's two predecessors are not all the ways to reach it. `volatile` is also ignored by the
walk.

Missing condition: nothing in the walked prefix can be resumed again (returns-twice call), and no tracked local is
volatile.

## Regression lock
None.

## Likely fix
Do not run the pass on a function that calls a returns-twice function; also never record a value for a volatile local.

**Fix complexity:** S
