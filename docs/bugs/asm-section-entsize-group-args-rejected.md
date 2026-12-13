# `.section name,"aMS",%progbits,1` (and `"axG",%progbits,grp,comdat`) is refused

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-13 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
Arguments after the section type are not consumed. Compiler-generated assembly uses them for mergeable strings and COMDAT groups.

## Reproducer
`out/i.c`:

```c
// expect: 120
#include <stdio.h>
__asm__(".syntax unified\n"
        ".thumb\n"
        ".section .rodata.str1.1,\"aMS\",%progbits,1\n"
        ".global tab\n"
        "tab: .asciz \"x\"\n"
        ".text\n");
extern unsigned char tab[];
int main(void)
{
  printf("%d\n", tab[0]);
  return 0;
}
```

GNU as accepts it (expected `120`). tcc: `error: end of line expected`; judge: `error`.

Pass: none (integrated assembler), so the result does not depend on the -O level.

## Root cause
`asm_parse_directive`, `case TOK_ASMDIR_section` (lines 1162-1168): after `%type` nothing else is read.

Missing condition: entsize, group name and linkage arguments must be consumed.

## Regression lock
none

## Likely fix
Skip (or honour) the remaining arguments.

**Fix complexity:** S
