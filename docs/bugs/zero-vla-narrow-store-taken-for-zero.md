# zero_vla_elim takes a byte store of 0 into the size slot for a zero size and drops the allocation

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-04 (review of `tcc_ir_opt_zero_vla_elim`, judged) · **Reported by:** MiniMax-M4 (high, found), Claude Opus 5.5 (judged `hit` 2026-12-04)

## Summary

`tcc_ir_opt_zero_vla_elim` decides that a `VLA_ALLOC` allocates nothing by walking
backwards for the last store to the size slot and testing whether that store's source
is the immediate 0. It never looks at the *width* of that store. A one-byte store of 0
into the low byte of a slot that still holds a nonzero value in its upper bytes is taken
for a zero size, the `VLA_ALLOC` is turned into a `NOP`, and the allocation never
happens: the base pointer the following `VLA_SP_SAVE` captures is then the bare SP, so
the "allocated" object is the function's own frame.

The size slot is a compiler-generated hidden slot for a VLA declaration, so a plain VLA
cannot reach this; but `__builtin_alloca` passes the size expression through unchanged
(`frontend/gen/builtin/fp.c`: `SValue size_sv = *vtop;`), so the size operand is the
user's own object, and a union or any aggregate member gives it a plain frame slot.

## Reproducer

`d3_union_narrow2.c` (also `d2_union_narrow.c`, which crashes instead):

```c
#include <stdio.h>

__attribute__((noinline)) int f(int n0, int *p)
{
  union { int n; unsigned char b[4]; } u;
  int pad[4];
  pad[0] = 0x11111111;
  pad[1] = 0x22222222;
  pad[2] = 0x33333333;
  pad[3] = 0x44444444;
  u.n = n0;
  u.b[0] = 0;
  char *q = (char *)__builtin_alloca(u.n);
  for (int i = 0; i < 20; i++)
    q[i] = 0x5A;
  *p = u.n + (pad[0] & 0xff);
  return 0;
}

int main(void)
{
  int a = 0;
  f(256, &a);
  printf("%d\n", a);
  return 0;
}
```

`u.n` is 256 at run time (`u.b[0] = 0` writes the low byte, which already is 0), so
`alloca` allocates 256 bytes and the 20-byte fill stays inside them.

| build | output |
|---|---|
| clang -fsanitize=address,undefined | `273` |
| clang -O2 | `273` |
| gcc -O2 | `273` |
| tcc -O0 | `273` |
| tcc -O1 | `1515870827` |
| tcc -O2 | `1515870827` |
| tcc -Os | `1515870827` |

`1515870827` is `0x5A5A5A5A + 0x11`: `u.n` was overwritten by the fill, because the
fill ran through a pointer that was never allocated — it is the frame itself.
`d2_union_narrow.c` fills 64 bytes and takes the saved return address with it, so it
prints nothing at -O1, -O2 and -Os.

The IR (`armv8m-tcc -O2 -dump-ir-passes=all`) around the pass:

```
=== AFTER alloca_load_fwd ===
0002: StackLoc[-8] <-- T1 [STORE]            u.n = n0
0003: StackLoc[-8] <-- #0 [STORE]            u.b[0] = 0     (one byte)
0004: VReg? <-- StackLoc[-8] VLA_ALLOC #8    alloca(u.n)
=== AFTER zero_vla ===
0004: NOP                                     <-- dropped
```

With `TCC_DISABLE_PASS=zero_vla` the pass does not run and the `VLA_ALLOC` survives.

## Root cause

`source/opt/flat/dce/zero_vla_elim.c:66`, in `tcc_ir_opt_zero_vla_elim`:

```c
if (jop == TCCIR_OP_STORE)
{
  IROperand dest = tcc_ir_op_get_dest(ir, qj);
  if (irop_get_tag(dest) == IROP_TAG_STACKOFF &&
      irop_get_stack_offset(dest) == slot)
  {
    if (tcc_ir_op_src1_is_imm(ir, qj) && tcc_ir_op_src1_imm(ir, qj) == 0)
      size_is_zero = 1;
    break;
  }
}
```

The slot is matched by offset only, and the value by "is an immediate 0" only. A store
whose width is smaller than the width the `VLA_ALLOC` reads (`irop_get_btype` of the
store's dest or src1, or the operand's `is_lval`/btype against the size operand's) leaves
the upper bytes of the slot as they were; the size is then not 0.

**Missing condition:** the store the backward scan takes for the size's definition must
write the whole width that the `VLA_ALLOC`'s size operand reads, not just the bytes its
immediate covers.

## Regression lock

None. `tests/unit/arm/armv8m/test_opt_dead_store.c` pins only the immediate-zero
`VLA_ALLOC` and the non-zero one; `test_opt_dce.c` pins the immediate zero and the
`SP_SAVE`/`SP_RESTORE` pair. Nothing exercises the backward slot scan.

## Likely fix

Compare the store's width with the size operand's before accepting the store as the
size's definition, and treat a narrower store as "unknown" (`size_is_zero` stays 0):

```c
IROperand d = tcc_ir_op_get_dest(ir, qj);
if (irop_get_tag(d) == IROP_TAG_STACKOFF && irop_get_stack_offset(d) == slot)
{
  int dw = irop_btype_bytes(irop_get_btype(d));
  int sw = irop_btype_bytes(irop_get_btype(size_op));
  if (dw >= sw && tcc_ir_op_src1_is_imm(ir, qj) && tcc_ir_op_src1_imm(ir, qj) == 0)
    size_is_zero = 1;
  break;
}
```

An overlapping store that starts below `slot` (`offset < slot && offset + width > slot`)
must stop the scan as well; today only an exact offset match is considered.

**Fix complexity:** S
