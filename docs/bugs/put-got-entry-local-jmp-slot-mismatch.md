# `put_got_entry` emits `R_RELATIVE` into `.got` for `STB_LOCAL` `R_JMP_SLOT`, failing `fill_local_got_entries`

**Status:** open · **Severity:** correctness (rejects valid asm/link input) · **Found:** 2026-12-16 (review of `put_got_entry`) · **Reported by:** Antigravity, 2026-12-16

**Fix complexity:** S

## Summary

When linking a forward `bl` (`R_ARM_THM_PC22`) to a local (`STB_LOCAL`) `SHN_ABS` symbol with a non-zero value, `build_got_entries` requests a PLT slot (`put_got_entry(s1, R_JMP_SLOT, sym_index)`). `put_got_entry` takes its `STB_LOCAL` `R_RELATIVE` path (emitting an `R_RELATIVE` relocation on `.got`), then sets `attr->plt_offset` while leaving `attr->got_offset == 0`. `fill_local_got_entries` subsequently sees `0 != got_offset` and aborts the link with `tcc: error: fill_local_got_entries: huh?`.

## Reproducer

`out/test_abs_local3.c`:

```c
// expect: 42
#include <stdio.h>

__asm__(
    ".text\n"
    ".balign 2\n"
    ".globl helper\n"
    ".thumb_func\n"
    "helper:\n"
    "  mov r0, #0\n"
    "  cmp r0, #1\n"
    "  bne 1f\n"
    "  bl local_abs\n"
    "1:\n"
    "  mov r0, #42\n"
    "  bx lr\n"
    ".type local_abs, %function\n"
    ".set local_abs, 0x10001001\n"
);

extern int helper(void);

int main(void) {
    printf("%d\n", helper());
    return 0;
}
```

| build | result |
|---|---|
| `arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -T tests/ir_tests/qemu/mps2-an505/linker_script.ld --specs=rdimon.specs out/test_abs_local3.c` | links cleanly (exit 0) |
| `DIR/judge out/test_abs_local3.c` (`tcc -O0`, verdict `error`) | `tcc: error: fill_local_got_entries: huh?` (exit 1) |

## Root cause

Pass: none (linker).

1. `source/obj/tccelf_reloc.c:build_got_entries` (line 560) sends non-zero `SHN_ABS` symbols with `R_ARM_THM_PC22` (`code_reloc == 1`) to `put_got_entry(s1, R_JMP_SLOT, sym_index)` (`need_plt_entry == 1`).
2. `source/obj/tccelf_reloc.c:put_got_entry` (lines 422-440) enters the `R_RELATIVE` `.got` branch whenever `ELFW(ST_BIND)(sym->st_info) == STB_LOCAL` (regardless of `need_plt_entry` and without checking `sym->st_shndx < SHN_LORESERVE`, unlike the `elf_sym_is_module_local` clause at line 423), emitting `put_elf_reloc(s1->dynsym, s1->got, got_offset, R_RELATIVE, sym_index)`.
3. Lines 453-469 then execute the `if (need_plt_entry)` branch, setting `attr->plt_offset` and leaving `attr->got_offset == 0`.
4. `source/obj/tccelf_layout.c:fill_local_got_entries` (lines 89-91) compares `attr->got_offset` (`0`) against `rel->r_offset - s1->got->sh_addr` (`got_offset`) and raises `tcc_error_noabort("fill_local_got_entries: huh?")`.

Missing condition: `put_got_entry` must not emit an `R_RELATIVE` `.got` relocation (and `build_got_entries` must not request `R_JMP_SLOT`) for a local or module-local `SHN_ABS` symbol where `need_plt_entry` is set or `sym->st_shndx >= SHN_LORESERVE`.

## Regression lock

none

## Likely fix

In `build_got_entries`, skip PLT/GOT redirection for `STB_LOCAL` (and module-local) `SHN_ABS` branch relocations; in `put_got_entry`, guard the `R_RELATIVE` branch with `!need_plt_entry && sym->st_shndx < SHN_LORESERVE` on `STB_LOCAL` as well as `elf_sym_is_module_local`.
