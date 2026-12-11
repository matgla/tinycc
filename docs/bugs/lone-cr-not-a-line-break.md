# A lone CR (not followed by LF) is not a line break: a `//` comment swallows the next line, `__LINE__` is low

**Status:** open · **Severity:** correctness (wrong code; only with old-Mac CR line ends in the source) · **Found:** 2026-12-11 (Sonnet review of `parse_pp_string`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
GCC and clang treat a CR that is not followed by LF as an end of line. tcc treats it as white space everywhere in the
lexer: it does not count a line, it does not end a `//` comment, a directive or a skipped string. A `//` comment
ended by a lone CR therefore swallows the statement after it, and `__LINE__` is one too low per lone CR. How physical
lines map to new-lines is implementation-defined (C11 5.1.1.2p1, phase 1), but tcc silently drops code that both
hosts compile.

## Reproducer
`out/p10.c` (`<CR>` is one 0x0D byte, no LF after it):

```c
#include <stdio.h>
int main(void){
  int x = 1;
  // note<CR>x = 5;
  printf("%d %d\n", x, __LINE__);
  return 0;}
```

| | output |
|---|---|
| gcc, clang (hosts) | `5 6` |
| tcc -O0, -O1, -O2, -Os | `1 5` |

Judge verdict `o0`; -O1/-O2/-Os run with `tcc_run`. Lexer only. `out/p7.c` (`x<CR>y` inside `#if 0`) and
`out/p8.c` (`"a<CR>b"` inside `#if 0`) print `6` where the hosts print `7`; `out/p6.c` prints `8`, hosts `9`
(all `o0`, the same at -O1/-O2).

## Root cause
Pass: none (preprocessor, source/frontend/tccpp.c).
- `parse_line_comment` (1794-1817) stops only at `\n` (and a `\` splice), so a lone CR does not end a `//` comment.
- `next_nomacro_raw` (6533-6535): `case '\r': p++; goto redo_no_start;` skips it as white space, no `line_num++`.
- `preprocess_skip` (2160-2162): `case '\r': p++; continue;` likewise in a skipped group.
- `parse_pp_string` (2115-2127): after `\r` not followed by `\n` it adds the CR and continues the string
  (`goto redo`) instead of taking the `add_lf` path.

Missing condition: a CR not followed by LF must end the line like `\n` (count `file->line_num`, end a `//` comment,
a directive and an unterminated skipped string).

## Regression lock
none

## Likely fix
Normalise line ends when a buffer is filled (lone `\r` -> `\n`, `\r\n` -> `\n`), or make every CR branch of the
lexer (the four places above plus `handle_stray_noerror` 1735-1740) treat a lone `\r` as `\n`.

**Fix complexity:** M
