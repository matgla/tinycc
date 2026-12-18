# `-Woverflow` ignores constant arithmetic overflow on signed `_BitInt(N)` (`N != 32, 64`)

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-16 (review of `fe_check_overflow`) · **Reported by:** Antigravity, 2026-12-16

## Summary
Constant arithmetic on signed `_BitInt(N)` whose promoted width `N` is neither 32 nor 64 (`_BitInt(2)`, `_BitInt(8)`, `_BitInt(16)`, `_BitInt(40)`, etc.) is checked against 64-bit `INT64_MIN..INT64_MAX`, so overflows produce no `-Woverflow` warning.

## Reproducer
`out/fe_check_overflow_bitint.c` (`// diag: -Woverflow`):
```c
// diag: -Woverflow
void test(void)
{
    _BitInt(2) b2 = (_BitInt(2))1 + (_BitInt(2))1;                         // expect-warning: overflow
    _BitInt(8) b8 = (_BitInt(8))100 + (_BitInt(8))100;                     // expect-warning: overflow
    _BitInt(16) b16 = (_BitInt(16))30000 + (_BitInt(16))30000;             // expect-warning: overflow
    _BitInt(40) b40 = (_BitInt(40))(1LL << 38) + (_BitInt(40))(1LL << 38); // expect-warning: overflow
    (void)b2; (void)b8; (void)b16; (void)b40;
}
```
| compiler | lines 4-7 |
|---|---|
| gcc -m32 -std=c23 -Woverflow | warns on all four (`integer overflow in expression of type '_BitInt(2)'` / `(8)` / `(16)` / `(40)`) |
| clang -m32 -std=c23 -Woverflow | warns on all four (`overflow in expression; result is ... with type '_BitInt(...)'`) |
| armv8m-tcc -O0/-O1/-O2/-Os -Woverflow | no warning (judge verdict: `o0`) |

## Root cause
Pass: none (front end, `-Woverflow`). In `source/frontend/gen/op/op.c:fe_check_overflow`, `fe_promoted_bits` (lines 69-74) returns `BITINT_WIDTH(t)` without promotion for `_BitInt(N)`, so `w` can be any value `2..64`. `fe_check_overflow` (lines 163-212) only handles `if (w == 32)` and `else` (64-bit), so every `w != 32` is checked for 64-bit signed overflow instead of `w`-bit signed overflow.

Missing condition: `fe_check_overflow` must check whether the exact result fits in the signed `w`-bit range `[-2^(w-1), 2^(w-1)-1]` for any `w` (`2..64`), not only `w == 32` and `w == 64`.

## Regression lock
none

## Likely fix
Compute the 64-bit result (using the `w == 64` overflow-checked arithmetic) and, for `w < 64`, also check that `r` sign-extended from bit `w - 1` equals `r` (and format `tn` with the `_BitInt(w)` type when `IS_BITINT`).

**Fix complexity:** S
