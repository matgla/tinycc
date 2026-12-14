# `(p->d)[i]` on a trailing array member is bounds-checked although `p->d[i]` is not

**Status:** open · **Severity:** correctness (false trap under -fsanitize=bounds; false -Warray-bounds warning) · **Found:** 2026-12-14 (Sonnet review of `unary`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A trailing array member reached through a pointer is taken as flexible, so its subscript is not checked. The fact
is lost when the member access is parenthesized, as in a `#define DATA(p) ((p)->d)` accessor.

## Reproducer
`out/flex2.c` (`out/flex2ctl.c` is the same with `p->d[i]`: verdict "same"):

```c
// flags: -fsanitize=bounds
#include <stdio.h>
#include <stdlib.h>
struct msg { int n; char d[2]; };
#define DATA(p) ((p)->d)
__attribute__((noinline)) int get(struct msg *p, int i) { return DATA(p)[i]; }
int main(void)
{
  struct msg *p = malloc(sizeof *p + 16);
  int i;
  p->n = 16;
  for (i = 0; i < 16; i++)
    p->d[i] = (char)(i + 1);
  printf("%d\n", get(p, 5));
  free(p);
  return 0;
}
```

| | result |
|---|---|
| gcc, clang | rc 0, `6` |
| tcc -O0, -O1, -O2, -Os | rc 1, no output (bounds trap, UDF HardFault) |

`out/warnparen.c` (`// diag: -Warray-bounds`): `return (p->d)[3];` with `char d[1]` gives
`array subscript 3 is above array bounds of 'char[1]'`; `return p->d[3];` gives none.

Judge verdict `o0` for both; every level re-run on QEMU with `-fsanitize=bounds` (flex2ctl.c prints `6` at each).
The trailing-array idiom is what gcc and tcc itself (without parentheses) accept.

## Root cause
Pass: none (front end). `source/frontend/gen/expr/unary.c`, `unary()`: `member_flex` (line 1487) is local to the
postfix loop of the `unary()` that parsed the `->`. The inner `unary()` ends at `)`, and the outer one enters its
loop (`goto postfix` after `unary_paren`, line 1460) with `member_flex = 0`, so `unary_subscript(0, ...)` checks it (lines 1164, 1193, 1195).

Missing condition: a parenthesized flexible-like member is still a flexible-like member.

## Regression lock
none

## Likely fix
Have the postfix loop leave its last `member_flex` where the `'('` case can read it after `unary_paren` returns,
valid only when the parenthesized expression is that member access itself.

**Fix complexity:** M
