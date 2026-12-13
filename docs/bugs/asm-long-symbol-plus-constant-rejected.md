# Assembler `.long sym + 4` / `ldr r0, =sym + 4` is refused: "non-zero addend on REL architecture"

**Status:** open · **Severity:** rejects valid program · **Found:** 2026-12-13 (review of `asm_parse_directive`) · **Reported by:** claude-opus-5-5 (program, verification)

## Summary
A data word that holds a symbol plus a constant is ordinary assembler (tables of pointers into an object). tcc passes
the constant as a relocation addend, but ARM uses REL relocations, whose addend lives in the section data, and stops.

Not the same as asm-sym-minus-dot-emitted-as-abs32-pcrel-ignored.md, which prints the same error for `sym - .` because
the PC-relative flag is ignored; here the relocation type (R_ARM_ABS32) is right and only the addend is not written.

## Reproducer
`out/v_addend.c`:
```c
// expect: 22
#include <stdio.h>
__asm__(".data\n"
        ".balign 4\n"
        ".global tab_x\n"
        "tab_x: .long 11, 22\n"
        ".global ptr_x\n"
        "ptr_x: .long tab_x + 4\n"
        ".text\n");
extern int *ptr_x;
int main(void)
{
  printf("%d\n", *ptr_x);
  return 0;
}
```

| | result |
|---|---|
| expected (GNU as: word `04000000`, `R_ARM_ABS32 .data`) | `22` |
| tcc, every level (the assembler does not depend on it) | `error: non-zero addend on REL architecture` |

Judge verdict: `error`. `ldr r0, =tab+4` in a `.s` file gives the same error (line 2582 of arm-thumb-asm.c calls the same
function); `arm-none-eabi-as` accepts it.

## Root cause
Pass: none (integrated assembler). `source/backend/arch/arm/thumb/arm-thumb-asm.c:gen_expr32`, lines 203-204:
`greloca(..., R_ARM_ABS32, pe->v); gen_le32(0);`. `put_elf_reloca` (`source/obj/tccelf_sym.c:955-956`) refuses a non-zero
addend when the relocation section is REL.

Missing condition: on a REL target the addend has to be written into the word, with addend 0 in the relocation.

## Regression lock
none

## Likely fix
`greloca(cur_text_section, pe->sym, ind, R_ARM_ABS32, 0); gen_le32(pe->v);`, and check that the R_ARM_ABS32 case of
the linker adds the word already there.

**Fix complexity:** S
