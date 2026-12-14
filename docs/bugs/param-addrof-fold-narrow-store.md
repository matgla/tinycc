# param_addrof_const_fold treats a narrow store through &p as a store of the whole parameter

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review) · **Reported by:** claude-sonnet-5-5

## Summary
`*(unsigned char*)&p = 3;` writes one byte of an int parameter, but the pass replaces every later read of `p` with the constant 3.

## Reproducer
out/a1.c (also out/a3.c: `*(unsigned*)&p = 3` on a 64-bit param, `*(unsigned short*)&p = 0x1234` on an int):
```c
__attribute__((noinline)) int f(int p){ *(unsigned char*)&p = 3; return p; }
// f(0x1234) -> want 4611, f(-1) -> want -253
```
Outputs: hosts and tcc -O0 `4611 / -253`; tcc -O1, -O2, -Os `3 / 3`. a3.c: want `5 2147422772`, O1/O2/Os `0 4660`.
Judge verdict: hit (irexec names ZZ_padrof).

## Root cause
source/opt/flat/scalar/addrof_const_fold.c: tcc_ir_opt_param_addrof_const_fold, lines 262-290 (store accepted, only the value's width tested at line 277, never the store's btype against P's) and 346-367 (reads rewritten to the whole constant).

Missing condition: the STORE through T has the same width (btype) as the parameter P.

## Likely fix
In Phase 2, at line 277, require the store's dest btype size == the size of P's own type (P's live-interval / PARAM operand btype), otherwise disqualify p.

**Fix complexity:** S
