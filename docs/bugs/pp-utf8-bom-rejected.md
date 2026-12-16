**Status:** open · **Severity:** correctness (valid program refused) · **Found:** 2026-12-16 (function review) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-sonnet-5-5 (verification)

# A UTF-8 byte order mark at the start of a source file is read as an identifier

## Summary
GCC and Clang skip a leading `EF BB BF`. tcc lexes it as an identifier, so the `#` after it is not at the start of a
line.

## Reproducer
`out/bom.c` (the file begins with the bytes `EF BB BF`):

```c
<BOM>#include <stdio.h>
int main(void)
{
  printf("ok\n");
  return 0;
}
```
Hosts print `ok`. tcc -O0: `bom.c:1: error: ';' expected (got "#")` (judge verdict `error`; a front-end refusal, so no
level gets further).

A header that starts with a BOM fails the same way.

## Root cause
`source/frontend/tccpp.c:next_nomacro_raw`, lines 7104-7106: every byte >= 0x80 starts an identifier, and nothing
drops a BOM when a file is opened.

Missing condition: a BOM at offset 0 of a source or header file must be skipped, leaving `TOK_FLAG_BOL | TOK_FLAG_BOF`
set.

## Regression lock
none

## Likely fix
Skip the three bytes after the first buffer fill of a newly opened file (main file and includes).

**Fix complexity:** S
