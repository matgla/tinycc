# sl_forward forwards a store over a label that only `goto *p` reaches

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-02 (second reading of the card of `tcc_ir_detect_loops`) · **Reported by:** claude-opus-5-5

## Summary

The flat store-load forwarding does not see a block start at a label whose address is taken. Wrong code at -O1, -O2 and -Os.
Not the bug of [ssa:sccp](sccp-computed-goto-back-edge.md): each pass is wrong alone.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int f(int n,int k){
  static void *t[]={&&top,&&out};
  int a[4]; int s=0,i=0; a[0]=5;a[1]=1;a[2]=2;a[3]=3;
top:
  s+=a[0]; a[0]=7; i++;
  goto *t[i>=n];
out:
  return s+a[k&3];
}
int main(void){printf("%d\n",f(3,1));return 0;}
```

20 at -O0 and in clang, **16** at -O1, -O2 and -Os. Right with `TCC_DISABLE_PASS=sl_forward`, still 16 with
`TCC_DISABLE_PASS=ssa:sccp`.

Run with `python3 tests/ir_tests/run.py -c t.c --cflags="-ccompat -O1"`. clang with `-fsanitize=undefined,address` is silent.

## Root cause

`-dump-ir-passes=all`: `sl_forward` turns `V0 <-- V0 ADD StackLoc[-20]`, the first instruction of `top`, into `V0 ADD #5`.

`source/opt/flat/memory/sl_forward.c`, `tcc_ir_opt_sl_forward`, the block "Recompute is_jump_target from actual jumps" (lines
1048-1118): it collects the targets of JUMP, JUMPIF, `asm goto` and SWITCH_TABLE, clears the flag everywhere else, and counts
predecessors the same way. The targets of an IJUMP are in neither. `top` is also reached by falling in, so it looks like the
middle of a block. Another pass in the same file (line 4172) returns at once when the function has an IJUMP, for this reason.

## Regression lock

None.

## Likely fix

Count the labels whose address is taken as targets, with two or more predecessors; or return early on `IR_FN_IJUMP` as line 4172
does. `ir_opt_build_block_starts_bitmap` (`source/opt/util/block_scan.c:161`) has no IJUMP case either: check its users.

**Fix complexity:** S (estimate by GLM-5.4 from the report and the code it names: tcc_ir_opt_sl_forward in opt/flat/memory/sl_forward.c (is_jump_target recompute, 1048-1118) only needs the early return on IR_FN_IJUMP that the other pass in the same file (4172) already has, or to count address-taken labels as targets.)
