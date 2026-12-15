# Inline asm "r" input that is a bit-field of a global gets the whole containing word, not the field

**Status:** open · **Severity:** correctness (miscompile, every level) · **Found:** 2026-12-14 (Sonnet review of `asm_instr`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A bit-field member of a global struct used as an `"r"` input operand reaches the asm as the raw 32-bit word that holds
it: no shift, no mask. Wrong at -O0 and at every -O level. A bit-field of a local struct and one reached through a
pointer parameter (`p->c`) are right.

## Reproducer
`out/bfin.c` (also `out/a.c` `gs.b`, `out/d.c` `gt.b` / `gt.s`); ARM asm, output stated:
```c
#include <stdio.h>
struct T { unsigned a : 3; unsigned b : 5; };
struct T gt = {5, 9};
__attribute__((noinline)) void f(void)
{
  int x, y;
  __asm__("mov %0, %1" : "=r"(x) : "r"(gt.b));
  __asm__("mov %0, %1" : "=r"(y) : "r"(gt.a));
  printf("%d %d\n", x, y);
}
int main(void) { f(); return 0; }
```

| | output |
|---|---|
| stated (`gt.b` = 9, `gt.a` = 5); arm-none-eabi-gcc 15.2 compiles it | `9 5` |
| tcc -O0, -O1, -O2 | `77 77` (0x4d, the whole word: 9 << 3 \| 5) |

Judge verdict `o0` (bfin.c, a.c, d.c); -O1 and -O2 rerun with `tcc_run`: `77 77`. d.c: `gt.b` (4-bit field after a
`signed char`) gives `386` instead of `2`, `gt.s + 48` gives `98881` instead of `40`.

-O0 code of `f` (disassembly): `ldr r3, =gt; ldr r0, [r3]; mov r0, r0` for each operand, no `ubfx`/shift.

## Root cause
Pass: none (front end).
source/frontend/tccasm.c `parse_asm_operands`, lines 2982-2995: an input operand is loaded with `gv(RC_INT)` only when
it is an lvalue held in a register or VT_LLOCAL, or a flags/jump value. A global's bit-field is a `VT_CONST|VT_LVAL`
lvalue with `VT_BITFIELD` in its type; it is left as it is, and `asm_instr` puts it in the `ASM_INPUT` marker
(line 3284) as a plain word lvalue. Why a local's bit-field comes out right (its lowering goes another way) is not
traced: inference.

Missing condition: an input operand whose type is a bit-field is extracted (`gv`) before it becomes the operand
(unless the constraint is a memory one).

## Regression lock
none

## Likely fix
In `parse_asm_operands` add `|| (vtop->type.t & VT_BITFIELD)` to the input branch that calls `gv(RC_INT)` (when the
constraint has no `m`).

**Fix complexity:** S
