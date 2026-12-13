# `__builtin_nan` rejects a concatenated literal and a non-literal string

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-13 (Sonnet review of `unary_builtin_fp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The argument of `__builtin_nan{,f,l}` is an ordinary `const char *` expression. tcc reads exactly one `TOK_STR`
token: adjacent literals (translation phase 6) and any other expression are refused.

## Reproducer
`out/f.c`:
```c
#include <stdio.h>
#include <string.h>
#define PAYLOAD "0x"
int main(void) {
  double d = __builtin_nan(PAYLOAD "12");
  unsigned long long u;
  memcpy(&u, &d, sizeof u);
  printf("%llx\n", u);
  return 0;
}
```
`out/o.c`:
```c
#include <stdio.h>
__attribute__((noinline)) int f(const char *s) { double d = __builtin_nan(s); return d != d; }
int main(void) {
  printf("%d\n", f(""));
  return 0;
}
```
| | f.c | o.c |
|---|---|---|
| gcc, clang (`-m32`, `-lm` for o.c) | `7ff8000000000012` | `1` |
| tcc, every level | `error: ')' expected (got ""12"")` | `error: string constant expected` |

Judge: `error` for both. The hosts turn o.c into a call of `nan` from libm.

## Root cause
Pass: none (front end). source/frontend/gen/builtin/fp.c:652-667, `unary_builtin_fp`: `if (tok == TOK_STR) ... next();`
else `expect("string constant")`.

Missing condition: the argument must be parsed as an expression (literals concatenated), with a call of `nan()` when
it is not a constant string.

## Regression lock
none

## Likely fix
Concatenate while `tok == TOK_STR` (or parse with `expr_eq` and inspect the result); otherwise call `nan` / `nanf`.

**Fix complexity:** S for concatenation, M with the runtime fallback
