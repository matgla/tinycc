# `.section .text.NAME` with no flags makes a non-executable section: `.balign` in it pads code with zeros

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-15 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A new section opened by `.section .text.myfn` with no flags argument (a common way to write it in GAS) gets
`sh_flags = SHF_ALLOC` only; GAS gives a `.text*` name the default flags `ax`. The alignment padding takes the Thumb
`nop` only in an `SHF_EXECINSTR` section, so `.balign 4` in this section pads with `0x0000` (`movs r0, r0`), which
sets the flags between a `cmp` and its `beq`. The section is also typed DATA in the object file.

## Reproducer
`out/secnop.c` (the integrated assembler: the result does not depend on the -O level):
```c
#include <stdio.h>
extern int is5(int v);
__asm__(".section .text.myfn\n"
        ".globl is5\n.type is5, %function\n.thumb_func\n"
        "is5:\n cmp r0, #5\n .balign 4\n beq 1f\n movs r0, #0\n bx lr\n"
        "1: movs r0, #1\n bx lr\n.text\n");
int main(void) { printf("%d %d\n", is5(5), is5(6)); return 0; }
```
| build | output |
|---|---|
| expected (ARM asm, no host; GNU as pads with `bf00 nop`, section `CODE`) | `1 0` |
| tcc -O0 / -O1 / -O2 / -Os | `0 0` |

tcc object: `objdump -h` shows `.text.myfn ... CONTENTS, ALLOC, LOAD, RELOC, READONLY, DATA`; `objdump -d` shows
`2805 cmp r0, #5` / `0000 movs r0, r0` / `beq.w`. `arm-none-eabi-as` on the same lines: `CODE`, `bf00 nop`.

## Root cause
Pass: none (integrated assembler).
`source/frontend/tccasm.c:asm_parse_directive`, case `TOK_ASMDIR_pushsection`/`TOK_ASMDIR_section` (lines 1987-2061):
`flags` starts as `SHF_ALLOC` (line 1992) and gets `SHF_EXECINSTR` only from an explicit `"x"` (line 2018); a new
section takes these flags at line 2059. The nop padding test at line 1168
(`!fill_given && is_align && (sec->sh_flags & SHF_EXECINSTR)`) then fails and the gap is zero-filled.
Missing condition: a new section named `.text` / `.text.*` with no flags argument is `SHF_ALLOC|SHF_EXECINSTR`.

## Regression lock
none

## Likely fix
When no flags string is given, derive the defaults from the name as GAS does (`.text*` -> `ax`, `.data*` and
`.bss*` -> `aw` with `.bss*` NOBITS, `.rodata*` -> `a`).

**Fix complexity:** S
