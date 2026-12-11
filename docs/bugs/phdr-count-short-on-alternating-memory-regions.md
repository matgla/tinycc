# layout_sections writes past `d->phdr` when a linker script switches memory regions more often than it counted

**Status:** open · **Severity:** correctness (linker heap overflow, broken image) · **Found:** 2026-12-08 (Sonnet review of `layout_sections`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`phnum` adds `nb_memory_regions - 1` for region changes (line 711), but the loop opens a header at every change
(lines 859-867). Output sections FLASH, RAM, FLASH, RAM change region more often than there are regions. The extra
`d->phdr[]` entries are written outside the allocation.

## Reproducer
`out/phnum.c` with the script `out/alt4.ld` (the mps2-an505 script plus `.a1 > FLASH`, `.a2 > RAM`, `.a3 > FLASH`,
`.a4 > RAM`), -O0: hosts print `11 22 33 44`; the judge says o0, tcc build exits 1 with no output.

```c
__attribute__((section("a1"), used)) const int v1 = 11;   /* a2, a3, a4 alike */
int _start(void) { return v1; }
```
With these four sections, `armv8m-tcc -nostdlib -static -Wl,-oformat=elf32-littlearm -Talt4.ld` crashes (at
verification: segfault; Sonnet saw `malloc(): invalid size (unsorted)` without `-static`). valgrind: `Invalid write of
size 4 at layout_sections`, 0 bytes after a block of 128 (192 in Sonnet's run). With eight sections (`out/altmr.c`,
`out/alt.ld`) the judge's link segfaults (verdict `error`).

## Root cause
source/obj/tccelf_layout.c: layout_sections, lines 709-711 against 857-868 and 908-909. Pass: link (all levels).
Missing condition: the number of headers allocated is at least the number of PT_LOADs the loop opens.

## Regression lock
none

## Likely fix
Count the region changes over `sec_order` as the loop will make them (or one per allocatable output section), and
assert `phfill + n < phnum` before writing.

**Fix complexity:** S
