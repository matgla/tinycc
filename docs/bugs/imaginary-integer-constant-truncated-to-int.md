# GNU imaginary integer constants (`5000000000LLi`, `0xffffffffUi`) are always `_Complex int`

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `parse_number`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
An integer constant with the `i`/`j` suffix gets type `_Complex int` and its value is cut to 32 bits, whatever its
value and its `l`/`ll`/`u` suffixes. GCC gives `5000000000LLi` type `_Complex long long` (16 bytes, imaginary part
5000000000) and `0xffffffffUi` type `_Complex unsigned int`.

## Reproducer
```c
#include <stdio.h>
int main(void)
{
  printf("%d\n", (int)sizeof(5000000000LLi));
  printf("%lld\n", (long long)__imag__ 5000000000LLi);
  printf("%d\n", __imag__ 0xffffffffUi > 0);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `16` / `5000000000` / `1` |
| tcc -O0, -O1, -O2, -Os | `8` / `705032704` / `0` |

## Root cause
Pass: none (front end).
source/frontend/tccpp.c:6472-6480 (`parse_number`) replaces the integer token kind chosen from the value and suffixes
by a single `TOK_CINT_I`; source/frontend/gen/expr/primary.c:78-89 builds `VT_INT | VT_COMPLEX` with
`(uint32_t)tokc.i << 32`. The token string also stores `TOK_CINT_I` in one 32-bit word (tccpp.c:2774, the TOK_CINT
group).
Missing condition: the imaginary constant has the complex type of the integer constant's own type (int, unsigned,
long long, ...).

## Regression lock
none

## Likely fix
Keep the integer token kind and an "imaginary" flag (or one TOK_C*_I per kind, with 64-bit token storage for the long
long ones), and in primary.c build the matching complex type; `_Complex long long` needs the 16-byte materialisation
gen_cast already uses.

**Fix complexity:** M
