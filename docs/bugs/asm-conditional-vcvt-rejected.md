# Inline asm refuses a conditional `vcvt` inside an IT block (`vcvtne.s32.f32`)

**Status:** open · **Severity:** rejects valid program (compile error) · **Found:** 2026-12-14 (Sonnet review of `asm_opcode`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`it ne; vcvtne.s32.f32 s0, s0` stops with `unsupported VFP instruction 'vcvtne.s32.f32'`.
GNU as assembles it (`bf18`, `eebd 0ac0`).

## Reproducer
out/vcvtcc.c (judge verdict `error`):

```c
// float-abi: hard
// expect: 2
// expect: 40200000
#include <stdio.h>
__attribute__((noinline)) static unsigned f(unsigned bits, int c)
{
  unsigned r;
  __asm__ volatile("vmov s0, %1\n\tcmp %2, #0\n\tit ne\n\tvcvtne.s32.f32 s0, s0\n\tvmov %0, s0"
                   : "=r"(r) : "r"(bits), "r"(c) : "s0", "cc");
  return r;
}
int main(void)
{
  printf("%x\n", f(0x40200000u, 1));
  printf("%x\n", f(0x40200000u, 0));
  return 0;
}
```

| build | result |
|---|---|
| stated (GNU as assembles the asm) | `2`, `40200000` |
| tcc -O0, -O1, -O2, -Os | `error: unsupported VFP instruction 'vcvtne.s32.f32'` |

## Root cause
Pass: none (inline assembler). source/backend/arch/arm/thumb/arm-thumb-asm.c: `asm_opcode` line 4372 passes the unstripped
mnemonic (`orig_token_str`) to `thumb_vcvt_opcode`, which takes every letter between `vcvt`
and the first `.` as a rounding mode (`thumb_vcvt_opcode`, lines 3467-3481): length 6 gives mode 0, not in
`ranpm`, so it errors. The same holds for `vcvtreq` and for `vcvteq.f32.s32`.

Missing condition: the condition code must be removed from the mnemonic before the rounding-mode
letter is read.

## Regression lock
none

## Likely fix
In `thumb_vcvt_opcode` strip a trailing condition code (from `cond_names`) from the part before
the first `.`, then look for `r` (the only mode that may carry a condition; `a/n/p/m` may not).

**Fix complexity:** S
