# Linker script: `ALIGN(...)` inside an expression wipes the LOADADDR / `.` state of the enclosing expression

**Status:** open · **Severity:** correctness (wrong link address, silent) · **Found:** 2026-12-11 (Sonnet review of `ld_parse_primary`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
The ALIGN branch of `ld_parse_primary` parses its argument with `ld_parse_expr`, which resets the per-expression state
(`expr_has_loadaddr`, `expr_loadaddr_name`, `expr_loadaddr_nonlinear`, `expr_uses_dot`, `expr_coef`). Whatever the
enclosing expression saw before the `ALIGN` is forgotten: `LOADADDR(.data) + ALIGN(16)` loses the LOADADDR term, and
`. + ALIGN(4)` inside an output section loses the "uses `.`" mark and becomes a wrong absolute value. No diagnostic.

## Reproducer
Not judged (the hosts do not link with the script); linked by hand with armv8m-tcc and GNU ld (arm-none-eabi-gcc).
`out/a1.c`: `int d=1; int _start(void){return d;}`; `out/a1.ld` (flash 0x10000000, ram 0x20000000,
`.data : { *(.data*) } > ram AT> flash`, then at top level `. = 0x20000023;`):
```
sym_a  = LOADADDR(.data) + ALIGN(16);
sym_a0 = LOADADDR(.data) + 16;
```
`armv8m-tcc -fno-pic -mno-sb-relative-got -nostdlib -static -g -Wl,-oformat=elf32-littlearm -T out/a1.ld -o a1.elf out/a1.c`

| symbol | tcc (LMA of .data 0x10000010) | GNU ld (LMA of .data 0x10000014) |
|---|---|---|
| `sym_a` | `0x20000030` (LOADADDR dropped) | `0x30000044` = LMA + 0x20000030 |
| `sym_a0` | `0x10000020` | `0x10000024` |

`out/a3.ld` (same memory map), inside the output section:
`.data : { *(.data*) sym_y = . + ALIGN(4); sym_z = ALIGN(4) + .; } > ram AT> flash`

| symbol | tcc | GNU ld |
|---|---|---|
| `sym_y` (`. + ALIGN(4)`) | `0x00000000`, ABS | `0x20000008`, section 2 |
| `sym_z` (`ALIGN(4) + .`) | `0x20000004`, ABS | `0x20000008`, section 2 |

The two orders of the same sum give different values in tcc: the `.` read before the ALIGN is forgotten, the symbol is
treated as absolute (tccld.c:1041/1079 test `expr_uses_dot`). (`sym_z` vs GNU is a separate question of how `.` and
ALIGN combine inside a section; not part of this report.)

## Root cause
Pass: none (linker-script parser, every level).
- source/obj/tccld.c:416 (ALIGN branch of `ld_parse_primary`): `align = ld_parse_expr(p);`
- source/obj/tccld.c:684-689 (`ld_parse_expr`): clears `expr_has_loadaddr`, `expr_loadaddr_section_idx`,
  `expr_loadaddr_name`, `expr_uses_dot`, `expr_coef`, `expr_loadaddr_nonlinear`.
The `(` branch (line 523-530) already calls `ld_parse_or` for exactly this reason.

Missing condition: a nested expression (ALIGN's argument) must not reset the enclosing expression's state.

## Regression lock
none

## Likely fix
Call `ld_parse_or` in the ALIGN branch (as the `(` branch does), keep `coef = 0` for the ALIGN result, and set
`expr_loadaddr_nonlinear` if the argument itself carries a LOADADDR coefficient.

**Fix complexity:** S
