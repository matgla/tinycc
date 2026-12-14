# `__builtin_{add,sub,mul}_overflow` on 64-bit operands re-reads an operand after storing through a result pointer that aliases it

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `unary_builtin_overflow`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

On the 64-bit path of `unary_builtin_overflow` (`res_bt == VT_LLONG`), operands that are already
`long long` / `unsigned long long` pass through `gen_cast(&ll_type)` unchanged and stay
unloaded lvalues. `overflow.c:576-582` loads them before the store only for `fits32` and
LP64 (`PTR_SIZE == 8`), so on ARM the saved copies `a2`/`b2` (`overflow.c:584-588`) are lvalues
that the overflow check reads *after* the store through `res_ptr` (`overflow.c:600-605`). When
the result pointer names an operand (`__builtin_add_overflow(a, b, &a)`, `(*p, *q, p)`), the
check sees the new value and the flag is wrong. Signed add, unsigned add, signed sub, unsigned
sub and signed mul are affected; the stored result is right. Wrong at every level, -O0
included.

The comment at `overflow.c:570-575` names exactly this case (gcc PR85095/PR108789) but assumes
that widening to `long long` loads the operand, which is not true when the operand is already
64-bit.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(long long *p, long long *q) { return __builtin_add_overflow(*p, *q, p); }
__attribute__((noinline)) int g(unsigned long long *p, unsigned long long *q) { return __builtin_add_overflow(*p, *q, p); }
int main(void)
{
  long long a = 0x7fffffffffffffffLL, b = 5;
  unsigned long long c = ~0ULL, d = 5;
  long long k = -1;
  int r = f(&a, &b);
  printf("%d %llx\n", r, (unsigned long long)a);
  r = g(&c, &d);
  printf("%d %llx\n", r, c);
  r = __builtin_mul_overflow(k, 3LL, &k);
  printf("%d %lld\n", r, k);
  return 0;
}
```

| level | output |
| --- | --- |
| clang -O0 -fsanitize=undefined,address, gcc -O2 | `1 8000000000000004` / `1 4` / `0 -3` |
| tcc -O0, -O1, -O2, -Os | `0 8000000000000004` / `0 4` / `1 -3` |

Pack programs: `out/alias64.c` (all six builtins, both operands as the target: every signed
and unsigned add/sub with the first operand as target, signed add and signed mul with either
operand), `out/loop.c` (a local: `__builtin_mul_overflow(k, v[i], &k)` and
`__builtin_mul_overflow(t, ..., &t)` in a loop).

## Root cause

**Pass:** none (the IR is built that way; same output at every level).
**Function and line:** `source/frontend/gen/builtin/overflow.c:unary_builtin_overflow`,
lines 566-588: `gen_cast(&ll_type)` is a no-op for an operand of type `ll_type`, and the
`gv(RC_INT)` at 576-582 is skipped on PTR_SIZE 4 unless `fits32`.

Missing condition: both operands must be values (not lvalues) before the store through
`res_ptr`, whatever their type and the target's pointer size.

## Regression lock

none.

## Likely fix

Drop the `fits32 || PTR_SIZE == 8` condition at `overflow.c:576`, i.e. always `gv` both operands
(or `gv` them only when `vtop->r & VT_LVAL`) before the copies at 584-588. Check `out/alias64.c`
and `out/loop.c` at every level.

**Fix complexity:** S
