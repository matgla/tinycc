# `\@` (the macro invocation counter) in a `.macro` body is not substituted: "bad expression syntax"

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-15 (Sonnet review of `asm_parse_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In a GAS macro body `\@` expands to the number of macros executed so far (0, 1, ...), used for unique local labels
(`1\@:`) and counters. tcc copies `\` and `@` into the expansion unchanged, so `.long \@` fails with "bad expression
syntax" and `x\@:` with "known instruction expected".

## Reproducer
`out/macat.c` (the integrated assembler: every -O level):
```c
#include <stdio.h>
__asm__(".data\n.macro num\n.long \\@\n.endm\n.globl mt\nmt:\nnum\nnum\n.text\n");
extern int mt[];
int main(void) { printf("%d %d\n", mt[0], mt[1]); return 0; }
```
| build | output |
|---|---|
| gcc -m32, clang -m32 (GNU as / LLVM MC) | `0 1` |
| arm-none-eabi-gcc -c | assembles |
| tcc -O0 / -O1 / -O2 / -Os | `macat.c:10: error: bad expression syntax [` |

## Root cause
Pass: none (integrated assembler).
`source/frontend/tccasm.c:tcc_assemble_internal`, macro expansion (lines 2449-2486): after a `\` the next token is
substituted only when it names a macro argument; any other token, `@` included, is copied with its `\`
("not an argument reference", lines 2483-2486). No invocation counter exists.
Missing condition: `\@` in a macro body expands to the macro execution count.

## Regression lock
none

## Likely fix
Keep a global count of macro expansions; in the `\` branch, when the next token is `@`, emit the count as a number
token (`TOK_CINT`) and increment it per expansion. Text adjacency (`x\@`) needs the text substitution of
`asm-macro-argument-not-concatenated-with-adjacent-text.md`.

**Fix complexity:** S
