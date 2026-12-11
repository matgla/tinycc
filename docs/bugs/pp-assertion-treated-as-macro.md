# `#if #cpu(X)` asks the macro table: a user macro `__X__` makes the assertion true, a user macro `X` is expanded and rejected

**Status:** open · **Severity:** correctness (wrong `#if` group, every level) · **Found:** 2026-12-09 (Sonnet review of `pp_assertion_macro_defined`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GCC assertions (`#cpu`, `#machine`, `#system`) have their own namespace: neither the predicate nor the answer is
macro-expanded and user macros do not change the result. tcc emulates them through the macro table:
`pp_assertion_macro_defined` answers `#cpu(X)` with `define_find` of `X`, `__X__` and `__X`, so a user macro of one of
those names makes the assertion true. And `pp_parse_assertion` reads the predicate and answer tokens with `next()`,
which expands macros inside `#if`: after `#define arm 1`, `#if #cpu(arm)` is a hard error.

## Reproducer
```c
#include <stdio.h>
#define __foo__ 1
__attribute__((noinline)) int f(int x)
{
#if #cpu(foo)
  return x + 1;
#else
  return x;
#endif
}
int main(void) { printf("%d\n", f(5)); return 0; }
// expect: 5
```

| | output |
|---|---|
| gcc (host `gcc -E`: `#define __foo__ 1` / `#if #cpu(foo)` takes the `#else` group) | `5` |
| tcc -O0 | `6` |
| tcc -O1, -O2 | `6` |

Judge verdict `o0` (clang has no assertions, so the program states its output). -O1/-O2 run on QEMU with `tcc_run`.
Second form (out/a1.c, out/a2.c): `#define foo 1` (or `#define arm 1`) then `#if #cpu(foo)` → tcc at every level:
`error: identifier in preprocessor assertion expected` (judge verdict `error`). Host gcc with `#define foo 1` /
`#if #cpu(foo)` and with `#define x86_64 1` / `#if #cpu(x86_64)` gives the unexpanded answers (no, yes).

## Root cause
Pass: none (preprocessor).
- source/frontend/tccpp.c:4112-4137 `pp_assertion_macro_defined`: `define_find` at 4120 (`X`), 4131 (`__X__`), 4136
  (`__X`) sees user macros.
- source/frontend/tccpp.c:4156-4180 `pp_parse_assertion`: `next()` at 4160, 4165, 4169, 4174 macro-expands the
  predicate and answer (called from the `#if` expression reader at 4212).

Missing condition: an assertion's tokens and answer must not depend on user macros.

## Regression lock
none

## Likely fix
Read the assertion's tokens with `pp_next_nosubst()` (same file, already used for unexpanded `#if` tokens), and answer
from the compiler's own predefined assertion set (a fixed table per target, e.g. cpu=arm on ARM) rather than
`define_find` on user-definable names.

**Fix complexity:** S
