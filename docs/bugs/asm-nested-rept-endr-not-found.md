# Nested `.rept` blocks fail with ".endr not found"

**Status:** open · **Severity:** correctness (rejects valid code) · **Found:** 2026-12-07 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GNU as nests `.rept` (and `.irp`): each `.endr` closes the innermost open block. tcc collects the body of a
`.rept` up to the first `.endr`, so the inner `.endr` ends the outer block. The replayed body then holds an inner
`.rept` whose `.endr` is gone, and the inner collection runs to the end of the input.

## Reproducer
```c
__asm__(".rept 2\n.rept 3\n.byte 1\n.endr\n.endr");
```
| | result |
|---|---|
| arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -c | accepted (6 bytes of 1) |
| tcc -O0, -O1 | `error: we at end of file, .endr not found` |

Original program: `tccasm__asm_parse_directive/out/nest.c` (`.rept 2 / .rept 3 / .byte 1 / .endr / .byte 2 / .endr`
in a top-level asm, expected `1 1 1 2 1 1 1 2`).

## Root cause
Pass: none (assembler).
- source/frontend/tccasm.c:824-847 (`asm_parse_directive`, `case TOK_ASMDIR_rept`): the loop at 831-836
  `while (next(), tok != TOK_ASMDIR_endr)` stops at the first `.endr` with no nesting depth.
Missing case: a `.rept` inside the body being collected.

## Regression lock
none

## Likely fix
Count depth while collecting: `.rept` / `.irp` / `.irpc` increment it, `.endr` decrements it, and the collection
ends at the `.endr` that brings it to zero (that one is not added to the body). The replay already assembles the
inner `.rept` recursively.

**Fix complexity:** S
