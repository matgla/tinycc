# -Wtainted-format: `int (*)[]` / `int (*)[n]` and `int (*)[3]` parameters give different call shapes: missed warning

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `ts_type`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A call through a function pointer is joined only with taken functions whose shape string (`tcc_typesig_type`) is
equal, or open (`int ()`). `ts_type` writes an array dimension only when it is a known constant: `int (*)[]` and a
VLA `int (*)[n]` print as `[]`, `int (*)[3]` as `[3]`. These are compatible types (C 6.7.6.2p6), so
`void (*fp)(const char *, int (*)[3]) = say;` with `say(const char *, int (*)[])` is valid, but the call
`fp(argv[1], 0)` is not joined with `say` and its `printf(s)` gets no warning.

## Reproducer
out/vla_inc.c:
```c
// diag: -Wtainted-format
#include <stdio.h>

__attribute__((noinline)) static void say(const char *s, int (*a)[]) { printf(s); } // expect-warning: untrusted
__attribute__((noinline)) int run(int argc, char **argv)
{
  void (*fp)(const char *, int (*)[3]) = say;
  if (argc > 100)
    fp("x", 0);
  fp(argv[1], 0);
  return 0;
}
int main(int argc, char **argv) { return argc > 5 ? run(argc, argv) : 0; }
```

| | diagnostics |
|---|---|
| expected (the program's comments) | `4: warning: ... untrusted ...` |
| tcc -O0 (judge `o0`) | none |

Control out/vla_ctl.c (`fp` typed `int (*)[]`, the same string as `say`): the warning comes (judge `same`).
out/vla_n.c (`say(const char *, int n, int (*a)[n])`, VLA `[n]`): also no taint warning, and in its place a false
"assignment from incompatible pointer type", which is a separate front-end bug
(vla-bound-param-vs-fixed-bound-incompatible.md in this pack).

## Root cause
Pass: none (-Wtainted-format, source/ir/taint.c).
- source/frontend/gen/decl/typesig.c:195-206 (`ts_type`, array): `if (s->c >= 0 && !(t & VT_VLA)) snprintf(dim, ...)`,
  otherwise `[]`.
- source/ir/taint.c:485-500 `shape_match`: equal strings, or the `" ()"` (no prototype) rule; no rule for array
  dimensions. taint.c:1598-1601 uses it to pick the callees of a call through a pointer.
Missing condition: shapes of compatible function types match (an unknown or variable dimension matches any
dimension). Whether -Wcross-tu, which writes the same strings, also reports a false mismatch was not tried.

## Regression lock
none

## Likely fix
In `shape_match`, compare the two strings with `[]` matching any `[N]` (or intern a normalised shape with every
array dimension dropped for the taint use).

**Fix complexity:** M
