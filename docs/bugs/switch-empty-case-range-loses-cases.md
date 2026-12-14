# An empty case range (`case 20 ... 0:`) makes other cases of the switch unreachable

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `gcase`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)


## Summary

GNU C accepts an empty range with a warning, and it matches nothing. tcc warns and keeps it in the sorted case list, where
(a) `gcase` can take it as the binary-search pivot and (b) `case_sort` can merge the preceding case into it.

## Reproducer

(a) `out/empty.c`, judge `o0`:

```c
#include <stdio.h>
__attribute__((noinline)) int f(int x)
{
  switch (x) {
  case 1: return 11; case 3: return 13; case 5: return 15; case 7: return 17;
  case 9: return 19;
  case 20 ... 0: return 99;
  case 30: return 30; case 32: return 32; case 34: return 34; case 36: return 36;
  }
  return -1;
}
int main(void)
{
  int i;
  for (i = 0; i < 40; i++)
    printf("%d %d\n", i, f(i));
  return 0;
}
```

Hosts: 11, 13, 15, 17, 19 for x = 1, 3, 5, 7, 9. tcc -O0: -1 for all five.

(b) `out/emerge.c`, judge `o0`:

```c
#include <stdio.h>
__attribute__((noinline)) int f(int x)
{
  switch (x) {
  case 4:
  case 5 ... 2:
    return 1;
  case 10: return 2;
  }
  return -1;
}
int main(void)
{
  int i;
  for (i = 0; i < 12; i++)
    printf("%d %d\n", i, f(i));
  return 0;
}
```

Hosts: `f(4)=1`. tcc -O0: -1. Both programs are wrong the same way at -O1, -O2 and -Os (single runs). Pass: none (front end).

## Root cause

`source/frontend/gen/stmt/switch.c: gcase` lines 275-293: `x > v2` skips to the right half, which is only right if `v2 >= v1`.
`case_sort` lines 67-72: `case 4` and `5 ... 2` are merged into `4 ... 2`.

Missing condition: every entry that reaches `case_sort`/`gcase` has `v1 <= v2`.

## Regression lock

None.

## Likely fix

Drop entries with `case_cmp(v2, v1) < 0` at the start of `case_sort` (free them, shrink `sw->n`), also when `n < 2`.
`gcase_jump_table` and `switch_can_use_jump_table` then never see them.

**Fix complexity:** S
