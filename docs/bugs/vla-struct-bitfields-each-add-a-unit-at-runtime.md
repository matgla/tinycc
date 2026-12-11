# In a struct with a VLA member, every bit-field adds a whole storage unit to the runtime offsets and sizeof

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (verification of the Sonnet review of `vpush_vla_struct_offset`) · **Reported by:** claude-opus-5-5 (program and verification)

## Summary
For a struct with a VLA member (GNU extension), `sizeof` and the address of a member that comes after a VLA member
are computed at run time by `vpush_vla_struct_offset`. That walk adds `type_size` of every field, bit-fields
included, so `unsigned char a:4, b:4` counts as two bytes and `int a:3, b:5, c:7` as twelve, although the bit-fields
share one unit (the static layout, `struct_layout`, packs them: the VLA member's own offset `s.v` is right). The
members after the VLA and `sizeof` are then too far out, and disagree with the static offset of the VLA member.

## Reproducer
`out/vbf1.c` (stated output from gcc, `// expect:` lines; clang rejects VLA members):
```c
#include <stdio.h>
__attribute__((noinline)) void f(int n)
{
  struct S { unsigned char a : 4, b : 4; char v[n]; char c; } s;
  printf("%d %d %d\n", (int)sizeof(s), (int)((char *)s.v - (char *)&s), (int)((char *)&s.c - (char *)&s));
}
__attribute__((noinline)) void g(int n)
{
  struct T { int a : 3, b : 5, c : 7; char v[n]; char d; } t;
  printf("%d %d %d\n", (int)sizeof(t), (int)((char *)t.v - (char *)&t), (int)((char *)&t.d - (char *)&t));
}
int main(void) { f(5); g(5); return 0; }
```

| | output |
|---|---|
| gcc x86_64 -O0 (host), arm-none-eabi-gcc -O2 (asm read: `g` gives size `(n+6)&~3`, `d` at `n+2`) | `7 1 6` / `8 2 7` |
| tcc -O0, -O1, -O2, -Os (QEMU, `tcc_run`; judge verdict `o0`) | `8 1 7` / `20 2 17` |

`out/p3.c` (judge `o0`) shows the same on its first line (`1 7 8` for `1 6 7`); its other lines (int, double,
aligned char and short[n][m] members, no bit-fields) match gcc.

## Root cause
Pass: none (front end, runtime struct layout).
source/frontend/gen/type/size.c:214-218 (`vpush_vla_struct_offset`, non-VLA field): `f_size = type_size(&f->type,
&f_align)` is added for each field (lines 238-239), with no regard to bit-fields sharing a storage unit; `f->c` and
the bit position that `struct_layout` (source/frontend/gen/decl/struct.c) computed are never read. With `a:4, b:4`
the walk gives 1 + 1 and then the 5-byte VLA: `c` at 7, `sizeof` 8 (shown by the outputs above).
Missing condition: consecutive bit-fields that share a storage unit must add that unit once (or the walk must take
the static offsets of the fields before the first VLA member from `f->c`).

## Regression lock
none

## Likely fix
In `vpush_vla_struct_offset`, until the first VLA member use the static layout (`f->c` + its size, or the struct's
fixed offset of the VLA member); after a VLA member, add a run of bit-fields as one unit sized as `struct_layout`
packs it (start a new unit only where `struct_layout` does).

**Fix complexity:** M
