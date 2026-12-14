# region_merge pairs `*p = v` in one case body with `*q = v` in another, and the merged body stores through the wrong pointer

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_region_merge`) · **Reported by:** Claude Sonnet 5.5 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

A store through a pointer parameter has the parameter as its dest operand (an lval). `cj_defines` counts that dest as a definition
of the parameter, so `*p = 3` in one case body and `*q = 3` in another look like "P1 first defined here" and "P2 first defined
here", the two are paired, and the second body becomes a jump into the first. The store goes through `p` for both cases. Wrong code
at -O1, -O2, -Os. No conditional write is needed (the sibling report `region-merge-param-first-def-conditional.md` has the same
pairing check failing for another reason).

## Reproducer

Program: `p3.c` (in the review directory).

```c
volatile int gv;
__attribute__((noinline)) int f(int s, int *p, int *q)
{
  switch (s) {
  case 1: *p = 3; gv = 1; return gv + 10;
  case 2: *q = 3; gv = 1; return gv + 10;
  case 3: gv = 9; return 4;
  case 4: gv = 8; return 5;
  }
  return 0;
}
/* main: int x = 0, y = 0; r1 = f(1,&x,&y); print r1 x y; x = y = 0; r2 = f(2,&x,&y); print r2 x y */
```

tcc -O0 and the hosts: `11 3 0` then `11 0 3`. tcc -O1, -O2, -Os: `11 3 0` then `11 3 0` (the second call wrote `x`, not `y`).
The judge names the pass: `region_merge`. Function `tcc_ir_region_merge` (source/ir/cross_jump.c), pairing at line 1489, `cj_defines` at line 250-256.
Note the return must be a vreg (`gv + 10`): with `return 10` the same bodies were not merged by `region_merge` (the tail merge handled them).
Not a known bug.

## Root cause

`cj_defines` (line 250): for a non-TEMP vreg it returns `!irop_is_llocal(o)`, which is true for every operand that has a vreg. The comment
says "a VAR is written through its slot operand", but a dest operand with `is_lval` on a VAR or PARAM is the pointer being
dereferenced (a use), exactly as for a TEMP, where the code does test `!o.is_lval`. The same function is used by the tail merge (`cross_jump`);
not checked there.

Missing condition: a dest operand that is an lval is a read of the vreg, whatever the vreg's type.

## Regression lock

None.

## Likely fix

In `cj_defines`, `return !o.is_lval;` for every vreg type (keep the `s != 0 || STORE_INDEXED || STORE_POSTINC` exit).

**Fix complexity:** S

## Second way
The same broken `cj_defines` (`source/ir/cross_jump.c:250-257`: a non-TEMP dest counts as a definition without
looking at `is_lval`) is reached through the tail merge `tcc_ir_cross_jump` (pairing in `cj_verify`, occurrence count
at 303-305), not only through `region_merge`. `P1***DEREF*** <-- P3 [STORE]` and `P2***DEREF*** <-- P3 [STORE]` are
paired as "tail-local values", the copy `*q = v` is removed and its path jumps into `*p = v`. Wrong code at -O1.

```c
#include <stdio.h>
int g, h;
__attribute__((noinline)) void f(int c, int *p, int *q, int v)
{
  switch (c)
  {
  case 1: g = 11; *p = v; h = 2; break;
  case 2: h = 7; *q = v; h = 2; break;
  default: g = 3;
  }
  g += h;
}
int main(void)
{
  int a = 0, b = 0;
  f(1, &a, &b, 9);
  printf("%d %d %d %d\n", a, b, g, h);
  a = b = 0;
  f(2, &a, &b, 8);
  printf("%d %d %d %d\n", a, b, g, h);
  return 0;
}
```
(`out/a2.c`, same program with one statement per line.)

| build | output |
|---|---|
| gcc, clang, tcc -O0, tcc -O2, -Os | `9 0 13 2` / `0 8 15 2` |
| tcc -O1 | `9 0 13 2` / **`0 0 15 2`** |
| -O1, `TCC_DISABLE_PASS=region_merge` | still wrong |
| -O1, `TCC_DISABLE_PASS=cross_jump` | still wrong (`cross_jump_alloc` merges it) |
| -O1, `TCC_DISABLE_PASS=cross_jump,cross_jump_alloc` | right |

IR after `cross_jump` at -O1 (case 2 jumps to 8, which stores through `P1`):
```
0008: P1***DEREF*** <-- P3 [STORE]
0009: GlobalSym(h)***DEREF*** <-- #2 [STORE]
0010: JMP to 18
0011: GlobalSym(h)***DEREF*** <-- #7 [STORE]
0016: JMP to 8
```
Why -O2/-Os are right was not examined (the shape differs before the tail merge runs).

The fix proposed in the main report (`return !o.is_lval;` for every vreg type in `cj_defines`) covers this way too;
a regression test should hold both the `region_merge` and this tail-merge program.
