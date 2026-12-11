# x86_64 inline asm rejects a displacement that starts with a parenthesised subexpression: `(2)+4(%1)`, `(2+3)*4(%1)`

**Status:** open · **Severity:** correctness (valid program refused, every level) · **Found:** 2026-12-10 (Sonnet review of `parse_operand`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
A memory operand whose displacement expression begins with `(` but continues after the `)` (`(2)+4(%rsi)`,
`(2+3)*4(%rsi)`) is valid AT&T syntax (gcc and clang take it). tcc stops with
`error: bad operand with opcode 'lea'`.

## Reproducer
```c
#include <stdio.h>
__attribute__((noinline)) long f(long b){ long r; __asm__("lea (2)+4(%1), %0":"=r"(r):"r"(b)); return r;}
int main(void){ printf("%ld\n", f(100)); return 0;}
```
(out/b1.c; out/a1.c uses `(2+3)*4(%1)`, hosts `120`.)

| | output |
|---|---|
| hosts (gcc -O2, clang -O2) | `106` |
| x86_64-tcc -O0, -O1, -O2, -Os | `b1.c:2: error: bad operand with opcode 'lea'` |

## Root cause
Pass: none (x86_64 inline assembler).
`source/backend/arch/x86_64/x86_64-asm.c: parse_operand`, lines 452-466: after `(`, when the next token is not
`%`, the code takes the bracketed expression as the whole displacement, `expect`s `)` and stops there. The rest of
the expression (`+4`, `*4`) is never parsed, so the operand ends at `+`/`*` and the `(%reg)` part is not reached.
Missing condition: the bracketed value must be the left operand of the rest of the displacement expression, not
the whole of it.

(Related, a different missing condition in the same branch: docs/bugs/x86-asm-index-only-no-disp-rejected.md,
`(,%reg,s)`.)

## Regression lock
none

## Likely fix
In the non-`%` branch, push back the `(` and let `asm_expr` parse the whole displacement (its primary handles
parentheses), then fall through to the `(%reg...)` check; or continue the binary-operator parse with the bracketed
value as the left operand.

**Fix complexity:** S
