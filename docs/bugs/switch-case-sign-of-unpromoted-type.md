# A switch on `unsigned char`/`unsigned short` with negative case labels sorts them as unsigned and compares them as signed

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `gcase`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)


## Summary

Case values must be converted to the *promoted* type of the controlling expression (`int` for `unsigned char`/`short`).
tcc converts and orders them by the unpromoted type: `-70` sorts above `5` (unsigned). `gcase` compares in `int` (signed).
The binary search (more than 8 entries) takes a negative pivot, `c > -40` is always true, and every case left of the pivot is lost.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(unsigned char c)
{
  switch (c) {
  case 1: return 11;
  case 3: return 13;
  case 5: return 15;
  case -70: return 1;
  case -60: return 2;
  case -50: return 3;
  case -40: return 4;
  case -30: return 5;
  case -20: return 6;
  case -10: return 7;
  }
  return -1;
}
int main(void)
{
  int i;
  for (i = 0; i < 7; i++)
    printf("%d %d\n", i, f(i));
  return 0;
}
```

Hosts: `f(1)=11 f(3)=13 f(5)=15`. tcc -O0, -O1, -O2, -Os: every call returns -1 (judge verdict `o0`; the other levels checked with single runs). Pass: none
(front end: `block.c` TOK_SWITCH calls `case_sort`, then `gcase` builds the dispatch from the sorted list).
The same with `unsigned short`. Programs: `out/uc.c`, `out/us.c`.

A range variant needs no binary search (`out/rng2.c`, `o0`): in `case -5 ... 1: ... case 2 ... 3: ... case 7 ... 200: ... case -9 ... -8:`
on `unsigned char`, `g(0)` and `g(1)` return -1 instead of 1 at every level, because `-5 ... 1` sorts after `2 ... 3` in unsigned order
and the linear chain sends anything below `2` to default.

## Root cause

`source/frontend/gen/stmt/block.c`, `TOK_CASE` (line 1365): `value64(..., cur_switch->sv.type.t)` (for `unsigned char` this gives `(uint32_t)-70`, `0xffffffba`) and
`source/frontend/gen/stmt/switch.c: case_cmp` (line 31) take the signedness of the unpromoted type.
`gcase` (lines 247-249) compares in `VT_INT`.

Missing condition: the order and the conversion of case values must use the same (promoted) type as the dispatch comparisons.

## Regression lock

None.

## Likely fix

Apply the integer promotion to the controlling expression's type before it is saved in `sw->sv` (or in both `case_cmp` and
`TOK_CASE`). Check unsigned bit-fields narrower than `int` and `_Bool` too (not shown broken here).

**Fix complexity:** S
