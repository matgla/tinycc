# __builtin_prefetch of a stack-passed pointer parameter is refused at -O0: "unsupported operand type for __builtin_prefetch"

**Status:** open · **Severity:** rejects valid program (compile error at -O0) · **Found:** 2026-12-11 (Sonnet review of `tcc_gen_machine_prefetch_mop`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`tcc_gen_machine_prefetch_mop` handles the address operand kinds REG, SPILL, IMM, SYMBOL and FRAME_ADDR only. At -O0
a pointer parameter passed on the stack (5th and later integer argument) reaches it as `MACH_OP_PARAM_STACK`, falls
into the default case and the compile stops with an error. At -O1 and up the same operand arrives in a register
and the program compiles and runs correctly.

## Reproducer
`out/q2.c` (also `out/q3.c`, `out/p5.c`):
```c
#include <stdio.h>
__attribute__((noinline)) int f(int*a,int*b,int*c,int*d,int*e,int n){
  int s=0;
  for(int x=0;x<n;x++){ __builtin_prefetch(e,1); s+=a[x]+b[x]+c[x]+d[x]+e[x];}
  return s;}
int main(void){int v[5][4];for(int k=0;k<5;k++)for(int i=0;i<4;i++)v[k][i]=k*i+1;
 printf("%d\n",f(v[0],v[1],v[2],v[3],v[4],4));return 0;}
```

| | output |
|---|---|
| gcc -O2, clang -O2, clang (ASan, UBSan) | `80` |
| tcc -O0 | `q2.c:5: error: unsupported operand type for __builtin_prefetch` |
| tcc -O1, -O2, -Os | `80` |

Judge verdict `error` (tcc -O0); the other levels were run on QEMU (mps2-an505, `tcc_run`). q3.c (stack parameter
`h`, 7 pointer parameters) gives the same error at -O0 and `74` at -O1/-O2/-Os.

## Root cause
Pass: none (Thumb code generation, no TCC_DISABLE_PASS gate).
- source/backend/arch/arm/thumb/arm-thumb-call.c:5226-5296 (`tcc_gen_machine_prefetch_mop`): no case for
  `MACH_OP_PARAM_STACK` (nor `MACH_OP_CHAIN_REL`, `MACH_OP_VFP_REG`); the default at line 5295 calls `tcc_error`.
- Shown under gdb on armv8m-tcc: at entry of `tcc_gen_machine_prefetch_mop` for q2.c the operand's kind byte is 6
  (`MACH_OP_PARAM_STACK`, source/ir/machine_op.h:62) at -O0 and 1 (`MACH_OP_REG`) at -O1.
- Missing condition: an operand that holds the pointer value in the caller's argument frame must be loaded into a
  scratch register (as `tcc_machine_load_*` does for PARAM_STACK elsewhere, e.g. arm-thumb-mem.c:173) before the PLD.

Inference, by reading only (PLD is a hint, nothing observable): the SPILL case (5235-5253) prefetches the spill
slot's own address FP+offset, not the pointer stored in it; the FRAME_ADDR case computes the SP-relative offset (5277)
before `get_scratch_reg_with_save` (5281), which may push and move SP by 4.

## Regression lock
none

## Likely fix
Add a `MACH_OP_PARAM_STACK` case (and SPILL with a load) that loads the pointer value into a scratch register and
emits `PLD [scr]`; or, since PLD is only a hint, emit nothing for operand kinds that cannot be addressed cheaply
instead of erroring.

**Fix complexity:** S
