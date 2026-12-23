# stack_addr_cse replaces a later `&a[k]` by an earlier one that does not dominate it or is redefined on a back edge

**Status:** closed (fixed 2026-12-24: `tcc_ir_opt_stack_addr_cse` bails on `IJUMP`/asm-goto, restricts CSE to pairs in the same basic block with no intervening jump target or block terminator, and requires both vregs to have no other def/LEA/postinc update in the function) · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review) · **Reported by:** claude-sonnet-5-5

## Summary
`tcc_ir_opt_stack_addr_cse` treats two `ASSIGN Vx <- Addr[StackLoc]; ADD Vx,#c` pairs with the same
offset as duplicates when the earlier vreg is not written *between the two in index order*. It looks
at straight-line index order only: no dominance, no back edge, no check of writes after the duplicate.
The later vreg's uses are rewritten to the earlier vreg (all instructions of the function), so the
code reads a vreg that is undefined on the other path, or one that was reassigned.

## Reproducer
Program 1 (dominance): `out/b3.c`
```c
__attribute__((noinline)) int h(int c){ int a[8]; for(int i=0;i<8;i++)a[i]=i*10+c; int s=0; int *p;
 if(c&1){ p=a; p+=3; s+=*p;} else { p=a; p+=3; s+=*p*2; }
 int *q=a; q+=3; s+=*q; return s+*p;}
/* main: printf("%d %d\n",h(1),h(2)); */
```
hosts and -O0: `93 128`; -O1/-O2/-Os: `93 64`. After pass stack_addr_cse (dump label ZZ2_paf) the else
arm's `V2 <- Addr; V2 ADD #12` are NOPs and its uses read V2 which only the then-arm defines
(IR idx 17 vs 22-31; the V3 at idx 27 is merged into V2 as well).

Program 2 (loop back edge): `out/a2.c`
```c
__attribute__((noinline)) int f(int n){ int a[8]; for(int i=0;i<8;i++)a[i]=i+n; int s=0; int *p=a; p+=1;
 for(int k=0;k<n;k++){ int *q=a; q+=1; s+=*q; q=a+4; s+=*p; p=a+k; }
 return s;}
/* main: printf("%d %d\n",f(3),f(5)); */
```
hosts and -O0: `23 62`; -O1/-O2/-Os: `22 64`. The pair before the loop (V2) and the pair in the loop
body (V4) are merged; V2 is reassigned at the end of the loop body (`V2 <- T9 ADD T7`), after
the duplicate, so on the second iteration the load through the replaced `q` reads `p`'s new value.

## Root cause
source/opt/flat/memory/stack_addr_cse.c: tcc_ir_opt_stack_addr_cse, lines 135-151 (scan only
`first_last_def+1 .. second_start` in index order) and 164-193 (global rewrite of old_vr to new_vr
in every instruction). Missing condition: the earlier definition dominates the duplicate and the
earlier vreg is not redefined on any path from it to any use of the later vreg (and the later vreg has no other definition).

## Regression lock
none

## Likely fix
Require seqs[i] to dominate seqs[j] and no write of the earlier vreg reachable between them
(CFG based, loops included) and only rewrite uses that the duplicate's def alone reaches; or
restrict to single-definition temporaries (not V-vregs) in the same basic block. Simplest: only CSE
within one basic block and only if both vregs are single-def and the earlier vreg is not redefined later in the function.

**Fix complexity:** M

## Full program

```c
#include <stdio.h>
__attribute__((noinline)) int h(int c){ int a[8]; for(int i=0;i<8;i++)a[i]=i*10+c; int s=0; int *p;
 if(c&1){ p=a; p+=3; s+=*p;} else { p=a; p+=3; s+=*p*2; }
 int *q=a; q+=3; s+=*q; return s+*p;}
int main(void){ printf("%d %d\n",h(1),h(2)); return 0;}
```

## Verified

claude-opus-5-5 judged the program again on 2026-12-03: same output.
