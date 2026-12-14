# ssa:loop_unroll_midexit unrolls a loop that an `asm goto` enters at its header

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (card of `mx_unroll`) · **Reported by:** Claude Sonnet 5.5 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

`mx_unroll` makes sure nothing enters `[start..end]` but the fall-through into the header. It looks at `JUMP` and `JUMPIF`
(loop at 1122-1130) and at switch tables (1131-1139). An `INLINE_ASM` with `asm goto` labels is also a branch: its target list
(`tcc_ir_asm_goto_target`) is not examined. When the label is the loop header, the entry counter value taken from the code
above the loop (`i = 0`) is not the only one: the asm path arrives with another. The loop is unrolled for the trips of the first.

(For a label inside the loop the CFG's dominance test in `mx_try_candidate` refuses; for `goto *p` at the header
`lcs_mark_headers` refuses. The header of an `asm goto` is not covered: `tcc_ir_cfg_loop_has_label_block` knows IJUMP labels only.)

Wrong code at -O2 and -Os. The program: `/home/mateusz/.cache/tinycc-review/son55/loop_unroll__mx_unroll/`h4.c`.

## Reproducer

```c
#include <stdio.h>
#define NI __attribute__((noinline))
NI int f(int c)
{
  int i, s = 0;
  if (c) {
    i = -3;
#ifdef __TINYC__
    asm goto("b %l0" : : : : H);
#else
    asm goto("jmp %l0" : : : : H);
#endif
  }
  i = 0;
H:
  for (;;) {
    s += 1;
    i++;
    if (i == 4) break;
    s ^= 2;
  }
  return s;
}
int main(void)
{
  printf("%d %d\n", f(0), f(1));
  return 0;
}
```

| level | output |
|---|---|
| clang (ASan+UBSan, -O2), gcc -O2, tcc -O0, tcc -O1 | `6 11` |
| tcc -O2, tcc -Os | **`6 4`** |

After the pass `f` has four copies of the body after `0005: V0 <-- #0 [ASSIGN]`, the INLINE_ASM (`0004: VReg? <-- #0`) jumps to the
first copy with `V0 = -3`, which needs 7.

## Root cause

`source/opt/ssa/loop/loop_unroll.c`, `mx_unroll` 1122-1130: only `TCCIR_OP_JUMP` and `TCCIR_OP_JUMPIF` outside `[start..end]` that
target the range make it return 0.

Missing condition: **no `asm goto` outside the loop names a label in `[start..end]`** (the header above all).

## Regression lock

None.

## Likely fix

In the same loop over `0..next_instruction_index`, for every `TCCIR_OP_INLINE_ASM` outside the range, walk
`tcc_ir_asm_goto_target(ir, q, k)` and return 0 when a target lies in `[start..end]` (as `tcc_ir_cfg_build` does at cfg.c:241-244).

**Fix complexity:** S
