# `.popsection` with no `.pushsection` open is a hard error; GNU as warns and assembles on

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-14 (measured while testing the `.pushsection` stack fix of `asm-popsection-wrong-section-prev-pointer-not-stack.md`) · **Reported by:** qwen3.8-flash-next (IQ3_XXS)

## Summary

GNU as pops a stack it also warns about: a `.popsection` with nothing pushed prints
`Warning: .popsection without corresponding .pushsection; ignored` and the assembly goes on in the current
section. `pop_section` (`source/frontend/tccasm.c`) calls `tcc_error` instead, so the whole compile fails and the
rest of the unit is not assembled.

## Reproducer

```c
#include <stdio.h>
__asm__(".data\n"
        ".global v\n.balign 4\nv: .long 7\n"
        ".section .x,\"aw\"\n"
        ".long 8\n"
        ".popsection\n"          /* nothing was pushed */
        ".global w\nw: .long 9\n"
        ".text\n");
extern int v, w;
int main(void) { printf("%d %d\n", v, w); return 0; }
```

| | result |
|---|---|
| host gcc (GNU as) | `Warning: .popsection without corresponding .pushsection; ignored`, then `7 9` |
| tcc -O0, -O1, -O2, -Os | `error: .popsection without .pushsection`, the compile fails |

Pass: none (integrated assembler), so it does not depend on the -O level.

## Root cause

`source/frontend/tccasm.c:pop_section` — the empty stack is reported with `tcc_error`, which is fatal for the unit.
GNU as reports it with `as_bad` (a diagnostic) and keeps assembling where it is.

## Regression lock

none. `tests/ir_tests/1011_asm_pushsection_same_section_twice.c` exercises a `.popsection` that *does* have a
matching `.pushsection`; it says nothing about this case.

## Likely fix

Emit the warning (`tcc_warning_c` / a plain diagnostic) and return without changing the section, as GNU as does.
Keeping the error is defensible for a unit where the mismatch is a real mistake, but then it is a divergence to
document, not to fix by accident.

**Fix complexity:** S
