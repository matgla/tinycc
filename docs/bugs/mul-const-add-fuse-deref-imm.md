# MUL+ADD fusion by `*(volatile int *)ADDR` fuses with the address: the read is gone (-O0 only)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-20 (checking the fusion named in thumb-mul-by-const-mop-multiplies-by-deref-address.md while fixing it) · **Reported by:** Muse Glimmer 1.5 30B (UD-Q4_K_XL)

## Summary
A read of a constant address is a `MACH_OP_IMM` with `needs_deref`. The codegen
MUL+ADD fusion peephole in `source/ir/codegen.c` tests only the kind, so when
the address has a handled shape (2^n, (2^a±1)*2^b, ...) it fuses the multiply
with the address itself and emits a single shifted add, dropping the load.
A volatile read is lost too.

## Reproducer
`tests/ir_tests/1075_mul_add_fuse_deref_const.c` (xfail at -O0 only):
```c
__attribute__((noinline)) int fuse_vol(int x, int b) {
  return (int)((unsigned)x * (unsigned)*(volatile int *)0x20000000) + b;
}
```
The volatile access makes `cg_peep` true at -O0, so the peephole fires.
At -O1, -O2 and -Os the MLA pass converts the MUL+ADD first and handles the
deref correctly, so only -O0 is wrong.

| level | output |
|---|---|
| hosts, tcc -O1, -O2, -Os | `1` |
| tcc -O0 | `0` |

Generated code at -O0, `fuse_vol`:
```
add.w r0, r1, r0, lsl #29
bx lr
```
0x20000000 = 2^29: the address itself is the multiplier, and no load is left.

## Root cause
Pass: none (codegen peephole, not gated by `TCC_DISABLE_PASS`).
`source/ir/codegen.c`, `case TCCIR_OP_MUL` peephole (~lines 5584-5593) picks
the operand whose `kind == MACH_OP_IMM` as the constant without testing
`needs_deref`, and line ~5646 passes `imm_op->u.imm.val` (the address) to
`tcc_gen_machine_mul_const_add_fused_mop`. The fused helper then shifts the
other operand by the address's decomposition.
Missing condition: the immediate operand must not be a read (`!needs_deref`).

Same class as thumb-mul-by-const-mop-multiplies-by-deref-address.md, but a
different function. The `var_op` path is fine: the helper loads it through
`mach_ensure_in_reg`.

## Regression lock
none (`tests/ir_tests/1075_mul_add_fuse_deref_const.c` is xfail at -O0)

## Likely fix
Pick `imm_op` only if `kind == MACH_OP_IMM && !needs_deref`; otherwise skip
the fusion and lower the MUL normally.

**Fix complexity:** S
