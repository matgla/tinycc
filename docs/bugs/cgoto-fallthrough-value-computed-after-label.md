# A value the fall-through path computes before an address-taken label is computed after the label

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-05 (local review pipeline, review of `gdcse_apply`) · **Reported by:** qwen4-35b-a3b (program), qwen3.8-flash-next (analysis), claude-opus-5-5 (reduction, cause)

## Summary
`a = 0; if (x) goto *&&skip; a = g + 1; skip: return a + (g & 0xff);`. At -O1, -O2 and -Os the instruction that makes
`a = g + 1` lands after the label `skip`. The path that comes in by `goto *` runs it too, so it returns `g + 1 + 52`
instead of `52`. No `TCC_DISABLE_PASS` name changes it: with all 187 names off at once -O1 is still wrong. tcc -O0 is
right.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int f(int x, int g)
{
    int a = 0;
    void *targets[2] = { &&first, &&skip };
    if (x)
        goto *targets[1];
first:
    a = g + 1;
skip:
    int b = g & 0xff;
    return a + b;
}
int main(void) { printf("%d %d\n", f(0, 0x1234), f(1, 0x1234)); return 0; }
```
gcc, clang (ASan, UBSan), tcc -O0: `4713 52`. tcc -O1, -O2, -Os: `4713 4713` (judge: hit; irexec cannot run the function,
IJUMP is unsupported).

`f` at -O1 (`arm-none-eabi-objdump -D -b binary -M force-thumb` of `.text`; `skip` = 0x13, the Thumb address of 0x12):
```
   2:  movs  r2, #0          a = 0
   4:  ldr.w r3, [r9]        &&skip  (R_ARM_THM_BF18 skip)
   a:  cbz   r0, 0x12
   c:  ldr r3, [sp]; mov ip, r3; bx ip     goto *targets[1]
  12:  uxtb  r0, r1          skip: b = g & 0xff
  14:  adds  r2, r1, #1      a = g + 1   <- after the label: the goto path runs it
  16:  adds  r0, r2, r0
```
At -O0 `first` and `skip` are at different addresses and the code is right. The reviewed program had `g` as a static
global that is never written: at -O1 the whole function folds to `movw r0, #4713` and `first` and `skip` get the same
address. That is the same bug: `a = g + 1` is still on both paths.

Found by the review of `gdcse_apply` (source/opt/flat/memory/global_deref_cse.c), but not caused by it:
`TCC_DISABLE_PASS=global_deref_cse` (also with `ra:`, `ssa:`, `flat:`) leaves the output wrong. It is not
[gdcse-computed-goto-label](gdcse-computed-goto-label.md), and not
[codegen-drops-reload-at-address-taken-label](codegen-drops-reload-at-address-taken-label.md) (that is an -O0 reload
left out; here nothing is reloaded, the add is put on the wrong side of the label).

## Root cause
Not established. At `skip`, `a` is a join of `0` (the `goto *` path) and `g + 1` (fall-through). The copy
`a <- g + 1` belongs on the fall-through edge, before the label. It ends up after the label, as if `skip` were reached
only by falling through. Where to check, in this order:
- out of SSA (phi elimination): where the copies for a phi are placed when the join block is a label reached by IJUMP.
  The edge from the IJUMP is not one of the block's predecessors.
- an ungated step that sinks or schedules an instruction past a label that `ir->label_pos` holds but `is_jump_target`
  does not mark.

Missing condition (hypothesis, not verified): **a label whose address is taken is a join point; nothing that belongs to
the path before it moves after it.**

## Regression lock
None.

## Likely fix
Not verified (no compiler change made). Find the step that puts the add after the label: diff `-dump-ir-passes=all`
around the label, then the codegen. The fix is probably to treat `ir->label_pos` labels as entries with an
unknown predecessor wherever phi copies are placed or code is moved.

**Fix complexity:** M
