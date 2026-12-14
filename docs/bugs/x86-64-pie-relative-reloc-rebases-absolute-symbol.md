# x86_64 PIE: a 64-bit reference to an absolute symbol is rebased by the load address

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-08 (Sonnet review of `relocate`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
x86_64-tcc links PIE executables by default (`CONFIG_TCC_PIE`). For `R_X86_64_64` against a symbol with no dynamic
index, `relocate` always emits `R_X86_64_RELATIVE`. For an `SHN_ABS` symbol the loader then adds the load base to a
constant that must not move.

## Reproducer
```c
#include <stdio.h>
__asm__(".data\n.globl tab\n.p2align 3\ntab:\n.quad abs_v\n.text\n.set abs_v, 0x1234\n");
extern unsigned long long tab[];
__attribute__((noinline)) unsigned long long get(unsigned long long *q) { return *q; }
int main(void) {
  printf("%llx\n", get(tab));
  return 0;
}
```
Target x86_64 (x86_64-tcc -ccompat, PIE output by default). Program: `out/m.c`.

| compiler | output |
|---|---|
| hosts (gcc -O2, clang -O2, clang ASan/UBSan) | `1234` |
| tcc -O0, -O1, -O2, -Os | load base + 0x1234, e.g. `55f584357234` (varies per run) |

The fault is at link time, so every level is wrong and no optimization pass is involved. `readelf -r` of the -O1
binary (Type DYN, PIE) shows `R_X86_64_RELATIVE 1234` entries.

## Root cause
Pass: none (linker).
`source/backend/arch/x86_64/x86_64-link.c`: `relocate`, lines 182-194.

Missing condition: a `R_X86_64_RELATIVE` is right only if the target moves with the image, i.e. the symbol is not
`SHN_ABS` (and not an unresolved weak symbol).

The `R_X86_64_32/32S` branch (lines 200-207) has no such test either (not run).

## Regression lock
None.

## Likely fix
In the no-`dyn_index` path, look up `symtab_section` entry `sym_index`; for `st_shndx == SHN_ABS` skip the dynamic
relocation and only `add64le(ptr, val)`. `prepare_dynamic_rel` may keep reserving the slot, since `relocate_section`
shrinks `.rela` to what was written.

**Fix complexity:** S
