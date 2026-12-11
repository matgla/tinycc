# `return v = y;` with a defer returns what the defer wrote to `v`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `defer_settle_return_value`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

**Fix complexity:** S

## Summary

`return EXPR;` must take EXPR's value before the defers run. When EXPR is an assignment to a local
(`v = y`, `v += 1`), the value still names `v`'s vreg, so a defer that writes `v` changes the result.

Missing condition: a non-lvalue return operand that names a variable's vreg must be copied to a fresh temp before the
defers run, not only an lvalue.

## Reproducer

`out/defer-return-assign-min.c`:

```c
#include <stdio.h>
#ifdef __TINYC__
#pragma yasc
#endif
__attribute__((noinline)) static int f(int y)
{
  int v = 1;
#ifdef __TINYC__
  defer v = 100;
  return v = y;
#else
  int r = (v = y);
  v = 100;
  (void)v;
  return r;
#endif
}
int main(void)
{
  printf("%d\n", f(4));
  return 0;
}
```

| | output |
|---|---|
| hosts (the `#else` form) | `4` |
| tcc -O0, -O1 | `100` |

(judge: `o0`). The hosts cannot compile `defer`; they run the equivalent `#else` body.

Other forms seen wrong at -O0:
- `return v += 1;` (`out/r.c`, `r3`)
- `long long`, `double` and `signed char` locals with `return v = y;` (`out/v.c`, `f9`, `f10`, `f14`)
- a parameter of an inlined `static inline` function: `out/defer-return-assign.c` prints `4` expected, `100` at
  -O1, -O2 and -Os (judged hit; `4` at -O0, where it is not inlined); `out/s4.c` `u1` the same (`43` wanted, `1003`).

`return ++v;`, `return v++;` and `return g = y;` (global) were right.

IR of `f` (-O1, first dump):

```
0000: V0 <-- #1 [ASSIGN]
0001: V0 <-- P0 [LOAD]
0002: V0 <-- #100 [ASSIGN]
0003: RETURNVALUE V0
```

## Root cause

Pass: none (front end). `source/frontend/gen/store/vstore.c:1820-1821` leaves the result of an
`ASSIGN` store as `vtop->vr = <destination vreg>; vtop->r = 0`. `defer_settle_return_value`
(`source/frontend/gen/stmt/defer.c:266`) copies only when `vtop->r & VT_LVAL`, so nothing is copied.

## Regression lock

None. `tests/ir_tests/bug_yasc_defer_complex_return.c` covers only `_Complex`.

## Likely fix

In `defer_settle_return_value`, after the `VT_LVAL` case: if the operand is a register value (`VT_VALMASK` below
`VT_CONST`) whose vreg is not a temporary, emit `ASSIGN` into a new temp and use that. Check the `long long` /
`double` forms and a pending `VT_MUSTCAST`.
