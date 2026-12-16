# An inline-asm VFP register clobber is recorded as a core register: s16-s31 are not saved

**Status:** open · **Severity:** correctness (miscompile, ABI break; rejects valid program) · **Found:** 2026-12-16 (Sonnet review of `asm_gen_code`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-sonnet-5-5 (verification)

## Summary
A function whose asm declares `"s16"` clobbered returns with s16 changed, although AAPCS-VFP makes s16-s31
callee-saved. The clobber name of a VFP register is turned into its VFP index and stored in the array of core
registers. So `"s4"` saves r4, `"d8"` saves r8, `"s0"`-`"s15"` take r0-r15 away from the operands, and
`"s16"`-`"s31"` write past the end of the array. No VFP register is ever saved.

## Reproducer

`out/vfp.c`. Judge verdict: `o0`. The caller keeps a value in s16 across a call, as GCC-built code does.

```c
// float-abi: hard
// expect: 42
#include <stdio.h>
void clob(void)
{
  __asm__ volatile("vmov s16, %0" : : "r"(0) : "s16");
}
__attribute__((noinline)) int f(void)
{
  int r;
  __asm__ volatile("vmov s16, %1\n bl clob\n vmov %0, s16" : "=r"(r) : "r"(42)
                   : "r0", "r1", "r2", "r3", "r12", "lr", "s16", "memory");
  return r;
}
int main(void)
{
  printf("%d\n", f());
  return 0;
}
```

| build (-mfloat-abi=hard -mfpu=fpv5-sp-d16) | output |
|---|---|
| stated | `42` |
| tcc -O0, -O1, -O2, -Os | `0` |

`clob` has no `vpush`/`vstmdb`. Object code (-O0 and -O2) of empty asm statements with one clobber:
`"s16"`, `"s31"`, `"d15"`: only `bx lr`; `"s4"`: `stmdb sp!, {r4}`; `"d8"`: `stmdb sp!, {r8}`.

Second symptom (`out/v_fpclob.c`, judge verdict `error`; arm-none-eabi-gcc compiles it):

```c
__asm__ volatile("mov %0, %1" : "=r"(r) : "r"(x)
                 : "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11", "s12", "s13", "s14", "s15");
```
`error: asm constraint 0 ('=r') could not be satisfied`.

## Root cause
Pass: none (inline assembler).
- source/backend/arch/arm/thumb/arm-thumb-asm.c, `asm_parse_regvar` (lines 1481-1488) returns `t - TOK_ASM_s0` or
  `t - TOK_ASM_d0` for a VFP name; `asm_clobber` (line 1428) does `clobber_regs[reg] = 1` with it. The array has
  `NB_ASM_REGS` = 16 entries (source/frontend/tccasm.c, `uint8_t clobber_regs[NB_ASM_REGS]`), so indices 16-31 are
  out of bounds (read from the source; no visible effect was observed).
- same file, `asm_gen_code` (line 437): `reg_saved[]` lists r4-r11 only, so there is no VFP save at all.

Missing condition: a VFP clobber must be recorded as a VFP register, and every callee-saved VFP register the
statement clobbers must be preserved for the caller.

## Regression lock
none

## Likely fix
Give VFP clobbers their own mask in `asm_clobber`, and VPUSH/VPOP the clobbered d8-d15 around the statement in
`asm_gen_code` (adding the bytes to `asm_save_sp_bias`), or have the function prologue save them.

**Fix complexity:** M
