# Assembler `.long sym + 4` / `ldr r0, =sym + 4` is refused: "non-zero addend on REL architecture"

**Status:** ready to verify · **Severity:** rejects valid program · **Found:** 2026-12-13 (review of `asm_parse_directive`) · **Reported by:** claude-opus-5-5 (program, verification)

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

## Fix (ready to verify)

- Problem: `gen_expr32` (source/backend/arch/arm/thumb/arm-thumb-asm.c) passed the constant part of a symbol
  expression as the relocation addend (`greloca(..., R_ARM_ABS32, pe->v)`) and wrote 0 into the word. ARM's ELF is
  REL, and `put_elf_reloca` (source/obj/tccelf_sym.c) refuses a non-zero addend, so `.long sym + 4` and
  `ldr r0, =sym + 4` were rejected with "non-zero addend on REL architecture" at every level.
- Change: the constant goes into the word (`gen_le32(pe->v)`) and the relocation is emitted with addend 0 — the REL
  convention, the addend lives in the section data. No linker change was needed: the R_ARM_ABS32 case of `relocate`
  (source/backend/arch/arm/arm-link.c) already adds the symbol value to the word that is there (`add32le`), and the
  YAFF writer carries the word as the data-relocation entry's `from` addend. A plain symbol (addend 0) emits exactly
  the same bytes as before.
- Test: tests/ir_tests/1008_asm_long_symbol_plus_const.c — the report's reproducer unchanged plus the neighbouring
  shapes (plain symbol, negative addend, `ldr r0, =tab_x + 4` through the literal pool). Fails on the unfixed
  compiler at -O0, -O1, -O2 and -Os: base rc=1 with "non-zero addend on REL architecture" at the three
  symbol+constant sites (lines 17, 27, 37); passes at all four levels on the fixed one (QEMU prints 22, 11, 11, 1).
  Note: `bench/basecheck.py` shows the base as ERROR, not FAIL, at every level — it classifies a base compile
  failure as ERROR and does not count it as a base failure (its closing line "the base passes this test" is wrong
  for this bug class); the local `bench/.basecheck` record was set to `base_failed: true` with a note so
  `bench/finish.py` does not re-run it and report a false "NOT FAILING ON THE BASE".
- Code size: finish.py — -O1 7291260 -> 7291260 (+0), -O2 6215960 -> 6215960 (+0), -Os 6055194 -> 6055194 (+0);
  no function grew (the "new 2" functions per level are the new test file's own `main` and `ldr_tab_plus4` entering
  the measurement corpus). IR suite 19806 passed / 2 xfailed, golden IR ok, ASan+LSan suite 19731 passed / 2 xfailed.
- Not covered: `gen_expr32` still ignores `pe->pcrel`, so `.long sym - .` with `sym` in another section is still
  wrong — already reported in docs/bugs/asm-sym-minus-dot-emitted-as-abs32-pcrel-ignored.md (open). That report's
  fix (emit R_ARM_REL32 when `pcrel`) subsumes this one for that shape; this fix only turns its non-zero-offset
  case from a refused error into an emitted R_ARM_ABS32 word.
