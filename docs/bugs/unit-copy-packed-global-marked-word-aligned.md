# ir_emit_struct_unit_copy marks the word chunks of a packed global as 4-byte aligned, and they are stored with STRD

**Status:** open · **Severity:** correctness (runtime fault: unaligned STRD, -O1/-O2/-Os) · **Found:** 2026-12-08 (Sonnet review of `ir_emit_struct_unit_copy`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The unit copy handles only structs with alignment below 4 (vstore.c, `(align & 3)`), so a global side may sit at any
address. It types a 4-byte chunk `int` and sets `underaligned` only from the side's mark or `p & 3`
(struct_copy.c:227 and :242). Chunks at offsets 0, 4, 8, 12 therefore get `IROP_AUX_ALIGN4_OK`. `symaddr_cse` rebases the
stores onto a hoisted address, carrying that mark, and codegen pairs two of them into `STRD`.

## Reproducer
`out/e1.c` (judge `hit`; `out/d2.c` is the same with `&g + 1`):

```c
#include <stdio.h>
struct __attribute__((packed)) S { unsigned int a; unsigned int b; unsigned int c; unsigned int d:7; unsigned int e:25; };
char pad = 1;
struct S g[2] = { { 1, 1, 1, 1, 1 }, { 5, 6, 7, 8, 9 } };
int seen;
__attribute__((noinline)) void touch(struct S *p)
{
  seen += p->a;
}
__attribute__((noinline)) void k(unsigned x, unsigned y, unsigned z)
{
  struct S l = { x, y, z, 1, 2 };
  touch(&g[1]);
  touch(&g[1]);
  touch(&g[1]);
  g[0] = l;
}
int main(void)
{
  k(7, 8, 9);
  printf("%u %u %u %u\n", g[0].a, g[0].b, g[0].c, g[0].e);
  printf("%d %d\n", seen, pad);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan), tcc -O0 | `7 8 9 2` / `15 1` |
| tcc -O1, -O2, -Os | no output: HardFault, CFSR=0x01000000 (UNALIGNED usage fault) |
| tcc -O1, -O2, -Os, `TCC_DISABLE_PASS=symaddr_cse` | `7 8 9 2` / `15 1` |

Code of `k` in `out/d2.c` at -O1/-O2/-Os, with `g` at `.data+1`: `strd r5, r6, [r4, #-16]` (out/e1.c at -O1: the same
`strd r5, r6, [r4, #-16]` after `adds r4, #16` on the address of `g`). An unaligned STRD is a
UsageFault whatever UNALIGN_TRP says. `out/d2.c` is `same` with `TCC_DISABLE_PASS=symaddr_cse`. The three `touch` calls
only make `symaddr_cse` hoist an address of `g`.

## Root cause
Pass: none at fault (the mark is the front end's); `symaddr_cse` only exposes it (disabling it hides the fault).
source/frontend/gen/store/struct_copy.c, `ir_emit_struct_unit_copy`, lines 227 and 242. The comment says "same
sticky-mark rule as small_copy_lval", but `small_copy_lval` (line 386) also tests `side_align < 4`.

Shown: the STRD, and that the fault goes with symaddr_cse disabled; out/d3.c (the same stores written member by
member, no unit copy) is right at every level. That the unit copy's chunk mark is what becomes `IROP_AUX_ALIGN4_OK` on
the rebased stores is read from the source (inference; the IR dump does not print the aux bits).

Missing condition: a chunk of a side whose type is aligned below 4 must be marked `underaligned`, whatever its offset.

## Regression lock
none

## Likely fix
Take the alignment of `stype` (`type_size(stype, &align)`) and set
`s.underaligned = src->underaligned || align < 4 || (p & 3)`, the same for `d`.

**Fix complexity:** S
