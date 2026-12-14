# cast<enum(E)> accepts an unsigned value that only wraps to a negative enumerator

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `yc_apply`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The run-time check converts the enumerators to the source's promoted type, so 0xFFFFFFFF (or ~0ull) passes as the enumerator -1 instead of trapping.

## Reproducer
out/tr.c (unsigned long long), out/tr3.c (unsigned):

```c
// expect: start
// expect-rc: 1
#pragma yasc
#include <stdio.h>
enum E { A = -1, B = 1 };
__attribute__((noinline)) static int f(unsigned long long v) { return cast<enum(enum E)>(v); }
int main(void)
{
  printf("start\n");
  fflush(stdout);
  printf("%d\n", f(~0ull));
  return 0;
}
```
| program | expected | tcc -O0 | tcc -O1 | tcc -O2 |
|---|---|---|---|---|
| tr.c (`~0ull`) | `start`, trap (rc 1) | `start` `-1`, rc 0 | as -O0 | as -O0 |
| tr3.c (`~0u`) | `start`, trap (rc 1) | `start` `-1`, rc 0 | as -O0 | as -O0 |

Judge verdict o0 for both; -O1/-O2 by verification. Control out/ctl.c (value 7) traps with rc 1
(its own o0 verdict is a wrong `// expect-rc: 134` in the program).

## Root cause
Pass: none (front end / run-time check emission). source/frontend/gen/type/yasc_cast.c: yc_value_checks:545-546 (reached from yc_apply:772) hands the values to source/frontend/gen/op/ubsan.c:967 yasc_cast_check_enum, which compares modulo the source width (yc_check_range(pt, lo, hi - lo), yc_push_int(pt, ...)). The constant path at 538 compares the same way for a 64-bit unsigned constant (read from the code, not run).
Missing condition: only enumerators representable in the source type may match.

## Regression lock
none

## Likely fix
Drop the enumerators outside the source type's range before building the check (trap always if none is left).

**Fix complexity:** S
