# The overflow builtins test a `_BitInt(N)` result against its container's width, not N

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `ovf_exact`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`unary_builtin_overflow` derives the result width `w` from `res_bt` alone (`overflow.c:508`:
64/32/16/8/1) and passes it to `ovf_exact`. For a `_BitInt(N)` result, N is smaller than the
container. `ovf_exact` then tests the multiply magnitude against the container (lines 290-295
and 300), and for a 64-bit container skips the round-trip compare (`w < 64`, line 206).
The flag is 0 although the value does not fit in N bits. The stored values in the programs
below are right. Add/sub with a container narrower than 64 bits are caught by the round-trip
compare (lines 208-211).

## Reproducer

`out/bitint2.c` (64-bit operands, `ovf_exact`):

```c
#include <stdio.h>
__attribute__((noinline)) int f(long long a, long long b, _BitInt(40) *r) { return __builtin_add_overflow(a, b, r); }
__attribute__((noinline)) int g(long long a, int b, unsigned _BitInt(7) *r) { return __builtin_mul_overflow(a, b, r); }
__attribute__((noinline)) int k(long long a, long long b, unsigned _BitInt(20) *r) { return __builtin_sub_overflow(a, b, r); }
int main(void)
{
  _BitInt(40) x; unsigned _BitInt(7) y; unsigned _BitInt(20) z; int o;
  o = f(1LL << 45, 1, &x); printf("%d %lld\n", o, (long long)x);
  o = g(100, 2, &y); printf("%d %d\n", o, (int)y);
  o = k(3000000, 1, &z); printf("%d %d\n", o, (int)z);
  return 0;
}
```

| build | output |
| --- | --- |
| clang (ASan, UBSan), clang -O2, gcc -O2 | `1 1` / `1 72` / `1 902847` |
| tcc -O0, -O1, -O2, -Os (judge `o0`; levels run on QEMU) | `0 1` / `0 72` / `1 902847` |

`out/bitint3.c` shows the same flag loss with `int` operands, outside `ovf_exact`:
`__builtin_mul_overflow(2000000, 2000000, (unsigned _BitInt(40) *)r)` gives flag 0, hosts 1.
Every level gives the same flag. (Its other line, a `_BitInt(12)` stored value, is the open
lexpand-coalesce-destroys-shared-vreg.md, "Second way": at -O0 the `strh` stores a register nothing wrote; the
same holds for the `_BitInt(12)` row of `out/bitint.c`.)

## Root cause

**Pass:** none (front end).
**Function and line:** `source/frontend/gen/builtin/overflow.c:unary_builtin_overflow` line 508
(and the same expression in the `_p` case, about line 1022), consumed by `ovf_exact` lines
206, 293 and 300.

Missing condition: the width a result is checked against must be the precision of the result
type (`BITINT_WIDTH` for `IS_BITINT`), not the size of its basic type.

## Regression lock

none.

## Likely fix

Take `w = BITINT_WIDTH(res_type.t)` when `IS_BITINT(res_type.t)`, make `ovf_exact` correct for
any w in 1..64 (the signed add/sub path already shifts by `w - 1`; the `w < 64` round trip
needs `gen_cast` to reduce to N bits), and send every `_BitInt` result to `ovf_exact`.
For `_p`, gcc also uses a bit-field dummy's precision (from memory, not tested here).

**Fix complexity:** M
