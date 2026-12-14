# ssa:sccp folds `*p` to the value of `p` when `p` is a VAR holding a constant address

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `sccp_visit_instr`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

A LOAD whose source is `V***DEREF***` (V an address-taken pointer variable) is treated as a read of V's slot.
After `V <-- #8`, `T <-- V***DEREF*** [LOAD]` becomes `T <-- #8`.

## Reproducer

`-O1`, `-O2`, `-Os`. The target reads the word at address 8, which is readable there; the hosts use a real object.
Program also at `out/b.c` in the review directory.

```c
#include <stdio.h>
#ifdef __TINYC__
#define ADDR(obj) ((int *)8)
#else
#define ADDR(obj) (&obj)
#endif
int obj = 77;
int **keep;
__attribute__((noinline)) int f(int *q)
{
  int *p;
  keep = &p;
  p = ADDR(obj);
  int x = *p;
  return x == *(volatile int *)q;
}
int main(void)
{
  int *volatile a = ADDR(obj);
  printf("%d\n", f(a));
  return 0;
}
```

| | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2 | `1` |
| tcc -O0 | `1` |
| tcc -O1, -O2, -Os | `0` |
| tcc -O1 with `TCC_DISABLE_PASS=ssa:sccp` | `1` |

Judge verdict `hit` (also `out/e.c`, the same load in a second function and through an `if`). The constant must be an
address written as a number (device registers): the target build reads address 8, the hosts a real object, so the
macro keeps the program defined on both.

IR (-O1): after `ssa:cprop` `0004: T4 <-- V0***DEREF*** [LOAD]`; after the next `ssa:sccp` `0004: T4 <-- #8 [ASSIGN]`.

## Root cause

Pass: `ssa:sccp` (shown by the disabling run and the IR dump).
`source/opt/ssa/scalar/sccp.c: sccp_visit_instr`, line 1507 (pass `ssa:sccp`): the LOAD branch calls
`sccp_resolve_var` for any source with a VAR vreg. `sccp_get_operand_value_ex` (lines 1227-1242) rejects this
shape (`tag == IROP_TAG_VREG && is_lval && !is_local`), the LOAD branch does not.

Related, not the same cause: docs/bugs/sccp-constant-address-loses-dereference.md (the same symptom from
`sccp_materialize_const_phis`, a phi use; this one is the LOAD branch of `sccp_visit_instr`, no phi).

Missing condition: the LOAD source must name V's own slot, not the memory V points to.

## Regression lock

None.

## Likely fix

At line 1507 also require that the source is not a dereference of V
(`!(src.tag == IROP_TAG_VREG && src.is_lval && !irop_is_local(src))`), so it falls to BOTTOM.

**Fix complexity:** S
