# licm takes a label along with the instruction it hoists (`goto *p`, `asm goto`)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (card of `licm_move_jump_target_off_nop`) · **Reported by:** claude-opus-5-5

## Summary

A label whose address is taken, or that an `asm goto` names, is found by the `orig_index` of its instruction. The hoisted copy carries
that index to the preheader, so the label goes there too. A jump to a label in the body of a loop then restarts the loop:
the program never ends. Wrong code at -O1, -O2 and -Os.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(int a, int b, int n, int c)
{
  static void *const tab[] = { &&A, &&L };
  int s = 0, i = 0, t;
  do {
    i++;
    goto *tab[c];
  A:
    s += 1000;
  L:
    t = a * b;
    s += t; s ^= t + i;
  } while (i < n);
  return s;
}
int main(void) { printf("%d %d\n", f(3, 5, 4, 1), f(3, 5, 4, 0)); return 0; }
```

`120 4056` at -O0 and in clang, **never ends** at -O1, -O2 and -Os. The same with `asm goto("b %l0" : : : : L);` in place of the
computed goto (and without `A`, `tab` and `c`): `120` expected, never ends.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. clang with `-fsanitize=undefined,address` is silent.
Right with `TCC_DISABLE_PASS=ssa:licm`, which also switches off `ra:licm`, the second run of the same code: there an `asm goto`
whose loop ssa:licm left alone breaks (`TCC_DISABLE_PASS=ra:licm` repairs that one). The IR interpreter supports neither jump.

## Root cause

```
0002: V2 <-- P0 MUL P1      hoisted, with the orig_index of L
0003: T0 <-- V1 [ASSIGN]    header
...
0006: IJMP T5
0007: V0 <-- V0 ADD #1000
0008: NOP                   L belongs here; same orig_index
```

`source/ir/frame.c`, `label_resolve`, takes the first instruction with the anchor's `orig_index`. `source/opt/flat/loop/licm.c` copies
the index to the clone (3034; the same at 2095 in the field pointer hoist and at 3103 for a split MLA) for the backend's side
tables, and the original stays behind as a NOP.

Missing condition: **the hoisted instruction is nobody's anchor**.

## Regression lock

None.

## Likely fix

When an instruction is moved away, its label stays: give the NOP a fresh `orig_index` and every label record anchored to the old one
the new one (`label_pos` words 1 and 2), in a helper next to `tcc_ir_keep_label_ahead`. The split MLA: the same for the ADD that stays,
together with `tcc_ir_copy_orig_annotations` where it needs them. Look for other passes that carry `orig_index` in a move
(`write_instr_at_nop`'s comment names loop_rotate).

**Fix complexity:** M (estimate by GLM-5.4 from the report and the code it names: A helper next to tcc_ir_keep_label_ahead that re-anchors label_pos to the NOP left behind, applied at three licm.c sites (3034, 2095, 3103) and to tcc_ir_copy_orig_annotations for the split MLA, with other orig_index-moving passes to audit.)
