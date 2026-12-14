# A `\arg` in a `.macro` parameter's default value is refused ("stray '\' in program")

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-14 (probing the parameter list written for `asm-macro-default-arguments-rejected.md`) · **Reported by:** qwen3.8-flash-next-iq3_xxs

## Summary

A default value may name another parameter (`b=\a`). The `.macro` parameter list is
read with the ordinary tokenizer flags — only the macro *body* is collected with
`PARSE_FLAG_ACCEPT_STRAYS` — so the backslash is a stray character and the
definition is refused. GNU as reads the whole parameter list as text and inserts
the default's text where the body writes `\b`.

## Reproducer

`da.c` (every -O level; the integrated assembler, so the result does not depend on
the level):

```c
__asm__(".data\n"
        ".global dd\n"
        "dd:\n"
        ".macro da a, b=\\a\n"
        ".ascii \"x\\b\"\n"
        ".endm\n"
        "da 4\n"
        ".text\n");
extern unsigned char dd[];
int main(void) { printf("%d %d\n", dd[0], dd[1]); return 0; }
```

GNU as (host binutils 2.47.50): prints `120 97` (`x`, `a`). tcc:
`error: stray '\' in program` at the `.macro` line.
With a numeric body the same definition fails in GNU as too (`Error: bad
expression`), so only the shapes GNU as assembles are at stake here.

## Root cause

`asm_parse_directive`, `case TOK_ASMDIR_macro`: the default value is collected by
`tok_str_add_tok` under the directive's parse_flags, which do not include
`PARSE_FLAG_ACCEPT_STRAYS` (the body collection a few lines below sets it). A
stored default is also used as its tokens at the call, so a `\name` inside it is
never substituted.

## Regression lock

none

## Likely fix

Collect a default with `PARSE_FLAG_ACCEPT_STRAYS` as the body is, and substitute
`\name` in it against the parameters that precede it when a call fills that
argument.
