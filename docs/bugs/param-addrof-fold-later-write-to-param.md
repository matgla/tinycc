# param_addrof_const_fold rewrites reads of p after p was assigned again

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review) · **Reported by:** claude-sonnet-5-5

## Summary
After `*(&p) = 7;` the pass replaces all later reads of the parameter with 7, including reads that follow a direct write to `p` (`p++`, `p = q`).

## Reproducer
out/a2.c, out/b1.c:
```c
__attribute__((noinline)) int f(int p){ *(&p) = 7; p = p + 1; return p; }  // want 8
__attribute__((noinline)) int g(int p, int q){ *(&p) = 7; p = q; return p; } // want 9 for g(1,9)
```
a2.c: want `8 9`, tcc -O1/-O2/-Os `7 7`. b1.c: want `820 8 18`, got `820 7 14`.
Judge verdict: hit (irexec ZZ_padrof). After the pass the IR is `T1 <-- #7 ADD #1; P0 <-- T1 [STORE]; T2 <-- #7 ASSIGN; RETURNVALUE T2`.

## Root cause
source/opt/flat/scalar/addrof_const_fold.c: tcc_ir_opt_param_addrof_const_fold, Phase 2 lines 317-321 and Phase 3 lines 335-368. A write with dest = PARAM p after store_idx is not a disqualifying use (only a use before the store is), and Phase 3 rewrites every read after store_idx without stopping at a redefinition.

Missing condition: no instruction between the store and a rewritten read redefines P (dest operand of vreg type PARAM p).

## Likely fix
In Phase 2, when an operand 0 is PARAM p with lea_idx >= 0 (a write: dest of STORE/ASSIGN or a dest operand), set pi[p].disqualified = 1 (or stop the Phase 3 scan at the first redefinition).

**Fix complexity:** S
