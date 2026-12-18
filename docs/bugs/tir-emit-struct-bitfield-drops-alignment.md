# `tir_emit_struct` drops struct `aligned(N)` and member padding on structs with bitfields

**Status:** open · **Severity:** correctness (debug tool: the saved IR file does not compile) · **Found:** 2026-12-16 (group review of `source/ir/tir.c`) · **Reported by:** Antigravity, 2026-12-16

## Summary
`tir_struct_natural` returns `-1` as soon as it encounters any bitfield member, before checking `s->r` (`__attribute__((aligned(N)))`) or the offsets of non-bitfield members. In `tir_emit_struct`, the `natural < 0` path emits `#pragma pack(s->r)` only when `s->r < maxa` and `__attribute__((packed))` only when `s->a.packed`, dropping larger `aligned(N)` attributes on the struct and member alignments/padding on non-bitfield members. The resulting struct has the wrong size and fails `_Static_assert`.

## Reproducer
`out/b_bf_aligned.c` (`// judge: tir`):
```c
// judge: tir
#include <stdio.h>

struct __attribute__((aligned(16))) AlignedBf {
  unsigned a : 3;
  unsigned b : 5;
};

__attribute__((noinline)) int f(struct AlignedBf s)
{
  return (int)s.a + (int)s.b + (int)sizeof(struct AlignedBf);
}

int main(void)
{
  struct AlignedBf s = { 1, 2 };
  printf("%d\n", f(s));
  return 0;
}
```
Also `out/b_bf_member_aligned.c` (`struct BfMemberAlign { char c; int a : 3; int b __attribute__((aligned(8))); };`).
Saved `f.c` omits `__attribute__((aligned(16)))`, failing `_Static_assert(sizeof(struct AlignedBf) == 16)`.
- `-O0`, `-O1`, `-O2`, `-Os`: `judge` verdict `hit` (`rejected`: `f.c:8: error: tir: struct AlignedBf has another layout`).

## Root cause
Pass: none (the IR writer). `source/ir/tir.c`: `tir_struct_natural` (line 550) returns `-1` immediately on the first bitfield, and `tir_emit_struct` (lines 599-618, 636-659) only emits `aligned(s->r)` when `natural == 0` and never emits `aligned` or padding for non-bitfield members when `natural < 0`.
Missing condition: when `natural < 0`, struct alignment `s->r > maxa` and non-bitfield member offsets/padding must be preserved on the emitted struct.

## Regression lock
none

## Likely fix
In `tir_emit_struct`, emit `__attribute__((aligned(s->r)))` in the `natural < 0` closing brace whenever `s->r > maxa` (or always when `s->r > 1`), and insert `char __tir_padN[...]` before non-bitfield members whose offset `m->c` exceeds the natural bitfield/member cursor (or before trailing padding if `s->c` exceeds it).

**Fix complexity:** M
