# x86_64 PIE: an R_X86_64_32/32S becomes an 8-byte R_X86_64_RELATIVE that overwrites the next 4 bytes

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-11 (Sonnet review of `subst_asm_operand`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
x86_64-tcc links PIE executables by default (`CONFIG_TCC_PIE`). For a 32-bit absolute relocation
(`R_X86_64_32` / `R_X86_64_32S`, e.g. `.long sym` or `movq $sym+8, %reg` in asm) `relocate` emits a dynamic
`R_X86_64_RELATIVE`, which the loader applies as a 64-bit store: the 4 bytes after the field are overwritten with the
high half of the address. In `.data` the neighbour is corrupted; in `.text` (out/c1.c, out/c2.c, out/a2.c,
out/b2h.c) the program crashes with SIGSEGV. With `-no-pie` all of them print the expected values.

## Reproducer
`out/f1.c`:
```c
// expect: 11223344
#include <stdio.h>
int tab[4] = {1, 2, 3, 4};
__asm__(".data\n.globl w\n.p2align 3\nw:\n.long tab\n.long 0x11223344\n.text\n");
extern unsigned w[2];
int main(void) { printf("%x\n", w[1]); return 0; }
```

| compiler | f1.c | c2.c (`movq $tab+8, %0`) |
|---|---|---|
| hosts (gcc, clang, default link) | `11223344` | `8` |
| x86_64-tcc -O0, -O1, -O2, -Os (PIE) | high half of the load address, e.g. `5608` (varies) | SIGSEGV (rc 139) |
| x86_64-tcc -O0 -no-pie | `11223344` | `8` |

`readelf -r` of the tcc f1 binary: `R_X86_64_RELATIVE` at the `.long tab` field. Every level is wrong; no pass
is involved.

## Root cause
Pass: none (linker).
`source/backend/arch/x86_64/x86_64-link.c`: `relocate`, lines 198-208 (`case R_X86_64_32: case R_X86_64_32S:`):
for `TCC_OUTPUT_DYN` it always writes a `R_X86_64_RELATIVE` (a 64-bit relocation) for a 4-byte field. The comment
there ("TCC uses R_X86_64_32 even for a 64bit pointer") shows the assumption that no longer holds.

Missing condition: a dynamic relocation must have the width of the field; a 32-bit absolute address cannot be
represented in a PIE (GNU ld rejects it: "relocation R_X86_64_32 ... can not be used when making a PIE object").

Related but a different branch: docs/bugs/x86-64-pie-relative-reloc-rebases-absolute-symbol.md (the `R_X86_64_64`
branch rebasing `SHN_ABS` symbols).

## Regression lock
None.

## Likely fix
In the `R_X86_64_32/32S` branch, when the output is PIE/DLL and the symbol is not `SHN_ABS`, report an error like
GNU ld ("relocation R_X86_64_32 against `sym' cannot be used when making a PIE object; recompile with -fPIC")
instead of emitting `R_X86_64_RELATIVE`; for `SHN_ABS` symbols just `add32le`.

**Fix complexity:** S
