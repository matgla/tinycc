# -Wimplicit-fallthrough: a comment between the fall-through comment and `case` that is cut by an I/O buffer end loses the mark (false "may fall through")

**Status:** open · **Severity:** wrong diagnostic (false warning, only at a buffer boundary) · **Found:** 2026-12-10 (diag judge, generated sweep over 8192-byte boundaries) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`fallthrough_comment` -> `ft_label_after` scans from the end of a recognised fall-through comment to the end of the
I/O buffer, skipping blanks and further comments. When the buffer ends inside the *second* comment (or between the
two characters of its `/*` / `//` / `*/`), `ft_label_after` answers 0 ("no label") instead of -1 ("buffer ended
first", which arms `ft_pending`). The mark is never set and `case` is reported as falling through. The result depends
on where the 8192-byte boundary lands, so the same text warns or not after an unrelated edit far above it.

## Reproducer
Files in DIR/out: `b1.c`, `b2.c`, `b3.c` (-Wimplicit-fallthrough, no `expect-warning`; each is a normal switch whose
fall-through comment is followed by another comment and `case 2:`; the padding comment at the top puts byte 8192 at
the spot below):
- `b1.c`: `/* fall through */\n\n  /* x */ case 2:` with the buffer ending after `/* x` (inside the comment, ft_label_after line 1997 `q + 1 >= e` returns 0)
- `b2.c`: same text, buffer ending between `*` and `/` of `*/` (same line)
- `b3.c`: `// else fall through\n  // more\n  case 2:` with the buffer ending between the two `/` of `// more` (a lone `/` is
  taken for a non-label at 2007-2008, returns 0)

| build | b1.c / b2.c / b3.c |
|---|---|
| hosts (gcc, clang, -Wimplicit-fallthrough) | no warning |
| tcc -O0, -O1, -O2, -Os | `9: warning: this statement may fall through` |

The judge gives `o0` for all three (the warning comes from the preprocessor's comment scan, so every level has it).
The result moves with the boundary (verification: the padding line of each program lengthened or shortened by d
bytes, `armv8m-tcc -Wimplicit-fallthrough -c`, count of warnings):

| d | -3 | -2 | -1 | 0 | +1 | +2 | +3 | +8 |
|---|---|---|---|---|---|---|---|---|
| b1.c | 0 | 1 | 1 | 1 | 1 | 1 | 1 | 0 |
| b2.c | 0 | 0 | 0 | 1 | 1 | 1 | 1 | 0 |
| b3.c | 1 | 1 | 1 | 1 | 0 | 0 | 0 | 0 |

b3.c at d = -1..-3 is the second shape: the buffer ends after the `//` of `// more`, ft_label_after returns -1
(ft_pending is armed), and the rescan in handle_eob (line 1699) starts at ` more`, which is not blank, so it answers 0.
The generated sweeps hit both shapes too: out/ft_a.c (lines 2400, 5102: the buffer ends inside `/* x */`) and
out/ft_c.c (line 2946: between the two `/` of `// more`; lines 9645, 16344: inside `// more`), all `o0`.

## Root cause
Pass: none (preprocessor, -Wimplicit-fallthrough comment scan).
source/frontend/tccpp.c: `ft_label_after` (1987):
- 1997-1998: `if (q + 1 >= e) return 0;` after an unterminated `/* ...` that reached the end of the buffer.
- 1993/2001: `/` as the very last byte of the buffer (`q + 1 < e` false) falls to line 2007 and breaks out as "not blank".
Both are "the buffer ended first" and must return -1. Further, the pending rescan in `handle_eob` (1699) starts at the
new buffer's first byte, which for the first case is in the middle of the comment.

Missing condition: when the scan reaches the end of the buffer inside a comment or on a lone `/`, the result must be -1 (not 0), and the resumed scan must know it is inside a comment.

## Regression lock
none

## Likely fix
Return -1 at 1998 and when `*q == '/' && q + 1 == e`; keep a flag (`ft_in_comment`, plus line/block kind) next to
`ft_pending`/`ft_partial`, and have the `handle_eob` rescan first skip to the comment end (or keep the `/` as
ft_partial).

**Fix complexity:** M
