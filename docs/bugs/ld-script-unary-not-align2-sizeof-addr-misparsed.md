# Linker script: unary `!`, two-argument `ALIGN(exp, align)`, `SIZEOF` and `ADDR` are mis-parsed or silently 0

**Status:** open · **Severity:** correctness (wrong link address, silent) / rejects valid script · **Found:** 2026-12-11 (Sonnet review of `ld_parse_primary`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`ld_parse_primary` only knows the unary operators `~` and `-`; any other token that starts a primary (`!`, unary `+`)
is not consumed and the primary yields 0. `SIZEOF(...)` and `ADDR(...)` are TODO stubs that skip their argument and
yield 0 without a diagnostic. `ALIGN` accepts one argument only; the GNU two-argument form is a parse error.

## Reproducer
Not judged (the hosts do not link with the script); linked by hand with armv8m-tcc and GNU ld. Script: `out/a1.ld`
with its four `sym_*` lines replaced by the one line shown (top level, after `. = 0x20000023;`), program `out/a1.c`,
command as in ld-align-arg-resets-outer-expr-state.md.

| line | tcc | GNU ld |
|---|---|---|
| `sym_x = !0;` | `0x0` | `0x1` |
| `sym_x = ALIGN(0x23, 16);` | `error: linker script: expected ')'` | `0x30` |
| `sym_x = SIZEOF(.text) + 4;` | `0x4` | `0x18` (.text is 0x14 bytes) |
| `sym_x = ADDR(.data);` | `0x0` | `0x20000000` |
| `sym_x = ALIGN(0);` | `0x0` | `0x20000023` |

Unary `+` is also not a primary, but `+3` and `5 + +3` come out right (3, 8) by accident: the primary yields 0 and the
additive loop then consumes the `+` as a binary operator.

## Root cause
Pass: none (linker-script parser, every level).
- source/obj/tccld.c:532-544: the unary chain has only `~` and `-`; no else branch diagnoses an unexpected token.
- source/obj/tccld.c:446-463: SIZEOF and ADDR skip to `)` ("TODO") and leave `val = 0`.
- source/obj/tccld.c:412-419: ALIGN parses one expression then expects `)`; `align == 0` gives
  `(lc - 1) & ~(-1) = 0`.

Missing condition: every token that begins a primary must be evaluated or diagnosed; an unimplemented builtin must be
an error, not 0.

## Regression lock
none

## Likely fix
Add `!` (logical not) and unary `+` branches and an error for any other token; accept `ALIGN(exp, align)`;
implement SIZEOF/ADDR after layout like LOADADDR, or `tcc_error_noabort` until then; treat `ALIGN(0)` as `ALIGN(1)` or
diagnose it.

**Fix complexity:** S
