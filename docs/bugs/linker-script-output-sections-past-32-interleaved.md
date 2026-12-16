# A linker script with more than 32 output sections: the sections from the 32nd on are interleaved

**Status:** open · **Severity:** correctness (wrong link layout) · **Found:** 2026-12-16 (Sonnet review of `sort_sections`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-sonnet-5-5 (verification)

## Summary
`sort_sections` clamps the output section index of a script to 31, so output sections 31 and up share one class.
`ld_order_within_output_sections` then orders that class by pattern index alone, and the inputs of different output
sections alternate. An output section is no longer contiguous, and the symbols the script sets around it bracket
another section's bytes. tcc itself accepts 64 output sections (`LD_MAX_OUTPUT_SECTIONS`, source/obj/tccld.h:30).

## Reproducer
`p.c`: one `__attribute__((section(".pN"), used)) const int pN = N;` for N = 0..30, the same for `v_a0`, `v_a1`,
`v_b0`, `v_b1` in `.a0`, `.a1`, `.b0`, `.b1`, and
```c
extern char __a_start[], __a_end[];
__attribute__((section(".text"), used)) char *const bounds[] = {__a_start, __a_end};
void _start(void) {}
```
`p.ld` (31 sections `.p0`..`.p30` first, so `.a` has index 31 and `.b` 32):
```
MEMORY { FLASH(rx) : ORIGIN = 0x10000000, LENGTH = 512K  RAM(rwx) : ORIGIN = 0x80000000, LENGTH = 1M }
SECTIONS {
 .p0 : { *(.p0) } > FLASH
 ...
 .p30 : { *(.p30) } > FLASH
 .a : { __a_start = .; *(.a0) *(.a1) __a_end = .; } > FLASH
 .b : { *(.b0) *(.b1) } > FLASH
}
```
`armv8m-tcc -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -c p.c`, then
`armv8m-tcc ... -nostdlib -T p.ld p.o -Wl,-oformat=elf32-littlearm -o p.elf`.

| linker | order | `__a_end - __a_start` |
|---|---|---|
| arm-none-eabi-ld | `.a0 .a1 .b0 .b1` | 8 |
| armv8m-tcc | `.a0 .b0 .a1 .b1` | 12 (0x1000007c..0x10000088, holds `.b0`) |

With two of the filler sections removed (`.a` index 29, `.b` 30) tcc's order is `.a0 .a1 .b0 .b1`.
Not a judge verdict: the judge cannot pass a linker script, so this was linked and read with readelf/objdump, not run.
Only ELF output: the default YAFF output refuses the custom section names.

## Root cause
Pass: none (link step).
- source/obj/tccelf_layout.c:582-584 (`sort_sections`): `if (ld_idx > 31) ld_idx = 31; k = 0x100 + ld_idx;`.
- source/obj/tccelf_layout.c:364-391 (`ld_order_within_output_sections`): one class is sorted by pattern index, then
  name or input order; the output section index is not compared.

Missing condition: every output section of the script has its own class (or the order within a class compares the
output section index before the pattern index).

## Regression lock
none

## Likely fix
In `ld_order_within_output_sections` compare the output section index first. That fixes the interleaving of 31..63
without moving the class limits (classes from 0x140 up mean RELRO and the like).

**Fix complexity:** S
