# Inline asm `dmb ish` / `dmb st` / `dsb ishst` is rejected: only `sy` is recognised as a barrier option

**Status:** open · **Severity:** correctness (valid asm rejected) · **Found:** 2026-12-09 (Sonnet review of `thumb_dsb_opcode`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GNU as accepts `dmb ish`, `dmb st`, `dsb ishst`, ... (and `#15`). tcc only consumes the token `sy`/`SY`; any other
option stays in the token stream and the statement fails with "end of line expected". The encoders also always use
option 0xf, so even `dmb #15` is rejected.

## Reproducer
`out/dmb_ish.c` (stated output `42`), judge verdict `error` at -O0:
```c
#include <stdio.h>
__attribute__((noinline)) int f(int x)
{
  __asm__ volatile("dmb ish" ::: "memory");
  return x + 1;
}
int main(void) { printf("%d\n", f(41)); return 0; }
// expect: 42
```

| | output |
|---|---|
| expected | `42` |
| tcc -O0 | `dmb_ish.c:6: error: end of line expected` |

arm-none-eabi-as: `dmb ish` -> f3bf 8f5b, `dsb ishst` -> f3bf 8f4a, `dmb #15` -> f3bf 8f5f; tcc rejects all three
("end of line expected").

## Root cause
Pass: none (inline assembler).
source/backend/arch/arm/thumb/arm-thumb-asm.c:1990 and 2010: `strcmp(target, "sy") == 0 || "SY"`; the option is
hard-wired to `fullsystem = 0xf` (1987, 2008).
Missing condition: every architected option name (st, ish, ishst, nsh, nshst, osh, oshst) and a numeric option must be
parsed and passed to th_dmb/th_dsb/th_isb.

## Regression lock
none.

## Likely fix
Table of option names to values, parse by name or `#imm`; shared with the numeric-option fix (asm-barrier-numeric-option-segfault.md).

**Fix complexity:** S
