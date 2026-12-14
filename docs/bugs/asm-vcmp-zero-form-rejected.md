# Inline asm refuses the compare-with-zero form `vcmp.f32 s0, #0.0`

**Status:** open · **Severity:** rejects valid program (compile error) · **Found:** 2026-12-14 (Sonnet review of `asm_opcode`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`vcmp.f32 s0, #0.0` stops with `invalid number syntax`, `vcmp.f32 s0, #0` with
`expected source VFP s register`. GNU as assembles both to `eeb5 0a40`.

## Reproducer
out/vcmpz.c (judge verdict `error`):

```c
// float-abi: hard
// expect: 1 0
#include <stdio.h>
__attribute__((noinline)) static unsigned f(unsigned bits)
{
  unsigned r;
  __asm__ volatile("vmov s0, %1\n\tvcmp.f32 s0, #0.0\n\tvmrs %0, fpscr\n\tlsr %0, %0, #30\n\tand %0, %0, #1"
                   : "=r"(r) : "r"(bits) : "s0", "cc");
  return r;
}
int main(void)
{
  unsigned a = f(0u);
  unsigned b = f(0x3f800000u);
  printf("%u %u\n", a, b);
  return 0;
}
```

| build | result |
|---|---|
| stated | `1 0` |
| tcc -O0, -O1, -O2, -Os | `error: invalid number syntax` |

## Root cause
Pass: none (inline assembler). source/backend/arch/arm/thumb/arm-thumb-asm.c `asm_opcode` line 4355 sends `vcmp` to
`thumb_vcmp_opcode`, which requires two VFP registers (`process_operands` then `thumb_vfp_expect_operand` on both, lines 3252-3261).

Missing condition: a second operand of `#0` / `#0.0` must select the compare-with-zero encoding.

## Regression lock
none

## Likely fix
Recognise `#0` / `#0.0` before `process_operands` and add the with-zero encoder (opc2 = 0101).

**Fix complexity:** M
