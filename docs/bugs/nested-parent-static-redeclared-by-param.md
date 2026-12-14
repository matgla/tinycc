# A nested function cannot name a parameter or local like a parent's static

**Status:** open · **Severity:** rejects-valid (compile error on a valid GNU C program) · **Found:** 2026-12-10 (Sonnet review of `compile_nested_functions`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A GNU nested function whose parameter, or whose local at the top level of its
body, has the name of a `static` local of the enclosing function is refused
with `error: redeclaration of 'st'`. gcc accepts it (the inner name shadows
the parent's static). A local in an inner block of the nested body, a name
of an earlier nested function, and a parent enum constant are all accepted.

## Reproducer
out/r3.c (also out/r1.c with a body-level local, out/m2.c; judge verdict
`error` for all three):

```c
#include <stdio.h>
__attribute__((noinline)) int parent(int x) {
  static int st = 3;
  int b(int st) { return st + 1; }
  return b(x) + st;
}
int main(void) { printf("%d\n", parent(4)); return 0; }
```

| build | output |
|---|---|
| gcc -O0 / gcc -O2 (host) | `8` |
| tcc -O0, -O1, -O2, -Os | `r3.c:5: error: redeclaration of 'st'` (front end, every level) |

Accepted by tcc: out/r2.c (`int st` in an inner block of the nested body),
out/r4.c (local named like an earlier nested function), and
`enum { K = 5 }; int b(int K) {...}` in the parent (checked by hand).

## Root cause
Pass: none (front end).
source/frontend/gen/nested/nested.c:555-562, `nested_env_enter`: the parent's
static Syms are re-linked as they are (`nested_ident_link(ss)`), keeping the
`sym_scope` they got in the parent. The error comes from
source/frontend/gen/sym/symtab.c:1534-1535 (`sym_scope(s->prev_tok) ==
s->sym_scope` -> "redeclaration"). That the body's parameter / top-level
local gets the same scope number as the parent static is an inference from
the source and the behaviour (inner block accepted, top level refused), not
shown by an IR dump. Nested functions avoid this in `nested_link`
(nested.c:234-236 sets `sym_scope = level > 0 ? level : -1`, "below every
scope of the body"); typedef copies get `sym_scope = 0` (nested.c:535).
Missing condition: a parent static bound for the nested body sits below
every scope of the body.

## Regression lock
none

## Likely fix
In `nested_env_enter` save `ss->sym_scope` next to `e->static_prev[j]` and
set it to -1 while the static is linked; restore it in `nested_env_unlink`
(nested.c ~593-600) together with `prev_tok`.

**Fix complexity:** S
