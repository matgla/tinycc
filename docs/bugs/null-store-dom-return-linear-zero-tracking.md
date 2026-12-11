# null-store-dom-return takes a value that is zero on one path for known-zero at a join

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review batch3) · **Reported by:** claude-sonnet-5-5

## Summary
At -O2/-Os, `tcc_ir_opt_null_store_dom_return` follows the instructions in index order and
treats a vreg that was assigned 0 on a fall-through path as zero at a later join, although
another path reaches the join with a different value. A valid store through a pointer that
is non-null on that path is taken for the UB "store through NULL" and the whole function body
is replaced by `bx lr`.

## Reproducer
`out/b1.c` (also out/a1.c, out/b2.c):
```c
#include <stdio.h>
int x;
__attribute__((noinline)) void f(int c, int *q) {
  int *p = q;
  if (!c)
    p = 0;
  *p = 7;
}
int main(void){ x=1; f(1,&x); printf("%d\n",x); return 0; }
```
Hosts and tcc -O0/-O1: `7`. tcc -O2 and -Os: `1`. b2.c adds `*r = 5;` before the branch: that store is dropped too (`7 5` vs `1 0`).
Passes in the IR: regalloc.c calls the pass; `irexec` names "regalloc".

## Root cause
source/opt/flat/dce/null_store_dom_return.c, `tcc_ir_opt_null_store_dom_return`, the scan loop
(lines 165-259): `temp_zero`/`var_zero` are updated linearly (211-248) and never reset or merged
at a label / jump target; JUMPIF/conditional edges and labels are not treated as joins (only
JUMP, return, call and SWITCH_TABLE stop the scan, 251-258). The dominance check at 269-306
only tests that the store's block dominates the returns, not that the zero fact holds on
every path reaching the store.
Missing condition: the known-zero state must be dropped (or intersected) at every instruction that is the target of a jump other than the fall-through predecessor.

## Likely fix
Stop the scan (or clear both bitmaps) at any instruction that is a jump target / starts a CFG block with more than one predecessor; or keep the scan inside the entry basic block.

**Fix complexity:** S
