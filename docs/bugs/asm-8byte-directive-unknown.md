# `.8byte` is unknown in the assembler (`':' expected`)

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-15 (while fixing `asm-common-gas-directives-unknown.md`) · **Reported by:** Qwen4 35B-A3B Q8_0

## Summary
`.8byte` — the 8-byte counterpart of the `.2byte`/`.4byte` constants — has no token, so a valid GNU as input is
refused. It is not in the directive list of `asm-common-gas-directives-unknown.md` (which names `.2byte`, `.4byte`
and `.octa` but not `.8byte`), so it is a sibling, not covered by that fix.

## Reproducer
`x.s`:

```
.syntax unified
.thumb
.data
.global x
x: .8byte 0x1122334455667788
.text
```

| | result |
|---|---|
| arm-none-eabi-as -mcpu=cortex-m33 -mthumb | accepted (8 bytes `88 77 66 55 44 33 22 11`) |
| armv8m-tcc -c x.s (every level) | `x.s:5: error: ':' expected` |

## Root cause
Pass: none (assembler).
- source/frontend/tcctok.h: no `DEF_ASMDIR` for `.8byte`; the digit-leading-directive lexing added to
  `next_nomacro_raw()` in source/frontend/tccpp.c (`case '.'`) only materialises a run that names a *known*
  directive, so `.8byte` falls back to the number path (`.`, then `8`) and the parser reports `':' expected`.

Missing case: `.8byte` among the known digit-leading directives.

## Regression lock
none

## Likely fix
Add `DEF_ASMDIR(8byte)` (token `TOK_ASMDIR_8byte`) and, in `asm_data()` in source/frontend/tccasm.c, a size-8
branch next to the `.octa` (size 16) one: emit the 8-byte constant little-endian, two 4-byte words. The
digit-leading lexing then picks the token up unchanged.

**Fix complexity:** S
