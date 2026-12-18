# An `extern` declaration of a `.global`-less asm label segfaults the compiler at end of compile

**Status:** open · **Severity:** crash · **Found:** 2026-12-13 (found while fixing `asm-balign-zero-crashes-compiler`) · **Reported by:** Qwen4 35B-A3B UD-IQ4_XS (MTP), bench

## Summary

Inline asm defines a label **without** `.global`, and the C code declares that
label with `extern`: the compiler (default mode, i.e. without `-ccompat`)
segfaults at the end of the compile, in `tcc_typesig_unit`. The `extern`
declaration alone is enough — the program body may be empty. With `-ccompat`
the same file compiles; adding `.global` to the label avoids the crash. The
crash does not depend on the -O level (frontend). Present on the unchanged
base tree too (verified with the `bench/base_tree` copy).

## Reproducer

`out/s1.c`:

```c
// tcc: no-ccompat
#include <stdio.h>
__asm__(".data\nx:\n.long 5\n.text\n");
extern char x[];
int main(void)
{
  printf("%d\n", x[0]);   // expect: 5
  return 0;
}
```

Reference (host gcc/clang -m32, arm-none-eabi-gcc): `5`. The `// tcc: no-ccompat` line makes the IR test harness
(tests/ir_tests/qemu_run.py) build it without `-ccompat`, the mode the crash needs.
`armv8m-tcc -c s1.c`: Segmentation fault (rc 139), also at -O2. With
`extern char x[];` removed (or `.global x` added) it compiles rc 0; with
`-ccompat -c` it compiles rc 0.

## Root cause

Not fully traced. gdb on the release build: SIGSEGV in `tcc_typesig_unit`
(`source/frontend/gen/decl/typesig.c:483-484`),
`name = (char *)symtab_section->link->data + esym->st_name; if (!name[0])` —
the base `symtab_section->link->data` is NULL (rcx = 0 at the fault) and
`esym->st_name` is garbage (rax = 0x808d9e8e), so the symbol-table section was
never allocated for this compile and the ElfSym of the symbol C's `extern`
bound to the non-global asm label is invalid. The existing guard
`!esym || STB_LOCAL` (lines 480-482) does not catch it.

## Regression lock

none

## Likely fix

Trace why `symtab_section->link->data` is NULL and the bound symbol's ElfSym
invalid when a non-global asm label is referenced from C in `-c` mode; either
give the label a valid ElfSym (the way a `.global` label gets one) or make
`tcc_typesig_unit` skip symbols whose ElfSym does not resolve. The `-ccompat`
mode is unaffected, so the difference between the two modes is the lead.