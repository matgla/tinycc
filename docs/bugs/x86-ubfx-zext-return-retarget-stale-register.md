# x86_64: `UBFX; ZEXT; RETURNVALUE` returns the unmasked input (fused ZEXT dropped after return-register retarget)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `x86_data_processing_mop_impl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When a UBFX feeds only a ZEXT whose result is returned, the UBFX writes one register and the function returns another.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) long long h1(unsigned x) { return (long long)(int)((x >> 4) & 0xfff); }
int main(void) { printf("%lld\n", h1(0xabcdu)); return 0; }
```
Target x86_64 (x86_64-tcc -ccompat). Program: `out/d1.c` (also the first line of `out/d.c`).

| compiler | output |
|---|---|
| hosts (gcc -O2, clang -O2, clang ASan/UBSan), tcc -O0 | `2748` |
| tcc -O1, -O2, -Os | `43981` (the input) |

-O1 code of `h1`:

```
mov  %rdi,%rax
mov  %eax,%ecx ; shr $0x4,%rcx ; and $0xfff,%ecx    # result in rcx
leave ; ret                                         # returns rax = x
```
Final IR: `T1 <-- P0 UBFX #388 ; T2 <-- T1 (ZEXT) ; RETURNVALUE T2`.

## Root cause
Pass: none (codegen: `source/ir/codegen.c` with `source/backend/arch/x86_64/x86_64-gen.c`).

- At the UBFX, `x86_ubfx_mop_impl` (x86_64-gen.c:2734) asks `x86_ext_pair_direct(ir, z)` for the ZEXT's register and gets rcx.
- At the ZEXT, `decode_mop_args` runs `ir_codegen_before_ret_peephole` (called at codegen.c:3428), which rewrites T2's allocation to rax
  (`li->allocation.r0 = REG_IRET`, codegen.c:2739).
- `tcc_gen_machine_assign_mop_ex` (x86_64-gen.c:1544-1548) asks `x86_ext_pair_direct` again, now gets rax, sees `dest == r` and emits nothing.

Traced with gdb: `x86_ext_pair_direct(2)` returns 1 during the UBFX and 0 during the ZEXT.

Missing condition: the register the UBFX wrote into must be the one the ZEXT later assumes it wrote, but the ZEXT's allocation can be retargeted between the two decodes.

`x86_load_ubfx_reg` (x86_64-gen.c:2058, used at 1620 and 2729) decodes the same way and is likely affected too (not tested).

## Regression lock
None.

## Likely fix
In `x86_ubfx_feeds_zext`, refuse when the instruction after the ZEXT is a RETURNVALUE of its dest (the case the before-return peephole retargets). Alternatively record the register chosen at the UBFX and have the ZEXT move from that one.

**Fix complexity:** S
