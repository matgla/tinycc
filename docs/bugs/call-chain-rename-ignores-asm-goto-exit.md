# call_chain_rename renames a call result past an `asm goto` that can jump to a label reading the old value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_opt_call_chain_rename`, judged "hit") · **Reported by:** claude-sonnet-5-5

## Summary

`tcc_ir_opt_call_chain_rename` rewrites `V = CALL f; PARAMVAL[0] V; ...; V = CALL/ASSIGN/LOAD` to use a fresh
temp `T` at the first CALL's dest and the PARAMVAL source only.  After the rewrite `V` is not written by the first
call.  This is only right when no path leaves the straight-line range between the PARAMVAL and the redefinition
while `V` is live.  The scan stops at JUMP, JUMPIF, IJUMP, RETURN* and SWITCH_TABLE, but not at an `INLINE_ASM` that
can branch (`asm goto`, `IROP_A_MAY_BRANCH`).  A label that the `asm goto` jumps to reads `V`, and on that path `V`
now holds whatever was in its register before.

## Reproducer

`out/b1.c` (clean C, hosts and `tcc -O0` agree; `-O1`, `-O2`, `-Os` differ):

```c
#include <stdio.h>
int g_acc;
int g_one = 1;
__attribute__((noinline)) int f1(int x) { g_acc += 1; return x * 3 + 1; }
__attribute__((noinline)) void g1(int x) { g_acc += x; }
__attribute__((noinline)) int t3(int a, int b, int c)
{
  int y = f1(a);
  g1(y);
#if defined(__TINYC__) || defined(__arm__)
  asm goto("cmp %0, #0\n\tbeq %l1" : : "r"(c) : "cc" : L1);
#else
  asm goto("testl %0, %0\n\tje %l1" : : "r"(c) : "cc" : L1);
#endif
  y = f1(b);
  return y;
L1:
  return y + 100;
}
int main(void)
{
  printf("%d\n", t3(2, 5, g_one));
  printf("%d\n", t3(2, 5, g_one - 1));
  printf("%d\n", g_acc);
  return 0;
}
```

| level | output |
|---|---|
| clang / gcc / `tcc -O0` | `16`, `107`, `17` |
| `tcc -O1`, `-O2`, `-Os` | `16`, `100`, `17` |

The second call jumps to `L1` and must return `f1(2) + 100 = 107`; it returns `100`: `y` was never set.
`out/b2.c` is the same with `y = *p` after the `asm goto` (LOAD redefinition); there the wrong value is garbage
(`-2147483544` instead of `107`).

IR at the pass (`dump out/b1.c 1`, after `propagation_group`), indices 0..13:

```
0001: CALL f1 --> V0         <- renamed to T3 (dest)
0002: PARAM0[call_1] V0      <- renamed to T3
0003: CALL g1
0004: T0 <-- P2 [LOAD]
0005: VReg? <-- T0           (the ASM_INPUT, dump prints no op name)
0006: VReg? <-- #0           (the INLINE_ASM of the asm goto, may jump to 12; not a stop)
0007: PARAM0[call_2] P1
0008: CALL f1 --> V0         <- the redefinition: safe = 1
...
0012: T2 <-- V0 ADD #100     <- jump target, reads V0 defined only by instruction 1
```

## Root cause

`source/opt/flat/fusion/call_chain_rename.c: tcc_ir_opt_call_chain_rename`, the scan loop at lines 85-130.  The
list of block ends at lines 92-93 (`JUMP`, `JUMPIF`, `IJUMP`, `RETURNVOID`, `RETURNVALUE`, `SWITCH_TABLE`) does not
contain `TCCIR_OP_INLINE_ASM`, whose row in `ir_op_props[]` carries `IROP_A_MAY_BRANCH`.  Nothing else in the loop
looks at it: the ASM_INPUT is a read of other vregs only, the INLINE_ASM has no dest.  Missing condition: no
instruction between the PARAMVAL and the redefinition may transfer control out of the range while V is live
(`asm goto`).

## Regression lock

none

## Likely fix

In the scan loop replace the hand-written op list by the table: `if (ir_op_has(kq->op, IROP_ENDS_BLOCK)) break;`
(`IR_HZ_BRANCH | IROP_A_NO_FALLTHROUGH | IROP_A_RETURNS_TWICE | IROP_A_MAY_BRANCH`).  That also stops at SETJMP,
LONGJMP, TRAP and the other ops that never fall through.

**Fix complexity:** S
