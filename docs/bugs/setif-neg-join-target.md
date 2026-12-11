# setif_neg_to_select rewrites a negate that is a join point, the other path's SETIF value is lost

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review) · **Reported by:** claude-sonnet-5-5

## Summary
`tcc_ir_opt_setif_neg_to_select` turns `t <- SETIF; r <- #0 SUB t` into a SELECT that reads the flags.
When `t` is a variable with two definitions (a conditional reassignment), the `SUB` is a jump target:
the path that jumps to it carries `t` from the OTHER SETIF, and its flags are not the ones the SELECT reads.

## Reproducer
`out/g1.c` (judged "hit"), -O1, -O2, -Os:
```c
__attribute__((noinline)) int g(int a,int b,int c){ int t=(a<b); if(c) t=(a==b); return -t; }
/* g(1,2,0),g(2,1,0),g(2,2,1),g(1,2,1),g(3,3,0),g(3,4,1),g(0,0,0),g(0,5,1) */
```
hosts and tcc -O0: `-1 0 -1 0 / 0 0 0 0`; tcc -O1/-O2/-Os: `-1 -1 -1 0 / -1 0 -1 0`.
(g(2,1,0), g(3,3,0), g(0,0,0) return -1 instead of 0: the c==0 path jumps to the SELECT, whose flags come
from the second CMP (a==b).)

IR before the pass (ZZ2_af):
```
0000: CMP P0,P1 / 0001: V0 <-- (cond=0x9c) / 0002: TEST_ZERO P2 / 0003: JMP to 6 if "=="
0004: CMP P0,P1 / 0005: V0 <-- (cond=0x94) / 0006: T0 <-- #0 SUB V0
```
after: `0005: NOP`, `0006: T0 <-- #-1 SELECT #0 [cond=0x94]`.

## Root cause
Pass `tcc_ir_opt_setif_neg_to_select`, source/opt/flat/cfg/if_convert.c lines 92 and 97-104.
`tcc_ir_vreg_has_single_use(t)` counts uses only; `t` has two defs (instruction 1 and 5) and instruction 6
is a jump target.
Missing condition: the SUB is not a jump target and `t` has exactly one definition (the SETIF), so the flags that reach the SELECT are the SETIF's.

## Regression lock
none

## Likely fix
Require `tcc_ir_vreg_has_single_def(ir, t)` and that no jump/switch targets `j` (or any index in i+1..j);
also no jump targeting a NOP between CMP and SETIF's... (a target at i is fine only if every path arrives with CMP flags: simplest is to reject any target in (k, j]).

**Fix complexity:** S

## Full program

```c
#include <stdio.h>
__attribute__((noinline)) int g(int a,int b,int c){ int t=(a<b); if(c) t=(a==b); return -t; }
int main(void){
 printf("%d %d %d %d\n",g(1,2,0),g(2,1,0),g(2,2,1),g(1,2,1));
 printf("%d %d %d %d\n",g(3,3,0),g(3,4,1),g(0,0,0),g(0,5,1));
 return 0;}
```

## Verified

claude-opus-5-5 judged the program again on 2026-12-03: same output.
