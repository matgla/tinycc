# Call through a constant address is emitted as a PC-relative branch; far addresses ICE

**Status:** open · **Severity:** correctness (miscompile: wrong call target; compiler ICE) · **Found:** 2026-12-11 (Sonnet review of `gcall_or_jump_mop`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`((int (*)(int))0x20000100)(x)` (a valid call through an absolute address) reaches `gcall_or_jump_mop` as a
`MACH_OP_IMM` target. That branch treats the value as a displacement from the current position
(`th_encbranch(ind, ind + val)`), so the BL goes to `here + val`, not to `val`. When `here + val` is out of BL range,
`th_bl_t1` yields opcode 0 and `ot_check` stops with an internal error.

## Reproducer
`out/t8.c` (the call is behind a runtime test, so the hosts never execute it):
```c
#include <stdio.h>
typedef int (*fn)(int);
__attribute__((noinline)) int a1(int x,unsigned long addr){ if(addr==0) return ((fn)0x20000100)(x)+1; return x; }
int main(void){ printf("%d\n",a1(3,5)); return 0; }
```

| build | result |
|---|---|
| hosts (gcc, clang) | compile, print 3 |
| tcc -O0 / -O1 / -Os | `t8.c:3: error: compiler_error: received invalid opcode: 0x0` |

Judge: `error t8.c tcc -O0: ... compiler_error: received invalid opcode: 0x0` (`out/t9.c`, three variants, the same
error at line 4).

Near address, `out/t10.c` (`((fn)0x100)(x)`): compiles at every level, but the call is PC-relative with no relocation:
-O0 `12: f000 f87e  bl 112 <b1+0x112>`, -O1/-O2 `10: f000 f87e  bl 110 <b1+0x110>` (target = call site + 0x100).
arm-none-eabi-gcc -O1: `mov.w r3, #256; blx r3`.

## Root cause
Pass: none (Thumb backend).
source/backend/arch/arm/thumb/arm-thumb-frame.c:1292-1304, `gcall_or_jump_mop`, the `MACH_OP_IMM` branch:
`th_encbranch(ind, ind + (int32_t)target.u.imm.val)` treats an absolute address as a relative displacement, and
`ot_check(th_bl_t1(imm))` raises the ICE when the encoding fails.
Missing condition: a constant call target is an absolute address; it must be materialised in a register and called
through BLX (BX for a tail jump), never added to `ind`.

## Regression lock
none.

## Likely fix
Drop the IMM fast path and fall through to the register path (`mach_ensure_in_reg` has `MACH_OP_IMM` support in the
backend; inference, not tried), giving `mov/ldr rX, =val; blx rX` as gcc does. The value is used as given (gcc does
not set bit 0).

**Fix complexity:** S
