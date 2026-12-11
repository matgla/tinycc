# SCCP sign-extends a 32-bit operand of a 64-bit operation

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (review of `ra_fold_const_branches`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

A 64-bit loop counter that starts just below 2^32 and is stepped with `i++` in a `for` header makes the loop
run once at -O1, -O2 and -Os.  The fault is not in `ra_fold_const_branches`.

## Reproducer

`out/u64min.c`:

```c
#include <stdio.h>
__attribute__((noinline)) int f(int k){ int n = 0; for (unsigned long long i = 0xfffffff8ull; i < 0x100000008ull; i++) n += k; return n; }
int main(void){ printf("%d\n", f(1)); return 0; }
```

| level | output |
|-------|--------|
| hosts, tcc -O0 | 16 |
| -O1, -O2, -Os | 1 |

`TCC_DISABLE_PASS=ssa:sccp` gives the right result at -O1, -O2 and -Os (QEMU, `tcc_run`). out/u64loop.c and the
`a6` line of out/rot.c (the same loop summing `(long long)i`) give `4294967288` for `68719478048` and are right with
`ssa:sccp` off too. The verifier's IR dump shows `T8 <-- T9 OR T5` before and `T14 <-- #-7` after `ssa:sccp`.

## Root cause

Pass: ssa:sccp. `ssa:sccp`, `source/opt/ssa/scalar/sccp.c`, binary-operation evaluation (about lines 1473-1495, calling
`sccp_eval_binary`, line 1283).  The IR for `i++` splits the counter into halves and rebuilds it:
`T5 <-- T2` (low word), `T9 <-- T4 SHL #32`, `T8 <-- T9 OR T5`, `V1 <-- T8 ADD #1`.
The lattice keeps 32-bit values sign-extended (comment at line 1456), so `T5` is `#-8`.  The 64-bit `OR`
takes that value as is, giving 0xfffffffffffffff8 instead of 0x00000000fffffff8.  After sccp the dump shows
`T14 <-- #-7`, so `CMP T14,#4294967304 / if <U` is false and the loop exits.

Missing condition: a 32-bit operand of a 64-bit operation must be extended the way the operation reads it
(zero-extended here), not taken in the lattice's sign-extended form.

## Regression lock

none

## Likely fix

In the binary path, when `is_64` and an operand's btype is not INT64, extend it as the backend does for that
operand, or go to BOTTOM if that is not known.  The plain `ASSIGN` that narrows (`T5 <-- T2`) may carry no
signedness, so check what the backend does with it.  Other users of `ssa_opt_eval_binary` need the same look. The flat tier already does this for one case:
`const_prop_tmp.c:cpt_propagate_src2` (lines 300-305) zero-extends a narrow constant for an INT64 OR/AND/XOR.

**Fix complexity:** S
