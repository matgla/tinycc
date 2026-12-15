# `__heap_start__` / `__stack_start__` are 4 mod 8 when the last RAM section ends unaligned: `. = ALIGN(8)` in a NOLOAD output section is dropped

**Status:** open · **Severity:** correctness (wrong linker symbol value) · **Found:** 2026-12-15 (Sonnet review of `ld_update_symbol_values`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The mps2-an505 script (`tests/ir_tests/qemu/mps2-an505/linker_script.ld`:88-107) opens `.heap (NOLOAD)` and
`.stack (NOLOAD)` with `. = ALIGN(8);` before `__heap_start__ = .;` / `__stack_start__ = .;`. `ld_update_symbol_values`
places a NOLOAD output section at `mr_end[mr]`, the raw end of the last allocated section in its region, and adds the
symbol's parse-time `section_offset`. When the last RAM section ends at 4 mod 8 (here a 12-byte orphan section
`zz_tab`), `__heap_start__` and, since the heap size is a multiple of 8, `__stack_start__` are 4 mod 8. GNU ld
honours the `ALIGN(8)`. A heap on such a base misaligns `double`/`long long` allocations; a stack base off 8 breaks
the AAPCS stack alignment.

## Reproducer
`out/heapdbl.c` (also `out/heapal.c`, which prints `heap&7 stack&7`):
```c
#include <stdio.h>
#include <stdint.h>
extern char __heap_start__[];
const struct { int a[3]; } tab __attribute__((section("zz_tab"), used)) = {{1, 2, 3}};
__attribute__((noinline)) int ok(uintptr_t h) { return (h & 7u) == 0; }
int main(void) { printf("%d\n", ok((uintptr_t)__heap_start__)); return tab.a[0] - 1; }
```
| build | heapdbl.c | heapal.c |
|---|---|---|
| expected (the script says ALIGN(8)) | `1` | `0 0` |
| tcc -O0 (judge `o0`) | `0` | `4 4` |
| tcc -O1 / -O2 / -Os | `1` | `0 0` |

The -O level only changes the layout: at -O1 and up the last RAM section happens to end 8-aligned for these programs.
Any level is wrong when the last RAM section ends at 4 mod 8.

## Root cause
Pass: none (linker).
`source/obj/tccelf_ld.c:ld_update_symbol_values`: the NOLOAD placement loop (lines 951-966) sets
`output_section_addrs[j] = mr_end[mr]` (line 962) with no rounding, and the first symbol pass computes
`v = section_addr + sym->section_offset` (line 984). The script parser (`source/obj/tccld.c`:997-1000, 1071) evaluates
`. = ALIGN(8)` against its own parse-time location counter, which knows nothing of the input sizes, so the offset it
records does not round the real address (inference from reading the parser; the outputs above show the missing
rounding). Missing condition: a NOLOAD output section's start and the symbols after `. = ALIGN(n)` honour that
alignment.

## Regression lock
none

## Likely fix
Record the alignment requested by a leading `. = ALIGN(n)` (or an output-section `ALIGN(n)` attribute) on the output
section in the parser, and round `mr_end[mr]` up to it at line 962, before the symbol pass at line 984.

**Fix complexity:** M
