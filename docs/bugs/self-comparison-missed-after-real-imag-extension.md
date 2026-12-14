# -Wtautological-compare misses `n + __real__ z == n + __real__ z` (a `__real__`/`__imag__`/`__extension__` operand after a binary operator)

**Status:** open · **Severity:** missing diagnostic (front end, -Wtautological-compare) · **Found:** 2026-12-10 (verification of the Sonnet review of `tokfp_add`) · **Reported by:** Sonnet 5.5 (Claude Code) (program out/imag3.c), claude-opus-5-5 (reduction and verification)

## Summary
Two comparison operands that read the same tokens get no self-comparison warning when either operand has a
`__real__`, `__imag__` or `__extension__` prefix operator on a sub-operand that follows a binary operator
(`n + __real__ z`, `n + __extension__ *p`, `(n + (int)__imag__ z)`). The same operands without the keyword (`n + *p`),
or with the keyword at the very start of the operand (`__real__ z + 0`), do warn. gcc warns on all of them (clang on
none). Sonnet's out/imag3.c (`(n + (int)__imag__ 1.0i) == (n + (int)__imag__ 1.0i)`, judge `o0`) is one case.

## Reproducer
`out/taut1.c` (`// diag: -Wtautological-compare`):
```c
int b2(_Complex int z) { return __real__ z + 0 == __real__ z + 0; } // expect-warning: self-comparison
int b3(int n, _Complex int z) { return n + __real__ z == n + __real__ z; } // expect-warning: self-comparison
int b4(int n, int *p) { return n + *p == n + *p; } // expect-warning: self-comparison
int b7(int n, int *p) { return n + __extension__ *p == n + __extension__ *p; } // expect-warning: self-comparison
int b8(int n, _Complex int z) { return (n + (int)__imag__ z) == (n + (int)__imag__ z); } // expect-warning: self-comparison
int main(void) { return 0; }
```

| | self-comparison warnings |
|---|---|
| expected (expect comments; gcc warns on lines 2-6) | lines 2, 3, 4, 5, 6 |
| tcc -O0 (judge verdict `o0`), every level (front end) | lines 2 and 4 only |

Also silent in tcc: `n + __extension__ *p + 0 == n + __extension__ *p + 0`, `(n + __real__ z) == (n + __real__ z)`.

## Root cause
Pass: none (front end, -Wtautological-compare operand check).
Not located. Either a test of check_same_operands (infix.c:409: `re.effects != ls->effects`, the span lengths, or
`tokfp_span(ls, le) != tokfp_span(rs, &re)`) or an exclusion of fe_check_same_operands
(source/frontend/gen/op/op.c:383-388, e.g. `volatile_access` or the operand's `r`) stops the warning; which one, and why
only for these keywords after a binary operator, was not shown (no debug build was used). Inference: a token around
the keyword is hashed (`tokfp_add`, tccpp.c:8469/8493) or counted differently on the two sides. Not caused by
tokfp_add's value hashing: the two operands are token-identical.
Missing condition: identical operands must give identical spans whatever prefix keyword they contain.

## Regression lock
none

## Likely fix
Find which test (check_same_operands or fe_check_same_operands) fails for `n + __extension__ *p == n + __extension__ *p` (print
`ls/le/rs/re` n, h, effects) and make the operand start/end records skip the same tokens on both sides.

**Fix complexity:** M
