# Inline asm `vcmpe` is assembled as `vcmp`: a quiet NaN does not raise Invalid Operation

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-14 (Sonnet review of `asm_opcode`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`vcmpe.f32 s0, s1` assembles to `eeb4 0a60`, which is `vcmp.f32`. GNU as gives `eeb4 0ae0`
(E bit set). No diagnostic. With a quiet NaN operand FPSCR.IOC stays 0 where it must be 1.

## Reproducer
out/vcmpe.c (judge verdict `o0`):

```c
// float-abi: hard
// expect: vcmp 0
// expect: vcmpe 1
#include <stdio.h>
__attribute__((noinline)) static unsigned quiet(unsigned bits)
{
  unsigned r;
  __asm__ volatile("vmov s0, %1\n\tvmsr fpscr, %2\n\tvcmp.f32 s0, s0\n\tvmrs %0, fpscr"
                   : "=r"(r) : "r"(bits), "r"(0u) : "s0");
  return r & 1u;
}
__attribute__((noinline)) static unsigned signalling(unsigned bits)
{
  unsigned r;
  __asm__ volatile("vmov s0, %1\n\tvmsr fpscr, %2\n\tvcmpe.f32 s0, s0\n\tvmrs %0, fpscr"
                   : "=r"(r) : "r"(bits), "r"(0u) : "s0");
  return r & 1u;
}
int main(void)
{
  printf("vcmp %u\n", quiet(0x7fc00000u));
  printf("vcmpe %u\n", signalling(0x7fc00000u));
  return 0;
}
```

| build | output / code |
|---|---|
| stated (GNU as encoding) | `vcmp 0`, `vcmpe 1` |
| tcc -O0 (run) | `vcmp 0`, `vcmpe 0` |
| tcc -O1, -O2, -Os (object code, not run) | both statements are `vcmp.f32 s0, s0` |

## Root cause
Pass: none (inline assembler). source/backend/arch/arm/thumb/arm-thumb-asm.c: `asm_opcode`
line 4355 sends every mnemonic that starts with `vcmp` to `thumb_vcmp_opcode` (lines 3242-3264), which skips the `.f32` suffix, picks
the size and calls `th_vcmp_f`; the `e` is never looked at.

Missing condition: the letter `e` after `vcmp` must select the signalling encoding (or the
mnemonic be refused).

## Regression lock
none

## Likely fix
In `thumb_vcmp_opcode` set bit 7 of the opcode for `vcmpe`. Test the mnemonic with the condition
removed: `vcmpeq` is `vcmp` + `eq`, `vcmpeeq` is `vcmpe` + `eq`.

**Fix complexity:** S
