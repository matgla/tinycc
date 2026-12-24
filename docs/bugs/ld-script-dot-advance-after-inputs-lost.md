# Linker script: `. = . + N` / `. = ALIGN(n)` after input sections is lost in the symbols that follow

**Status:** open · **Severity:** correctness (wrong symbol address) · **Found:** 2026-12-24 (while fixing `end = __end__`) · **Reported by:** claude-opus-5-6
**Fix complexity:** M

## Summary
A symbol assigned from '.' after the output section's inputs gets the end of those inputs; any advance or alignment
of '.' between the two is dropped unless it exceeds the size of the inputs themselves.

## Reproducer
```
.bss (NOLOAD) : { bss0 = .; *(.bss*) *(COMMON) bss1 = .; . = . + 0x100; top = .; . = ALIGN(256); end_pad = .; } > ram
```
with `char b[0x200];` in .bss. Relative to bss0:

| symbol | tcc | GNU ld |
|---|---|---|
| bss1 | +0x200 | +0x200 |
| top | +0x200 | +0x300 |
| end_pad | +0x200 | next 256-byte boundary after top |

## Root cause
Input sections have no size at parse time, so `ld_parse_symbol_value` (source/obj/tccld.c) records '.' as if they were
empty (`top` = start + 0x100). `ld_update_symbol_values` (source/obj/tccelf_ld.c) then takes
max(start + that offset, end of the inputs before the symbol), where the advance has to be added to the end instead.
The space is not reserved in the layout either.

## Fix direction
Keep the '.' assignments of an output section in order with the input statements and replay them after layout: each
input statement moves '.' to the end of what it placed, each `. = expr` is evaluated on that value.
