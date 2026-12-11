# A `_BitInt` bit-field is promoted to `int` instead of staying bit-precise

**Status:** open · **Severity:** correctness (wrong value and type at every level, -O0 included) · **Found:** 2026-12-07 (review of combine_types) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
C23 6.3.1.1p2: a bit-field of a bit-precise type is not integer-promoted. tcc treats it as an ordinary narrow bit-field and promotes it to `int`.

## Reproducer
Program: out/p_bfbitint.c (judge: o0)
```c
#include <stdio.h>
struct S { unsigned _BitInt(12) a : 12; };
__attribute__((noinline)) static void run(const struct S *s, _BitInt(4) one)
{
  printf("%d\n", (int)(s->a - one));
  printf("%d\n", _Generic(s->a + one, unsigned _BitInt(12): 1, int: 2, default: 3));
}
int main(void) { struct S s = {0}; run(&s, 1); return 0; }
```
hosts: `4095`, `1`; tcc -O0: `-1`, `2`. tcc -O1 prints the same `-1`, `2` (front-end typing). Also `out/b_bitintbf.c` (o0): lines 2 and 4 (`sizeof(s->a + (_BitInt(4))1)`, `s->c - k`) are this bug.

## Root cause
Pass: none (front end). `source/frontend/gen/decl/struct.c` (line 1087) clears the VT_BITINT marker when it makes a bit-field, and `promote_bitfield_expr_type` (`source/frontend/gen/type/compare.c:631`, used by `combine_types` at 728-731) then promotes it to int.
Missing condition: a bit-field declared with a `_BitInt` type must keep a bit-precise type in the usual arithmetic conversions.

## Likely fix
Keep a record that the bit-field is bit-precise (VT_BITINT shares bits with BIT_POS, so it needs another place) and return the bit-precise type from the promotion; check unary operators too. Note: for a width below the declared one gcc uses `_BitInt(width)` and clang the declared type.

**Fix complexity:** M
