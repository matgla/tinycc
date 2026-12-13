# Linear scan evicts the owner of a return-shared register and overwrites the returned value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (Sonnet review of `ra_linear_scan`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The return-block share gives `cur` a register that an active interval (`partner`) still owns, sets
`cur->reg_shared`, and never puts `cur` into `active`. A later interval inside `cur`'s range that needs a
register can then evict `partner`: no scan sees `cur` as a second holder, so the register is handed out and
overwritten before the return.

## Reproducer
`out/retshare.c` (-O1, -O2, -Os; hosts and tcc -O0 agree):

```c
#include <stdio.h>
volatile unsigned in[40]; volatile unsigned o[40];
__attribute__((noinline)) unsigned f(void)
{
  unsigned p = in[0];
  if (in[1]) {
    unsigned x0, x1, x2, x3, x4, x5, x6, x7, x8, x9, x10;
    return (in[2] * 5u) + (x0 = in[3], x1 = in[4], x2 = in[5], x3 = in[6], x4 = in[7], x5 = in[8],
      x6 = in[9], x7 = in[10], x8 = in[11], x9 = in[12], x10 = in[13],
      o[0] = x0 + x1, o[1] = x1 + x2, o[2] = x2 + x3, o[3] = x3 + x4, o[4] = x4 + x5, o[5] = x5 + x6,
      o[6] = x6 + x7, o[7] = x7 + x8, o[8] = x8 + x9, o[9] = x9 + x10, o[10] = x10 + x0,
      o[0] = x0 * x3, o[1] = x1 * x4, o[2] = x2 * x5, o[3] = x3 * x6, o[4] = x4 * x7, o[5] = x5 * x0,
      o[6] = x6 * x1, o[7] = x7 * x10, o[8] = x8 * x0, o[9] = x9 * x1, o[10] = x10 * x2, 0u);
  }
  return p + 1;
}
int main(void)
{
  for (int i = 0; i < 40; i++) in[i] = i * 7 + 1;
  printf("%u\n", f());
  return 0;
}
```

| level | output |
|---|---|
| hosts, tcc -O0 | 75 |
| -O1, -O2, -Os | 3312 |

`out/b4.c` (six functions of this shape with growing pressure) is wrong the same way: `3312`, `3564`, `3816`, `4068` for `75`.

In the -O2 code `in[2] * 5` is computed into r0, shared with `p`. `p` is then spilled (`str r0, [sp, #12]`
right after its load), r0 is reused for later products (`mul.w r0, ...`), and the function returns r0.

## Root cause
Pass: none (register allocation, linear scan; `ra:evict_density`, `ra:evict_swap` and `ra:remat_spilled` off change nothing;
the judge's irexec blames `regalloc`). `source/ir/regalloc_scan.c: ra_linear_scan`, the return-block share
(lines 2636-2691; a `reg_shared` cur is kept out of `active` at 2825-2830) and every eviction that follows it: spill victim scan (2871-2895, `co_held` looks only at
`active`), `pair_victim` (2325-2395) and the call-crossing pair eviction (2149-2202), which use
`ra_reg_has_other_holder` over `active`. This program reaches the single spill victim path; that the other two have the same
hole was read, not shown.

Missing condition: a register that a `reg_shared` interval still lives in must not be taken from its owner
(or handed out again) until that interval ends.

Checked at verification in a scratch copy of the tree: with the `reg_shared` interval added to `active` at line 2830,
retshare.c and b4.c match the hosts at every level.

## Regression lock
none

## Likely fix
Put the `reg_shared` interval into `active` (the expiry path already refuses to free its register for
`reg_shared`), so `co_held` / `ra_reg_has_other_holder` see it; check that the loops that pick donors and
victims skip it.

**Fix complexity:** S
