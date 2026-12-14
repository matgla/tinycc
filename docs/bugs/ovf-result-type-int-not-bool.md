# The overflow builtins have type `int`, not `_Bool`

**Status:** open · **Severity:** correctness (wrong value in a valid program) · **Found:** 2026-12-13 (review of `unary_builtin_overflow`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

GCC and clang declare the result of `__builtin_{add,sub,mul}_overflow` (and the typed forms) as `_Bool`.
tcc leaves the flag as an `int` on the value stack, so `sizeof`, `_Generic`, `__typeof__` and `__auto_type` see `int`.

## Reproducer

`out/bt.c`:

```c
#include <stdio.h>

__attribute__((noinline)) void f(int a, int b)
{
  int r;
  int size = sizeof(__builtin_add_overflow(a, b, &r));
  int kind = _Generic(__builtin_mul_overflow(a, b, &r), _Bool: 1, int: 2, default: 3);
  __typeof__(__builtin_sub_overflow(a, b, &r)) flag = 0;
  flag = a;
  printf("%d %d %d\n", size, kind, (int)flag);
}

int main(void)
{
  f(2, 3);
  return 0;
}
```

| level | output |
| --- | --- |
| clang (ASan+UBSan), clang -O2, gcc -O2 | `1 1 1` |
| tcc -O0, -O1, -O2, -Os | `4 2 2` |

## Root cause

`source/frontend/gen/builtin/overflow.c`, `unary_builtin_overflow`: every exit leaves the result of a
compare (or of `|` on compares) with type `int` (`ovf_cmp_keep`, lines 632, 640, 674, 710, 736, 770, 970, 1083;
`ovf_exact`, lines 202-222 and 267-318). Nothing sets `VT_BOOL` before `break`.

**Missing condition:** the value the builtin leaves on the stack must have type `_Bool`.

The `_overflow_p` and typed forms take the same exits: `out/ptype.c` (judge `o0`) prints `4 2 4` for `sizeof` and
`_Generic` of `_overflow_p` and `sizeof(__builtin_sadd_overflow(...))`, gcc `1 1 1`.

## Regression lock

none.

## Likely fix

After the outer `switch`, set `vtop->type.t = VT_BOOL` (the value is already 0 or 1), or `gen_cast` to `_Bool`.

**Fix complexity:** S
