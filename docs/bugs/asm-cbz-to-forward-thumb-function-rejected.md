# asm cbz/cbnz to a forward Thumb function label fails to link ("misaligned: offset 1")

**Status:** open · **Severity:** rejects-valid (link error) · **Found:** 2026-12-14 (Sonnet review of `relocate`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

**Fix complexity:** S

## Summary
`cbz r, t`, where `t` is defined later and typed as a Thumb function (`.thumb_func` / `.type t, %function`), stops the
link with `R_ARM_THM_JUMP6 (cbz/cbnz) target out of range or misaligned: offset 1 (0..126, even)`. GNU as/ld accept it.
The target is in range and even; the odd offset is the Thumb bit of the symbol value.

## Reproducer
Program `out/cbzfn.c`:

```c
#include <stdio.h>
__attribute__((noinline)) int f(int a)
{
  int r;
#ifdef __arm__
  __asm__ volatile("movs %0, #1\n\t"
                   "cbz %1, cbz_target\n\t"
                   "adds %0, %0, #1\n\t"
                   ".thumb_func\n\t"
                   ".type cbz_target, %%function\n"
                   "cbz_target:\n\t"
                   "adds %0, %0, #10"
                   : "=&l"(r) : "l"(a) : "cc");
#else
  r = a ? 12 : 11;
#endif
  return r;
}
int main(void)
{
  printf("%d\n", f(0));
  printf("%d\n", f(1));
  return 0;
}
```

| build | result |
|---|---|
| hosts (C model of the asm) | `11` `12` |
| arm-none-eabi-gcc -O1 -c (GNU as) | assembles; `cbz r0, <cbz_target>` = `b100` |
| tcc -O0 (judge: error) | link error, `offset 1` |

A reduced `.s` form (`cbz r0, t; nop; .thumb_func; .type t,%function; t: bx lr`, `out/c.s`) gives the same error from
`armv8m-tcc` at -O0, -O1, -O2 and -Os, and links with `arm-none-eabi-as` + `ld`.

## Root cause
Pass: none (linker). `source/backend/arch/arm/arm-link.c:relocate`, `case R_ARM_THM_JUMP6` (lines 277-298):
`x = val - addr - 4` (line 286) keeps bit 0 of an STT_FUNC Thumb symbol, and the `(x & 1)` test (line 288) rejects it.
The assembler strips that bit only for a target already defined (`arm-thumb-asm.c`, the `asm_sym_here` branch); a
forward label always goes through the relocation.

Missing condition: the Thumb bit of the target symbol must not be part of a CBZ/CBNZ branch offset.

Not the same as `asm-cbz-forward-label-addend-dropped.md` (the addend in the same case) or
`thm-pc12-literal-load-keeps-thumb-bit.md` (literal loads).

## Regression lock
none

## Likely fix
In the `R_ARM_THM_JUMP6` case use `x = (val & ~1) - addr - 4`. A real odd target (an addend of 1) cannot occur
through `val` alone today, because the addend is not carried (see the report above).
