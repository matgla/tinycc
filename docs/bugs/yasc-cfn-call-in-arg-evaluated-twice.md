# A constexpr function evaluates a call argument twice when the call is not spelled `name(`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `yasc_tok_alias_use`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

The "no side effects" check on an argument used more than once sees a call only as an identifier immediately followed
by `(`. `(*f)()` passes it, and so does `bump` and `()` on separate lines (a line-number token sits between them).
The call then runs twice.

## Reproducer

`out/cfneff.c` (`sq((*f)())`) and `out/cfnline.c`:

```c
#pragma yasc
#include <stdio.h>
constexpr int sq(int x) { return x * x; }
static int n;
static int bump(void) { return ++n; }
__attribute__((noinline)) int run(void)
{
  return sq(bump
            ());
}
int main(void) { int r = run(); printf("%d %d\n", r, n); return 0; }
```

Expected a compile error (docs/yasc_modules.md, "Each argument once, or no side effects") or `1 1`; tcc -O0 prints
`2 2`, for both programs (judge: `o0`); -O1 and -O2 also print `2 2`. Control: `sq(bump())` on one line is
rejected with "argument 1 of 'sq' is evaluated 2 times".

## Root cause

Pass: none (front end). `source/frontend/gen/decl/module.c:yasc_cfn_arg_effects`, line 2161: `prev >= TOK_UIDENT` misses a callee that ends
in `)` or `]`, and `prev` is overwritten by `TOK_LINENUM`.

Missing condition: every function call in a repeated argument must be detected, whatever its callee's spelling.

## Regression lock

None.

## Likely fix

Skip `TOK_LINENUM`, and treat `(` after `)` or `]` as a call unless the parentheses before it are a cast (or evaluate
each repeated argument once into a temporary).

**Fix complexity:** S
