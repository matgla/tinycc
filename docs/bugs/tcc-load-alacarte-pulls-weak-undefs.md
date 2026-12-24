# `tcc_load_alacarte` extracts static archive members for weak undefined (`STB_WEAK`) symbols

**Status:** open · **Severity:** correctness (wrong link semantics) · **Found:** 2026-12-16 (review of `tcc_load_alacarte`) · **Reported by:** Antigravity, 2026-12-16

**Fix complexity:** S

## Summary

When linking against static archives (`.a`), `tcc_load_alacarte` resolves every `SHN_UNDEF` symbol in `s1->undef_sym_list` against the archive's symbol index without checking whether the symbol binding is `STB_WEAK`. An undefined weak symbol (`__attribute__((weak)) extern ...`) whose name happens to exist in `libc.a` or `libm.a` therefore extracts that archive member and becomes non-NULL instead of remaining 0.

## Reproducer

`out/test_weak_archive.c`:

```c
#include <stdio.h>

__attribute__((weak)) extern int iprintf(const char *, ...);

int main(void) {
    printf("%d\n", iprintf != 0);
    return 0;
}
```

| build | result |
|---|---|
| hosts (`clang -O0` ASan/UBSan, `clang -O2`, `gcc -O2`) | `0\n` (exit 0) |
| `arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -T tests/ir_tests/qemu/mps2-an505/linker_script.ld --specs=rdimon.specs out/test_weak_archive.c` | `iprintf` not extracted from `libc.a` (`arm-none-eabi-nm` shows no `iprintf`) |
| `DIR/judge out/test_weak_archive.c` (`tcc -O0`, verdict `o0`) | `1\n` (exit 0) |

## Root cause

Pass: none (linker).

- `source/obj/tccelf_load.c:tcc_load_alacarte` (lines 1100-1107) checks only `if (sym->st_shndx != SHN_UNDEF) continue;` before calling `archive_cache_lookup` and `tcc_load_object_file`.
- `source/obj/tccelf_load.c:tcc_group_has_satisfiable_undefs` (lines 904-909) similarly omits any `STB_WEAK` check when scanning `s1->undef_sym_list` for `--start-group` rescans.
- Under ELF static archive semantics, an `STB_WEAK` undefined symbol must not trigger extraction of an archive member (it resolves only if another strong reference pulls that member in).

Missing condition: `tcc_load_alacarte` (and `tcc_group_has_satisfiable_undefs`) must skip `SHN_UNDEF` symbols whose binding is `STB_WEAK`.

## Regression lock

none

## Likely fix

In `source/obj/tccelf_load.c:tcc_load_alacarte` (line 1102) and `tcc_group_has_satisfiable_undefs` (line 904), add `if (sym->st_shndx != SHN_UNDEF || ELFW(ST_BIND)(sym->st_info) == STB_WEAK) continue;`. (Also verify `set_elf_sym` does not downgrade an existing `STB_GLOBAL` `SHN_UNDEF` when a later object references the same symbol as `STB_WEAK` `SHN_UNDEF`.)
