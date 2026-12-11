# pure_forward turns a wrapper that returns a constant or an address into a branch to its callee

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_backend_fold_pure_forward`) · **Reported by:** MiniMax-M4 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

`tcc_ir_backend_fold_pure_forward` accepts a function whose body only hands its parameters to one
direct call of an ABI-identical signature, and drops the arguments so the call becomes a branch to
the callee.  It checks that the value the function returns is the call's own result by comparing
`irop_get_vreg` of the `RETURNVALUE` source with `irop_get_vreg` of the call's dest.  An operand
that has no vreg answers `-1` (a constant, an address, a memory operand), so a function that
returns a constant or an address while its call's result is used by nobody compares `-1` with
`-1`, passes the check, and becomes a branch: it returns whatever the callee left in r0.

## Reproducer

`e3_addr.c`:

```c
#include <stdio.h>

static int glob = 42;

__attribute__((noinline)) static int g2(int a, int b) { return a * 10 + b; }

/* the call's result is used by nobody, so its dest has no vreg; the returned
   address has no vreg either: the two compare equal */
__attribute__((noinline)) static int *f_addr(int a, int b) { g2(a, b); return &glob; }

/* the same shape with a constant: -O1 only */
__attribute__((noinline)) static int f_const(int a, int b) { g2(a, b); return 5; }

/* the safe direction: the returned value is a parameter, which has a vreg */
__attribute__((noinline)) static int f_param(int a, int b) { g2(a, b); return b; }

int main(void)
{
  printf("%d\n", f_addr(1, 2) == &glob);
  printf("%d\n", f_const(1, 2));
  printf("%d\n", f_param(1, 2));
  return 0;
}
```

Output (clang -O2, gcc -O2, clang with ASan/UBSan and tcc -O0 all agree on the first line):

| level | output |
|---|---|
| hosts and `tcc -O0` | `1\n5\n2\n` |
| `tcc -O1` | `0\n12\n2\n` |
| `tcc -O2` | `0\n5\n2\n` |
| `tcc -Os` | `0\n5\n2\n` |

`f_addr` returns `g2`'s result (12) instead of `&glob` at every optimised level; `f_const`
returns 12 instead of 5 at `-O1`.  `f_param`, whose returned operand does have a vreg, is right
everywhere.

The IR of `f_addr` at `-O1` (dump tool):

```
0000: PARAM0[call_0] P0
0001: PARAM1[call_0] P1
0002: CALL GlobalSym(1588) --> VReg?      <- the dest has no vreg
0003: RETURNVALUE <address of glob>       <- no vreg either
```

Generated code for `f_addr` at `-O1`:

```
00000008 <f_addr>:
   8:   b.w     0 <g2>          <- the whole function
   c:   ldr     r0, [pc, #0]    <- dead: the literal pool of &glob
```

With `TCC_DISABLE_PASS=pure_forward` the same function is
`push {r3, lr}; bl g2; ldr r0, [pc, #4]; pop {r3, pc}` and the output is right.

## Root cause

`source/backend/generators/regalloc.c`, `tcc_ir_backend_fold_pure_forward`, lines 230-234:

```c
if (ret >= 0 && ir->compact_instructions[ret].op == TCCIR_OP_RETURNVALUE &&
    (cq->op != TCCIR_OP_FUNCCALLVAL ||
     irop_get_vreg(tcc_ir_op_get_src1(ir, &ir->compact_instructions[ret])) !=
         irop_get_vreg(tcc_ir_op_get_dest(ir, cq))))
  return;
```

`irop_get_vreg` (source/ir/tccir_operand.h:444) answers `-1` for every operand whose vreg type
field is 0 -- "an operand with no vreg".  A call whose result nobody uses has such a dest
(`VReg?` in the dump), and a constant or a symbol address is such an operand, so the two `-1`s
compare equal and the function is folded.

**Missing condition:** the returned operand must be a vreg operand, and the call's dest must be
that same vreg; two operands that both have no vreg are not the same value.

## Regression lock

None.  `tests/ir_tests/test_pure_forward.c` covers swapped, modified and narrowed arguments and a
struct return, but no wrapper that returns something else than the call's result.

## Likely fix

Require a real vreg on both sides and compare it:

```c
if (ret >= 0 && ir->compact_instructions[ret].op == TCCIR_OP_RETURNVALUE)
{
  const int dv = irop_get_vreg(tcc_ir_op_get_dest(ir, cq));
  IROperand rs = tcc_ir_op_get_src1(ir, &ir->compact_instructions[ret]);
  if (cq->op != TCCIR_OP_FUNCCALLVAL || dv < 0 || irop_get_tag(rs) != IROP_TAG_VREG || irop_get_vreg(rs) != dv)
    return;
}
```

**Fix complexity:** S
