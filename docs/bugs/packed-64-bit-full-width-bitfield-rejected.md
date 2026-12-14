# A full-width 64-bit bit-field in a packed struct is rejected ("field width 64 not implemented")

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `struct_member`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`unsigned long long x : 64;` in a struct whose `packed` attribute is known before the members (or with `packed` on the
member) stops compilation with `field width 64 not implemented`, then cascades into `too many initializers` and
`field not found: x`. GCC (host and arm-none-eabi, cortex-m33) and Clang accept it. The same field without packing, or
under `#pragma pack(1)` (which `struct_member` does not see), compiles.

## Reproducer
`out/packed64.c` (judge: error):
```c
#include <stdio.h>
struct __attribute__((packed)) S { char c; unsigned long long x : 64; };
int main(void){
  struct S s = {1, 5};
  printf("%d\n", (int)sizeof s);
  printf("%llu\n", (unsigned long long)s.x);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang | `9 5` |
| arm-none-eabi-gcc -mcpu=cortex-m33 | compiles |
| tcc (every level) | `packed64.c:2: error: field width 64 not implemented` |

## Root cause
Pass: none (front end, member parsing). source/frontend/gen/decl/struct.c, `struct_member`: a full-width field
(`bit_size == bsize`) stays a plain member only when the record and the member are not packed (line 1076). Under
`packed` it reaches line 1081, which refuses width 64 because the bit-field width is kept in 6 bits of the type word
(line 1087, `bit_size << (VT_STRUCT_SHIFT + 6)`), max 63.
Missing condition: a packed full-width 64-bit field needs a representation (or a plain-member placement at the right
bit offset) instead of an error.

## Regression lock
none

## Likely fix
For `bit_size == 64` under packing, keep the field a plain 64-bit member with alignment 1 when the preceding bit
offset is byte-aligned (the common case, as here), and teach `struct_layout` to place it at a non-byte bit offset
otherwise (or widen the width encoding).

**Fix complexity:** M
