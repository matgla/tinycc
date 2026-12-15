# Inline asm refuses a conditional `vcvt` inside an IT block (`vcvtne.s32.f32`)

**Status:** ready to verify · **Severity:** rejects valid program (compile error) · **Found:** 2026-12-14 (Sonnet review of `asm_opcode`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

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

## Fix (ready to verify)

- Problem: `thumb_vcvt_opcode` (source/backend/arch/arm/thumb/arm-thumb-asm.c) read the
  rounding-mode letter from the unstripped mnemonic: for `vcvtne.s32.f32` the part before the
  first `.` is `vcvtne` (6 letters), which is neither the bare `vcvt` (4) nor a mode letter (5),
  so every conditional form (`vcvtne`, `vcvteq`, `vcvtreq`, ...) hit the
  "unsupported VFP instruction" error.
- Change: before the rounding-mode check, a trailing two-letter condition code (from `cond_names`)
  is stripped from the part before the first `.`: `vcvt{cond}` becomes the plain instruction and
  `vcvtr{cond}` keeps mode `r`. A condition may only combine with `r` (FPSCR rounding); a
  directed-rounding mode (`a`/`n`/`m`/`p`) plus a condition is still an error, as is an unknown
  suffix. No condition bits are encoded: a T32 VFP instruction carries no condition field -- the
  report's own GNU as evidence (`bf18` + `eebd 0ac0`, the same word as the unconditional `vcvt`)
  and the QEMU run of the reproducer confirm the IT block supplies the condition.
- Test: tests/ir_tests/1012_asm_conditional_vcvt.c (the report's reproducer unchanged, plus the
  plain `vcvt.s32.f32`, `vcvteq.f32.s32` under `it eq` and `vcvtreq.s32.f32` neighbours). On the
  unfixed compiler it fails at every level: pytest shows `4 failed` with
  `error: unsupported VFP instruction 'vcvtne.s32.f32'`, and basecheck shows `base: ERROR` at
  -O0/-O1/-O2/-Os (basecheck counts a compile rejection as ERROR, not FAIL, for this bug kind);
  on the fixed compiler it passes at all four levels (QEMU: `2`, `40200000`, ... as the report
  states GNU as produces).
- Code size: finish.py totals +0 / +0.000% at -O1, -O2 and -Os, no function grew (the only new
  functions are the five of the new test itself).
- Not covered: a conditional `vcvt` *outside* an IT block is now silently accepted as the
  unconditional instruction; the general "conditional mnemonic outside an IT block must be an
  error" check is the open report
  docs/bugs/asm-conditional-bl-bx-blx-condition-dropped.md. The half-precision/fixed-point vcvt
  forms (asm-vcvt-half-fixed-forms-rejected.md) and the `vcmp` zero form
  (asm-vcmp-zero-form-rejected.md) are separate open reports and still rejected.
