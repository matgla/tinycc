# `return x;` reads the value after the `__attribute__((cleanup))` calls ran

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-07 (Sonnet review of `gen_return_emit`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
C (gcc, clang) evaluates the `return` operand before cleanup functions run. tcc leaves the return operand as an
lvalue, runs the cleanup calls in `leave_scope`, and only then reads it for RETURNVALUE. A cleanup that writes the
returned variable itself, or a global the return reads, changes the returned value. Inline expansions (scalar and
struct return) are wrong the same way.

## Reproducer
```c
#include <stdio.h>
int g = 5;
static void clr(int *p) { g = 0; *p = 0; }
__attribute__((noinline)) int f(int v) { __attribute__((cleanup(clr))) int x = v; return g; }
__attribute__((noinline)) int h(int v) { __attribute__((cleanup(clr))) int x = v; return x; }
int main(void) { int a = f(3); printf("%d\n", a); g = 7; int b = h(g); printf("%d\n", b); return 0; }
```

| | output |
|---|---|
| gcc, clang | `5` `7` |
| tcc -O0, -O1, -O2, -Os | `0` `0` |

Judge verdict `o0`; -O1/-O2/-Os run on QEMU with `tcc_run`. Also wrong at -O0 and -O1: out/h.c (static inline,
struct `return G;` and scalar `return G.a[0];`: `40 40 / 41 41`, hosts `1 2 / 3 41`) and out/l.c (static inline,
`return g + 0;`: `1 1`, hosts `5 1`).

## Root cause
Pass: none (front end).
- source/frontend/gen/stmt/block.c:458: `gen_return_emit` calls `defer_settle_return_value()` to fix the value
  before `leave_scope(root_scope, NULL)` (line 461) emits the cleanup calls.
- source/frontend/gen/stmt/defer.c:241: `defer_settle_return_value` only counts entries with
  `cls->type.t && cls->type.t != CLEANUP_BCHECK`; a cleanup-attribute entry is pushed with type 0
  (source/frontend/gen/init/alloc.c:914, `sym_push2(&all_cleanups, ..., 0, 0)`), so with only cleanup attributes
  pending it returns without loading the lvalue.

Missing condition: a pending `cleanup` attribute entry (`type.t == 0`, `cleanup_func` set) must also make the return
value settle first.

## Regression lock
none

## Likely fix
In `defer_settle_return_value`, set `pending` for cleanup-attribute entries too (`cls->cleanup_func` or
`type.t == 0`), so the scalar is loaded / the struct copied to a temp before `leave_scope` runs the cleanups.

**Fix complexity:** S
