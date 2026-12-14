# `enum __attribute__((packed))` is ignored: the enum stays 4 bytes (GCC: 1)

**Status:** open · **Severity:** correctness (ABI / layout mismatch with GCC, every level) · **Found:** 2026-12-07 (Sonnet review of `parse_btype_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`packed` on an enum makes GCC (and clang) use the smallest integer type that holds all the enumerators. tcc parses
the attribute (attribute.c sets `ad->a.packed`) but the enum body always picks `int` (or a 64-bit type), so
`sizeof` and the layout of every struct holding such an enum differ from GCC-compiled code. No warning is given.
(`enum : signed char` works.)

## Reproducer
```c
#include <stdio.h>
enum __attribute__((packed)) E { A = 1, B = 2 };
struct S { enum E e; char c; };
int main(void) { printf("%d %d\n", (int)sizeof(enum E), (int)sizeof(struct S)); return 0; }
```

| | output |
|---|---|
| gcc, clang | `1 2` |
| tcc -O0, -O1, -O2, -Os | `4 8` |

Run on QEMU (mps2-an505, `tcc_run`). The pack's `out/pe.c` (judge verdict `o0`) shows `sizeof` 4 with the right
values.

## Root cause
Pass: none (front end).
- source/frontend/gen/decl/struct.c:1385-1394 (`struct_decl_enum_body`): the integral type is `VT_INT` unless a value
  needs 64 bits; the attributes written before the tag (`StructDef.ad`, parsed in `struct_decl_head`, 1183-1186)
  are not consulted.
Missing condition: with `packed`, the smallest of char / short / int that holds the range,
signed if any value is negative.

## Regression lock
none

## Likely fix
Pass `d->ad.a.packed` (and a packed attribute written after the closing brace) to `struct_decl_enum_body` and pick
VT_BYTE / VT_SHORT there, with VT_DEFSIGN set so a signed byte is not made unsigned by the plain-char rule.

**Fix complexity:** M
