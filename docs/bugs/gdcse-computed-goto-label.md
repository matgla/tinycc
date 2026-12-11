# global_deref_cse materialises a global read in front of a label that only `goto *p` reaches

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review) · **Reported by:** MiniMax-M4

## Summary

`gdcse_apply` inserts `Tv <- <read>` before the first use of a global lvalue operand that is read twice in one region, and
`gsym_cse_insert_before` repoints every branch that targeted the first use past the new instruction. The pass therefore
declines when the first use is a jump target — but `is_jump_target` is not set on a label whose address is taken and that no
`goto` names, so the pass does not see that a computed jump lands there. The load is skipped on that path and `Tv` is read
without a definition. The same missing flag lets the scan's region span such a label, so a use after the label reads `Tv`
that a path entering at the label never wrote.

## Reproducer

`~/.cache/tinycc-review/m4b/gdcse_apply/out/t1.c` — the label is the first use:

```c
#include <stdio.h>
#define NI __attribute__((noinline))
int g;
NI int f(int x, int sel)
{
  static void *tab[1] = {&&L0};
  int r;
  if (sel) goto *tab[0];
  r = x;
  goto out;
L0:
  r = (g >> 3) + (g & 7) + x;
  goto out;
out:
  return r;
}
int main(void)
{
  g = 0x5a;
  printf("%d\n", f(1, 1));
  printf("%d\n", f(1, 0));
  g = 0x7f;
  printf("%d\n", f(2, 1));
  printf("%d\n", f(2, 0));
  return 0;
}
```

clang with ASan and UBSan, clang -O2, gcc -O2 and tcc -O0 print `14\n1\n24\n2\n`; tcc -O1, -O2 and -Os print
`33554484\n1\n33554485\n2\n`. With `TCC_DISABLE_PASS=global_deref_cse` -O1 prints `14\n1\n24\n2\n`.

IR the pass sees, and what it leaves (`Tv` is the new temp):

```
0005: JMP to 12
0006: T0 <-- GlobalSym(g)***DEREF*** SAR #3      <- the label L0 is here
0007: T1 <-- GlobalSym(g)***DEREF*** AND #7
```

```
0006: Tv <-- GlobalSym(g)***DEREF*** [ASSIGN]    <- never reached by the computed jump
0007: T0 <-- Tv SAR #3                          <- L0 resolves here (frame.c:327-336, by orig_index)
0008: T1 <-- Tv AND #7
```

`~/.cache/tinycc-review/m4b/gdcse_apply/out/t5.c` — the label is the second use, the first use is before it:

```c
NI int f(int x, int sel)
{
  static void *tab[1] = {&&L0};
  int a = 0, b, r;
  if (sel) goto *tab[0];
  x = x + 1;
  a = g & 7;
L0:
  b = g >> 3;
  r = a + b + x;
  return r;
}
```

hosts and tcc -O0 print `12\n15\n17\n25\n`; tcc -O1, -O2 and -Os print `1\n15\n2\n25\n`.

## Root cause

`source/opt/flat/memory/global_deref_cse.c`, `gdcse_apply` line 218 (the guard) and
`tcc_ir_opt_global_deref_cse` line 293 (the scan's region end). Both take `is_jump_target` for "reached only by falling
into it". A C label whose address is taken is recorded with `tcc_ir_label_note` (frontend/gen/stmt/block.c:1542-1543) but
gets the flag only when it is an asm-goto label (block.c:1546-1547) or when a `goto` backpatches to it
(ir/gen/jump.c:43-46); `compact_nops` re-derives the flags from JUMP and JUMPIF targets and switch tables only
(opt/flat/dce/compact_nops.c:181-205) and re-marks asm-goto targets (line 209). So a label that only `goto *p` reaches has
no flag at any point, the region spans it, and `gdcse_apply` inserts the load in front of it. The sibling pass
`deref_operand_cse` refuses the whole function when `IR_FN_IJUMP` is set (deref_operand_cse.c:359-361) and marks label
targets in an entry map (deref_operand_cse.c:192-221); `global_deref_cse` does neither.

Missing condition: an instruction that a computed jump can land on must end the region and must not be the first use of an
entry.

## Regression lock

None.

## Likely fix

Either refuse the function when `ir_opt_fn_features(ir) & IR_FN_IJUMP`, as `deref_operand_cse` does (one test, but it
gives up the optimisation for every function with a computed goto), or mark every label of `ir->label_pos[]` (through
`tcc_ir_label_insn`) as a region end in the scan and as an entry point in `gdcse_apply`, as
`docse_entry_map` does. Not verified (no compiler change or build made).

**Fix complexity:** M
