# `.balign`/`.align`/`.p2align` in a code section pad with the Thumb `nop` encoding (0xbf00) on the non-Thumb targets too

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-13 (reading `asm_parse_directive` while fixing `asm-balign-pads-code-with-zeros.md`) · **Reported by:** qwen4-35b-iq4_xs

## Summary
The fix for `asm-balign-pads-code-with-zeros.md` pads an `SHF_EXECINSTR` section's alignment gap with Thumb `nop`
(`0xbf00` halfwords, leading `0x00` byte if `ind` is odd) whenever no fill value is given. That encoding is right for
this tree's product (`armv8m-tcc`, `TCC_TARGET_ARM_THUMB`) but wrong for the other target configurations the Makefile
still defines, and the frontend is shared:

- `x86_64-tcc` (`make x86_64-tcc`): GAS pads code with `0x90` (1-byte `nop`). `0xbf00` decodes as `add bh,
  [rdi+disp32]` — it consumes 6 bytes, writes memory or faults.
- The legacy ARM DEF variants (`DEF-arm-fpa`/`arm-vfp`/`arm-eabi`/`arm-eabihf`: `TCC_TARGET_ARM` without
  `TCC_TARGET_ARM_THUMB`, ARM mode): the ARM-mode `nop` is `0xe1a00000` (4 bytes).

Before that fix these targets zero-filled the gap, which is wrong there too (0x0000 executes as `add [rax], al` on
x86-64 and as an ANDS-forming opcode in ARM mode, clobbering flags/memory). So this is a sibling of the fixed bug —
the same missing check ("executable section → pad with the target's nop"), a shape the report does not show.

## Reproducer
None run: found by reading. `x86_64-tcc` is not part of this tree's test flow, so the shape was not executed. Any
inline asm of x86_64-tcc that puts `.balign 4` between a flag-setting instruction and a conditional branch hits it,
the same way the Thumb reproducer of `asm-balign-pads-code-with-zeros.md` does.

## Root cause
Pass: none (integrated assembler).
`source/frontend/tccasm.c:asm_parse_directive`: the `nop_pad` fill added for the Thumb bug hardcodes the `0xbf00`
halfword (and the odd-`ind` leading byte) for every executable section, with no target condition. Missing condition:
the nop encoding depends on the target (Thumb 0xbf00 halfword, x86-64 0x90 byte, ARM mode 0xe1a00000 word).

## Regression lock
none (the Thumb behaviour is locked by tests/ir_tests/1007_asm_balign_pads_code_with_zeros.c and must keep passing)

## Likely fix
Choose the fill by target: keep the current `0xbf00` halfword path for `TCC_TARGET_ARM_THUMB`, pad with `0x90` bytes
for `TCC_TARGET_X86_64`, `0xe1a00000` words for ARM mode — or, until those are handled, gate the `nop_pad` path on
`TCC_TARGET_ARM_THUMB` so the other targets keep their (equally wrong, but unchanged) zero fill.

**Fix complexity:** S