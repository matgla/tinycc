# Sections `data` and `.data` (or `mytab` and `.mytab`) in one link fail with "'__start_data' defined twice"

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-13 (Sonnet review of `elf_output_file`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`tcc_add_linker_symbols` makes `__start_X` / `__stop_X` for a section `X` and also for a section `.X` (it drops the
leading dot). When both exist, the second definition goes through `set_global_sym` and the link fails, even if the
program never names either symbol. A user section called `data` is enough, because `.data` always exists. GNU ld
defines these symbols only for section names that are C identifiers, so `.data` never competes with `data`.

## Reproducer
`out/secdata.c`:
```c
#include <stdio.h>
int normal = 1;
__attribute__((section("data"))) int in_data = 41;
int main(void)
{
  printf("%d\n", in_data + normal);
  return 0;
}
```
`out/secdot.c` (two user sections):
```c
#include <stdio.h>
__attribute__((section("mytab"))) int a = 1;
__attribute__((section(".mytab"))) int b = 2;
int main(void)
{
  printf("%d\n", a + b);
  return 0;
}
```

| build | secdata.c | secdot.c |
|---|---|---|
| gcc -m32 | `42` | `3` |
| arm-none-eabi-gcc (GNU ld) | links | links |
| tcc -O0 (judge `error`), -O1, -O2, -Os | `'__start_data' defined twice`, `'__stop_data' defined twice` | the same for `__start_mytab`, `__stop_mytab` |

`out/names.c` (`section("data")` read through `__start_data`) fails the same way. Without a linker script the link fails
too, for YAFF and for `-static -Wl,-oformat=elf32-littlearm` output.

## Root cause
Pass: none (link step). Reached from `elf_output_file` (source/obj/tccelf_output.c:1319, `resolve_common_syms`).
`source/obj/tccelf_reloc.c:tcc_add_linker_symbols`, lines 1245-1260: the dot is stripped at 1245-1246 and both
sections call `set_default_linker_sym` with the same name. At lines 650-652 `set_default_linker_sym` cannot tell its
own earlier definition from an input's, and `set_global_sym` -> `set_elf_sym` reports "defined twice".

Missing condition: each `__start_X` / `__stop_X` is defined by one section only, and a section named exactly `X` wins
over `.X`.

## Regression lock
none

## Likely fix
Make two passes over the sections: first those whose name is itself a C identifier, then the dot-stripped names, and
in the second pass skip a name that is already defined. (Or drop the dot-stripped names, as GNU ld has none, after
checking that nothing uses them.)

**Fix complexity:** S
