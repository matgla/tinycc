# -Wimplicit-fallthrough: a whole I/O buffer of blanks between the fall-through comment and `case` loses the mark (false "may fall through")

**Status:** open · **Severity:** wrong diagnostic (false warning, only across a whole 8192-byte buffer of blanks) · **Found:** 2026-12-11 (Sonnet review of `handle_eob`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
After a recognised fall-through comment the preprocessor looks for the next label up to the end of the I/O buffer;
when the buffer ends first (`ft_label_after` returns -1) it arms `ft_pending`, and the refill in `handle_eob` scans
the new buffer. If that new buffer is blanks only, the rescan returns -1 again, but `handle_eob` has already cleared
`ft_pending` and only acts on `> 0`, so the `case` in the buffer after it is never marked and is reported as falling
through.

## Reproducer
`out/ft_blank_buffer_a.c` (5000 lines of 4 blanks between `/* fall through */` and `case 2:`, 25316 bytes) and
`out/ft_blank_buffer_b.c` (20000 empty lines); both `// diag: -Wimplicit-fallthrough`, no `expect-warning`:
```c
  switch (x)
  {
  case 1:
    r += 1;
    /* fall through */
    /* ... more than 8192 bytes of blank lines ... */
  case 2:
    r += 2;
    break;
  default:
    break;
  }
```
| build | ft_blank_buffer_a.c / _b.c |
|---|---|
| hosts (gcc, clang, -Wimplicit-fallthrough) | no warning |
| tcc -O0, -O1, -O2 | `9: warning: this statement may fall through` (`5010: note: here` for _a.c) |

Judge verdict `o0` for both (the warning comes from the preprocessor, so every level has it; -O1/-O2 by
verification). Controls, verdict `same`: `out/ft_blank_buffer_d.c` (a 9500-byte gap, one buffer boundary inside the
blanks) and `out/ft_blank_buffer_c.c` (gap within one buffer).

## Root cause
Pass: none (preprocessor, -Wimplicit-fallthrough comment scan).
source/frontend/tccpp.c: `fallthrough_comment` (2034-2038) arms `ft_pending` when `ft_label_after` returns -1.
`handle_eob` clears it at 1686 and rescans the new buffer at 1699 (`ft_label_after(bf->buffer, bf->buf_end, &lines)
> 0`); a -1 answer (new buffer ended before any non-blank) is ignored, and the partial-word branch at 1695 does the
same. Read from the code; consistent with the two-buffer control being clean and the three-buffer programs warning.

Missing condition: when the rescan in `handle_eob` returns -1, `ft_pending` stays armed for the next refill.

## Regression lock
none

## Likely fix
In `handle_eob`, keep the result: `r = ft_label_after(...); if (r > 0) tcc_diag_first(...); else if (r < 0 &&
bf->fd >= 0) ft_pending = 1;` (line numbers stay right: the blank buffer's newlines are counted while it is read).
The `ft_partial` branch needs the same, though a partial `case` word followed by a blank buffer is already a non-label.
Related but a different condition: ft-label-after-split-comment-at-buffer-end.md (a comment cut by the buffer end).

**Fix complexity:** S
