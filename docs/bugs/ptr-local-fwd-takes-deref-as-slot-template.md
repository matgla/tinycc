# ptr_local_fwd clones `V***DEREF***` as the direct access of V, so `**pp` dereferences one level too many

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (Sonnet review of `ssa_opt_sccp`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`ptr_local_fwd` replaces `*T` (T known to be `&V`) with a "template" operand cloned from an existing lval access of
V. When the first such destination is a store *through* V (`V0***DEREF*** <-- #0`), the template is a dereference of
V, not V's slot. The read of V through `pp` then reads `*V`, and the following `*` dereferences that value.

## Reproducer

`-O1`, `-O2`, `-Os`. Program also at `out/d.c` in the review directory.

```c
#include <stdio.h>
int obj = 77;
__attribute__((noinline)) int f(int *q, int c)
{
  int *p;
  *(p = q) = 0;
  int **pp = &p;
  return c + **pp;
}
int main(void) { int r = f(&obj, 5); printf("%d %d\n", r, obj); return 0; }
```

| | output |
|---|---|
| clang (ASan, UBSan), clang -O2, gcc -O2, tcc -O0 | `5 0` |
| tcc -O1, -O2, -Os | `-2145382451 0` |
| tcc -O1, -O2 with `TCC_DISABLE_PASS=ptr_local_fwd` | `5 0` |

Judge verdict `hit`. `out/c.c` (the same with `if (!p) return 1;` before `pp`) gives the same wrong number; with
`ptr_local_fwd` off it prints `1 0`, which is the separate bug
sccp-cmp-takes-store-through-var-pointer-as-var-write.md. IR (-O1):

```
before:  0001: V0***DEREF*** <-- #0 [STORE]
         0004: T1 <-- T0***DEREF*** [ASSIGN]        ; T0 is a copy of V1 = &V0
after:   0001: V0***DEREF*** <-- #0 [STORE]
         0004: T1 <-- V0***DEREF*** [ASSIGN]        ; now *V0, not V0
         0005: T2 <-- P1 ADD T1***DEREF***
```

## Root cause

Pass: `ptr_local_fwd` (shown by the disabling run and the IR dump).
`source/opt/flat/memory/ptr_local_fwd.c: tcc_ir_opt_ptr_local_fwd`, template selection (line 603, INT32; line 625,
INT64): a destination qualifies if it is a VAR, `is_lval` and not `llocal`. A dereference of a register-held VAR
(`is_lval`, not `is_local`) passes. The front end emits that form when `*p` is written before `&p` appears.

Missing condition: the template operand must name V's own slot (`irop_is_local`).

## Regression lock

None.

## Likely fix

Require `irop_is_local(d)` in both template loops, and check any other place that clones a template from a source
operand.

**Fix complexity:** S
