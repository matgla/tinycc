# Form feed and vertical tab are not counted as white space: `#x` and `-E` glue the neighbouring tokens

**Status:** open · **Severity:** correctness (miscompile: wrong value) · **Found:** 2026-12-16 (Sonnet review of `next_nomacro_raw`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-sonnet-5-5 (verification)

## Summary
A `\f` or `\v` that starts a lexer step is skipped silently. No space token is made even with `PARSE_FLAG_SPACES`, so
`#x` and `-E` output lose the white space between the two neighbouring tokens. (A run that begins with a space or tab
swallows them correctly.) A CR takes the same branch; a lone CR as a line end is `lone-cr-not-a-line-break.md`.

## Reproducer
`out/ws_fv.c` (`<FF>` is the byte 0x0C, `<VT>` 0x0B):

```c
#include <stdio.h>
#define S(x) #x
int main(void)
{
  printf("[%s]\n", S(p<FF>q));
  printf("[%s]\n", S(r<VT>s));
  return 0;
}
```

| | output |
|---|---|
| gcc, clang (hosts) | `[p q]` `[r s]` |
| tcc -O0 (and every level: lexer only) | `[pq]` `[rs]` |

Judge verdict `o0`. `armv8m-tcc -E` writes the same glued strings (`"pq"`, `"rs"`).

Related: inside a directive C allows only space and tab (C11 6.10p5), so `#define F<FF>(x) + 1` is not strictly valid;
the hosts still make `F` object-like, tcc makes it function-like (`out/wsdef.c`: `'F' undeclared`).

## Root cause
Pass: none (preprocessor). `source/frontend/tccpp.c:next_nomacro_raw`, lines 6531-6535: `case '\f': case '\v':
case '\r':` do `p++; goto redo_no_start` and never reach `maybe_space` (lines 6525-6530).

Missing condition: every non-newline white-space character must yield white space when `PARSE_FLAG_SPACES` is set.

## Regression lock
none

## Likely fix
Move `\f` and `\v` (and the CR of a CR LF) to the `' '` / `'\t'` case.

**Fix complexity:** S
