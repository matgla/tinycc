# `__builtin___memset_chk` / `memcpy_chk` / `memmove_chk` have type `char *` instead of `void *`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `chk_call`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Every `_chk` builtin that returns a pointer gets `char_pointer_type`, also those whose library function returns
`void *` (memcpy, memmove, memset, mempcpy). `_Generic`, `typeof` and pointer arithmetic on the result see the
wrong type.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) void f(unsigned n){ char b[8];
  int t = _Generic(__builtin___memset_chk(b,0,n,sizeof b), void *: 1, char *: 2, default: 3);
  printf("%d\n",t); }
int main(void){ f(4); return 0; }
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `1` |
| tcc -O0, -O1, -O2, -Os | `2` |

## Root cause
Pass: none (front end).
source/frontend/gen/builtin/chk.c:224 (unevaluated context, the `_Generic` case) and chk.c:461 (emitted call) set
`vtop->type = char_pointer_type` whenever `desc->returns_ptr`.
Missing condition: the result type must be the library function's return type (`void *` for the mem* family,
`char *` for the str* family).

## Regression lock
none

## Likely fix
Add the return type (or a "returns void *" flag) to `struct chk_desc` and use it at both places.

**Fix complexity:** S
