# Inline asm that clobbers r7 stores its outputs through the clobbered frame pointer, before the restore

**Status:** open · **Severity:** correctness (miscompile, wild store) · **Found:** 2026-12-18 (variant test while fixing the sibling report `asm-r-operand-allocated-to-frame-pointer-r7.md`) · **Reported by:** Qwen4 35B-A3B Q8_0

## Summary

In a function with a frame pointer (alloca here), an inline asm whose body writes r7 and declares `"r7"` in the
clobber list has its output stores emitted as `[r7, #off]` (the frame-relative home of a local) BEFORE the epilogue
`ldmia` restores r7. The store goes to an address based on the clobbered value: a wild store, and the output variable
keeps its old value. The prologue does push r7 (`stmdb sp!,{r7}`), so the value is saved — the defect is the order
(stores, then restore), and the frame-relative addressing of the stores. GCC refuses this clobber; tcc accepts it and
miscompiles.

The sibling report (`asm-r-operand-allocated-to-frame-pointer-r7.md`, fixed: an "r" operand is no longer allocated to
r7 in a frame-pointer function) noted this exposure in passing — "A `"r7"` clobber in such a function has the same
exposure (not tried); GCC refuses it." The operand-allocation half is fixed; this clobber half is not.

## Reproducer

```c
// expect: 1 5
#include <stdio.h>
__attribute__((noinline)) void use(int *p) { printf("%d ", p[1]); }
__attribute__((noinline)) int f(int n, int *v)
{
  volatile int *buf = __builtin_alloca(n * sizeof(int));
  int out[2] = {0, 0};
  buf[0] = 5;
  __asm__ volatile("mov %0, %1\n mov r7, #99" : "=&r"(out[1]) : "r"(v[0]) : "r7");
  use(out);
  printf("%d\n", buf[0]);
  return 0;
}
int main(void)
{
  int v[8] = {1, 2, 3, 4, 5, 6, 7, 8};
  return f(4, v);
}
```

| level | output |
| --- | --- |
| expected | `1 5` |
| tcc -O0, -O1, -O2, -Os | `0 5` |

-O1 code (the store at 0x56 goes to 99+12, not to out[1]):

```
stmdb sp!,{r7}      ; asm prologue saves the clobbered r7
mov   r0,r1         ; the body: mov %0,%1
mov.w r7,#99        ; the body: clobbers r7 (declared "r7")
str   r0,[r7,#12]   ; output store to out[1]'s frame slot -- through the CLOBBERED r7
ldmia.w sp!,{r7}    ; r7 restored -- one store too late
```

A clobber that the body does not actually perform (just `"r7"` in the list, body not writing it) is unaffected: r7
still holds the frame base when the stores run. The defect needs the body to write r7.

## Root cause

backend/arch/arm/thumb/arm-thumb-asm.c, `asm_gen_code`: the epilogue (`is_output` pass) emits the output stores
first and the `saved_regset` restore (`ldmia sp!`, the `/* generate reg restore code */` block at the end of the
function) second. `saved_regset` covers the clobbered callee-saved registers (`reg_saved[]` = r4..r11), so r7 is
pushed in the prologue and popped in the epilogue — but in a frame-pointer function the output stores address frame
slots through r7 (`[r7, #off]`: the ST_HOME/`tcc_gen_mach_store_from_reg` path, and the same `need_frame_pointer ?
R_FP : R_SP` addressing `subst_asm_operands` uses for "m" operands), so a body that writes r7 turns every such store
into a wild store. Without a frame pointer the stores are SP-relative and the clobber is harmless.

## Regression lock

`tests/ir_tests/1059_asm_r7_clobber_output_store_before_restore.c`, registered strictly xfail against this report
(fails at every level: `0 5` instead of `1 5`).

## Likely fix

Two directions, not tried:

1. Refuse it, as GCC does: an asm clobber list naming r7 in a frame-pointer function is an error ("cannot clobber
   the frame pointer"). The constraint solver already marks clobbered registers allocated, so the operand side is
   covered; only the diagnostic is missing.
2. Keep accepting it: in a frame-pointer function, restore the clobbered callee-saved registers BEFORE the output
   stores (split or reorder the epilogue), so the frame-relative stores see a valid r7. The stores read the output
   registers, not r7, so the order is safe; the parked-store mechanism must stay properly nested around it.