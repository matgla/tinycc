# `__atomic_add_fetch` / `__atomic_fetch_sub` on a pointer object are rejected

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `thumb_inline_atomic_call`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GCC's add/sub forms of `__atomic_*_fetch` / `__atomic_fetch_*` accept an object of pointer type ("operations on pointer
arguments are performed as if the operands were of the uintptr_t type", not scaled by the pointee size); gcc and clang
compile it. tcc stops with "integral or integer-sized pointer target type expected", with or without
`-minline-atomics`.

## Reproducer
```c
#include <stdio.h>
int g[8];
int *gp = g + 2;
int main(void)
{
  int *r = __atomic_add_fetch(&gp, 4, __ATOMIC_SEQ_CST);
  int *s = __atomic_fetch_sub(&gp, 4, __ATOMIC_SEQ_CST);
  printf("%d %d %d\n", (int)((char *)r - (char *)g), (int)((char *)s - (char *)g), (int)((char *)gp - (char *)g));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (host) | `12 12 8` |
| tcc -O0 (and every level: the front end) | `error: integral or integer-sized pointer target type expected` (lines 6 and 7) |

Programs: `out/ptr_fetch.c` (this one), `out/b.c` (Sonnet's, `int **` with `__atomic_add_fetch` /
`__atomic_fetch_add`); both judged `error`.

## Root cause
Pass: none (front end).
`source/frontend/gen/expr/atomic.c:461-464` (`parse_atomic`, operand kind `'a'`): for `atok` in
`TOK___atomic_fetch_add .. TOK___atomic_nand_fetch` it rejects `(atom->t & VT_BTYPE) == VT_PTR` explicitly.
Missing condition: a pointer object is a valid operand of the add/sub fetch ops; it must be treated as a 4-byte unsigned
integer (unscaled operand).

## Regression lock
none

## Likely fix
Drop the `VT_PTR` exclusion for add/sub (`__atomic_fetch_add`, `__atomic_fetch_sub`, `__atomic_add_fetch`,
`__atomic_sub_fetch`: gcc and clang accept them; and/or/xor/nand on a pointer gcc accepts but clang rejects, so they
may stay an error), and type the operation as `uintptr_t` (the operand converted to an unsigned int, the result
cast back to the pointer type), so neither the helper call nor the inline path scales by the pointee size.

**Fix complexity:** S
