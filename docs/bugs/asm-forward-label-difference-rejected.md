# Assembler `.long 2f - 1f` / `.long end - start` with a label defined later is refused: "invalid operation with label"

**Status:** open · **Severity:** rejects valid program · **Found:** 2026-12-11 (Sonnet review of `asm_expr_sum`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In the `-` branch of `asm_expr_sum`, `a - b` with `b` not yet defined (a forward label: `elfsym(b) == NULL`) goes to
`cannot_relocate` (source/frontend/tccasm.c:440-442) and stops the build. GAS accepts the difference of two labels of
one section and resolves it once both are defined. The code comment calls it "less powerful than gas", but
`.long 2f - 1f` / `.long end - start` size tables are ordinary assembler.

## Reproducer
```c
#include <stdio.h>
__asm__(".data\n.balign 4\n.globl tab\ntab: .long 2f - 1f\n1: .long 7\n.long 8\n2: .long 9\n.globl tab2\ntab2: .long e - s\ns: .long 1\n.long 2\ne:\n.long 5\n.text\n");
extern int tab, tab2;
int main(void){ printf("%d\n", tab); printf("%d\n", tab2); return 0;}
```

| | output |
|---|---|
| gcc, clang (-m32) | `8` / `8` |
| tcc -O0 (the assembler does not depend on the level) | `error: invalid operation with label` |

Program `out/a2.c` (judge verdict `error`); `out/a3.c` (`.long 9 - (b - a)` before `a:` and `b:`) is refused the
same way. `out/b2.c`, with every label defined before its use, builds and agrees with the hosts.

## Root cause
Pass: none (assembler).
source/frontend/tccasm.c:440-442 (asm_expr_sum): `esym2 == NULL` (the subtrahend is still undefined) goes straight to
`cannot_relocate`; the expression is evaluated once, at parse time, with no deferred fix-up.

Missing condition: a difference of two labels of one section must be evaluated even if one of them is defined later.

## Regression lock
none

## Likely fix
Record such an expression (the two symbols, the addend and the place it is written) and patch the word when the
assembly of the section ends and both symbols are defined in the same section; refuse it then if they are not.

**Fix complexity:** L
