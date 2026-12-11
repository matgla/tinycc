# setif_window_fuse fuses CMP/SETIF/copy/TEST_ZERO/JUMPIF although the other arm of a diamond joins at the copy chain's test

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review of bt_run) · **Reported by:** claude-sonnet-5-5

## Summary
`setif_window_fuse` (source/opt/flat/scalar/branch.c, run by `tcc_ir_opt_setif_branch_fuse`, pass `ra:setif_fuse`)
turns `CMP; t <- SETIF cc; v <- t; TEST_ZERO v; JUMPIF ==` into `CMP; JUMPIF !cc` and NOPs the SETIF, the copy
and the test. When `v` has a second definition on another arm of a diamond that jumps to the test, that arm
now reaches the fused JUMPIF with ITS OWN compare's condition missing: the JUMPIF tests the other arm's `cc`.

## Reproducer
`out/b1.c` (judged "hit"), -O1, -O2, -Os:
```c
__attribute__((noinline)) int g3(unsigned a,unsigned b,int c){
  int r; if(c) r=a<b; else r=(a>b); int t=r; if(t) return (int)a; return (int)b+t; }
/* main: printf("%d %d %d %d\n",g3(0,3,3),g3(3,0,0),g3(5,5,1),g3(0,3,0)); */
```
hosts and tcc -O0: `0 3 5 3`; tcc -O1/-O2/-Os: `3 3 5 3` (g3(0,3,3): a<b is true, must return a=0, returns b=3).
Turning off `ra:setif_fuse` (TCC_DISABLE_PASS) gives the right answer; `ra:branch_thread` and `ssa:bool_diamond_branch` off do not help.

IR before (after ssa:global_addr_hoist) and after ra:setif_fuse:
```
0000 TEST_ZERO P2            0000 TEST_ZERO P2
0001 JMP to 6 if "=="        0001 JMP to 6 if "=="
0002 CMP P0,P1               0002 CMP P0,P1
0003 T3 <-- (cond=0x92)      0003 T3 <-- (cond=0x92)
0004 T2 <-- T3               0004 T2 <-- T3
0005 JMP to 9                0005 JMP to 9
0006 CMP P0,P1               0006 CMP P0,P1
0007 T4 <-- (cond=0x97)      0007..0010 NOP
0008 T2 <-- T4               0011 JMP to 14 if "<=U"
0009 NOP                     ...
0010 TEST_ZERO T2
0011 JMP to 14 if "=="
```
The arm 0002-0005 jumps to 9 and now reaches `JMP if "<=U"` (the negation of 0x97, from the second CMP) with the flags
of its own CMP, whose condition is 0x92 (inverse: ">=U").

## Root cause
source/opt/flat/scalar/branch.c: `setif_window_fuse`. The window walk stops at `q->is_jump_target`, but the join
here is the NOP at 0009 (target of the JMP at 0005) and the window walk reaches the TEST_ZERO through it; the flag is
not seen (the NOP is skipped, or the flag is stale after earlier NOP-ing / bool_diamond cleanup in `ra:setif_fuse`).
The counts cannot save it: the code deliberately allows a link vreg ("v") to have other plain definitions ("a phi
merge wrote a constant into the same vreg that no path can carry into this test"), which is false here.
Missing condition: no branch (JUMP/JUMPIF/switch target) lands anywhere in (SETIF, JUMPIF] of the window, computed from the
instructions' targets rather than the `is_jump_target` flag, and a NOP that is a target counts.

## Regression lock
none

## Likely fix
Compute the set of branch targets from the IR in `setif_window_fuse` (as bt_run does with `refs[]` over
next_real) instead of trusting `is_jump_target`, and treat a target on a NOP inside the window as a target of the next real instruction.

**Fix complexity:** S
