# An auto-inlined body that calls `__builtin_alloca` allocates in the caller's frame, which then grows with every call or scope exit

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `try_inline_cleanup_call`) · **Reported by:** MiniMax-M4 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

A function whose body calls `__builtin_alloca` (or `alloca` / `__builtin_frame_address`) is a normal auto-inline
candidate: neither the registration of `func_auto_inline` nor the call-site gate tests for it.  Expanded into a
caller, the allocation is made in the caller's frame and lives until the caller returns, where the callee's own
`alloca` block dies with the call.  In a loop, or at a scope exit emitted once per trip, the caller's frame grows
with the number of expansions until the stack is exhausted and the program dies.

The inliner already knows this: `called_once_body_ok` rejects such a body (`source/frontend/gen/inline/emit.c:809`,
"alloca memory lives until the function returns: expanded into a caller, a block freed at each return of the
callee would pile up in the caller's frame -- every iteration of a loop around the call").  No other inline path
makes the test, so `try_inline_cleanup_call` inherits the hole through `func_auto_inline`.

## Reproducer

`b9_alloca2.c` (the cleanup path; `b10_alloca_call.c` is the same program with an ordinary call site and
hits the same way):

```c
#include <stdio.h>
static unsigned long long g;
static void cl(int *p) {
  char *q = __builtin_alloca(64);
  q[0] = 1;
  g += (unsigned long long)*p + (unsigned long long)q[0];
}
__attribute__((noinline)) static void f(int a) {
  for (int i = 0; i < a; i++) {
    int x __attribute__((cleanup(cl))) = i;
    g += (unsigned long long)x;
  }
}
int main(void) { f(300000); printf("%llu\n", g); return 0; }
```

| level | output |
| --- | --- |
| clang -O0 -fsanitize=undefined,address, clang -O2, gcc -O2 | `90000000000` |
| tcc -O0 | `90000000000` |
| tcc -O1 | `90000000000` (`DBG_CLINL` prints `[CLINL] cl: auto_inline=0 noinline=0`: the body is not an auto-inline candidate at this level, so the cleanup stays a call) |
| tcc -O2, tcc -Os | no output; the run fails.  `DBG_CLINL` shows `[CLINL] cl: INLINING`, so `f`'s frame holds 300000 x 64 bytes = 19.2 MB |

With 1000 scope exits (`b11_alloca_small.c`) every level prints `1000000`: the difference is the size of the
caller's frame, not the values.

Pass: none -- a frontend inliner decision; `TCC_IR_EXEC` names no pass.  Function and line: `try_inline_cleanup_call`
(`source/frontend/gen/stmt/cleanup.c:66`, the `func_auto_inline` test) and the same hole in `unary_funcall`'s gate
(`source/frontend/gen/builtin/call.c:2704-2708`).  Registration sites without the test:
`source/frontend/gen/decl/decl.c:1200-1203`, `decl.c:1331-1332`, `decl.c:2758`,
`source/backend/generators/function.c:1541,1550,1555,1561,1578,1690`, `source/frontend/gen/inline/emit.c:1724`.

## Root cause

`body_uses_frame_builtins` (`source/frontend/gen/inline/emit.c:770`) is `static` and is called from exactly one
place, `called_once_body_ok` (`emit.c:809`).  The auto-inline paths never ask.

Missing condition: a body that calls `alloca`, `__builtin_alloca` or `__builtin_frame_address` must not be replayed
into another function, because its allocation and its frame address would become the caller's.

## Regression lock

None.

## Likely fix

Make `body_uses_frame_builtins` non-static (or add `inline_body_uses_frame_builtins` beside the other
`inline_body_has_*` predicates in `source/frontend/gen/inline/analysis.c`) and test it at the two consumers, which
covers every registration site at once: the auto-inline gate in `unary_funcall`
(`call.c:2704-2708`, beside `inline_body_has_static_local` at `call.c:2764`) and `try_inline_cleanup_call`
(`cleanup.c:120`, beside `inline_body_has_static_local`).  Not verified.

**Fix complexity:** M
