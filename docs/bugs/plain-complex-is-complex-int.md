# A plain `_Complex` is `_Complex int`; GCC and Clang make it `_Complex double`

**Status:** open · **Severity:** correctness (miscompile, GNU extension) · **Found:** 2026-12-13 (Sonnet review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
With no other type specifier, `_Complex` / `__complex__` means `_Complex double` in GCC and Clang. tcc keeps the
default `int`, so the size is 8 instead of 16 and the fraction of an initializer is lost, with no diagnostic.

## Reproducer
`out/plain_complex.c`:
```c
#include <stdio.h>
static __attribute__((noinline)) void f(double v)
{
  _Complex x = v;
  __complex__ y = v / 2;
  printf("%d %d\n", (int)sizeof x, (int)sizeof y);
  printf("%d %d\n", (int)(__real__ x * 4), (int)(__real__ y * 4));
}
int main(void) { f(2.75); return 0; }
```
| | output |
|---|---|
| gcc, clang | `16 16` / `11 5` |
| tcc -O0, -O1, -O2, -Os (judge verdict `o0`) | `8 8` / `8 4` |

## Root cause
Pass: none (front end). source/frontend/gen/decl/btype.c, `parse_btype_body`: `TOK_COMPLEX` (lines 295-304) only
ORs `VT_COMPLEX` into the default `t = VT_INT` (line 185); `the_end` never looks whether a base type was written.
Missing condition: `VT_COMPLEX` with no `char`/`short`/`int`/`long`/`signed`/`unsigned`/floating specifier means double.

## Regression lock
none

## Likely fix
At `the_end`: if `(t & VT_COMPLEX) && bt == -1 && st == -1 && !(t & VT_DEFSIGN)`, set the basic type to `VT_DOUBLE`.
Check the yasc word alias (`alias complex = _Complex;`) afterwards.

**Fix complexity:** S
