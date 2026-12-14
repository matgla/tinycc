# A cross-region `bl sym+N` is redirected to a range veneer that ignores the addend: the branch lands inside the veneer

**Status:** open · **Severity:** correctness (miscompile: wrong link of valid asm, crash) · **Found:** 2026-12-11 (Sonnet review of `arm_add_range_veneers`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`arm_add_range_veneers` retargets an R_ARM_THM_PC22 / R_ARM_THM_JUMP24 relocation whose callee lies in a far memory
region (RAM caller, flash callee under the mps2-an505 script) to a veneer `ldr.w pc, [pc, #0]` + the callee address.
The relocation's addend (REL: the implicit addend in the BL/B.W, `target+2` assembles as `f7ff ffff` instead of
`f7ff fffe`, the same with GNU as and tcc's assembler) stays in the instruction, so after the retarget it applies to
the veneer: `bl target+2` branches to `veneer+2`, the middle of the `ldr.w`, and the veneer's literal holds only
`target|1`, not `target+2`.

## Reproducer
`out/b1.c`:
```c
#include <stdio.h>
// expect: 15
// expect: 14
__asm__(
  ".text\n.thumb\n.syntax unified\n"
  ".global target\n.thumb_func\ntarget:\n"
  " adds r0, r0, #1\n"
  " adds r0, r0, #10\n"
  " bx lr\n"
  ".section .data.fastx,\"ax\"\n.thumb\n.global fastcall\n.thumb_func\nfastcall:\n"
  " push {lr}\n"
  " bl target+2\n"
  " pop {pc}\n"
  ".global fastcall0\n.thumb_func\nfastcall0:\n"
  " push {lr}\n"
  " bl target\n"
  " pop {pc}\n"
  ".text\n");
int fastcall(int);
int fastcall0(int);
int main(void)
{
  printf("%d\n", fastcall(5));
  printf("%d\n", fastcall0(3));
  return 0;
}
```

| | output |
|---|---|
| expected (stated: `bl target+2` skips the first `adds`) | `15` `14` |
| tcc -O0 (judge verdict `o0`), -O1, -Os (QEMU `tcc_run`) | rc 1, no output: `HardFault: PC=0x800004BA` (RAM, in `.data.fastx`), BFAR=0x50C00000 |
| `out/b2.c`: the same with `bl target` | `16` `14` (right) |
| `out/b3.c`: `bl target+2` with `fastcall` in `.text` (same region, no veneer) | `15` `14` (right) |

b3.c is the control: the same branch with an addend links right when no veneer is made (judge: lines 1015-1034 did
not run), so the veneer is what breaks it.

## Root cause
Pass: none (linker, source/backend/arch/arm/arm-link.c).
`arm_add_range_veneers`, line 1034: `rel->r_info = ELFW(R_INFO)(veneer_of[sym_index], type);` replaces the symbol
and keeps the instruction's addend; the veneer literal (line 1028, R_ARM_ABS32 of `sym_index`) carries the bare
symbol. Veneers are keyed by symbol only (`veneer_of[sym_index]`).
Missing condition: a branch whose addend is not the plain PC bias (-4) must not be redirected to a veneer of the bare
symbol. That the crash is the landing at `veneer+2` is an inference from the encoding (not traced in the binary).
`arm_add_hot_text_veneers` (line 875) retargets the same way and probably has the same gap (not run).

## Regression lock
none

## Likely fix
Decode the branch's implicit addend; if it is not -4, either keep the direct branch (and let the range check report
it) or key the veneer on (symbol, addend), put `sym + addend + 4` in the literal and reset the instruction's addend
to -4.

**Fix complexity:** M
