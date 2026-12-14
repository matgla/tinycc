# Linker-script link overwrites variables and script assignments named like boundary symbols (`end`, `_etext`, ...)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `ld_update_symbol_values`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
With a linker script, every name of the fixed boundary list (`end`, `_end`, `__end__`, `_etext`, `__text_end__`,
`__rodata_start__`, `_edata`, `__bss_start__`, ...) that the script does not assign inside an output section is forced
to a layout address, even when an object file defines it or the script assigned it at top level. GNU ld keeps the
object's definition and the script's value.

## Reproducer
`out/endvar.c` (uses `out/noend.ld`: the mps2-an505 script with the `end = .;` line of `.heap` removed):
```c
#include <stdio.h>
#pragma comment(option, "-T.../out/noend.ld")   /* under #ifdef __TINYC__ */
int end = 5;
__attribute__((noinline)) int get(int *p) { return *p; }
int main(void) { int a = get(&end); printf("%d\n", a); return 0; }
```

| build | output |
|---|---|
| hosts (gcc, clang) | `5` |
| tcc -O0 (judge, o0) | `0` |
| tcc -O1 | `0` |

`&end` is redirected to the end of the laid-out image instead of the variable.

Also judged: `out/usersym2.c` (`int __rodata_start__ = 7; int __text_end__ = 9;`, mps2 script): hosts `7 9`, tcc -O0
`680997 680997` (o0). Those names are reserved identifiers, so that program alone is outside ISO C.

Seen by linking, not judged: `out/ls/t.c` with `out/ls/a.ld` (`_etext = 0x1234;` at top level, no `end` in the
script), `-nostdlib -static`: tcc gives `_etext` = 0x10000028 and `&end` = 0x20000060 while the variable `end` is at
0x20000008; GNU ld gives `_etext` = 0x1234 and `end` = the variable (0x20000004).

## Root cause
Pass: none (link step, every level). Read from the code:
- source/obj/tccld.c:1802 `ld_script_add_standard_symbols` adds every boundary name to `ld->symbols` (section_idx -1).
- source/obj/tccelf_ld.c:1026-1081 (ld_update_symbol_values, second pass) skips only `section_idx >= 0`, then sets the
  layout value and `defined = 1`, whether or not the script assigned the symbol or an object defines it.
- source/obj/tccelf_ld.c:665 `ld_apply_symbols` then overwrites the ELF symbol (st_value, SHN_ABS); only PROVIDE
  symbols are checked for an existing definition.

Missing condition: a boundary default may be given only to a name that neither the script assigns nor an input object
defines.

(Separate, not this bug: `int _etext = 5;` fails with "'_etext' defined twice", with or without a script, from
`tcc_add_linker_symbols` (tccelf_reloc.c:1220); `_etext` is a reserved name, `out/usersym.c`.)

## Regression lock
none

## Likely fix
In the second pass, skip symbols the script assigned (record that at parse time), and treat the remaining boundary
defaults like PROVIDE: in ld_apply_symbols, skip when the ELF symbol exists with `st_shndx != SHN_UNDEF` and the
definition is not the script's own (`!sym->applied`).

**Fix complexity:** S
