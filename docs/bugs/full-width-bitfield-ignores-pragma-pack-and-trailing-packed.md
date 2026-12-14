# A full-width bit-field loses its bit-field flag under `#pragma pack` or a packed attribute after `}`, so it is byte-aligned

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `struct_layout`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`struct_member` (source/frontend/gen/decl/struct.c:1076) turns a bit-field whose width equals its type's
(`char b:8`, `int b:32`) into a plain member unless `sb->ad->a.packed` or the member's own packed attribute is
already set. `#pragma pack(1)` is not tested, and a `__attribute__((packed))` written after the closing `}` is
not parsed yet. The member then starts at the next byte instead of the next bit, so every later bit-field moves and
the record is one byte larger than GCC's.

## Reproducer
```c
#include <stdio.h>
#pragma pack(push,1)
struct A { int a:4; char b:8; int c:4; };
struct A7 { int a:4; char b:7; int c:4; };
#pragma pack(pop)
struct B { int a:4; int b:32; int c:4; } __attribute__((packed));
struct __attribute__((packed)) B2 { int a:4; int b:32; int c:4; };
int main(void){ printf("%u %u %u %u\n",(unsigned)sizeof(struct A),(unsigned)sizeof(struct A7),
  (unsigned)sizeof(struct B),(unsigned)sizeof(struct B2)); return 0; }
```

| | output |
|---|---|
| gcc (host) | `2 2 5 5` |
| tcc -O0, -O1, -O2, -Os | `3 2 6 5` |

`A7` (width 7, not full) and `B2` (packed known before the members) are right: only the full-width fields with the
packing not yet visible are wrong. The pack's out/i.c stores through the fields and prints the bytes (hosts `aff5`,
`8f674523f1`; tcc at every level `0f5a0f`, `0f785634120f`); judge verdict `o0`. arm-none-eabi-gcc (cortex-m33)
gives sizes 2 and 5 (static asserts).

## Root cause
Pass: none (front end, member parsing).
- source/frontend/gen/decl/struct.c:1076: `else if (bit_size == bsize && !sb->ad->a.packed && !ad1->a.packed)` drops
  `VT_BITFIELD`; `struct_layout` then places the member as a non-bit-field (struct.c:261-270, byte-rounded).
- Missing condition: the drop is only layout-neutral when the record is not packed; pragma pack and a trailing packed
  attribute are invisible at this point.

## Regression lock
none

## Likely fix
Keep `VT_BITFIELD` for a full-width field also when a pragma pack is active, and for the trailing attribute either
always keep it in pcc mode (inference: an unpacked full-width field is placed in its aligned container anyway, the same
offset as a plain member) or redo the decision in `struct_layout` once `ad->a.packed` is final.

**Fix complexity:** M
