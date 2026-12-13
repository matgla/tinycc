# `.zero`, `.2byte`, `.4byte`, `.comm`, `.local`, `.equ` and other common GNU directives are unknown in the assembler

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Common GNU directives (GCC emits `.zero`, `.comm`, `.local`, `.eabi_attribute`) have no token, so they are read as
instructions or labels and refused. `gcc -S` output cannot be assembled.

## Reproducer
`out/m.c`:

```c
// expect: 0
#include <stdio.h>
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".global tab\n"
        "tab: .zero 4\n"
        ".text\n");
extern unsigned char tab[];
int main(void)
{
  printf("%d\n", tab[3]);
  return 0;
}
```

GNU as accepts it (expected `0`). tcc: `error: known instruction expected`; judge: `error`. `.2byte`/`.4byte` on a `.s` file: `':' expected`.

Two more valid programs the judge gives `error` for, with the same message: `out/v_comm.c`
(`__asm__(".comm buf_v, 16, 4\n"); extern int buf_v[4];`) and `out/v_local.c` (`.local loc_v` before its label). Each
of these, alone in a `.s` file, is refused by `armv8m-tcc` and accepted by `arm-none-eabi-as -mcpu=cortex-m33`:
`.zero` `.2byte` `.4byte` `.comm` `.lcomm` `.local` `.equ` `.float` `.single` `.sleb128` `.octa` `.even` `.irp`
`.eabi_attribute` `.fnstart` `.ltorg` `.pool` `.inst` `.inst.n` `.thumb_set`.

Pass: none (integrated assembler), so the result does not depend on the -O level.

## Root cause
`source/frontend/tcctok.h` has no `DEF_ASMDIR` for them; `asm_parse_directive` has no case.

Missing condition: the GAS directives in common use are recognised.

## Regression lock
none

## Likely fix
Add the tokens: `.zero`, `.2byte`, `.4byte`, `.equ` as aliases of `.skip`, `.short`, `.long`, `.set`; `.comm`/`.lcomm` and
`.local` through the symbol code; `.eabi_attribute` and the unwind directives can be skipped to the end of the line. The
others one by one.

**Fix complexity:** M
