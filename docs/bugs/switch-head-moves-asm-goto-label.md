# switch_head takes the label in front of a `switch` along with the jump it moves (`asm goto`)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (second reading of the card of `tcc_ir_ssa_opt_local_addr_cse`) · **Reported by:** claude-opus-5-5

## Summary

An `asm goto` to a label directly in front of a `switch` enters the first case body instead of the dispatch. Wrong code at -O1, -O2 and
-Os. The same mechanism as [licm](licm-hoist-moves-label.md): a label is found by the `orig_index` of its instruction, and the
instruction moves.

## Reproducer

```c
#include <stdio.h>
int g,h,cnt;
__attribute__((noinline)) int f(int x)
{
  g = 1;
  __asm__ goto("cmp %0, #7\n\tbeq.w %l[L]" : : "r"(x) : "cc" : L);
  g = 10;
  h = 20;
L:
  switch (x) {
  case 0: g += 100; h = g; break;
  case 1: g += 200; h = g; break;
  case 7: g += 300; h = g; break;
  case 900: g += 400; h = g; break;
  }
  return g + h;
}
int main(void)
{
  int a = f(0); int b = f(1); int c = f(7); int d = f(5);
  printf("%d %d %d %d\n", a, b, c, d);
  return 0;
}
```

`220 420 602 30` at -O0, **`220 420 202 30`** at -O1, -O2 and -Os. Right with `TCC_DISABLE_PASS=switch_head` at all three levels.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. The asm is ARM, so the host check is the same program with
`if (x == 7) goto L;` in place of the asm: clang with `-fsanitize=undefined,address` is silent and prints the -O0 result.

## Root cause

The value of the switch is a parameter, so no instruction stands between `L` and the `JUMP` to the dispatch: that JUMP, at `b`, is the
label's anchor. `source/opt/flat/cfg/switch_head.c`, `tcc_ir_opt_switch_head`, moves it behind the dispatch (`head`, 168-182) as a NOP, or as the jump to E.
Line 166 maps only the fallback index (`label_pos` word 1). `source/ir/frame.c`, `label_resolve` (327), looks for the anchor's
`orig_index` first and finds it behind the dispatch. After the pass, at -O2:

```
0006: CMP P0,#0             L belongs here
...
0014: JMP to 37
0015: NOP                   L is here
0016: T1 <-- GlobalSym(2233)***DEREF*** ADD #100        case 0
```

`sh_shape_ok` (84) refuses a JUMP, a JUMPIF (105) and a switch table (117) that reach `b`. It does not ask for labels.

Missing condition: **no label that an `asm goto` names is anchored at `b`**, or the label moves to the dispatch.
A function that takes a label's address is refused at line 126, so `goto *p` is not affected.

The flag is lost as well: 176 and 188-194 clear `is_jump_target` at `b` and look only at jumps. `tcc_ir_asm_mark_targets` alone does not
repair this, because it resolves the label to the wrong instruction.

## Regression lock

None. `tests/ir_tests/bug_asm_goto_label_hoisted_def.c` mentions switch_head but does not have this shape.

## Likely fix

Before the permutation, anchor every label that resolves to `b` to the dispatch's first instruction (`label_pos` word 1 = d, which line 166 then
maps, word 2 = its `orig_index`), and call `tcc_ir_asm_mark_targets` after the permutation. Built in a copy of the tree: the program above is right at -O0, -O1,
-O2 and -Os. No test suite was run. The alternative is to refuse in `sh_shape_ok` when `tcc_ir_asm_goto_target` gives `b`; not tried.
The licm report wants a helper of the same kind.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: In tcc_ir_opt_switch_head (opt/flat/cfg/switch_head.c) re-anchor every label resolving to b to the dispatch's first instruction before the permutation and call tcc_ir_asm_mark_targets after it.)
