# Re-assigning a `.set` symbol that already has a value leaves the references written before it at the old value

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-14 (while fixing `asm-set-to-later-label-evaluates-to-zero.md`, comparing a `.set` override case with `arm-none-eabi-as`) · **Reported by:** qwen3.8-flash-next-iq3_xxs

## Summary

A second `.set` (or `name = expr`) for a symbol that already has a value adds a
*second* ELF symbol of that name instead of changing the one the existing
references point at. GAS keeps one symbol and its new value; tcc keeps both, and
only the new entry gets the new value.

## Reproducer

`out/setoverride.c` (every -O level; the assembler is not affected by -O):

```c
// expect: 13
#include <stdio.h>
__asm__(".syntax unified\n"
        ".thumb\n"
        ".data\n"
        ".global ptr_a\n"
        "ptr_a:\n"
        ".long a\n"
        ".set a, 9\n"
        ".set a, later_a\n"
        "later_a:\n"
        ".long 13\n"
        ".text\n");
extern int *ptr_a;
int main(void) { printf("%d\n", ptr_a ? *ptr_a : -1); return 0; }
```

| | armv8m-tcc | arm-none-eabi-as |
|---|---|---|
| `a` | two entries: `ABS 9` and `.data 0x14` | one entry: `.data 4` (= `later_a`) |
| `.rel.data` for `ptr_a` | `R_ARM_ABS32` against the `ABS 9` entry | none (resolved to 4) |
| output | `*ptr_a` reads the word at address 9 (garbage) | `13` |

`readelf -s` / `readelf -r` of `tcc -c` output, quoted above. The order the other
way round (`.set a, later_a` first, then `.set a, 9`) does give `9`: there the
first assignment never reached the object, so there is one entry to patch.

## Root cause

Pass: none (integrated assembler).

`source/frontend/tccasm.c: asm_new_label1`, reached from `set_symbol`
(`.set` / `name = expr`): for a name whose ELF symbol is already defined and
whose `VT_EXTERN` is still set — which is exactly a previous `.set` — it takes
the `new_label` path (`if (IS_ASM_SYM(sym) && ... (sym->type.t & VT_EXTERN)) goto new_label;`)
and pushes a fresh symbol; `put_extern_sym2` then *adds* an ELF symbol entry of
that name rather than reusing the entry the relocations already emitted point to.
The old entry keeps the old value.

Missing condition: re-assigning a `.set` symbol must change the value the
references written before the assignment see.

## Regression lock

none (`tests/asmtest.S` has `.set overrideme, notimplemented` twice followed by
a real `overrideme:` definition, but never reads `overrideme` before it).

## Likely fix

In that path, keep the ELF symbol index the name already has (patch it in place,
as `asm_new_label1` already does for a symbol that is not yet defined) instead of
creating a second entry for the same name.

**Fix complexity:** S
