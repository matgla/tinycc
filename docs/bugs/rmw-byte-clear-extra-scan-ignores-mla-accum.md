# rmw_byte_clear's `extra` scan does not see the MLA accumulator: the ADD an MLA still reads is NOPed

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of tcc_ir_opt_rmw_byte_clear) · **Reported by:** MiniMax-M4

## Summary
Before folding `T_addr = base + #k` into the byte store, the single-pair path of `ssa:rmw_byte_clear` scans every
other instruction for a reader of `T_addr` (`source/opt/flat/memory/rmw_byte_clear.c:453-479`). The scan looks at
the dest, src1 and src2 slots only. An MLA keeps its accumulator in a fourth slot
(`pool[operand_base+3]`, `ir/gen/config.c:23`), so an address temp read only as an accumulator looks unused,
the ADD is NOPed, and the MLA reads a register nothing defines. The run path's
`rmw_byte_clear_vreg_used_elsewhere` does check `TCCIR_OP_MLA` (lines 184-189); the single-pair path does not.

## Reproducer
`out/a7.c` (judged "hit", `irexec` names `ssa:rmw_byte_clear`), built with
`armv8m-tcc -fno-pic -mno-sb-relative-got -O1|-O2|-Os`; hosts and tcc -O0 agree.

```c
__attribute__((noinline)) unsigned f(unsigned char *base, unsigned i, unsigned *out) {
  unsigned char *a = base + 8;
  unsigned char *r;
  *(unsigned *)a &= 0xFFFFFF00u;
  r = a + i * 3u;
  *out = (unsigned)(r - base);
  return *out;
}
```
called as `f((unsigned char *)buf, 5u, &out)` with `buf[k] = 0x01010101 * (k+1)`.

- hosts, tcc -O0: `17` / `3030300 17`
- tcc -O1, -O2, -Os: `c0403d2f` / `3030300 c0403d2f`

IR before the pass: `T7 <-- P0 ADD #8`, `T1 <-- T7***DEREF*** AND #-256`, `T7***DEREF*** <-- T1 [STORE]`,
`T8 <-- P1 MLA #3 + T7`. After it: the ADD and the AND are NOP, the store is
`P0 <-- #0 STORE_INDEXED #8`, and the MLA still reads `T7`, which nothing defines.

## Root cause
source/opt/flat/memory/rmw_byte_clear.c: `tcc_ir_opt_rmw_byte_clear`, the `extra` loop at lines 453-479.

**Missing condition:** the address temp must not be read in an operand slot outside dest/src1/src2 -- the
accumulator of an MLA (and, for completeness, of every op `tcc_ir_op_is_mac()` accepts).

## Regression lock
none

## Likely fix
In the `extra` loop add the same test `rmw_byte_clear_vreg_used_elsewhere` has:
`if (tcc_ir_op_is_mac(kq->op) && tcc_ir_op_accum_vreg(ir, kq) == addr_vr) { extra = 1; break; }`
(or call `rmw_byte_clear_vreg_used_elsewhere(ir, addr_vr, add_idx, i, j)` instead of the open-coded loop).

**Fix complexity:** S
