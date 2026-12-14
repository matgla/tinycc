# ir_opt_nonvreg_expr_equal: two loads of one stack slot with different signedness compare equal (cmp_expr_fold)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (Sonnet review of `ir_opt_nonvreg_expr_equal`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The STACKOFF branch of `ir_opt_nonvreg_expr_equal` (source/opt/util/expr_equal.c:28-37) compares vreg, offset,
lval, local, llocal, param and btype, but not `is_unsigned` (the SYMREF branch does, line 43). A signed and an
unsigned load of the same frame slot at the same width are taken as one value, and cmp_expr_fold folds a compare
of their results.

## Reproducer
`out/c1.c` (and `out/c2.c`, the `short` / `unsigned short` form with v = 40000):

```c
#include <stdio.h>
extern void sink(void*);
void sink(void*p){ (void)p; }
__attribute__((noinline)) int g(int v){
  unsigned char b[4]; b[0]=(unsigned char)v; sink(b);
  return (*(signed char*)b < 0) == (b[0] < 0);
}
int main(void){ printf("%d\n", g(200)); return 0; }
```

| | output |
|---|---|
| gcc, clang (judge hosts) | `0` |
| tcc -O0 | `0` |
| tcc -O1, -O2, -Os | `1` |
| tcc -O1, TCC_DISABLE_PASS=cmp_expr_fold | `0` (c1.c and c2.c) |

IR before cmp_expr_fold (-O1): `T3 <-- StackLoc[-8] [LOAD]; CMP T3,#0; T4 <-- SETIF; T5 <-- StackLoc[-8] [LOAD];
CMP T5,#0; T6 <-- SETIF; CMP T4,T6; T7 <-- SETIF`. After it: `T7 <-- #1`.

## Root cause
Pass: cmp_expr_fold. The CMP is `CMP T4,T6` (two temps), so the fold goes through `ir_opt_pure_def_equal`
(cmp_expr_fold.c:368), which follows the SETIF/CMP/LOAD definitions down to the two `StackLoc[-8]` operands and
compares those with `ir_opt_nonvreg_expr_equal` (the both_nonvreg call at cmp_expr_fold.c:264 is not the one taken;
the exact intermediate call site in expr_equal.c is inferred, not traced).
source/opt/util/expr_equal.c:33-34. Missing condition: `a.is_unsigned == b.is_unsigned` for STACKOFF operands.
Verified: a scratch build with that term added at line 33 emits `uxtb; sxtb; cmp r0,#0` for `g` (no fold) instead
of returning 1.

Related, not the same code: cse-eq-deref-ignores-access-width-sign.md (two derefs through a pointer vreg, the
vreg-lval branch of `ir_opt_pure_expr_equal_impl`); its report mentions this STACKOFF omission in passing but its
fix (after expr_equal.c:425) does not reach this branch.

## Regression lock
none

## Likely fix
Add `a.is_unsigned == b.is_unsigned` to the STACKOFF condition at expr_equal.c:33 (and `irop_is_const` as the SYMREF
branch has).

**Fix complexity:** S
