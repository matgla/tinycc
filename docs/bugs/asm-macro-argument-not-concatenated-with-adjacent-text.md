# A `.macro` argument next to other text is substituted as tokens, not as text

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-14 (looking for a shape that shows an empty argument, while fixing `asm-macro-default-arguments-rejected.md`) · **Reported by:** qwen3.8-flash-next-iq3_xxs

## Summary

GAS expands a macro by substituting the argument's *text*, so an argument that
touches other text joins with it: `.byte 5\b` with `b=2` becomes `.byte 52`.
tcc substitutes the argument's *tokens* into the body, which leaves `5` and `2`
as two adjacent numbers and the assembler refuses the line. Only a `\name` inside
a quoted string of the body is substituted as text (`asm_macro_subst_string`).

## Reproducer

`txt.c` (every -O level; the integrated assembler, so the result does not depend
on the level):

```c
__asm__(".data\n"
        ".global tt\n"
        "tt:\n"
        ".macro tx a, b\n"
        ".byte 5\\b\n"
        ".byte \\a\n"
        ".endm\n"
        "tx 1, 2\n"
        ".text\n");
int main(void){return 0;}
```

GNU as: `tt` is `52 01`. tcc: `error: end of line expected` at the call.
An empty argument is the case that does work today (`tx 1,` gives `.byte 5`).

## Root cause

`tcc_assemble_internal`, the macro expansion (`if (t == '\\')` branch): the
argument's token string is copied into the expanded body token by token, without
spelling it as text and without re-tokenizing the result, so nothing merges with
the token that precedes or follows the `\arg` in the body.

## Regression lock

`tests/ir_tests/1008_asm_macro_arg_in_string.c` pins the string case, where the
text substitution is done.

## Likely fix

Spell the argument with `asm_macro_arg_text` where the body's `\arg` is adjacent
to other text (a token that is not a separator), and re-tokenize that text; keep
the token copy where the argument stands on its own.
