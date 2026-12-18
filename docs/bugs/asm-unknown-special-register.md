# asm: unknown special register name in mrs/msr is silently encoded as SYSm 0xff

**Status:** open · **Severity:** correctness (missing diagnostic, wrong code) · **Found:** 2026-12-10 (Sonnet review of `mrs_emit`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`mrs r0, bogusreg` / `msr bogusreg, r0` in inline asm is accepted without any diagnostic, and an instruction with
SYSm = 0xff (no special register on ARMv8-M; UNPREDICTABLE) is emitted. GNU as rejects both lines
(`Error: syntax error -- 'mrs r0,bogusreg'`).

## Reproducer
```c
// diag: -Wall
#include <stdio.h>
__attribute__((noinline)) unsigned f(void)
{
  unsigned v;
  __asm__ volatile("mrs %0, bogusreg" : "=r"(v)); // expect-error: special
  return v;
}
int main(void)
{
  printf("%d\n", (int)(f() != 0));
  return 0;
}
```

| build | result |
|---|---|
| expected (GNU as) | error: unknown special register |
| tcc -O0 / -O1 / -O2 / -Os | compiles, no diagnostic |

Judge: `o0  a.c host (0, '6: error: special'), tcc -O0 (0, '')`.
The bug-desk task built from this block checks the rejection (`[compile-error special]` in the hidden `.expect`,
test_qemu.py): after the fix the block must fail to compile with "special" in the message (e.g. `unknown special
register 'bogusreg'`); msr with the same name too.
Disassembly at -O0 (with an added `msr bogusreg, %0`): `f3ef 80ff  mrs r0, <SYSm 0xff>` and `f380 88ff  msr <SYSm 0xff>, r0`.

## Root cause
Pass: none (inline assembler).
source/backend/arch/arm/thumb/arm-thumb-asm.c:3525 `thumb_parse_special_register` returns 0xff for any name it does
not recognise (line 3634); `thumb_mrs_opcode` (3661) and `thumb_msr_opcode` (3673) pass that value straight to
`th_mrs` / `th_msr` (thop_mrs.c:57, 62), whose emitters `mrs_emit` / `msr_emit` (thop_mrs.c:30, 42) OR it in.
For msr, `thumb_parse_special_register_mask` also falls back to mask 2 for any name (3659).
Missing condition: the special-register name must be a known one (0xff rejected with an error) before th_mrs/th_msr emit.

## Regression lock
none.

## Likely fix
In thumb_mrs_opcode / thumb_msr_opcode: `if (specreg == 0xff) tcc_error("unknown special register '%s'", get_tok_str(tok, NULL));`.
Optionally assert in mrs_emit/msr_emit that sysm < 256, mask < 4 and the core register is not 13/15.
(Side note, not shown by a program: the parser matches with strstr, so any name containing e.g. "control" is accepted.)

**Fix complexity:** S
