# Writable orphan data section after a `.data.ramfunc` function gets no flash load address: it reads zero

**Status:** open · **Severity:** correctness (initialized data reads zero) · **Found:** 2026-12-14 (Sonnet review of `layout_sections`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
With a linker script whose `.data` is `> RAM AT > FLASH`, tcc places a writable orphan section (`section("mydata")`,
flags WA) right after the `.data` inputs (sort_sections' writable-orphan rule) so that it shares the `.data` PT_LOAD
and its LMA. A function in `.data.ramfunc` (flags AX) ends that PT_LOAD at the flag change, so the orphan opens a
PT_LOAD of its own whose `p_paddr` stays equal to `p_vaddr` (a RAM address). The flash image at the LMA the boot code
copies from does not hold its bytes; boot.S copies `[__data_start__, __bss_start__)` from `__data_load__`, which
overwrites the orphan in RAM with whatever lies at that flash offset. Reads give 0.

## Reproducer
`out/rfm.c`:
```c
#include <stdio.h>
#ifdef __TINYC__
#define RAMFN __attribute__((section(".data.ramfunc"), noinline))
#else
#define RAMFN __attribute__((noinline))
#endif
int a = 5;
__attribute__((section("mydata"))) int c[2] = {7, 8};
RAMFN int rf(int x) { return x * a; }
__attribute__((noinline)) int sum(const int *p, int k)
{
  int s = 0;
  while (k--)
    s += *p++;
  return s;
}
int main(void)
{
  printf("%d %d\n", rf(3), sum(c, 2));
  return 0;
}
```

| build | output |
|---|---|
| gcc, clang | `15 15` |
| tcc -O0 (judge `o0`), -O1 | `15 0` |

Without the `.data.ramfunc` function (`out/od.c`, judged `same`) `mydata` joins the `.data` PT_LOAD
(`LOAD 0x80000000 paddr 0x10005440`, sections `.data mydata .tm_clone_table .got .bss`) and reads right.
`out/rf.c` (judged `o0`, hosts `18 6 15` / `19 0 15 5`, tcc `18 6 0` / `0 0 0 5`) shows the same for `mydata` and
`mysmall`; its `myconst` (`const int d[2]`) is the open const-array-named-section-made-writable.md.
Program headers of rfm.elf (-O0):
```
LOAD 0x80000000 paddr 0x10005450 filesz 0x2f8 RW    .data
LOAD 0x800002f8 paddr 0x10005748 filesz 0x010 R E   .data.ramfunc
LOAD 0x80000308 paddr 0x80000308 filesz 0x038 RW    mydata .tm_clone_table .got .bss
```
The fault is in the link step, so every -O level is affected (-O0 and -O1 run).

## Root cause
Pass: none (link step).
- source/obj/tccelf_layout.c:905-944 (`layout_sections`) opens a new PT_LOAD at the flag change after `.data.ramfunc`
  and sets `p_paddr = p_vaddr` (line 942).
- source/obj/tccelf_output.c:1531-1560: the LMA fixup moves `p_paddr` only for segments with `p_vaddr` in
  `[output_section_vmas[j], output_section_vma_ends[j])` of an `AT >` output section. The `mydata` segment is left at
  its VMA, so (inferred from the headers above; the range was not printed) its start lies at or past the recorded end
  of `.data`'s range, which ends with the script's inputs, not with the orphan placed after them.

Missing condition: a PT_LOAD that holds a writable orphan placed in an `AT >` output section's group gets the LMA of
that group (the group's load address plus its offset from the group start), also when a flag change split it from the
segment that starts the group.

## Regression lock
none

## Likely fix
Extend the `.data` output section's VMA range (`output_section_vma_ends`) over the orphans sorted into its group, so
the fixup in tccelf_output.c also moves the split segment's `p_paddr`; or give the orphan's segment the LMA of the
previous segment plus the VMA distance.

**Fix complexity:** M
