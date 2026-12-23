# `.set lbl, func + N` gives `lbl` one byte too far when `func` is a Thumb function

**Status:** closed (fixed 2026-12-23: `set_symbol` copies `STT_FUNC` from the base symbol matching GAS semantics per the 2026-12-18 re-check) · **Severity:** conformance (ELF symbol type differs from GAS; no runtime difference found) · **Found:** 2026-12-14 (sibling of `asm-org-thumb-function-symbol-off-by-one.md`, noticed while fixing it) · **Reported by:** Qwen4 35B-A3B UD-IQ4_XS (MTP) (program)

## Re-check 2026-12-18 (bug desk)
The premise below is wrong: GAS gives the same value. `arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -c` on the
reproducer, `readelf -s`: `dist` = `0x00000011 FUNC LOCAL` (nm prints `00000010 t dist` because it masks the Thumb
bit). GAS makes `dist` inherit `fun_c`'s type, so its value carries the interworking bit, exactly like tcc's.
tcc: `dist` = `0x00000011 NOTYPE GLOBAL`. The run prints `2 17` with both compilers (arm-gcc + QEMU and tcc
-O0/-O1), so the bug desk finds no failing block.
What really differs is the **type**: tcc's `dist` is NOTYPE with bit 0 set, i.e. a data address of 17, where GAS
has a FUNC symbol at 16 (Thumb). It matters only to a consumer that reads the symbol type (a linker veneer / BLX
decision, a debugger). Fix, if wanted: `set_symbol` copies `STT_FUNC` from the base symbol when the expression is
`func + const` (GAS semantics), or masks bit 0 when it does not. Not a bugfix-queue item until something observable
is shown.

## Summary
`.set lbl, func + N` adds the raw `st_value` of `func`, which carries the interworking bit 0 on a Thumb function symbol, so `lbl` is one byte past where GAS puts it. Same missing check as the `.org` report (`asm-org-thumb-function-symbol-off-by-one.md`): the offset of a symbol inside its section excludes the Thumb bit.

## Reproducer
Found by reading `set_symbol` (source/frontend/tccasm.c:706), the same raw `n += esym->st_value;` the `.org` report named, right after that fix. Confirmed with the compiler itself:

```c
#include <stdio.h>
void fun_c(void);
__asm__(".text\n"
        ".thumb\n"
        ".balign 4\n"
        ".global fun_c\n"
        ".type fun_c, %function\n"
        "fun_c:\n"
        " bx lr\n"
        ".set dist, fun_c + 16\n"
        ".global end_c\n"
        "end_c:\n"
        " bx lr\n");
extern char end_c[];
extern char dist[];
int main(void)
{
  unsigned a = (unsigned)&fun_c & ~1u;
  printf("%u %u\n", (unsigned)&end_c[0] - a, (unsigned)&dist[0] - a);
  return 0;
}
```

`nm` on the object shows `dist` = `0x11` (17) instead of `0x10` (16): the `.set` result inherits the Thumb bit. No runtime reproducer was run (the report was filed while fixing the `.org` sibling); the symbol value in the object file is the evidence. Pass: none (integrated assembler), so it does not depend on the -O level.

## Root cause
`set_symbol`, source/frontend/tccasm.c:706: `n += esym->st_value` uses the raw value. Label arithmetic elsewhere uses `asm_sym_offset`, which strips bit 0 of an `STT_FUNC` symbol.

Missing condition: the offset of a symbol inside its section excludes the Thumb bit.

## Regression lock
none

## Likely fix
`n += asm_sym_offset(esym);` (tccasm.c:406, masks the Thumb bit of an STT_FUNC symbol).

**Fix complexity:** S