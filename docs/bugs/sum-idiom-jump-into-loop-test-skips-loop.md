# x86_64 `ssa:sum_idiom` overwrites the loop test although an outside jump enters at it: the loop is skipped

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_opt_x86_sum_idiom`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In the bottom-tested shape (`H: body; CMP i,bound; JUMPIF H if <S`) the pass writes the helper call over slots
H.. and NOPs the rest, including the CMP and the JUMPIF. It never checks that nothing outside jumps to the CMP.
A `goto` to the test then lands in the NOPs (or in the middle of the call sequence) and the loop does not run.
The entry guard is present here, so the fix proposed in `sum-idiom-dowhile-drops-first-trip.md` does not cover it.

## Reproducer
Target x86_64, x86_64-tcc -ccompat -O2 (program: out/goto_guard.c)
```c
#include <stdio.h>
int a[600];
__attribute__((noinline)) int f(int lo, int n, int skip)
{
  int s = 0, i = lo;
  if (skip)
    goto test;
  if (i >= n)
    goto out;
body:
  s += a[i];
  i++;
test:
  if (i < n)
    goto body;
out:
  return s * 1000 + i;
}
int main(void)
{
  for (int k = 0; k < 600; k++)
    a[k] = k * 3 + 1;
  printf("%d\n", f(2, 20, 0));
  printf("%d\n", f(2, 20, 1));
  printf("%d\n", f(30, 9, 1));
  return 0;
}
```
- -O0, -O1, -Os, -O2 with TCC_DISABLE_PASS=ssa:sum_idiom, hosts: `585020` `585020` `30`
- -O2: `585020` `2` `30`

IR: `0003: JMP to 16 if "!="` targets the `CMP V1,P1` at 16; after the pass slots 14-18 are NOP (checked with
`-dump-ir-passes=ssa:licm_field_ptr,ssa:sum_idiom`).

Second program, no entry guard at all (out/goto_test.c: `goto test;` then the body, then `test: if (i < n) goto body;`):
`f(2,20)` gives `2` at -O2, `585020` at every other level, with the pass disabled and on the hosts. The guard check
proposed in `sum-idiom-dowhile-drops-first-trip.md` would also refuse this one; goto_guard.c is the case only this fix covers.

## Root cause
source/opt/flat/loop/sum_idiom.c: tcc_ir_opt_x86_sum_idiom, lines 438-445 and 503-504. si_walk checks
`is_jump_target` only inside [lo, hi] = [H, CMP-1] (line 195); the CMP and JUMPIF slots are never looked at.
Missing condition: no jump from outside the loop targets the CMP, the back branch, or any slot between them.

## Regression lock
none

## Likely fix
Refuse when any slot in (hi, last_slot] has `is_jump_target`.

**Fix complexity:** S
