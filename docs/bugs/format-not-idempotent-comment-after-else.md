# tcc -format: a block comment after `else` is padded on the second run (not idempotent)

**Status:** open · **Severity:** correctness (tcc -format not idempotent) · **Found:** 2026-12-11 (review of ft_sig) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
When a trailing comment `/* c2 */` ends a statement line and `else /* c3 */ stmt` follows on the same source
line, the first layout puts `else /* c3 */` on its own line with one space. Formatting that output again pads the
`/* c3 */` with spaces so that it lines up under `/* c2 */` of the line above (`else   /* c3 */`).

## Reproducer
Program: out/c4.c (`// judge: format`; the three-comment variant is out/c3.c, the same program is out/b4.c).
```c
  if (a) r++; /* c2 */ else /* c3 */ r--;
```
Judge: `hit {"format": "not idempotent", ...}`
```
once:   if (a)\n    r++; /* c2 */\n  else /* c3 */\n    r--;
twice:  if (a)\n    r++; /* c2 */\n  else   /* c3 */\n    r--;
```
The built programs print the same; only the text changes between runs.

## Root cause
Pass: none (tcc -format). source/driver/tcc_format.c: `ft_comment` (2083) records a trailing comment for
alignment (`ft_add_align`, 2093-2094) only when `ends_line` (2086) holds, and `ends_line` is taken from the
source: the next token starts a new source line. In `r++; /* c2 */ else /* c3 */ r--;` neither comment ends its
source line, so neither is recorded on the first run, but the layout puts both at the end of an output line
(`ft_sig` breaks before `else`, and its `else` PENDING frame, 1912-1917, sets `need_break` so `r--` goes to the next
line). On the second run both comments end their source lines, sit on adjacent output lines, and
`ft_align_comments` (2146) pads `/* c3 */` under `/* c2 */`. Shown by tcc -format runs: with `else /* c3 */` and
`r--;` on separate source lines the first output is the same as above (c2 is still not recorded), and the third run
equals the second (the second output is the fixed point).
Missing condition: whether a trailing comment ends its line must be decided on the output layout (the next
significant token will start a new output line), not on the source line breaks.

## Regression lock
none

## Likely fix
In `ft_comment`, also record the align entry when the comment will end its output line: the next significant token
gets a forced break (`need_break`, a pending `else`/`do`/control frame, or the break `ft_sig` makes before `else`).
That needs the decision deferred to the next token's layout (e.g. record the entry tentatively and drop it in
`ft_sig` when the next token is written on the same output line).

**Fix complexity:** S
