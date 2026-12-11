# `__builtin_mul_overflow` with a `_Bool` operand and a signed one into `unsigned long long` misses the negative-product overflow

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `unary_builtin_overflow`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

For a type-generic `__builtin_mul_overflow` into `unsigned long long` with a signed operand of
at most 32 bits, two checks must agree on which operands are "small":
`ovf_needs_exact` (`overflow.c:348-371`, the test at 367) declines the exact path when neither operand is
`VT_LLONG`, but the fast path's `signed_to_unsigned_mul` (`overflow.c:555-556`) requires
`a_bt <= VT_INT && b_bt <= VT_INT`. `VT_BOOL` is 11 (`tcc.h:3214`), so a `_Bool` operand
fails the second test: neither path handles the signedness, both operands are converted to
`unsigned long long` and multiplied unsigned, and a negative product (e.g. `-1 * 1`) is stored
wrapped with flag 0 instead of 1. Wrong at every level, -O0 included.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int m1(int a, _Bool b, unsigned long long *r) { return __builtin_mul_overflow(a, b, r); }
__attribute__((noinline)) int m2(_Bool a, signed char b, unsigned long long *r) { return __builtin_mul_overflow(a, b, r); }
int main(void)
{
  unsigned long long r;
  int o = m1(-1, 1, &r);
  printf("%d %llx\n", o, r);
  o = m2(1, -3, &r);
  printf("%d %llx\n", o, r);
  return 0;
}
```

| level | output |
| --- | --- |
| clang -O0 -fsanitize=undefined,address, gcc -O2 | `1 ffffffffffffffff` / `1 fffffffffffffffd` |
| tcc -O0, -O1, -O2, -Os | `0 ffffffffffffffff` / `0 fffffffffffffffd` |

Pack program: `out/boolmul.c` (the same two calls plus non-failing controls).

## Root cause

**Pass:** none (front end; same output at every level).
**Function and line:** `source/frontend/gen/builtin/overflow.c:unary_builtin_overflow`,
line 556 (`a_bt <= VT_INT && b_bt <= VT_INT`), against `ovf_needs_exact` line 367
(`!= VT_LLONG`).

Missing condition: `signed_to_unsigned_mul` must accept every operand type that
`ovf_needs_exact` treats as small, `_Bool` included.

## Regression lock

none.

## Likely fix

At `overflow.c:556` test `a_bt != VT_LLONG && b_bt != VT_LLONG` (the operands are integers,
checked by `ovf_check_operands`), matching line 367.

**Fix complexity:** S
