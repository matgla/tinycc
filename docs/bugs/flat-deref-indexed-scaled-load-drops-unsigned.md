# flat deref_indexed_fusion drops `unsigned` on the scaled-index form: `gh[i]` of `unsigned short` loads with LDRSH

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of codegen.c:try_demote_scratch_conflict; the program does not reach that function) · **Reported by:** Claude Sonnet 5.5 (medium, found), Claude Opus 5.5 (judged; also wrong in the 2026-12-03 tree)

## Summary

An operand `*(base + (i << 1))` of type `unsigned short` that is read inside an
instruction other than LOAD (a call argument, here) is folded into
`LOAD_INDEXED base, i, scale 1`. The new destination operand does not carry
`is_unsigned`, so the backend emits `ldrsh` and every element above 32767
comes out negative. Same fold with a constant displacement keeps the flag.

## Reproducer

`-O1`, `-O2`, `-Os` wrong; `-O0` and the hosts right. Judged `hit` (2026-12-04); the IR interpreter does not name a pass.

```c
#include <stdio.h>
unsigned short gh[4] = {60000, 1, 40000, 3};
int main(void){ int i; for(i=0;i<4;i++) printf("%d ", gh[i]); printf("\n"); return 0;}
```

The same in a noinline function with the element as a call argument (judged `hit` too).

| level | output |
|-------|--------|
| host clang/gcc, tcc -O0 | `60000 1 40000 3` |
| tcc -O1, -O2, -Os | `-5536 1 -25536 3` |

With `-fno-indexed-memory` the
loop uses `ldrh`; at -O1 the unfixed code has `ldrsh.w r1, [r5, r4, lsl #1]`.
A volatile array gives the same fold.

## Root cause

source/opt/flat/fusion/gens_fusion.c: `ir_gen_deref_indexed_fusion`, line 766-767:

```c
IROperand loaded_op = irop_make_vreg(loaded_vr, deref_op.btype ? deref_op.btype : IROP_BTYPE_INT32);
if (shl_idx < 0)
  loaded_op.is_unsigned = deref_op.is_unsigned;
```

Missing condition: `is_unsigned` of the dereferenced operand is copied only for the constant-displacement form (`shl_idx < 0`), so the scaled-index form (`shl_idx >= 0`, scale 1 = 16-bit element) loads a zero-extended type as signed.

## Regression lock

none

## Likely fix

Copy `deref_op.is_unsigned` unconditionally (the SSA twin, ssa/memory/deref_indexed.c:200, does
`dest.is_unsigned = deref.is_unsigned;` for both forms), or find out why the scaled form was excluded.

**Fix complexity:** S
