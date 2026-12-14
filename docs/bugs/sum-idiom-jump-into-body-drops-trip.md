# x86_64 `ssa:sum_idiom` ignores a jump into the head of a top-tested loop body: entered with `i >= bound` the trip is lost

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_opt_x86_sum_idiom`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In the top-tested shape the rewrite starts at the first body slot and relies on the `CMP; JUMPIF >=S` in front
having been passed (`i < bound`). si_walk allows the first slot to be a jump target (`k > lo`), so a `goto`
into the body from outside bypasses the test. With `i >= bound` the original runs one trip; the rewrite adds
nothing and sets `i = bound`.

## Reproducer
Target x86_64, x86_64-tcc -ccompat -O2 (program: out/while_body.c)
```c
#include <stdio.h>
int a[600];
__attribute__((noinline)) int f(int lo, int n, int skip)
{
  int s = 0, i = lo;
  if (skip)
    goto in;
  while (i < n)
  {
  in:
    s += a[i];
    i++;
  }
  return s * 1000 + i;
}
int main(void)
{
  for (int k = 0; k < 600; k++)
    a[k] = k * 3 + 1;
  printf("%d\n", f(2, 20, 0));
  printf("%d\n", f(30, 9, 1));
  printf("%d\n", f(3, 20, 1));
  return 0;
}
```
- -O0, -O1, -Os, -O2 with TCC_DISABLE_PASS=ssa:sum_idiom, hosts: `585020` `91031` `578020`
- -O2: `585020` `9` `578020`

IR: `0003: JMP to 7 if "!="` targets the first body slot; slot 7 becomes `PARAM0` of the helper call (checked
with `-dump-ir-passes=ssa:sum_idiom`).

## Root cause
source/opt/flat/loop/sum_idiom.c: tcc_ir_opt_x86_sum_idiom, lines 447-459, with si_walk line 195.
Missing condition: the first body slot of the top-tested shape is entered only by falling through the exit test.

## Regression lock
none

## Likely fix
In the top-tested branch refuse when any slot in (e, first real body instruction] has `is_jump_target`.

**Fix complexity:** S
