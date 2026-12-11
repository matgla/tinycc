# A yasc constexpr spelled `e+1` (a name ending in e/E/p/P, then +/- and a digit) is not parenthesized: its uses get the wrong precedence

**Status:** open · **Severity:** correctness (miscompile, front end) · **Found:** 2026-12-08 (Sonnet review of `yasc_one_operand`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A constexpr's macro is built from its source spelling and wrapped in parentheses unless `yasc_one_operand` says the
text is one operand. Its pp-number test accepts a `+`/`-` after any `e`, `E`, `p` or `P` followed by a digit, looking
only at the previous character, so the name `e` in `e+1` is read as the exponent of a pp-number such as `1e+1`. The
whole text counts as one operand, no parentheses are added, and `k * X` expands to `k * e+1`.

## Reproducer
```c
#pragma yasc
#include <stdio.h>
constexpr int e = 2;
constexpr int X = e+1;
__attribute__((noinline)) int f(int k) { return k * X; }
int main(void)
{
  printf("%d\n", f(2));
  return 0;
}
// expect: 6
```

| | output |
|---|---|
| stated (`X` is 3, 2 * 3) | `6` |
| tcc -O0, -O1, -O2, -Os | `5` |

Judge verdict `o0` (pack program out/p1.c); every level re-run on QEMU with `tcc_run`. Controls at -O0: the same
program with the name `a` (`X = a+1`) prints `6`, and `X = e + 1` (blanks) prints `6`: only a name ending in e/E/p/P
directly followed by the sign and a digit is affected. (`0xe+1` is rejected by tcc as an invalid pp-number, as in C.)

## Root cause
Pass: none (front end, yasc constexpr macro spelling).
- source/frontend/gen/decl/decl.c:59-62 (`yasc_one_operand`, the test at 60): the final loop accepts
  `(*p == '+' || *p == '-') && strchr("eEpP", p[-1]) && isnum(p[1])` whatever began the token, so `e+1` returns 1.
- decl.c:66-68 (`yasc_operand_text`): `paren = !yasc_one_operand(...)` is 0, the copy gets no parentheses.
- decl.c:938 (`yasc_const_decl`, the int-spelling path guarded by `yasc_int_spelling_ok` at 936) defines the macro from
  that text (`yasc_const_define_c`). (Mechanism read from the source; the output and the controls above show it.)

Missing condition: a sign after e/E/p/P belongs to one token only inside a pp-number, i.e. when the token began with a
digit or with `.` and a digit, not with a name.

## Regression lock
none

## Likely fix
In the final loop of `yasc_one_operand`, remember whether the current token started with a digit (or `.digit`) and
accept the exponent sign only then (a name followed by `+`/`-` makes the text not one operand).

**Fix complexity:** S
