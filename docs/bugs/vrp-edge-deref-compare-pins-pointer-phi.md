# ssa:vrp sv_apply_edge pins a pointer phi to the value its pointee was compared with

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (second review of sv_apply_edge) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
On an edge `*p == K` (CMP of a deref operand), `sv_apply_edge` takes `cmp.xvr = irop_get_vreg(x)`, which for an
`is_lval` deref operand is the vreg of the POINTER p, not of the loaded value. The singleton fact (`lo == hi`) is then
pushed through `sv_phi_for(xvr)` / `sv_backprop_phi_eq`: if p is a phi, its unique source slot q is set to [K,K]. So
`*p == 5` makes the pointer q look like the integer 5.

## Reproducer
`out/a2.c` (judge: hit, irexec ssa:vrp; -O0 and the hosts agree):
```c
__attribute__((noinline)) int f1(int *q, int c){
  int *p = c ? q : (int*)0;
  if (c) { if (*p == 5) return (uintptr_t)q > 100 ? 1 : 2; return 3; }
  return 4; }
```
main: `v=5; f1(&v,1)`, `f2(&v,1)` (`(uintptr_t)q == 5 ? 2 : 1`), then `v=6; f1(&v,1)`.
| | output |
|---|---|
| hosts, tcc -O0 | `1 1 3` |
| tcc -O1, -O2, -Os | `2 2 3` |
| tcc -O1, TCC_DISABLE_PASS=ssa:vrp | `1 1 3` |

(QEMU mps2-an505, tcc_run.)

## Root cause
source/opt/ssa/cfg/vrp.c: sv_apply_edge, lines 3104-3109 (`lo == hi` -> `sv_phi_for(s, cmp.xvr)`). `cmp.slot` is -1 for a
deref (sv_operand_slot, line 233, rejects a non-local lval; read from the code), so the range set is skipped, but `cmp.xvr` still names the pointer. Missing
condition: the compared operand is a plain value read (not `is_lval` deref) of the phi vreg before its phi is back-propagated.

## Regression lock
none.

## Likely fix
In sv_apply_edge guard the phi back-propagation with `cmp.slot >= 0` (or `!cmp.x.is_lval`); better, set `out->xvr = -1`
in sv_read_cmp when `slot < 0` because of a deref.

**Fix complexity:** S
