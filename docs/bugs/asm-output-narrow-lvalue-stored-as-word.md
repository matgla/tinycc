# An inline asm output to a `char`, `short` or bit-field lvalue is stored as a whole 32-bit word

**Status:** open · **Severity:** correctness (miscompile, neighbours overwritten) · **Found:** 2026-12-07 (Sonnet review of `asm_instr`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
After the asm body, the output operand's register is written back to its C lvalue. For an output through a pointer to
`unsigned char` or `short`, tcc emits `str` (4 bytes) instead of `strb`/`strh`, so the three or two bytes after the
object are overwritten. A bit-field output is stored the same way, over the whole containing word, wiping the other
fields.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) void f(unsigned char *c, short *s, int v)
{
  asm("" : "=r"(*c) : "0"(v));
  asm("" : "=r"(*s) : "0"(v));
}
int main(void)
{
  unsigned char c[4] = {9, 9, 9, 9};
  short s[2] = {9, 9};
  f(c, s, 1);
  printf("%d %d\n", c[0], c[1]);
  printf("%d %d\n", s[0], s[1]);
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (ASan, UBSan) | `1 9` / `1 9` |
| tcc -O0, -O1, -O2 | `1 0` / `1 0` |

-O0 code of `f`: `mov r0, r5; str r0, [r6]` and `mov r0, r5; str r0, [r4]` (word stores for both outputs).

Judge verdict `o0` (out/nar.c). Bit-field forms: out/s1.c function `bf` (`asm("" : "=r"(s->a) : "0"(v))` on a 5-bit
field next to a 20-bit field set to 77): hosts `40977`, tcc -O0 and -O1 `40000`. out/mc2.c (`mrs` into a bit-field and
into `*c` of an `unsigned char` array, host side emulated): hosts `10771` `9`, tcc -O0 `10001` `0`; -O1 happens to be
right there.

## Root cause
Pass: none (inline asm output store, every level).
- source/frontend/tccasm.c:2228-2230 records each output as one ASM_OUTPUT with the operand's SValue.
- source/backend/arch/arm/thumb/arm-thumb-asm.c:612-677 (`asm_gen_code` epilog, the plain store at 673-674) stores `op->reg` back through
  `tcc_gen_mach_store_from_reg` with the operand rebuilt by `asm_operand_irop`; it has no bit-field
  (read-modify-write) path, and for the char/short pointer outputs the emitted store is a word `str`.
Missing condition: the output store must use the lvalue's own width, and a bit-field output must be inserted into its
field. Which step loses the 8/16-bit width (the SValue saved for the operand or its IR rebuild) is inferred, not traced.

## Regression lock
none

## Likely fix
Have the front end store outputs itself: give the asm a temporary of the operand's type and emit an ordinary C store
(`vstore`, which handles widths and bit-fields) after INLINE_ASM, as GCC's "=r" semantics allow; or carry the btype
and bit-field info into the epilog store.

**Fix complexity:** M
