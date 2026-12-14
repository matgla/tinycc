# cmp_stack_addr_fold keeps a variable's value across a call that writes it through its address

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `tcc_ir_opt_cmp_stack_addr_fold`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`p = x; set(&p, q); p == x` is folded to true, though `set` changed `p`.

## Reproducer
out/e.c (its `g` is the STORE bug), out/m.c (two more variants)
```c
#include <stdio.h>
__attribute__((noinline)) void set(int **pp, int *q){ *pp = q; }
__attribute__((noinline)) int f(int *q){ int x[2] = {0,0}; int *p = x; set(&p, q); if (p == x) return 1 + x[1]; return 2; }
int main(void){ int y[2] = {0,0}; printf("%d\n", f(y)); return 0; }
```
Hosts and -O0: `2`. -O1, -O2, -Os: `1`.
out/m.c: want `4`, `101`; -O1/-O2/-Os give `3`, `100`.

The pass has no TCC_DISABLE_PASS name; it runs under `opt_const_prop` (`source/opt/function_pipeline.c:300-304`), and the
judge's irexec blames `ZZ2_dle1`, the dump right after it. `-O1 -fno-const-prop` (it also turns off the other const-prop passes) prints the right output. In
`-dump-ir-passes=ZZ2_paf,ZZ2_dle1` the CMP and its JUMPIF are NOPed between the two dumps (Pass: cmp_stack_addr_fold).

## Root cause
source/opt/flat/scalar/stack_addr_fold.c: `ir_resolve_stack_addr_value_ex`. The single-def fast path (lines 193-210)
and the backward scan (lines 218-270) look only at instructions with the vreg as dest. A VAR whose address is taken
(`T0 <-- &V0`) is also written by calls, asm and stores through pointers.
Used by `tcc_ir_opt_cmp_stack_addr_fold` (lines 388-390).

Missing condition: **the vreg's address is never taken, or nothing between the def and the use can write it**.

## Regression lock
None.

Related: `cmp-stack-addr-fold-ignores-store-redefinition.md` (same resolver, a different missing def: there the address is
no longer taken in the IR, so refusing address-taken vregs does not fix it).

## Likely fix
Refuse to resolve a VAR/PARAM vreg whose address is taken (mark it in `sav_build_def_map`). Check the other passes in
the file that use the resolver.

**Fix complexity:** S
