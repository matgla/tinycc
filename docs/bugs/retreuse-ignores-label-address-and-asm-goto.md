# ssa:branch return_const_reuse does not count `goto *p` and `asm goto` as entries into the return

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (function review of `ssa_fold_return_const_reuse`) · **Reported by:** claude-sonnet-5-5

## Summary
`ssa_fold_return_const_reuse` (`source/opt/ssa/cfg/branch.c`, gen `branch_retreuse`, -O2/-Os) rewrites `RETURNVALUE #C` to
`RETURNVALUE V` when the only predecessor is the `==` edge of `CMP V,#C`.  Its predecessor scan (lines 1534-1565) looks at JUMP,
JUMPIF and SWITCH_TABLE only.  A label whose address is taken (`&&L`, reached by `goto *p` = IJMP, which names no instruction) and
a label that an `asm goto` lists are entries too, and neither is seen.  The function does not test `ir->func_has_label_addr` or
`ir->func_has_asm_goto`.  On those entries V is not C and the function returns V.

## Reproducer
Computed goto, `out/c1.c` (judged "hit", `irexec: null`: the IR interpreter has no IJMP):
```c
#include <stdio.h>
__attribute__((noinline)) int g(int x, int sel, int a)
{
  void *p = sel ? &&L : &&M;
  if (x == 5) goto L;
  if (a == 100)
    return a;
  goto *p;
M:
  return a + 1;
L:
  return 5;
}
int main(void)
{
  printf("%d\n", g(5, 0, 1));
  printf("%d\n", g(4, 1, 2));   /* goto *p reaches L: 5 */
  printf("%d\n", g(4, 0, 7));
  printf("%d\n", g(3, 1, 100));
  return 0;
}
```
host (clang ASan+UBSan, clang -O2, gcc -O2), tcc -O0, -O1: `5 5 8 100`; tcc -O2, -Os: `5 4 8 100`.
Before the pass `0014: RETURNVALUE #5`, after it `0014: RETURNVALUE P0` (`0004: JMP to 14 if "=="`, `0010: IJMP V0`).

`asm goto`, `out/e1.c` (judged "hit"; the asm is `jmp %l0` on x86_64 and `b %l0` elsewhere):
```c
__attribute__((noinline)) int g(int x, int sel, int a)
{
  if (x == 5) goto L;
  if (sel) { asm goto(JMP : : : : L); }
  return a + 1;
L:
  return 5;
}
```
`g(4,1,2)`: hosts and tcc -O0/-O1 print `5`, tcc -O2/-Os print `4`.  The IR shows the asm as `0004: VReg? <-- #0` and `0008: RETURNVALUE #5`
becoming `RETURNVALUE P0`.  (With an empty asm body `out/c2.c` is "same": the asm falls through, so nothing enters L.)

Related reports for other passes: `sas-ijmp-label-not-an-entry.md`, `known-bits-ignores-computed-goto-label.md`,
`licm-global-load-ignores-asm-goto-entry.md`.

## Root cause
- pass: `ssa:branch`, gen `branch_retreuse`
- function: `ssa_fold_return_const_reuse`, `source/opt/ssa/cfg/branch.c`
- lines: 1534-1565 (the only entries counted are JUMP, JUMPIF, SWITCH_TABLE targets); no function-level guard at 1513

Missing condition: the function has no `&&label` entry (IJMP) and no `asm goto`, or the return's label is known not to be one.

## Regression lock
None.

## Likely fix
After line 1513: `if (ir->func_has_label_addr || ir->func_has_asm_goto) return 0;` (or `ir_opt_fn_features(ir) & (IR_FN_IJUMP | IR_FN_MAY_BRANCH)`).

**Fix complexity:** S
