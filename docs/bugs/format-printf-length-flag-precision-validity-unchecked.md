# -Wformat accepts printf length modifiers, flags and precision that the conversion does not take

**Status:** open · **Severity:** correctness (missing diagnostic) · **Found:** 2026-12-11 (Sonnet review of `fmt_directive`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
fmt_directive skips the flags, width, precision and length modifier of a printf directive without asking whether the
conversion allows them. gcc -Wformat warns on `%hs`, `%hf`, `%lp`, `%llc`, `%#s`, `%+s`, `%0p`, `%.c`, `%.p`, `%--d`,
`%0-d`, `% +d`; tcc says nothing.

## Reproducer
out/a1.c (`// diag: -Wformat`, `myp` is `format(printf,1,2)`); every line has the right argument type:
```c
r += myp("%hs", s);  r += myp("%hf", d);  r += myp("%lp", p);  r += myp("%llc", i);
r += myp("%#s", s);  r += myp("%+s", s);  r += myp("%0p", p);
r += myp("%.c", i);  r += myp("%.p", p);
r += myp("%--d", i); r += myp("%0-d", i); r += myp("% +d", i);
```
| compiler | result |
|---|---|
| gcc -m32 -Wformat | 13 warnings, 12 of them about the modifier/flag/precision (lines 8-10, 12-20: "use of 'h' length modifier with 's' type character has either no effect or undefined behavior", "'#' flag used with '%s'", "precision used with '%c'", "repeated '-' flag", "'0' flag ignored with '-' flag", ...) |
| tcc -O0..-Os | none (only `%Ld`, line 11, is reported, as a type mismatch) |

Judge verdict `o0`.

## Root cause
Pass: none (front end, -Wformat). source/frontend/gen/expr/attr_checks.c fmt_directive l.820-843 (flags, width, precision) and l.854-880 (length
modifier) only advance `p`; l.886 fmt_conv_class gives the class but nothing relates the class to the flags (`lm`)
collected. The strftime path has such a table (strftime_convs, l.614, checked at l.657-662), printf and scanf have none.

Missing condition: a length modifier, flag or precision seen in a printf directive must be one the conversion character accepts (and flags must not repeat or contradict).

## Regression lock
none.

## Likely fix
A per-conversion table of allowed length modifiers, flags and precision as for strftime; check after l.886.

**Fix complexity:** M
