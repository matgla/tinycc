# `.data N` / `.text N` / `.bss N` (a subsection number) fail with "end of line expected"

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-07 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GNU as takes an optional subsection number after `.text`, `.data` (and tcc after `.bss`). tcc parses it with
`asm_int_expr`, which already leaves `tok` on the token after the expression (the line end), and then calls
`next()` once more. That eats the newline, and the end-of-statement check in `tcc_assemble_internal` sees the next
line's first token (or EOF).

## Reproducer
```c
__asm__(".data 0\n.byte 2");
```
| | result |
|---|---|
| arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -c | accepted |
| tcc -O0, -O1 | `error: end of line expected` |

Also fails: `__asm__(".data 0");` alone and `.data 1`. Plain `.data` works. Original program:
`tccasm__asm_parse_directive/out/textn.c` (`.pushsection .data / tab: .byte 1 / .data 0 / .byte 2 / .byte 3 /
.popsection`, expected `1 2 3`).

## Root cause
Pass: none (assembler).
- source/frontend/tccasm.c:1018-1035 (`case TOK_ASMDIR_text/data/bss`): lines 1028-1029
  `n = asm_int_expr(s1); next();`; the `next()` is one too many.
- tccasm.c:1604-1606: `if (tok != ';' && tok != TOK_LINEFEED) expect("end of line");`.
Missing case: none; an extra `next()` after the number.

## Regression lock
none

## Likely fix
Drop the `next()` after `asm_int_expr`. Then check the meaning: for `n != 0` tcc switches to a separate section
named `.data1` (`snprintf("%s%d")`), while in GNU as `.data 1` is subsection 1 of `.data`, laid out after
subsection 0 in the same output section; `.data 0` must return to the main `.data` (as `n == 0` already does).

**Fix complexity:** S
