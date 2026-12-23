# Link without -T: a variable named `end` is overwritten by the layout end, and references to `end`/`__bss_start` are rejected

**Status:** closed (fixed 2026-12-24: `tcc_add_linker_symbols` defines undefined standard boundary symbols section-relatively before `bind_exe_dynsyms`, and `set_or_update_global_sym` preserves user-defined symbols; verified `x4` prints `5` and `x3` prints `1`) · **Severity:** correctness (miscompile; also rejects valid program) · **Found:** 2026-12-10 (rework of the Sonnet review of `set_or_update_global_sym`) · **Reported by:** claude-opus-5-5 (programs and verification)

## Summary
Without a linker script, `ld_export_standard_symbols` (source/obj/tccelf_ld.c:1106) gives `end`, `_end`, `__end__`,
`__bss_start`, `__bss_start__`, `__data_start__`, `_stext`, `__heap_start__`, ... layout addresses through
`set_or_update_global_sym`. Two defects, one function:
1. A program's own definition of such a name is overwritten: `int end = 5;` reads back garbage, because `&end` now
   points at the end of the image. `end` is not reserved in ISO C; GNU ld only PROVIDEs it.
2. A program's reference to such a name fails to link ("undefined symbol"), because a dynamic executable's undefined
   symbols are checked before this function runs. GNU ld defines `end` and `__bss_start`.
This is the no-script path; docs/bugs/ld-boundary-names-override-user-definitions.md is the same kind of override with
a -T script, in other code (ld_update_symbol_values / ld_apply_symbols).

## Reproducer
x86_64 mode (x86_64-tcc on the host, dynamic link against the host libc, no -T).

`out/x4.c`:
```c
#include <stdio.h>
int end = 5;
__attribute__((noinline)) int get(int *p) { return *p; }
int main(void) { printf("%d\n", get(&end)); return 0; }
```

| build | output |
|---|---|
| gcc -O2, clang -O2 (ASan+UBSan) | `5` |
| x86_64-tcc -O0 (judge: o0) | `1702112768` |
| x86_64-tcc -O1 | `1702112768` |

`out/x3.c`:
```c
#include <stdio.h>
#include <stdint.h>
extern char end[], __bss_start[];
static int zz[16];
__attribute__((noinline)) int in_bss(uintptr_t a, uintptr_t lo, uintptr_t hi) { return a >= lo && a < hi; }
int main(void) {
  printf("%d\n", in_bss((uintptr_t)zz, (uintptr_t)__bss_start, (uintptr_t)end));
  return 0;
}
```

| build | output |
|---|---|
| gcc -O2, clang -O2 (ASan+UBSan) | `1` |
| x86_64-tcc -O0 / -O1 / -O2 (judge: error) | `tcc: error: undefined symbol '__bss_start'`, `undefined symbol 'end'` |

Each name alone the same way: `end`, `__bss_start`, `__bss_start__`, `_stext`, `__heap_start__`, `__data_start__`,
`__end__` are rejected; `_etext` links (tcc_add_linker_symbols defines it early). `edata`/`etext`, which GNU ld also
defines and tcc never does, are not part of this report.

## Root cause
Pass: none (link step, every level).
1. source/obj/tccelf_ld.c:1089-1098 (`set_or_update_global_sym`): a name that `find_elf_sym` finds with
   `st_shndx != SHN_UNDEF` gets `st_value = value; st_shndx = SHN_ABS`, whoever defined it.
   Missing condition: only a symbol tcc itself defined as a boundary placeholder may be updated; an input's definition
   must be kept.
2. source/obj/tccelf_output.c:1426 `bind_exe_dynsyms` (tccelf_layout.c:110, error at :192) stops the link on every
   undefined non-weak symbol before `layout_sections` (tccelf_output.c:1513) and `ld_export_standard_symbols` (1522),
   so the define branch of `set_or_update_global_sym` (tccelf_ld.c:1102) never satisfies a reference.
   Missing condition: names defined after layout must be defined (as placeholders) before the undefined-symbol check.

## Regression lock
none

## Likely fix
In `tcc_add_linker_symbols` (tccelf_reloc.c:1205), before the undefined-symbol check, define each boundary name that
is still undefined (`st_shndx == SHN_UNDEF`, i.e. referenced but not defined by any input) as a placeholder, and
remember which ones tcc defined; in `ld_export_standard_symbols` / `set_or_update_global_sym` update only those
placeholders and the names nobody mentioned. (Not `set_default_linker_sym` as is: for an input-defined name it calls
`set_global_sym`, the "defined twice" path the -T report mentions for `_etext`.)

**Fix complexity:** S
