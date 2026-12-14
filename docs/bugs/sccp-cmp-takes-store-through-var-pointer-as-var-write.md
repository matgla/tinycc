# ssa:sccp takes a store through a pointer variable as a write of the variable, so `*p = 0; if (p == 0)` is true

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (Sonnet review of `ssa_opt_sccp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

In Phase 1.5 of `sccp_apply` (case C, a CMP/TEST_ZERO operand that is a VAR), the backward scan accepts
`V***DEREF*** <-- #imm [STORE]` as the definition of V, because it only compares the vreg of the destination.
`CMP V0,#0` after `V0***DEREF*** <-- #0` becomes `CMP #0,#0`. A nonzero constant works the same way.

## Reproducer

`-O1`, `-O2`, `-Os`. Program also at `out/a.c` in the review directory.

```c
#include <stdio.h>
int obj = 77;
int **keep;
__attribute__((noinline)) int f(int *q, int c)
{
  int *p;
  keep = &p;
  *(p = q) = 0;
  if (p == 0) return 1;
  return c;
}
int main(void) { int r = f(&obj, 5); printf("%d %d\n", r, obj); return 0; }
```

| | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2, tcc -O0 | `5 0` |
| tcc -O1, -O2, -Os | `1 0` |
| tcc with `TCC_DISABLE_PASS=ssa:sccp` | `5 0` |

Also `hit`:
- `out/b.c`: `p = q; *(p += 1) = 0; if (p == 0)` prints `1 0`, want `5 0`.
- `out/e.c`: `uintptr_t p; *(int *)(p = q) = 12; if (p > 1000) return 100; return 200;` prints `200 12`, want `100 12`
  (p is folded to the stored 12).

IR (-O1), after `ssa:sccp`:

```
0002: V0 <-- P0 [LOAD]
0003: V0***DEREF*** <-- #0 [STORE]
0004: CMP #0,#0
```

## Root cause

Pass: `ssa:sccp` (shown by the disabling run and the IR dump).
`source/opt/ssa/scalar/sccp.c: sccp_apply`, lines 2004-2018 (case C): for `kq->op == ASSIGN || STORE` with
`irop_get_vreg(kd)` equal to the VAR, the immediate source is taken as V's value. Nothing checks that `kd` names V's
own slot. `sccp_resolve_var` has that test (`irop_is_local(dest)` on the STORE path); this scan does not.

A destination that is a dereference of V must also stop the scan: it can write V itself if V points to itself.

Related, not the same path: docs/bugs/sccp-load-through-var-pointer-gives-pointer.md (the LOAD branch of
`sccp_visit_instr`).

Missing condition: the destination of the accepted definition must be V's slot, not the memory V points to.

## Regression lock

None.

## Likely fix

In the VAR-match branch, if `kd.is_lval && !irop_is_local(kd)`, `break` without setting `got`.

**Fix complexity:** S
