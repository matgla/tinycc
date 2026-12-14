# `constexpr _Float16` is handled as an integer constant

**Status:** open · **Severity:** correctness (wrong type, valid code rejected) · **Found:** 2026-12-08 (Sonnet review of `yasc_const_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
VT_HALF (and by reading VT_BF16) is not in the floating branch but is in the integer switch.

## Reproducer
out/half.c: expected `2`, tcc -O0 `4` (H is the int `3`).
```c
#pragma yasc
#include <stdio.h>
constexpr _Float16 H = 3;
int main(void) { printf("%d\n", (int)sizeof(H)); return 0; }
```
out/f16.c: `constexpr _Float16 G = 1.5f16;` is rejected: "'G' value 1069547520 does not fit its declared type".

| | output |
|---|---|
| expected | half.c `2`; f16.c accepted |
| tcc -O0 (front end: every level) | half.c `4`; f16.c rejected (`'G' value 1069547520 does not fit`, 1069547520 = 0x3fc00000, the float bits of 1.5) |

## Root cause
Pass: none (front end, yasc constexpr lowering).
source/frontend/gen/decl/decl.c: yasc_const_decl, line 776 omits VT_HALF/VT_BF16; lines 793-794 send them to the integer path.

Missing condition: every floating type must take the floating path.

## Regression lock
none

## Likely fix
Add both to line 776 (and check yasc_const_float_decl accepts them), or reject them.

**Fix complexity:** S
