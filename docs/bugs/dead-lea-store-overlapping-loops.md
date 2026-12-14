# dead_lea_store removes a store that a read reaches over two overlapping backward jumps

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review of tcc_ir_opt_dead_lea_store_elim) · **Reported by:** claude-sonnet-5-5

## Summary

A store to a local array or struct member is removed when every read of the slot sits at an earlier position and no single backward jump
spans both the read and the store. With two overlapping loops (written with `goto`) the value reaches the read anyway. Plain C, wrong code at -O1, -O2, -Os.

## Reproducer

Program: `~/.cache/tinycc-review/batch3/tcc_ir_opt_dead_lea_store_elim/out/a1.c` (and `a2.c` with a struct).

```c
#include <stdio.h>
__attribute__((noinline)) int f(int n, int m)
{
  int a[2];
  a[0] = 0;
  a[1] = n;
  int s = 0, k = 0;
L0:
  s += a[0] * 3 + 1;
L1:
  k++;
  if (k < m && (k & 1))
    goto L0;
  a[0] = k + 5;
  if (k < 20)
    goto L1;
  return s + a[1];
}
int main(void)
{
  printf("%d\n", f(3, 100));
  printf("%d\n", f(4, 7));
  printf("%d\n", f(1, 0));
  return 0;
}
```

-O0 and the hosts (clang with ASan/UBSan, clang -O2, gcc -O2): `419 56 2`. tcc -O1, -O2, -Os: `14 8 2`.
`TCC_DISABLE_PASS=dead_lea_store` gives the right answer (judge: irexec names dead_lea_store).

## Root cause

`source/opt/flat/memory/dead_lea_store.c: tcc_ir_opt_dead_lea_store_elim`, Pass 3, the loop-carried test (lines 545-553): a read at an earlier position
counts only if one back edge (t,b) has `t <= read.pos <= b` and `t <= i <= b`. The path from the store to the read may use two back edges:
store -> jump back to L1 (t1 > read.pos, b1 >= i) -> forward to a jump back to L0 (t0 <= read.pos, b0 < i). No single edge holds both.
Missing condition: a read at an earlier position is reached from the store whenever some back edge has `t <= read.pos` and `b >= i`, whatever `t` is relative to `i`.

## Regression lock

none.

## Likely fix

Test `backedges[e].t <= reads[r].pos && backedges[e].b >= i` (drop `t <= i`, `read.pos <= b`). Any path from i to an earlier position must end with
a back edge from at or after i... to at or before the read; this is the sound over-approximation.

**Fix complexity:** S
