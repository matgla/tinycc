# cmp_stack_addr_fold does not see a variable redefined by STORE

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_opt_cmp_stack_addr_fold`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A write of a local pointer that reaches the IR as `V0 <-- T1 [STORE]` is not counted as a definition, so `p == x` is
folded from the earlier `p = x`.

## Reproducer
out/store.c
```c
#include <stdio.h>
__attribute__((noinline)) int g(int *q){ int x[2] = {0,0}; int *p = x; int **pp = &p; *pp = q; if (p == x) return 10 + x[0]; return 20; }
int main(void){ int y[2] = {0,0}; printf("%d\n", g(y)); return 0; }
```
Hosts and -O0: `20`. -O1, -O2, -Os: `10`.

IR before the pass: `V0 <-- Addr[StackLoc[-12]] [ASSIGN]; T1 <-- P0 [LOAD]; V0 <-- T1 [STORE]; CMP V0,Addr[StackLoc[-12]]`.

The pass has no TCC_DISABLE_PASS name; it runs under `opt_const_prop` (`source/opt/function_pipeline.c:300-304`), and the
judge's irexec blames `ZZ2_dle1`, the dump right after it. `-O1 -fno-const-prop` (it also turns off the other const-prop passes) prints the right output. In
`-dump-ir-passes=ZZ2_paf,ZZ2_dle1` the CMP and its JUMPIF are NOPed between the two dumps (Pass: cmp_stack_addr_fold).

## Root cause
source/opt/flat/scalar/stack_addr_fold.c: `sav_is_def_op` (line 68) rejects every STORE, so `sav_build_def_map`
reports one def (the fast path, line 195) and the backward scan (line 224) would step over the STORE too.
Caller: `tcc_ir_opt_cmp_stack_addr_fold` (lines 388-390).

Missing condition: **a STORE whose destination is the variable itself (not memory it points to) is a definition of it**.

## Regression lock
None.

## Likely fix
In both places, treat a STORE whose dest is a VAR/PARAM vreg used as the object (not a dereference) as a def that
resolves to unknown. Check the other users of `sav_is_def_op` in the file.

**Fix complexity:** S
