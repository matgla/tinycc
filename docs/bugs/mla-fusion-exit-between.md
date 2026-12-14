# ir_gen_mla_fusion writes the ADD's destination before an `asm goto` or a non-local `goto` that skips the ADD

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-14 (Sonnet review of `ir_gen_mla_fusion`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`mla_fusion` (-O2, -Os) puts the MLA, and so the write of the ADD's destination, at the MUL. If control can leave the
code between the MUL and the ADD (an `asm goto` that branches, or a call of a nested function that does a non-local
`goto` into the parent), the ADD never runs in the source program, but the destination has already been overwritten.
The label then sees `a * b + c` instead of the old value.

This is not the case of mla-fusion-dest-read-between.md: nothing between the MUL and the ADD reads or writes the
destination. The read is at the branch target, outside the range. It is not mla-fusion-loop-join-between.md either:
there is no jump target between the two instructions.

## Reproducer

GNU C, the hosts cannot build it (ARM asm, nested function), so the output is stated.

`/home/mateusz/.cache/tinycc-review/fsec/sonnet55/gens_fusion__ir_gen_mla_fusion/out/a3.c`

```c
#include <stdio.h>
__attribute__((noinline)) int f(int a, int b, int c, int go) {
  int r = 1000;
  int t = a * b;
  asm goto("cmp %0, #0\n\tbne %l1" : : "r"(go) : "cc" : out);
  r = t + c;
out:
  return r;
}
int main(void) {
  printf("%d\n", f(3, 4, 5, 0));
  printf("%d\n", f(3, 4, 5, 1));
  return 0;
}
```

`/home/mateusz/.cache/tinycc-review/fsec/sonnet55/gens_fusion__ir_gen_mla_fusion/out/a8.c` is the same with a nested
function in place of the asm:

```c
  __label__ out;
  __attribute__((noinline)) void j(int g) { if (g) goto out; }
  int r = 1000;
  int t = a * b;
  j(go);
  r = t + c;
out:
  return r;
```

| level | output (a3.c and a8.c) |
|---|---|
| expected, tcc -O0, tcc -O1 | `17` `1000` |
| tcc -O2, tcc -Os | `17` `17` |

With `-fno-mla-fusion` (out/a3n.c, out/a8n.c carry it as `// flags:`) -O2 emits the separate `mul.w` and `adds` after the
`bne`, as -O1 does (checked in the disassembly of a3.c; `mla_fusion` is option-gated, not a TCC_DISABLE_PASS name).

IR of a8.c before (`compact_nops_pre_jthread`) and after (`compact_nops_pre_slfwd`):

```
0003: V1 <-- #1000 [ASSIGN]        0003: V1 <-- #1000 [ASSIGN]
0004: V2 <-- P0 MUL P1             0004: V1 <-- P0 MLA P1 + P2
0005: PARAM0[call_0] P3            0005: PARAM0[call_0] P3
0007: CALL j                       0007: CALL j
0008: V1 <-- V2 ADD P2
0009: T1 <-- V1 [LOAD]             0008: T1 <-- V1 [LOAD]
```

## Root cause

Pass: mla_fusion. `source/opt/flat/fusion/gens_fusion.c: ir_gen_mla_fusion`, line 289
`ir_xform_same_block(ir, mul_idx, i)`. In `source/opt/util/xform.c: ir_xform_same_block` the hazards `IR_HZ_ASM` and
`IR_HZ_NONLOCAL` are removed from the mask (`IR_LEGACY_GAP_HZ`), and `IR_HZ_CALL` is listed as not being control flow.
So an asm goto between the two instructions is accepted, and so is a call that does not return to the next instruction.
Nothing later in the generator looks at the instructions in the range unless the accumulator is a memory read.

Missing condition: every execution of the MUL reaches the ADD (no instruction in `(mul_idx, i)` can leave other than
by falling through).

A call of `longjmp` in the range is the same shape; one program (out/a9.c) did not show a difference.

## Regression lock

none

## Likely fix

In `ir_gen_mla_fusion`, refuse when `(mul_idx, i)` holds an inline asm, or a call and `add_dest` can be observed after
a non-local exit (simplest: refuse on any call in a function with a nested function that does a non-local goto, or
with setjmp; simpler still: refuse on any call or asm in the range).

**Fix complexity:** S
