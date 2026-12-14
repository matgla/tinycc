# yasc default argument on a function that returns a function pointer is refused

**Status:** open · **Severity:** rejects valid program (compile error at every level) · **Found:** 2026-12-11 (Sonnet review of `yasc_default_bind`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`int (*f(int a, int b = 1))(int);` puts the default on f's own parameter, which the documented rule allows. tcc refuses it with "default arguments (line N) go on a function declaration's own parameters, not in a typedef, a pointer or a parameter".

## Reproducer
`out/c5.c` (also `out/c2.c`, `int (*f(int a = 1))(int);` called as `f()(1)`):

```c
#pragma yasc
#include <stdio.h>
__attribute__((noinline)) int t(int x) { return x + 1; }
int (*f(int a, int b = 1))(int);
int (*f(int a, int b))(int) { return t; }
int main(void) {
  printf("%d\n", f(5)(1));
  return 0;
}
```

| | output |
|---|---|
| expected (stated; no host compiles yasc; docs/yasc_default_args.md: defaults go on "a function declaration's own parameters") | `2` |
| tcc -O0, -O1, -O2, -Os | `c5.c:4: error: default arguments (line 4) go on a function declaration's own parameters, not in a typedef, a pointer or a parameter`, then `c5.c:7: error: too few arguments to function` |

Judge verdict `error` (tcc -O0); -O0 also rerun with `tcc_run`. The same program without the default, called as
`f(5, 1)(1)` (`out/c6.c`), compiles.

## Root cause
Pass: none (front end). source/frontend/gen/decl/decl.c:2542 computes `own_functype` as `type.ref == declarator_last_functype`. post_type sets `declarator_last_functype` (declarator.c:461) for each parameter list it ends. In `int (*f(params))(int)` f's list is parsed first and the outer `(int)` list, which is the returned pointer's function type, is parsed last. So the variable names the `(int)` type, not f's (inference from the error and the code; the parse order was not traced in a debugger). In `yasc_default_bind` (default_arg.c:188) `p->fn == type->ref` is true for f's pending defaults, but `own_functype` is 0, so the else branch (line 190) raises the error.

## Regression lock
none.

## Likely fix
Test own-ness differently. Record, in the declarator, the function type Sym whose parameter list is directly the declared name's (the innermost, not the last built). Or accept `p->fn == type->ref` without `own_functype` when type->ref is not a typedef's type.

Missing condition: the declarator's own parameter list must be identified as the one attached to the name, not as the last one parsed.

**Fix complexity:** S
