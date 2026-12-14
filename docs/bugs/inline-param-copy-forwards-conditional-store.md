# inline_param_copy deletes a conditional store and reads the source on paths that skip it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `dd_apply`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A VAR whose only STORE copies another VAR (`T = Vsrc [LOAD]; Vdst <-- T [STORE]`) is replaced by that source VAR,
even when the STORE sits in one arm of a branch inside a loop. A read reached without passing the STORE should see
the value kept from an earlier iteration; after the rewrite it sees the source's current value.

## Reproducer
`out/kk2.c`:

```c
#include <stdio.h>
static void two(unsigned *o, unsigned *p, unsigned a, int c) { if (c) *o = a; else *p = a + 100; }
__attribute__((noinline)) unsigned k(unsigned mask, int n)
{
  unsigned s = 1, v, x;
  for (int i = 0; i < n; i++) {
    int c = (mask >> i) & 1;
    two(&v, &x, i * 3 + 11, c);
    if (i > 2) s = s * 31 + v + x * 9;
  }
  return s;
}
int main(void)
{
  printf("%u\n", k(0x5b, 8));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (hosts) | `1052771447` |
| tcc -O0 | `1052771447` |
| tcc -O1, -O2, -Os | `1052774333` |
| tcc -O1, `TCC_DISABLE_PASS=inline_param_copy` | `1052771447` |

Both `v` and `x` are assigned before the first read (mask bits 0 and 2 give v at i=0, x at i=2; reads start at i=3),
so the program is defined. The judge's verdict is `hit`. The larger program it came from (`out/kk.c`, and function `k`
of `out/k.c`) is also right with `inline_param_copy` disabled.

## Root cause
Pass: `inline_param_copy`.
`source/opt/flat/scalar/inline_param_copy.c: tcc_ir_opt_inline_param_copy_elim`, the `matched_var` case
(lines 345-358): when the stored temp is a LOAD of a VAR with a single static definition, the code skips the
`used_before` scan and `ipc_store_dominates_window` (both only under `if (!matched_var)`, lines 364-381). The comment
at 335-337 argues that a single assignment of the source means every use sees the same value; that is true of the
source but not of the destination, whose STORE may not run on every path (and the source is redefined each loop
iteration). Sonnet's IR before/after (store `V1 <-- T7` in one arm, `T11 <-- T10 ADD V1` after the join, rewritten to
`ADD V7`) was not re-dumped in verification; the disabling run shows the pass is the cause.

Missing condition: the deleted store dominates every read of its destination, with the source not redefined between.

## Regression lock
none

## Likely fix
Apply the `used_before` and `ipc_store_dominates_window` tests to the `matched_var` path too.

**Fix complexity:** S
