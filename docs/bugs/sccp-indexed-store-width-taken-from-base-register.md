# ssa:sccp takes the width of a STORE_INDEXED from its base-pointer operand, so a byte store answers a word read

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-03 (function review of `tcc_ir_opt_sl_forward__timed`) · **Reported by:** claude-sonnet-5-5

## Summary
`sccp_store_target_off` returns `irop_get_btype(sd)` for a STORE_INDEXED, where `sd` is the DEST operand, the base pointer (32-bit); the width of the access is
the btype of src1 (as `sl_forward` says at its STORE_INDEXED case). A one-byte store through a pointer into a slot is then a 32-bit store, and a 32-bit load of the
same address folds to the stored byte. Wrong code at -O1, -O2 and -Os.

## Reproducer
Program: `out/r_byte_store_width.c`
```c
#include <stdio.h>
typedef struct { char c; int v; } __attribute__((packed)) P;
__attribute__((noinline)) void sinkp(P *p) { p->c ^= 0; }
__attribute__((noinline)) int a1(int k)
{
  P s;
  s.c = 1;
  s.v = 0x11223344;
  ((char *)&s)[1] = 7;
  int r = s.v;
  sinkp(&s);
  return r + k;
}
int main(void) { printf("%d %d\n", a1(0), a1(1)); return 0; }
```
-O0, clang, gcc: `287453959 287453960` (0x11223307). -O1, -O2, -Os: **`7 8`**. The judge names `ssa:sccp`; `sl_forward` leaves the IR as it is
(`T3 <-- #7 STORE_INDEXED #1` after `T1 <-- #287454020 STORE_INDEXED #1`, `V0 <-- StackLoc[-7] [LOAD]`); after `ssa:sccp`: `T4 <-- #7 [ASSIGN]`.

## Root cause
`source/opt/ssa/scalar/sccp.c`, `sccp_store_target_off`, lines 270-274: `*out_btype = irop_get_btype(sd)` for `TCCIR_OP_STORE_INDEXED`. The caller (line 619) takes
`target == soff && store_btype == load_btype` as the same access and returns the stored constant.
Missing condition: the access width of an indexed store is the btype of its src1 operand, not of the base register.

## Likely fix
For STORE_INDEXED / STORE_POSTINC return `irop_get_btype(tcc_ir_op_get_src1(ir, sq))` (as sl_forward does, with the default INT32 for a non-memory btype).

**Fix complexity:** S
