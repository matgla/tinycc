# `.section .data.NAME` / `.section .bss.NAME` with no flags misses GAS's name defaults: not writable (`.bss*` also not NOBITS)

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-22 (probing `arm-none-eabi-as` name defaults while fixing `asm-section-text-name-not-executable-align-zero-pad.md`) · **Reported by:** muse-glimmer (bench q66)

## Summary
A new section opened by `.section .data.foo` or `.section .bss.foo` with no flags argument gets `sh_flags = SHF_ALLOC` only and `sh_type = SHT_PROGBITS`. GAS derives the defaults from the name: `.data*` and `.bss*` get flags `aw`, and `.bss*` is `SHT_NOBITS`. The `.data*` section comes out read-only (writing to an object in it faults on a device), and the `.bss*` section carries file contents instead of a zero-fill reservation. (`.rodata*` -> `a` already matches by accident: `SHF_ALLOC` only is what tcc gives every no-flags section.)

## Reproducer
`out/dbb.c` (the integrated assembler: the result does not depend on the -O level):
```c
__asm__(".section .data.foo\n.globl dfoo\ndfoo: .byte 1\n"
        ".section .bss.foo\n.globl bfoo\nbfoo: .zero 4\n"
        ".text\n");
```
| build | `.data.foo` | `.bss.foo` |
|---|---|---|
| expected (`arm-none-eabi-as`) | `CONTENTS, ALLOC, LOAD, DATA` (writable) | `ALLOC` only (NOBITS) |
| tcc | `CONTENTS, ALLOC, LOAD, READONLY, DATA` | `CONTENTS, ALLOC, LOAD, READONLY, DATA` (PROGBITS) |

## Root cause
Pass: none (integrated assembler).
`source/frontend/tccasm.c:asm_parse_directive`, case `TOK_ASMDIR_pushsection`/`TOK_ASMDIR_section` (lines 2191-2271): `flags` starts as `SHF_ALLOC` and gets `SHF_WRITE` only from an explicit `"w"` (line 2219); a new section takes these flags at line 2268 and keeps the `SHT_PROGBITS` that `find_section` created it with (`source/obj/tccelf_sym.c:382`). The `.text` case of the same missing condition (no flags string, name-derived defaults) is fixed by `asm-section-text-name-not-executable-align-zero-pad.md`; the `.data*` / `.bss*` cases remain.
Missing condition: a new section named `.data` / `.data.*` or `.bss` / `.bss.*` with no flags argument is `SHF_ALLOC|SHF_WRITE`, and a `.bss*` one is `SHT_NOBITS`.

## Regression lock
none

## Likely fix
In the same case, when no flags string is given, derive the defaults from the name as GAS does: `.data*` -> `aw`, `.bss*` -> `aw` with `sh_type = SHT_NOBITS`. The name test must be the exact `.data` / `.bss` or `.data.` / `.bss.` prefix (GAS gives `.datafoo` no flags at all).

**Fix complexity:** S
