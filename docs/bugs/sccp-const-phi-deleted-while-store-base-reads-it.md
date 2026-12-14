# ssa:sccp deletes a constant phi that a store still names as its base, so the store goes to a register nothing wrote

**Status:** open · **Severity:** correctness (miscompile, store to a wrong address) · **Found:** 2026-12-07 (Sonnet review of `sccp_materialize_const_phis`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary

`sccp_materialize_const_phis` admits a use when the phi is read in src1 or src2. A store that reads the same phi in
src AND as its destination/base (`T4 <-- T4 STORE_INDEXED P2`, `T4***DEREF*** <-- T4`) passes. Only the src slots are
rewritten, the phi is deleted, and the base keeps naming a temp with no definition.

## Reproducer

```c
#include <stdio.h>
#include <stdint.h>
int g[8];
__attribute__((noinline)) void f(int c, int a, uintptr_t base) {
  unsigned p; if (c) p = (a - a) + 8; else p = (a ^ a) + 8; *(int *)(p + base) = (int)p;
}
int main(void) {
  f(1, 12, (uintptr_t)g);
  for (int i = 0; i < 8; i++) printf("%d\n", g[i]);
  return 0;
}
```

| | output (`g[0..7]`) |
|---|---|
| hosts, tcc -O0 | `g[2] == 8`, the rest 0 |
| tcc -O1, -O2, -Os | `g[3] == 8` (the base register holds `a` = 12) |
| tcc -O1, `TCC_DISABLE_PASS=ssa:sccp` | `g[2] == 8` (right) |

`out/i1.c`, judge verdict `hit`, irexec blames `ssa:sccp`; run on QEMU (mps2-an505, `tcc_run`).

-O2 code of `f`:

```
mov  r0, r2
movs r2, #8
str  r2, [r1, r0]     ; r1 is the parameter `a`, not 8
```

IR: `T4 <-- T4 STORE_INDEXED P2` becomes `T4 <-- #8 STORE_INDEXED P2` after the second `ssa:sccp`, and the phi
defining T4 is gone.

The plain-store form is the same (`out/s2.c`, `selfp`, a fixed address, so not runnable on a host):
`int *p; ... = (int *)0x20001000; *p = (int)p;` compiles at -O1 to `str r1, [r0]`, with r0 still the parameter `c`.

## Root cause

`source/opt/ssa/scalar/sccp.c: sccp_materialize_const_phis`, lines 1810-1817: `in_src` says that SOME slot of the
instruction is rewritable, not that EVERY slot naming `dvr` is. The use list has the instruction once per slot
(`ssa_opt_scan_instr_uses` records the store destination too), and each entry passes the same test. Line 1808 handles
this for the MLA accumulator only.

Pass: `ssa:sccp` (disabling it fixes the program).

Missing condition: no use instruction names the phi in a slot `sccp_set_instr_operands_imm` does not rewrite,
including the destination of STORE / STORE_INDEXED / STORE_POSTINC.

## Regression lock

None.

## Likely fix

In the use loop, set `ok = 0` when the op is STORE_INDEXED or STORE_POSTINC, or a STORE with an lval destination, and
`tcc_ir_op_dest_vreg(ir, uq) == dvr`.

**Fix complexity:** S
