# `.section name,"aS",@progbits` is refused: the `@` type never arrives (it is a line comment on ARM) and the parser eats the next directive

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-14 (while fixing docs/bugs/asm-section-entsize-group-args-rejected.md) · **Reported by:** Qwen4 35B-A3B UD-IQ4_XS (MTP)

## Summary

On ARM `@` starts a line comment (`tccpp.c` `case '@'`: "GAS for ARM reads '@' as a line comment"), so in
`.section foo,"aS",@progbits` the type never arrives as a token: `@progbits` is a comment and GAS sees
`.section foo,"aS"`, which it accepts (host gcc, where `@` prefixes the type, accepts it too). tcc's `.section`
parser, after the flags string and the `,`, advances looking for the type, finds no `@`/`%` token (it was
eaten by the comment), and then advances once more unconditionally — swallowing the first token of the *next*
directive — so the end-of-line check fails.

## Reproducer

`.scratch/sibling.c` (every level; the integrated assembler, so the result does not depend on -O):

```c
#include <stdio.h>
__asm__(".section foo,\"aS\",@progbits\n"
        ".global val\n"
        "val: .byte 5\n"
        ".text\n");
extern unsigned char val[];
int main(void){ printf("%d\n", val[0]); return 0; }
```

GNU as and host gcc accept it (expected `5`; on ARM GAS the `@progbits` is a comment, leaving the valid
`.section foo,"aS"`). tcc (base tree, and also after the fix of docs/bugs/asm-section-entsize-group-args-rejected.md,
which does not touch this): `error: end of line expected` at the `.text` line.

## Root cause

`asm_parse_directive`, `case TOK_ASMDIR_section` / `TOK_ASMDIR_pushsection` (source/frontend/tccasm.c): after the
flags string, when `tok == ','` the code does `next()`, an optional `@`/`%` skip, then an unconditional `next()`
for the type token. When the type is spelled `@...` on ARM the lexer already consumed it as a line comment: the
token after the `,` is `TOK_LINEFEED`, the optional skip does not fire, and the unconditional `next()` eats the
next directive's first token; the end-of-line check (`expect("end of line")`) then fails. (The `tok == '@'` arm is
dead on ARM for the same reason.)

Missing condition: when the token after the `,` is a line terminator (`;` / `TOK_LINEFEED` / `CH_EOF`), the type
argument is absent — no further token may be consumed.

## Regression lock

none

## Likely fix

Consume the type token only when one is there: after the optional `@`/`%` skip, stop if the current token is a line
terminator, and only then advance past the type. The extra-argument skip loop added by the fix of
docs/bugs/asm-section-entsize-group-args-rejected.md sits right after this spot and needs no change.

**Fix complexity:** S