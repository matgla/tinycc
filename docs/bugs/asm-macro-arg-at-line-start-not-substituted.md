# A `\arg` at the start of a `.macro` body line is not substituted

**Status:** open · **Severity:** rejects valid · **Found:** 2026-12-21 (writing a variant test for `asm-macro-argument-not-concatenated-with-adjacent-text.md`) · **Reported by:** Muse Glimmer 1.5 30B UD-Q4_K_XL (dflash)

## Summary

A `\arg` that is the first token of a line in a `.macro` body expands
to the argument's name spelled literally, not to the argument: the
body collection stores a `TOK_LINENUM` between the `\` and the
argument's name (`tok_str_add_tok` inserts one when the line changes),
and the expansion in `tcc_assemble_internal` reads that token as `bt`
and `continue`s, dropping the `\` and leaving the bare name.  The same
`\arg` after a directive on the line (`.byte \arg`) substitutes
correctly.

## Reproducer

```c
__asm__(".data\n"
        ".macro mk a\n"
        "\\a:\n"
        ".byte 6\n"
        ".endm\n"
        ".global foo\n"
        "mk foo\n"
        ".text\n");
extern unsigned char foo[];
```

GNU as defines label `foo` and emits 6.  tcc defines a label `a`
instead (the bare argument name), so `foo` is undefined at link.
A first-token `\arg` in a nested `.macro` body hits the same path when
the outer macro expands.

## Root cause

`source/frontend/tccasm.c`, the `.macro` body collection: for a `\`
token it calls `tok_str_add_tok(m->body)` for the following token,
which inserts `TOK_LINENUM` before it when `file->line_num` changed.
The expansion (`if (t == '\\')`) then does one `tok_get` for `bt` and
`if (bt == TOK_LINENUM) continue;` — the `\` and the argument name are
both lost from the substitution, and the name is emitted as an ordinary
body token.

## Regression lock

`tests/ir_tests/1108_asm_macro_arg_at_line_start.c` pins the failing
shape as an `xfail` test for this report.
