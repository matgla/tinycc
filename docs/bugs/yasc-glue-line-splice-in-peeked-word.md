# yasc_glue peeks at raw bytes: a line splice between `@` and `(`, or `?` and `out`, is rejected

**Status:** open · **Severity:** rejects-valid (low) · **Found:** 2026-12-11 (Sonnet review of `yasc_glue`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`yasc_glue` decides `*@(` and `(?out` by reading the raw bytes after the token (`*file->buf_ptr == '('`, `yg_at_word("out")`). A backslash-newline there is not skipped, though phase 2 deletes it everywhere else (`*\<nl>view s` works, because that case goes through the lexer's own whitespace skipping and `glued`).

## Reproducer
`out/s2.c` (`const char *@\<nl>(const, view) s`, `#pragma yasc`, expected output `4`):
`error: plain pointer in yasc: say owned or view for 'const char *'` and `error: ',' expected (got "@")` at -O0.
`out/s5.c` (`static void set(?\<nl>out int *p)`, expected output `5`): `error: identifier expected`.
Same program with no splice: accepted, prints the expected value (verified: s2 without the splice prints `4`, s5 prints `5`). The splice versions fail the same way at -O0 and -O1 (front end, every level).

## Root cause
source/frontend/tccpp.c: yasc_glue, line 7285 (`*file->buf_ptr == '('` after `@`) and yg_at_word (7152-7158) used at lines 7268, 7275: they compare bytes at `file->buf_ptr` without skipping `\`+newline.

Missing condition: the byte after `@` / `?` (and the word after `?`) is read after line splices are removed.

## Regression lock
none

## Likely fix
Skip `\`+`\n` (and `\`+`\r\n`) at `buf_ptr` in a helper used by both places (or lex the next token with `next_nomacro_raw` in a saved state).

**Fix complexity:** S
