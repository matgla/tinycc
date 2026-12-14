# `catch { ... }` block ending in a declaration takes a nested block's "diverges"

**Status:** open · **Severity:** correctness (accepts invalid code; the error path falls into the success path) · **Found:** 2026-12-08 (Sonnet review of `yasc_catch`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A block arm of `catch` that can complete makes the whole `catch` void, so it cannot initialize a value. When the
block's last item is a declaration whose initializer holds a nested `catch { return ...; }`, `yasc_catch` reads the
nested block's `stmt_diverges` and treats the outer arm as diverging: the program is accepted, and at run time the
error path falls into the success path and yields the union's empty payload.

## Reproducer
`out/d.c` (yasc, must be rejected):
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
static __attribute__((noinline)) int g(int x)
{
  int v = f(x) catch { puts("err"); int w = f(1) catch { return -1; }; };
  return v;
}
int main(void){ printf("%d\n", g(-4)); return 0; }
// expect: rejected
```

| | output |
|---|---|
| expected | compile error (the outer block completes, the `catch` is void) |
| tcc -O0, -O1, -O2, -Os | compiles; prints `err`, `0` (judge `o0`; levels run with `tcc_run`) |

Control `out/d0.c` (last declaration `int w = 1; (void)w;`): `error: cannot convert 'void' to 'int'` (judge `error`,
the expected rejection).

## Root cause
Pass: none (front end).
- source/frontend/gen/expr/yasc_errors.c:659 (`yasc_catch`): `completes = !stmt_diverges && ...` after `block(0)`.
- source/frontend/gen/stmt/block.c:944: in the compound-statement loop a declaration goes through `decl(VT_LOCAL)`,
  which never writes `stmt_diverges`; it is only reset at the start of each `block()` (block.c:771) and set at its
  end (1054, 1612-1621). The inner `catch { return -1; }` runs `block()` for `return`, which sets it to 1
  (block.c:1054), and the outer compound loop ends right after the declaration, so the flag survives.
Missing condition: `stmt_diverges` must describe the last item of the catch block itself, not a statement nested in
that item's initializer.

## Regression lock
none

## Likely fix
In the compound-statement loop of `block()`, set `stmt_diverges` after `decl(VT_LOCAL)` from the code state
(`(nocode_wanted & CODE_OFF_BIT) != 0`, as for an expression statement), or clear it.

**Fix complexity:** S
