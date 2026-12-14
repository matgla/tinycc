# ssa:dce drops a store through `&param` although the parameter is read before the next store

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_ssa_opt_ptr_store_dse`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

Same program shape as ptr-store-dse-misses-read-of-addrtaken-param.md, a second, independent pass.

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

-O0, clang, gcc: `604`. -O1, -O2, -Os: `304`, also with `TCC_DISABLE_PASS=ssa:ptr_store_dse` (the judge then names
`ssa:dce` as the first pass that changes behaviour).

## Root cause

Pass: ssa:dce (both passes must be off for the right output).

`source/opt/ssa/dce/dead_overwrite_stores.c: dce_dead_overwrite_stores` (line 157 on): memory reads are found by
`is_lval` sources and load ops (the sweep skips `!s.is_lval`); a plain PARAM operand of an address-taken parameter
is not seen. The function is inferred from the pass name and this code; it was not isolated by itself.

Missing condition: **no instruction between the two stores reads an address-taken PARAM by its vreg**.

## Regression lock

None.

## Likely fix

Treat a source operand that is an address-taken PARAM/VAR as a read that may alias any pending store.

**Fix complexity:** S
