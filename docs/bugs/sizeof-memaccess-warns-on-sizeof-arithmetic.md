# -Wsizeof-pointer-memaccess warns when the length is an expression that merely starts with `sizeof p` (`sizeof p + 1`, `sizeof p * n`)

**Status:** open · **Severity:** wrong diagnostic (false warning, front end, -Wall) · **Found:** 2026-12-10 (Sonnet review of `fe_memaccess_arg`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The check is meant for a length argument that is exactly `sizeof p` (tests/ir_tests/test_sizeof_checks.py:57 pins
`memset(p, 0, 2 * sizeof p)` as no warning). `fe_memaccess_arg` (source/frontend/gen/builtin/call.c:730) accepts the
length when "the argument's first token was `sizeof`, exactly one sizeof was parsed in it, and the token after it is
`,` or `)`". So `sizeof p + 1`, `sizeof p * n`, `sizeof p - 1` pass the test although the length is not the sizeof,
and `fe_memaccess_end` (call.c:746) warns. gcc and clang do not warn: they look at the argument expression itself.

## Reproducer
`out/a1.c` (`// diag: -Wsizeof-pointer-memaccess`, no line expects a warning):
```c
#include <string.h>
__attribute__((noinline)) void f(char *p, char *q, int n)
{
  memset(p, 0, sizeof p + 1);     /* line 6 */
  memset(p, 0, sizeof p * n);     /* line 7 */
  strncpy(p, q, sizeof p - 1);    /* line 8 */
}
```

| | diagnostics on lines 6-8 |
|---|---|
| gcc -Wsizeof-pointer-memaccess, clang | none |
| tcc -O0 (judge verdict `o0`), every level (front end) | 3 x "argument to 'sizeof' in 'memset'/'strncpy' call is the same expression as the destination; did you mean to provide an explicit length?" |

## Root cause
Pass: none (front end, argument checks of a call).
source/frontend/gen/builtin/call.c:730 (`fe_memaccess_arg`):
`m->have_size = started_sizeof && fe_sizeof_seq == seq0 + 1 && (tok == ',' || tok == ')');`
The `tok == ','/')'` test is made after `expr_eq()` parsed the whole argument (call_arg_memaccess, call.c:1450-1457),
so it is always true and says nothing about where the sizeof ended.
Missing condition: the argument must be the sizeof expression alone, not a larger expression whose first operand is a
sizeof.

## Regression lock
none

## Likely fix
Record in `fe_note_sizeof` the token position right after the sizeof expression (or compare `fe_sizeof_span` with
the argument span when fe_tokfp_on, parentheses allowed) and require in `fe_memaccess_arg` that the argument ends
there.

**Fix complexity:** S
