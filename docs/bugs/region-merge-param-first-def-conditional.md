# region_merge pairs two parameters that are only written conditionally in their case bodies, and the merged body reads the wrong one

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_region_merge`) · **Reported by:** Claude Sonnet 5.5 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

`tcc_ir_region_merge` treats two vregs as one value when each is "first defined in its copy and occurring nowhere else". A
PARAM is never first defined in a region: it carries the caller's value from function entry, with no defining instruction.
When a case body writes the parameter only on one path (`if (c) p = 1;`) and then reads it, the read may see the incoming
value. Two case bodies that do this to two different parameters (`p` in one, `q` in the other) are paired, the second body is
replaced by a jump into the first, and it reads `p` where it should read `q`. Wrong code at -O1, -O2, -Os.

## Reproducer

Program: `p2.c` (in the review directory).

```c
volatile int gv;
__attribute__((noinline)) int f(int s, int c, int p, int q)
{
  switch (s) {
  case 1: if (c) p = 1; gv = 1; return p + 100;
  case 2: if (c) q = 1; gv = 1; return q + 100;
  case 3: gv = 9; return 4;
  case 4: gv = 8; return 5;
  }
  return 0;
}
/* main: printf("%d %d %d %d\n", f(1,0,5,6), f(2,0,5,6), f(1,1,5,6), f(2,1,5,6)); */
```

tcc -O0 and the hosts: `105 106 101 101`. tcc -O1, -O2, -Os: `105 105 101 101` (`f(2,0,5,6)` returns 105: `p`, not `q`).
IR after `region_merge` (`-dump-ir-passes=all`): case 2 (entry 10..15) became `JMP to 4`; case 1 reads `P2 <-- #1` / `T0 <-- P2 ADD #100`
where the original case 2 read P3. `TCC_DISABLE_PASS=region_merge` removes the fault.
Pass `region_merge`, function `tcc_ir_region_merge` (source/ir/cross_jump.c), pairing at line 1489 (`rm_vpair(..., cj_defines(qa, s, oa) && cj_defines(qb, s, ob))`),
`cj_defines` at line 250.
Not a known bug (no entry in README.md names region_merge or cross_jump).

## Root cause

`cj_defines` answers yes for any non-lval, non-llocal dest of a PARAM, so `P2 <-- #1` "defines" P2 and the pair (P2, P3) may start
there. The occurrence count (`e->cnt == occ[...]`) only proves P2 appears nowhere outside the region, not that its value inside the
region does not come from before it. For a TEMP or a VAR that follows from "no other occurrence" (a read before any write would be a
read of an uninitialised variable); for a PARAM it does not, and the write is also skipped on a path through the region.

Missing condition: a PARAM carries a value in from the function entry, so it must never start a pairing (and a def that does not
dominate the region's reads of the vreg is not a first definition).

## Regression lock

None.

## Likely fix

In `cj_defines`, return 0 for `TCCIR_VREG_TYPE_PARAM`. The two copies then need the same parameter, as for any live-in value. This loses
merges of bodies that write a parameter unconditionally first; those are rare.

**Fix complexity:** S

## Second way

**Found:** 2026-12-08 (Sonnet review of `cj_verify`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

The same broken condition (`cj_defines` says "defines" for a PARAM dest, so two different parameters may start a
pairing) reached through the tail merges instead of `region_merge`: `tcc_ir_cross_jump` (`cj_verify`) and
`tcc_ir_cross_jump_alloc` (`cjl_verify`) both pair P1 with P2 when each branch ends in `P = P MLA #3 + #1; *out = P`.
The merged tail is a single instruction `P1 <-- P1 MLA #3 + #1` whose slot 0 "defines" P1 while slot 1 reads its entry
value, so the `c == 2` path jumps into the `c == 1` copy and computes from `p` instead of `q`.

```c
#include <stdio.h>
__attribute__((noinline)) int f(int c, int p, int q, volatile int *out)
{
  if (c == 1) { p = p * 3 + 1; *out = p; }
  else if (c == 2) { q = q * 3 + 1; *out = q; }
  else { *out = 100; }
  return 7;
}
int main(void)
{
  volatile int o = 0;
  int r;
  for (int c = 0; c < 3; c++) { r = f(c, 5, 9, &o); printf("%d %d\n", r, (int)o); }
  return 0;
}
```

| build | output |
|---|---|
| hosts (clang ASan/UBSan, clang -O2, gcc -O2), tcc -O0 | `7 100` `7 16` `7 28` |
| tcc -O1, -O2, -Os | `7 100` `7 16` `7 16` |
| tcc -O1 / -O2, `TCC_DISABLE_PASS=cross_jump` | `7 100` `7 16` `7 16` (still wrong) |
| tcc -O1, `TCC_DISABLE_PASS=cross_jump_alloc` | `7 100` `7 16` `7 16` (still wrong) |
| tcc -O1, `TCC_DISABLE_PASS=cross_jump,cross_jump_alloc` | `7 100` `7 16` `7 28` |

Judge: `hit`, irexec names `cross_jump`. IR after `cross_jump` at -O1: the `c == 2` body is NOPs and `JMP to 3`, where
instruction 3 is `P1 <-- P1 MLA #3 + #1`; -O1 code: `beq` back into `add.w r1, r1, r1, lsl #1; adds r1, #1; str r1, [r3]`.

Where: `source/ir/cross_jump.c` `cj_defines` (250-257; line 256 `return !irop_is_llocal(o)` for a PARAM), used to start a
pair in `cj_verify` (line 292-297) and in `cjl_verify` (line 649-654). `cjl_verify`'s `live_in` path does not help: the
pair is started through `da && db`. The fix of the main report (`cj_defines` returns 0 for `TCCIR_VREG_TYPE_PARAM`)
covers both passes; the regression test should hold this program with both passes on.
