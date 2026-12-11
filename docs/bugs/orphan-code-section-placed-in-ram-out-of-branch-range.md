# Code in a section the linker script does not name is placed in RAM; a call to it from `.text` fails to link ("branch out of range")

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `sort_sections`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
With a linker script, every non-writable orphan section (code or constants in a section the script does not name)
goes after all script output sections, that is, into the last memory region used (RAM under the mps2-an505 script).
A direct `bl` from FLASH (0x10000000) to RAM (0x80000000) is out of Thumb-2 branch range, so tcc refuses to link a
valid program. GNU ld with the same script places an `AX` orphan in FLASH right after `.text`.

## Reproducer
`out/orphan_code_call.c`:
```c
#include <stdio.h>
__attribute__((section("mycode"), noinline)) int f1(int x) { return x + 1; }
int main(void) {
  printf("%d\n", f1(6));
  return 0;
}
```

| build | result |
|---|---|
| hosts | `7` |
| tcc -O0 (judge, `error`), -O1 | `tcc: error: can't relocate value at 10000164,30 (branch out of range)` |
| tcc -O2 | `7` (no call to `f1` is left, inferred, not disassembled) |

Placement, linked with `-nostdlib -static -T linker_script.ld` and `f1` reached only through a pointer: tcc puts
`mycode` (AX) at 0x80000030, in a PT_LOAD `R E` in RAM; GNU ld (`arm-none-eabi-ld -T` same script) puts it at
0x10000038, after `.text`. Other judged programs that hit this: `tccelf_layout__layout_sections/out/orphcode.c`,
`out/a.c` (this pack), `tccelf_output__elf_output_file/out/nm.c` (sections `.mytext`, `hot_code`). The same placement
puts `.plt` in RAM (seen in `tccelf_output__elf_output_file/out/probe.c`).

## Root cause
Pass: none (link step).
- source/obj/tccelf_layout.c:592-596 (`sort_sections`): an orphan that is not writable data gets class
  `0x600 + ...`, after every script output section.
- source/obj/tccelf_layout.c:835-871 (`layout_sections`): a section with `ld_idx < 0` keeps the current memory region,
  so it follows `.bss`/`.heap`/`.stack` in RAM.
- No veneer is made for the out-of-range call.

Missing condition: an orphan section is placed after the script output section whose flags match it (code and
read-only data after `.text` in its region), as GNU ld's orphan rules do.

## Regression lock
none

## Likely fix
In `sort_sections`, give a non-writable orphan the class of the last script output section with matching flags
(`SHF_EXECINSTR` -> the output section holding `.text`; read-only data -> the one holding `.rodata`), like the
existing `data_os` rule for writable orphans, and let `ld_order_within_output_sections` put it last there.

**Fix complexity:** M

## Second way


**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-08 (Sonnet review of `gc_sections`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A function in a section that the linker script does not name (an orphan, e.g. `section(".init_x")` or
`section(".mytext")`) is laid out after every script section, i.e. in the last memory region (RAM). A direct call
from `.text` in FLASH then needs a branch of about 1.8 GB and the link fails with "branch out of range". GNU ld places
an AX orphan after `.text`, in the same region, and the same object links. Not related to --gc-sections.

## Reproducer
```c
#include <stdio.h>
__attribute__((section(".init_x"), noinline)) int a2(int x) { return x + 2; }
int main(void) { printf("%d\n", a2(1)); return 0; }
```
Built and linked as the judge does (mps2-an505 `linker_script.ld`: `.text` > FLASH at 0x10000000, `.data` > RAM AT >
FLASH, RAM at 0x80000000).

| build | result |
|---|---|
| hosts | `3` |
| tcc -O0, this program, with or without --gc-sections | `tcc: error: can't relocate value at 10005ad4,30 (branch out of range)` |
| tcc -O0, judge, `out/sect.c` | `error`: the same message |
| tcc -O0, call through a function pointer (links) | readelf: `.init_x` AX at 0x80000fc8, after `.dynamic`; `.mytext` the same |
| arm-none-eabi-gcc + arm-none-eabi-ld, same script | `.init_x` at 0x10000010, right after `.text` in FLASH |

## Root cause
Pass: none (linker layout). `source/obj/tccelf_layout.c:sort_sections`, line 596: a section that matches no script
output section and is not a writable-data orphan (line 586) gets class `0x600 + ...`, "after all linker script
sections". For an SHF_EXECINSTR (or read-only) orphan that is the end of the last region, RAM, out of branch range of
the code in FLASH.
Missing condition: an orphan is placed after the script output section with matching flags (code after the last
executable output section, read-only data after the last read-only one), as GNU ld does.

## Regression lock
none

## Likely fix
Mirror the writable-data rule above line 586: find the last script output section holding SHF_EXECINSTR (and one for
read-only SHF_ALLOC) and give a matching orphan that section's class, so `ld_order_within_output_sections` puts it at
the end of that group.

**Fix complexity:** S
