# `-ffortify`: the dynamic object size is read from the variable after the later arguments ran

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `chk_call`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Under `-ffortify` the size passed to `__sprintf_chk` for `p = malloc(n)` is `n` itself, pushed as an lvalue of
`n` and saved unevaluated. It is loaded only when the call is emitted, after the remaining arguments were parsed and
generated, so an argument that assigns `n` changes the size: a correct program aborts with a false buffer overflow.

## Reproducer
```c
#include <stdio.h>
#include <stdlib.h>
#ifdef __TINYC__
#pragma comment(option, "-ffortify")
#endif
__attribute__((noinline)) void f(unsigned n){ char *p = malloc(n); sprintf(p,"hello %u",n = 1); printf("%s %u\n",p,n); free(p); }
int main(void){ f(32); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `hello 1 1` |
| tcc -O0, -O1, -O2, -Os | `*** buffer overflow detected ***: terminated`, exit 1 |

## Root cause
Pass: none (front end).
- source/frontend/gen/builtin/objsize.c:766-779 (`objsize_push_dynamic`, OI_HEAP case): `vset(&n->type, r, n->c)`
  pushes the variable `n` as an lvalue; `gen_cast_s(VT_SIZE_T)` is a no-op for 32-bit `unsigned`.
- source/frontend/gen/builtin/chk.c:166-169: the result is saved in `dropped_args` and popped without being loaded;
  the variadic arguments (chk.c:189-210) are generated before the call reads it.
The order is inferred from the source and the output (the check sees size 1); no IR dump was taken.
Missing condition: the implicit dynamic size must be evaluated into a value (register/temporary) at the destination
argument, before later arguments are generated.

## Regression lock
none

## Likely fix
After `objsize_push_dynamic` in chk.c:166, force the value (`gv(RC_INT)` and pin it like the other saved arguments)
before `dropped_args[i] = *vtop`.

**Fix complexity:** S
