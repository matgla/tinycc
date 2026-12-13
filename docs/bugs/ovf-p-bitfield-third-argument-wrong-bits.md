# `__builtin_*_overflow_p` with a bit-field third argument checks the wrong bits or the wrong width

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (review of `unary_builtin_overflow`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

GCC: "If the third argument is a bit-field, the type used for the result of the operation has the precision and
signedness of the given bit-field". tcc keeps the field's whole type, **bit position included**, in `dummy_type`
and casts to it. The later widening then extracts bits `[pos, pos+N)` of the wide result instead of bits `[0, N)`.
A field of up to 32 bits at position 0 happens to work with 32-bit operands. A 40-bit field, or a 64-bit operand, is checked at width 64 or 32.

## Reproducer

`out/bf.c` (clang has no `_overflow_p`, so the expected output is gcc's):

```c
#include <stdio.h>

struct S { int pad : 3; int s : 4; };
struct U { int pad : 3; unsigned u : 3; };
struct W { long long w : 40; };

__attribute__((noinline)) void f(int a, int b, long long c, long long d)
{
  struct S x = {0, 0};
  struct U y = {0, 0};
  struct W z = {0};
  printf("%d %d\n", __builtin_add_overflow_p(a, b, x.s), __builtin_add_overflow_p(a, 0, x.s));
  printf("%d %d\n", __builtin_add_overflow_p(a, b, y.u), __builtin_add_overflow_p(a, b + 1, y.u));
  printf("%d %d\n", __builtin_add_overflow_p(c, 0, x.s), __builtin_add_overflow_p(d, 0, z.w));
}

int main(void)
{
  f(3, 4, 100, 1LL << 39);
  return 0;
}
```

| level | output |
| --- | --- |
| gcc -O2 | `0 0` / `0 1` / `1 1` |
| tcc -O0, -O1, -O2, -Os | `1 1` / `1 1` / `1 0` |

IR of `__builtin_add_overflow_p(a, b, x.s)` (`s` is 4 bits at position 3):

```
0009: T9  <-- T7 ADD T3
0011: T11 <-- T10 SHL #25      ; 32 - (3 + 4): should be 28
0012: T12 <-- T11 SAR #28
0016: CMP T9,T14
```

`out/t_bf.c`, `out/t_bf2.c`, `out/t_bf3.c` (judge `o0`) are the same bug.

## Root cause

`source/frontend/gen/builtin/overflow.c`, `unary_builtin_overflow`:

- line 1026 `dummy_type = vtop->type;` keeps `VT_BITFIELD`, `BIT_POS` and `BIT_SIZE`;
- line 1077 `gen_cast(&dummy_type)` casts to a bit-field type, which `gen_cast` forbids; line 1080 then loads
  it as a field at `BIT_POS`;
- lines 1049 and 1052 choose the path and width `w` from the base type only (`ovf_exact`, line 205, has the
  same cast).

**Missing condition:** for a bit-field third argument, the check must use the field's `BIT_SIZE` and signedness,
with the value taken from bit 0.

This is not `ovf-bitint-result-checked-at-container-width.md`: that one is `_BitInt(N)`, not bit-fields.

## Regression lock

none.

## Likely fix

Read `BIT_SIZE` into the width, strip the bit-field bits from `dummy_type`, and truncate with a shift pair from
bit 0 (narrow path), or pass `w = BIT_SIZE` to `ovf_exact` with a matching truncation (it compares `(ull)T != L`,
so `T` must be truncated to `w` bits too).

**Fix complexity:** S
