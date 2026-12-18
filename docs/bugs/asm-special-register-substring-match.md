# asm: mrs/msr special-register name is matched by substring: `mspx`, `foo_control_bar`, `xpsr_junk` assemble as MSP / CONTROL / xPSR

**Status:** open · **Severity:** correctness (missing diagnostic, wrong code on a typo) · **Found:** 2026-12-11 (Sonnet review of `thumb_parse_special_register`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`thumb_parse_special_register` lower-cases the token and tests it with `strstr` against each register name, so any
identifier that merely *contains* a register name is accepted as that register. `mrs r0, mspx` silently reads MSP
(SYSm 0x08), `mrs r0, foo_control_bar` reads CONTROL, `mrs r0, xpsr_junk` reads xPSR. GNU as rejects all of them (`Error: syntax error -- 'mrs r3,mspx'`, checked with arm-none-eabi-gcc).
Differs from asm-unknown-special-register.md (names matching nothing -> 0xff; it mentions the strstr matching only as an unshown side note): here an unknown name is encoded as a
*valid, different-looking* register, so it cannot even be caught by testing for 0xff.

## Reproducer
programs: out/s1.c (`mrs %0, mspx`), out/s2.c (`mrs %0, foo_control_bar`), out/s3.c (`mrs %0, xpsr_junk`)
```c
// diag: -Wall
#include <stdio.h>
__attribute__((noinline)) unsigned f(void)
{
  unsigned v;
  __asm__ volatile("mrs %0, mspx" : "=r"(v)); // expect-error: special
  return v;
}
int main(void) { printf("%d\n", (int)(f() != 0)); return 0; }
```

```c
#include <stdio.h>
__attribute__((noinline)) unsigned f(void)
{
  unsigned v;
  __asm__ volatile("mrs %0, foo_control_bar" : "=r"(v)); // expect-error: special
  return v;
}
int main(void) { printf("%d\n", (int)(f() != 0)); return 0; }
```

```c
#include <stdio.h>
__attribute__((noinline)) unsigned f(void)
{
  unsigned v;
  __asm__ volatile("mrs %0, xpsr_junk" : "=r"(v)); // expect-error: special
  return v;
}
int main(void) { printf("%d\n", (int)(f() != 0)); return 0; }
```

The bug-desk task built from these blocks checks the rejection (`[compile-error special]` in the hidden `.expect`,
test_qemu.py): the fix must make each one fail to compile with "special" in the message, and valid names (`msp`,
`msp_ns`, `basepri_max`, `apsr_nzcvq`, ... - the existing asm tests) must keep assembling.

| build | result |
|---|---|
| expected (GNU as) | error |
| tcc -O0 / -O1 / -O2 / -Os | compiles, no diagnostic; `f3ef 8008 mrs r0, MSP` (s2: `f3ef 8014 mrs r0, CONTROL`, s3: `f3ef 8003 mrs r0, PSR`) |

Judge: `o0  s1.c host (0, '6: error: special\n'), tcc -O0 (0, '')` (same for s2, s3).

## Root cause
Pass: none (inline assembler). source/backend/arch/arm/thumb/arm-thumb-asm.c:3534-3633 `thumb_parse_special_register`:
`strstr(buffer, "msp")` etc. instead of comparing the whole name (the `_nzcvq`/`_g` suffixes of apsr are a separate
matter). The if-chain order is also what keeps `msp_ns`/`basepri_max` apart from `msp`/`basepri`; with exact
comparison that fragility goes away.

Missing condition: the whole token must equal a register name (apsr may be followed only by `_nzcvq`, `_g`, `_nzcvqg`).

## Regression lock
none.

## Likely fix
 compare with `strcmp` against a table of (name, SYSm); return a not-found value and let the callers error.

**Fix complexity:** S
