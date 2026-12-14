# ssa:ptr_store_dse drops a store through `&param` although the parameter is read before the next store

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_ssa_opt_ptr_store_dse`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`*p = a; y = q + 3; *p = b;` with `p = &q` (q a parameter): the read of `q` is a plain PARAM operand (no `is_lval`),
so the list of pending stores is kept and the first store is deleted as overwritten.

## Reproducer

```c
#include <stdio.h>
__attribute__((noinline)) int ra(int q, int a, int b)
{
  int *p = &q;
  *p = a;
  int y = q + 3;
  *p = b;
  return y * 100 + q;
}
int main(void)
{
  printf("%d\n", ra(0, 3, 4));
  return 0;
}
```

-O0, clang, gcc: `604`. -O1, -O2, -Os: `304`.

```
0000: T6 <-- &P0
0003: T6***DEREF*** <-- P1 [STORE]    deleted by ssa:ptr_store_dse
0004: T7 <-- P0 ADD #3                reads the slot
0007: T6***DEREF*** <-- P2 [STORE]
```

`ssa:dce` has the same hole (dce-overwrite-stores-misses-read-of-addrtaken-param.md): the output is right only with
both `ssa:ptr_store_dse` and `ssa:dce` off (verified at -O1: either one off alone
still gives `304`, both off give `604`). `out/addrread.c` (`rp`: `g = q` between the stores, 4 instead of 304) and
`out/varread.c` (`rc`: `y = q > 2`, 4 instead of 104) are the same bug; their address-taken *local* functions are right.

## Root cause

Pass: ssa:ptr_store_dse.

`source/opt/ssa/memory/ptr_store_dse.c: tcc_ir_ssa_opt_ptr_store_dse`, lines 201 and 240-243: a memory read is
recognised by `is_lval` (or the op's hazard bits) only. This is the read side; the open report
ptr-store-dse-ignores-store-through-root-address.md is about writes with a PARAM root (here the root is the TEMP
`&P0`, so its fix does not cover this).

Missing condition: **no instruction between the two stores reads an address-taken PARAM by its vreg**.

## Regression lock

None.

## Likely fix

Empty the list on any instruction (stores included) with a source operand that is a PARAM/VAR whose live interval is
`addrtaken`.

**Fix complexity:** S
