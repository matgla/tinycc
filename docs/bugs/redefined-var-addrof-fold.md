# local_addrof_const_fold: reads after a later redefinition of x are still replaced by the constant stored through &x

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review batch3) · **Reported by:** claude-sonnet-5-5

## Summary
After `*(volatile int*)&x = 7; x = a;` the pass replaces every later read of `x` by 7: it rewrites all reads after the store
and does not stop at a second definition of V. The only guard for a later write is for ops STORE (line 609-640); an
`x = a` that is an ASSIGN/LOAD with dest V (or any ALU op with dest V) is not examined (`var_def_count`
is not consulted for V itself either).

## Reproducer
Program: `~/.cache/tinycc-review/batch3/tcc_ir_opt_local_addrof_const_fold/out/hit2.c` (also g1.c, f1.c)
```c
__attribute__((noinline)) int f2(int a){ int x; int *p = &x; *p = 1; ee(a); *(volatile int*)&x = 7; x = a; ee(a); return x; }
```
main calls f2(2). Hosts and tcc -O0: `2`. tcc -O1, -O2, -Os: `7`.
(f1.c with a one-byte store shows 0 for `x = a; return x` too, mixed with the narrow-store bug.)

## Root cause
Pass `ZZ_ladrof`, `source/opt/flat/scalar/addrof_const_fold.c`: `tcc_ir_opt_local_addrof_const_fold`, Phase 2 lines 650-685 (a
dest operand V at oi == 0 is not an out-of-pattern use unless the op is the init STORE) and Phase 3 lines 700-732.
Missing condition: V has no definition after the store through T other than the pattern's own (no dest V with op != the tracked ones).
The volatile store is also dropped (NOP), which is wrong in itself.

## Regression lock
none

## Likely fix
In Phase 2, disqualify V when any instruction other than the init STORE has V as dest (oi == 0, any op); optionally refuse volatile stores.

**Fix complexity:** S
