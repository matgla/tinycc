# Link with `-Wl,-oformat=binary` reports a relocation error, writes the bad image and exits 0

**Status:** open · **Severity:** correctness (failed link reported as success) · **Found:** 2026-12-14 (Sonnet review of `elf_output_file`) · **Reported by:** Sonnet 5.5 (Claude Code) (suspicion, from reading), claude-opus-5-5 (program and verification)

## Summary
A relocation that does not fit prints an error, but with binary output the link still returns 0 and leaves the output
file with the unpatched instruction in it. ELF and YAFF output of the same program exit 1 and write no file. A build
that checks the exit status installs the broken image.

## Reproducer
`e.c` (kept as `out/v_binary_reloc_error.txt`; the judge cannot pass a link format):
```c
__asm__(".text\n.globl _start\n.thumb_func\n_start: ldr.w r0, lab\n.space 5000\n.balign 4\nlab: .word 1\n");
```
`armv8m-tcc -w -mcpu=cortex-m33 -mthumb -mfloat-abi=soft -nostdlib -static -T tests/ir_tests/qemu/mps2-an505/linker_script.ld -Wl,-oformat=FORMAT e.c -o e.out`

| FORMAT | message | exit status | `e.out` |
|---|---|---|---|
| `elf32-littlearm` | `tcc: error: literal relocation out of range: 10000000,54` | 1 | not written |
| `yaff` (without `-static -T`) | `tcc: error: literal relocation out of range: 0,54` | 1 | not written |
| `binary` | `tcc: error: literal relocation out of range: 10000000,54` | **0** | **written** |

The same without `-static`, and (-O0, -O1) for a C program whose call is out of branch range (a function in `section("mycode")`,
`orphan-code-section-placed-in-ram-out-of-branch-range.md`): "can't relocate value ... (branch out of range)", exit 0.
There the image holds the unrelocated `f7ff fffc`.

## Root cause
Pass: none (link step).
- `source/obj/tccelf_output.c:elf_output_file` checks `nb_errors` after `relocate_syms` (1580) but not after
  `relocate_sections`, which is where a relocation that does not fit is reported (`tcc_error_noabort`).
- The ELF writer catches it by itself (`tcc_output_elf`, line 83) and so does the YAFF one (`tccyaff.c:2034`).
  `tcc_output_binary` (170-198) returns 0 whatever `nb_errors` is, and `tcc_write_elf_file` (247) deletes the file only
  if `ret` is nonzero.

Missing condition: no output format may be written, and the link must fail, when relocating the sections reported an error.

## Regression lock
none

## Likely fix
In `elf_output_file`, `goto the_end` when `s1->nb_errors` is set after `relocate_sections(s1)` (`ret` is still -1 there),
so no writer runs; or return -1 from `tcc_output_binary` when `nb_errors` is set.

**Fix complexity:** S
