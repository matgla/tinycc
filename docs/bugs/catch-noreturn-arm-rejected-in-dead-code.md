# `x = f() catch abort();` is rejected in dead code ("cannot convert 'void' to 'int'")

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `yasc_catch`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A `catch` whose expression arm is a noreturn void call owes the expression no value, and tcc accepts
`int v = f(x) catch abort();` in live code. In code that is already off (`if (0) { ... }`, after a `return`), the
same declaration is refused with `cannot convert 'void' to 'int'`.

## Reproducer
`out/b.c`:
```c
#pragma yasc
#include <stdio.h>
#include <stdlib.h>
static __attribute__((noinline)) !int f(int x)
{
  if (x < 0)
    return error.Bad;
  return x;
}
#define DEBUG 0
static __attribute__((noinline)) int g(int x)
{
  if (DEBUG)
  {
    int v = f(x) catch abort();
    printf("%d\n", v);
  }
  return x;
}
int main(void){ printf("%d\n", g(4)); return 0; }
// expect: 4
```

| | result |
|---|---|
| expected | compiles, prints `4` |
| tcc (any level) | `b.c:15: error: cannot convert 'void' to 'int'` (judge `error`) |
| same with `#define DEBUG 1` | compiles |
| the declaration placed after `return x;` | same error |

## Root cause
Pass: none (front end). source/frontend/gen/expr/yasc_errors.c:666-667 (`yasc_catch`): a void arm is taken as
non-completing only if `!(saved_nocode_wanted & CODE_OFF_BIT) && (nocode_wanted & CODE_OFF_BIT)`, i.e. only when the
arm itself turned the code off. In code already off the test is false, so the void arm goes to `gen_assign_cast(&pt)`
(line 677) and is refused.
Missing condition: whether the arm completes must not depend on the code state before the `catch`.

## Regression lock
none

## Likely fix
In already-dead code accept a void arm without a value (nothing is emitted there anyway), or decide "noreturn" from
the arm itself (a call to a noreturn function / `unreachable`) rather than from the CODE_OFF transition.

**Fix complexity:** S
