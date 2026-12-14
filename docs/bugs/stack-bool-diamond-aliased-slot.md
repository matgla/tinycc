# stack_bool diamond deletes stores to an array element that is read through another pointer

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review) · **Reported by:** claude-sonnet-5-5

## Summary
`tcc_ir_opt_stack_bool_diamond` proves "the slot is referenced only by the diamond" by comparing the stack offset of operands.
An object whose address was taken from a different offset (`p = x`, base offset 0, reads `p[1]` = offset 4) is not seen, so
the two constant stores to `x[1]` are deleted although `p[1]` reads them later.

## Reproducer
`out/a3.c` (path: ~/.cache/tinycc-review/batch2/tcc_ir_opt_stack_bool_diamond/out/a3.c), -O1/-O2/-Os:
```c
__attribute__((noinline)) int f(int c, int d){
  int x[2]; x[0]=1; int *p = x;
  int r = 0;
  if (c) x[1] = 1; else x[1] = 0;
  if (x[1]) r += d;
  return r + p[1]*10 + x[0];
}
/* f(0,3), f(1,3) */
```
Hosts and tcc -O0: `1 14`. tcc -O1/-O2/-Os: `167772081 167772084` (uninitialised x[1] read). Pass: stack_bool.

## Root cause
source/opt/flat/scalar/stack_bool_diamond.c: tcc_ir_opt_stack_bool_diamond, lines 127-186 (full scan) using
operand_references_slot (source/opt/analysis/alias.c) which compares only `imm32` offset. Missing condition: the slot's
address must not be taken (no LEA/stack address of the enclosing object, and no operand of a call/store through a pointer
that may alias it), i.e. the stack object containing the slot must not be address-escaped, before its stores are removed.

## Regression lock
none

## Likely fix
Reject when the local object covering the slot is address-taken (use the existing slot-range helper in alias.c, which
yields base/end of the owning object, and scan for any stack-address operand of that object), or when any deref/call exists
that could read it.

**Fix complexity:** S

## Full program

```c
#include <stdio.h>
__attribute__((noinline)) int f(int c, int d){
  int x[2]; x[0]=1; int *p = x;
  int r = 0;
  if (c) x[1] = 1; else x[1] = 0;
  if (x[1]) r += d;
  return r + p[1]*10 + x[0];
}
int main(void){ printf("%d %d\n", f(0,3), f(1,3)); return 0; }
```

## Verified

claude-opus-5-5 judged the program again on 2026-12-03: same output.
