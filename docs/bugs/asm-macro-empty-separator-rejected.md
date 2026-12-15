# `\()` (the empty separator) in a `.macro` body is refused: "stray '\' in program"

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-15 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GAS macros use `\()` to end an argument reference and expand it to nothing (`\v\()` -> the value of `v`; `l\v\():`
builds a label). tcc refuses `\()` even where the argument stands alone: `.long \v\()` stops with "stray '\' in
program". This is not the text-adjacency bug of `asm-macro-argument-not-concatenated-with-adjacent-text.md`: here no
text touches the argument, the `\(` itself is not accepted.

## Reproducer
`out/macpar.c` (the integrated assembler: every -O level):
```c
#include <stdio.h>
__asm__(".data\n.macro one v\n.long \\v\\()\n.endm\n.globl mt\nmt:\none 4\none 5\n.text\n");
extern int mt[];
int main(void) { printf("%d %d\n", mt[0], mt[1]); return 0; }
```
| build | output |
|---|---|
| gcc -m32, clang -m32 (GNU as / LLVM MC) | `4 5` |
| arm-none-eabi-gcc -c | assembles |
| tcc -O0 / -O1 / -O2 / -Os | `macpar.c:10: error: stray '\' in program` |

## Root cause
Pass: none (integrated assembler).
`source/frontend/tccasm.c`: the macro body is recorded as tokens (`asm_parse_directive`, `.macro` case, lines
1591-1598 keep a `\` token) and the expansion in `tcc_assemble_internal` (lines 2449-2486) treats only `\argname`;
the `\` followed by `(` `)` is copied as is, and the preprocessor's lexer then reports the stray `\`
(`source/frontend/tccpp.c`:1743) when the expansion is read (inference on which lexer step reports it; the message
is tccpp's).
Missing condition: `\()` in a macro body is an empty separator, dropped by the expansion.

## Regression lock
none

## Likely fix
In the expansion's `\` branch, when the next tokens are `(` `)`, drop the three tokens (and, once argument text is
substituted as text per `asm-macro-argument-not-concatenated-with-adjacent-text.md`, use it as the join point).

**Fix complexity:** S
