# A static object named only in a static inline function's VLA parameter bound is dropped

**Status:** closed (fixed 2026-12-23: `prune_unused_statics` scans `vla_param_exprs` and `vla_inner_exprs` and seeds referenced statics as roots) · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of `prune_unused_statics`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A parameter's inner VLA bound (`int a[n][bound]`) is evaluated at function entry from tokens kept with the parameter
(`vla_array_str`), not from the function's saved body. `prune_unused_statics` walks only the body tokens, so a static
object named only in the bound of a `static inline` function is dropped; the inlined entry code still names it and the
link fails with `undefined symbol`.

## Reproducer
`out/vlainl.c`:
```c
#include <stdio.h>
static int tab[2] = {3, 4};
static inline int f(int n, int a[n][tab[0]]) { int s = sizeof(a[0]) / sizeof(int); return a[1][0] + s; }
int main(void)
{
  int a[2][3] = {{1, 2, 3}, {4, 5, 6}};
  printf("%d\n", f(2, a));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan), tcc -O0 | `7` |
| tcc -O1, -O2, -Os | link error: `tcc: error: undefined symbol 'tab'` |
| tcc -O1 -fno-drop-unused-statics | `7` |

Adding `used` to `tab` makes it pass (`out/vlainlused.c`, judge `same`).

Not this bug: `out/vladata.c`, `out/vlaext.c`, `out/vlaexpr.c` (bound `bound` / `bound + 0` with a never-written
`static int bound = 3`, noinline `f`) also fail at -O1 and up, but they still fail with `-fno-drop-unused-statics`:
the late re-optimization replay of `f` loses the bound's entry code, see `late-reopt-replay-drops-vla-param-bound-store.md`.

## Root cause
Pass: `drop-unused-statics` (`-fno-drop-unused-statics` fixes it).
`source/frontend/gen/inline/emit.c:prune_unused_statics`, lines 969-999 and 1080-1106: a node's mentions are
`d->body` / `fn->func_str` only. The bound's tokens (`vla_array_str`, `declarator.c:post_type`) are never walked, and
(inference, by reading) parsing the bound under `nocode_wanted` leaves no relocation and no `a.used`.

Missing condition: every token string replayed when a function is compiled, parameter VLA bounds included, must count
as a mention.

## Regression lock
none

## Likely fix
In the walk, also scan the saved bound strings of each function node's parameters (outer and inner dimensions), or
set `a.used` on file-scope symbols resolved while a parameter bound is parsed.

**Fix complexity:** S
