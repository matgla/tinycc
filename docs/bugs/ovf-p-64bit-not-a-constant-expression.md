# `__builtin_*_overflow_p` on constants is refused as a constant expression when a 64-bit type is involved

**Status:** open · **Severity:** correctness (valid program refused) · **Found:** 2026-12-13 (review of `unary_builtin_overflow`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

GCC accepts `__builtin_{add,sub,mul}_overflow_p` with constant arguments in static initializers, enumerators and
`_Static_assert`. tcc accepts it when everything is 32 bits or narrower, and refuses it on the exact path
(64-bit third argument, or a 64-bit operand), because that path stores the operands in stack temporaries.

## Reproducer

`out/ce.c` (clang has no `_overflow_p`, so the expected output is gcc's):

```c
#include <stdio.h>

static int s = __builtin_add_overflow_p(1LL << 62, 1LL << 62, 0LL);

int main(void)
{
  enum
  {
    E = __builtin_add_overflow_p(1LL << 40, 1, 0)
  };
  printf("%d %d\n", s, E);
  return 0;
}
```

| level | result |
| --- | --- |
| gcc -O2 | prints `1 1` |
| tcc -O0, -O1, -O2, -Os | `ce.c:11: error: constant expression expected`, `ce.c:12: error: 'E' undeclared` |

The static initializer alone (`out/ce2.c`) gives `error: initializer element is not constant`; the enumerator
alone (`out/ce3.c`) gives `error: constant expression expected`. `out/t_const.c`,
`t_const2.c` and `t_const3.c` (judge `error`) are the same.

## Root cause

`source/frontend/gen/builtin/overflow.c`, `unary_builtin_overflow`, lines 1049-1056: the `_p` case calls
`ovf_exact`, which always goes through `ovf_spill` (lines 100-109, called at 136 and 140). The result is a
run-time value even when both operands are `VT_CONST`.

**Missing condition:** with constant operands, the `_p` result must be a constant on every path, not only on the
narrow one (lines 1059-1083, which folds through `gen_op`).

## Regression lock

none.

## Likely fix

In the `_p` case, when both operands are constants, compute the flag in the compiler (on the 64-bit values, with
their signedness and the result width) and push it with `vpushi`, before reaching `ovf_exact`.

**Fix complexity:** S
