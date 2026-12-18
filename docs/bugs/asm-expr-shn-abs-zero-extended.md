# `asm_expr_unary` zero-extends 32-bit `SHN_ABS` symbol values, breaking negative `.set` constants

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-16 (review of `asm_expr_unary`) · **Reported by:** Antigravity, 2026-12-16

## Summary
When an assembler symbol defined via `.set` / `=` has a negative value (e.g. `.set NEG_ONE, -1`), `set_symbol` stores it in `Elf32_Sym.st_value` (`uint32_t`, `0xffffffff`) with `SHN_ABS`. Reading that symbol back in `asm_expr_unary` copies `esym->st_value` unsigned into `uint64_t pe->v` (`0x00000000ffffffffULL`), making `.if NEG_ONE < 0` and `.if NEG_ONE == -1` false, `.quad NEG_ONE` equal `4294967295`, and `.float NEG_ONE` emit `4294967296.0`.

## Reproducer
`out/t04_asm_expr_neg_set.c` (fails at every -O level, judged at `-O0`):

```c
// expect: -1 1 1 -1
#include <stdio.h>

__asm__(
    ".set NEG_ONE, -1\n"
    ".data\n"
    ".global g_neg\n"
    "g_neg:\n"
    "  .long NEG_ONE\n"
    ".global g_lt\n"
    "g_lt:\n"
    ".if NEG_ONE < 0\n"
    "  .long 1\n"
    ".else\n"
    "  .long 0\n"
    ".endif\n"
    ".global g_eq\n"
    "g_eq:\n"
    ".if NEG_ONE == -1\n"
    "  .long 1\n"
    ".else\n"
    "  .long 0\n"
    ".endif\n"
    ".global g_q\n"
    "g_q:\n"
    "  .quad NEG_ONE\n"
    ".text\n"
);

extern int g_neg;
extern int g_lt;
extern int g_eq;
extern long long g_q;

int main(void) {
    printf("%d %d %d %lld\n", g_neg, g_lt, g_eq, g_q);
    return 0;
}
```

Output:
- expected (`arm-none-eabi-as` agrees): `-1 1 1 -1\n`
- `tcc -O0`: `-1 0 0 4294967295\n`

(Also `out/t11b_asm_float_neg_set.c`: `.float NEG_ONE` prints `4294967296.0` instead of `-1.0`.)

## Root cause
Pass: none (integrated assembler).
`source/frontend/tccasm.c:553` (`asm_expr_unary`): `pe->v = esym->st_value;` reads the 32-bit unsigned `Elf32_Addr` field without sign-extension into the 64-bit `ExprValue.v` used by `asm_expr_cmp` (64-bit signed `<` / `==`), `.quad`, and `asm_float_value` (`(float)(int64_t)e.v`).

Missing condition: an `SHN_ABS` symbol's constant value read into a 64-bit `ExprValue` must preserve its signed 32-bit (or full 64-bit) value rather than zero-extending `uint32_t` `st_value`.

## Regression lock
none

## Likely fix
Sign-extend `(int32_t)esym->st_value` when `PTR_SIZE == 4` (or keep full 64-bit `.set` values for `SHN_ABS` symbols alongside `ElfSym`).

**Fix complexity:** S
