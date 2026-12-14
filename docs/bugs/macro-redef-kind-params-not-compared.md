# Redefining a macro as function-like (or with other parameters) but the same body gives no "redefined" warning

**Status:** open · **Severity:** correctness (missing diagnostic: a constraint violation is accepted silently) · **Found:** 2026-12-10 (Sonnet review of `macro_is_equal`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`define_push` decides whether a redefinition is "the same macro" with `macro_is_equal(o->d, s->d)`, which compares
only the replacement-list tokens. C11 6.10.3p2 (a constraint) also requires the same kind (object-like vs
function-like) and the same number and spelling of parameters. A redefinition that changes only the kind or the
parameter list, with the same body, replaces the old macro without any diagnostic.

## Reproducer

`out/redef_kind.c` (`// diag: -Wall`):

```c
#include <stdio.h>
#define B 1
#define B() 1 // expect-warning: redefined
#define D(x) 7
#define D(x,y) 7 // expect-warning: redefined
int main(void)
{
  printf("%d\n", D(1,2) + B());
  return 0;
}
```

| build | diagnostics |
|---|---|
| gcc -Wall, clang -Wall | `B redefined` (line 4), `D redefined` (line 6) |
| tcc -O0, -O1 (every level) | none (judge verdict `o0`) |

A redefinition with another body (`#define A 1.0` / `#define A 2.5`, out/redef_ok.c) is warned correctly.

## Root cause

Pass: none (preprocessor). source/frontend/tccpp.c:3478, `define_push`: `if (o && !macro_is_equal(o->d, s->d))`;
`macro_is_equal` (tccpp.c:3369-3387) walks the two token strings only. Neither the `MACRO_FUNC` bit of
`o->type.t` vs `macro_type` nor the parameter chains `o->next` vs `first_arg` are compared.

Missing condition: the old and new macro's kind and parameter lists (count and names) are equal.

## Regression lock

none

## Likely fix

In `define_push`, also warn when `(o->type.t ^ macro_type) & MACRO_FUNC`, or when the `next` parameter chains differ in
length or in the parameter tokens. The same check belongs to the constexpr path at tccpp.c:8754 if it can meet a
function-like macro.

**Fix complexity:** S
