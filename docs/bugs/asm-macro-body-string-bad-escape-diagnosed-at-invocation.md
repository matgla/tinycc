# A bad escape in a `.macro` body string is diagnosed where the macro is invoked, not where the body is written

**Status:** open · **Severity:** diagnostics (an error moves to the wrong line, or is not said at all; no wrong code) · **Found:** 2026-12-14 (while fixing asm-macro-arg-not-substituted-in-string.md) · **Reported by:** Qwen3.8-Flash-Next IQ3_XXS

## Summary

`asm-macro-arg-not-substituted-in-string` was fixed by keeping a `.macro` body's strings as their raw text
(`TOK_PPSTR`) so that `\arg` is still spelled `\arg` at expansion; `next()` parses the PPSTR back into a string
token when the expanded body is read. The escape processing that used to run while the body was *collected* now runs
when the macro is *expanded*, so an error in a body string's escapes is reported at the invocation's line — and never
at all for a macro that is never invoked. GAS also parses a macro body only at expansion, so the behaviour is right;
the line the error names is not.

## Reproducer

```
	.data
	.global s1
s1:
	.macro bad v
	.asciz "q\xz"
	.endm
	bad 1
	.global s2
s2:
	.text
```

`armv8m-tcc -w -c x.s -o x.o` (the same under `-ccompat`; no `-O` level matters — this is the integrated assembler):

| | output |
|---|---|
| before the fix | `x.s:5: error: more hex digits in universal-character-name expected` (line 5 is the `.asciz`), and the same error when `bad 1` is left out |
| after the fix | `x.s:8: error: more hex digits in universal-character-name expected` — the line after the invocation; no error at all when `bad 1` is left out |

## Root cause

Pass: none (integrated assembler).
`source/frontend/tccasm.c`: the `.macro` body is collected with `PARSE_FLAG_TOK_STR` cleared, so `parse_string` /
`parse_escape_string` (`source/frontend/tccpp.c`) no longer runs on a body string at definition time; it runs in
`next()`'s `convert:` step while the expanded body is read, i.e. with `file->line_num` at the invocation. Nothing in
the expansion carries the body's own line: `begin_macro(expanded, 1)` is given a token string with no `TOK_LINENUM`
tokens in it.

## Regression lock

None. `tests/ir_tests/1008_asm_macro_arg_in_string.c` locks the substitution itself, not the diagnostics.

## Likely fix

At `.macro` collection, validate a body string's escapes where the body is read (without keeping the parsed value), or
put the body's `TOK_LINENUM` into the collected body and carry it through the expansion so the error lands on the
body's line.
