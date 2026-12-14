# tcc -format copies a `tcc-format on` comment (and the rest of its line) twice when it shares a line with the off region's last token

**Status:** open · **Severity:** correctness (tcc -format refuses a valid file: token check fails) · **Found:** 2026-12-10 (Sonnet review of `ft_mark_verbatim`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
In a `tcc-format off` region, `ft_mark_verbatim` marks the tokens after the `off` comment's line verbatim (2) up to,
not including, the `on` comment. The layout loop copies every source line from the first to the last verbatim token
whole (`ft_copy_lines`), so when the `on` comment sits on the same line as the region's last token, that comment and
every token after it on the line are copied verbatim and then laid out a second time. The token check catches it and
`tcc -format` refuses the file, calling it its own bug.

## Reproducer
```c
// tcc-format off
int y = 2; /* tcc-format on */
```

| input | tcc -format |
|---|---|
| the two lines above | `error: tcc -format would change the tokens: file left as it is (a bug in tcc -format)`, rc 1 |
| same, `/* tcc-format on */` on its own line | rc 0, file unchanged |
| out/c1.c (`/* tcc-format off */ int y = 2 ; /* tcc-format on */ int z = 3;` on one line) | first run rc 0 (moves `int y = 2; /* tcc-format on */` to the next line); the second run on that output fails the token check (judge: "not idempotent") |
| out/c3.c (`int t = 1 ;  /* tcc-format on */ int s = 2 ; printf(...);` inside an off region) | token check fails (judge: hit) |
| out/b2.c (all of the above in one file) | token check fails (judge: hit) |

Formatter only: no -O level involved.

## Root cause
Pass: none (tcc -format). source/driver/tcc_format.c:`ft_mark_verbatim`, lines 849-857: the scan breaks at the `on`
comment without marking it, and marks only tokens with `line > from`. The layout loop in `tcc_format` (lines 2863-2876)
calls `ft_copy_lines(st, t->line, ft_tok_end_line(st, e))` for the run of verbatim-2 tokens, copying the whole last line,
including the `on` comment and anything after it, which the loop then emits again through `ft_comment` and the normal
layout. Missing condition: the off region may not end inside a line that is copied whole; the `on` comment (and the rest
of its line) must not be both copied and laid out.

## Regression lock
none

## Likely fix
In `ft_mark_verbatim`, when the `on` comment at k starts on the line `ft_tok_end_line(st, k - 1)` of the last verbatim
token, mark it and the remaining tokens of that line verbatim 2 as well (the region ends with that line), or have the
layout loop copy only up to the column where the `on` comment starts.

**Fix complexity:** S
