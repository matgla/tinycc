# A yasc alias or constexpr call splits its arguments at a comma between `?` and `:`

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `yasc_tok_alias_use`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The middle operand of `?:` is an *expression* (C11 6.5.15), so `c ? 0, 1 : 5` is one argument. A call of a token
alias with an argument list, or of a constexpr function, collects its arguments token by token and splits at every
comma outside `()[]{}`; the comma after `0` ends the first argument and the call is rejected with a wrong count. The
same call of a plain function is accepted (gcc, clang and tcc).

## Reproducer
`out/tern.c` (alias with an argument list):
```c
#pragma yasc
// expect: 21
#include <stdio.h>
static int sub(int a, int b) { return a * 10 + b; }
alias int rsub(int a, int b) = sub(b, a);
__attribute__((noinline)) int run(int c) { return rsub(c ? 0, 1 : 5, 2); }
int main(void)
{
  printf("%d\n", run(1));
  return 0;
}
```
The constexpr form (verifier's tern3.c): `constexpr int first(int a, int b) { return a + 0 * b; }` and
`first(c ? 0, 1 : 5, 2)`, expected `1`.

| | result |
|---|---|
| stated output | `21` (tern.c), `1` (tern3.c) |
| tcc -O0 (all levels) | `error: alias 'rsub' takes 2 arguments, not 3` / `error: alias 'first' takes 2 arguments, not 3` (judge: `error`) |

## Root cause
Pass: none (front end).
source/frontend/gen/decl/module.c:`yasc_tok_alias_use`, lines 2584-2591: the argument loop tracks the nesting of
`( [ {` only; a `,` at level 0 ends the argument even inside the middle operand of a conditional.
Missing condition: a comma after an unmatched `?` at the current nesting level belongs to the conditional's middle
operand, not to the argument list.

## Regression lock
none

## Likely fix
Count unmatched `?` per argument at level 0 (`?` increments, `:` at level 0 with a pending `?` decrements) and split
only when that count is 0. (`_Generic` associations and
designators sit inside parentheses or braces, so they are already nested.) The error text for a constexpr function should also not say "alias".

**Fix complexity:** S
