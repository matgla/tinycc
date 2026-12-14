# local_addrof_const_fold: a narrower store through &x is taken as a store of the whole variable

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review batch3) · **Reported by:** claude-sonnet-5-5

## Summary
`tcc_ir_opt_local_addrof_const_fold` replaces every read of a local `x` after `*(unsigned char*)&x = C1` by the constant `C1`,
though the store wrote only the low byte of `x`. The upper bytes of `x` keep the earlier value.

## Reproducer
Program: `~/.cache/tinycc-review/batch3/tcc_ir_opt_local_addrof_const_fold/out/hit1.c` (also f2.c, e1.c)
```c
__attribute__((noinline)) int f1(int a){ int x; int *p = &x; *p = 0x11223344; ee(a); *(unsigned char*)&x = 7; ee(a); return x; }
```
Output: clang -O2, gcc -O2, tcc -O0: `11223307`. tcc -O1, -O2, -Os: `7`.
f2.c: `x=0x100; *(unsigned char*)&x = 0; return x+a` gives 2 at O1+ instead of 258; `x=-1; *(signed char*)&x = 0` gives 0 instead of -256.

## Root cause
Pass `ZZ_ladrof`, `source/opt/flat/scalar/addrof_const_fold.c`: `tcc_ir_opt_local_addrof_const_fold`, lines 578-603 (store
through T accepted by `sv_ok`: tag IMM32/SYMREF and not 64 bit) and 710-720 (read replaced by `store_val`).
Missing condition: the width of the store through T (dest btype) equals the width of V, otherwise a read of V is not the stored constant.

## Regression lock
none

## Likely fix
In Phase 2, require that the STORE's dest btype size is the size of V (and for the init STORE too); otherwise set `vi[v].disqualified`.

**Fix complexity:** S
