# An alias argument that lands in the target's `...` keeps its own type

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `yasc_tok_alias_use`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`alias long long sec(long long v, int n) = second(n, v);` with `second(int n, ...)`: `sec(an_int, n)` passes an `int`
where the alias's parameter says `long long`, and `va_arg(ap, long long)` reads garbage.

## Reproducer

`out/variadic.c`:

```c
#pragma yasc
#include <stdio.h>
#include <stdarg.h>
static long long second(int n, ...)
{
  va_list ap;
  va_start(ap, n);
  long long v = va_arg(ap, long long);
  va_end(ap);
  return v * 10 + n;
}
alias long long sec(long long v, int n) = second(n, v);
__attribute__((noinline)) long long run(int v, int n) { return sec(v, n); }
int main(void)
{
  long long r = run(0, 5);
  long long s = run(0, 7);
  printf("%lld %lld\n", r, s);
  return 0;
}
```

| | output |
|---|---|
| stated output (`// expect`) | `5 7` |
| tcc -O0 | `-6916598909523460081 57` (judge: `o0`) |
| tcc -O1, -O2 | `-6916600971107762161 26845706407` |

## Root cause

Pass: none (front end). `source/frontend/gen/decl/module.c:yasc_alias_decl`: the `!generic && mapp` loop (lines
2885-2898) checks types only where the target has a parameter (`tp`), and the alias of a declared target is added with
`cast = NULL` (line 2906; casts are built only for an undeclared builtin, 2928-2932). So `yasc_tok_alias_use` line
2623 writes no `__yasc_alias_arg`, and an argument that lands in the target's `...` gets only the default argument
promotions (`int` stays `int`).

Missing condition: an argument that reaches the target's `...` must first be converted to the alias's parameter type.

## Regression lock

None.

## Likely fix

In that loop build `cast[k] = yasc_alias_type_tok(v, k, &pa->type)` for the parameters past the target's last one
(0 for the others), pass it to `yasc_tok_alias_add`, and write the same cast into the C header macro.

**Fix complexity:** S
