# `.balign`/`.align`/`.p2align` in a code section pad with zero bytes, which execute as `movs r0, r0` and clobber the flags

**Status:** ready to verify · **Severity:** correctness (miscompile) · **Found:** 2026-12-07 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
An alignment directive without a fill value, in an executable section, writes 0x00 bytes. In Thumb 0x0000 is
`movs r0, r0`: it executes and sets N and Z from r0. GAS pads Thumb code with `nop` (0xbf00). Flags live across the
directive are lost. Whether padding is needed depends on the length of the code before the asm, so the result changes
with the -O level: wrong at -O1 and up in one program, wrong at -O0 too in near variants.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) int f(int a, int b)
{
  int r;
  a = a + 1 - 1;
#ifdef __arm__
  __asm__ volatile("it al\n moval r3, r3\n cmp %1, %2\n .balign 4\n bne 1f\n mov %0, #1\n b 2f\n1: mov %0, #0\n2:" : "=&r"(r) : "r"(a), "r"(b) : "cc", "r3");
#else
  __asm__ volatile("cmpl %2, %1\n .balign 4\n jne 1f\n movl $1, %0\n jmp 2f\n1: movl $0, %0\n2:" : "=&r"(r) : "r"(a), "r"(b) : "cc");
#endif
  return r;
}
int main(void)
{
  printf("%d\n", f(5, 5));
  printf("%d\n", f(5, 6));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) (x86 branch of the asm) | `1 0` |
| tcc -O0 | `1 0` |
| tcc -O1, -O2, -Os | `0 0` |

Judge verdict `hit` (out/h_al0_3.c; out/h_al0_5.c the same). The hosts run the x86 form of the asm, so the expected
value rests on GAS semantics (`.balign` in code pads with nop), not on an ARM host run.
objdump of `f` at -O1: `cmp r1, r2` at 0x8, then `0000 movs r0, r0` at 0xa, then `bne.w` at 0xc; r0 holds 5, so Z is
cleared and `bne` is always taken. At -O0 the `cmp` lands at 0xe and `bne.w` at 0x10: no padding.
Without the `a = a + 1 - 1;` line (out/al0.c, alhit.c, h_al0_1/2/4/6.c, h_al1_3/5.c) -O0 is wrong too (`0 0`, judge `o0`).

## Root cause
Pass: none (integrated assembler).
`source/frontend/tccasm.c:asm_parse_directive`, line 704 `v = 0;` and line 717 `memset(ptr, v, size);` (zero_pad
block 709-721): the fill is 0 whether or not the section has `SHF_EXECINSTR`.
Missing condition: zero fill is right only for padding that is never executed; a code section with no explicit fill
value must be padded with `nop`.

## Regression lock
none

## Likely fix
For align/balign/p2align with no fill argument in an `SHF_EXECINSTR` section, emit `0xbf00` halfwords (a zero byte
first if `ind` is odd). Leave `.skip`, `.space`, `.org` and explicit fills as they are.

**Fix complexity:** S

## Fix (ready to verify)

- Problem: `asm_parse_directive` (source/frontend/tccasm.c) filled every alignment padding without an explicit fill
  value with 0x00 bytes, executable sections included. In Thumb 0x0000 executes as `movs r0, r0`: it sets N and Z from
  r0, so flags living across the directive are lost and the following conditional branch goes the wrong way.
- Change: `.align`/`.balign`/`.p2align` with no fill argument in a section with `SHF_EXECINSTR` now pad with Thumb
  `nop` (`0xbf00` halfwords, one `0x00` byte first when `ind` is odd so the nops stay halfword aligned), like GAS.
  `.skip`/`.space`/`.org`, explicit fill values and non-executable sections keep their zero fill; `size == 0`
  (`.balign 1`, already aligned) writes nothing.
- Test: tests/ir_tests/1007_asm_balign_pads_code_with_zeros.c — the report's reproducer unchanged (fails on the
  unfixed compiler at -O1, -O2, -Os; -O0 passes there because the reproducer's code lands so that no padding is
  emitted) plus a neighbouring case: `.balign` with no fill in a data section still pads with zero bytes.
- Code size: finish.py totals -O1 7289802 -> 7289802 (+0), -O2 6214502 -> 6214502 (+0), -Os 6053738 -> 6053738 (+0);
  no existing function grew (the 4 "new" functions are the new regression test's own). The fix only changes padding
  bytes the assembler emits, never generated code.
- Not covered: the fix hardcodes the Thumb nop encoding, as the report's likely fix says. On this tree's non-Thumb
  target configurations (x86_64-tcc, the legacy ARM-mode DEF variants) code-section padding now gets `0xbf00`, which
  is wrong there just as zero was — reported separately as
  docs/bugs/asm-balign-code-pad-non-thumb-targets.md. `.org`/`.skip`/`.space` keep zero fill per the report (GAS
  zero-fills those too).
