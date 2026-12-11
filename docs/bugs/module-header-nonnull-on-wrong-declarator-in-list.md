# -fmodule-header puts a function's __nonnull__ on the last declarator of a list (a variable) and drops it from the function

**Status:** open · **Severity:** wrong generated C header · **Found:** 2026-12-10 (review of yasc_export_piece) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For `int q1(const char *s), q2;` yasc_piece_declared gives the one name `q1` (a function name wins over
the last name), so yasc_export_piece believes the piece declares one name and appends
`__attribute__((__nonnull__(1)))` at the end of the whole declaration, i.e. on `q2`.

## Reproducer
out/b1_header_probe.yc, `armv8m-tcc -c -fmodule-dir=ifc -fmodule-header=inc b1_header_probe.yc` (the judge
does not run -fmodule-header, so no judge verdict). inc/b1.h gets
```
extern int q1(const char * s), q2 __attribute__((__nonnull__(1)));
```
gcc -fsyntax-only: `warning: 'nonnull' attribute only applies to function types` (an error under -Werror);
`int q5(const char *s), *q6;` the same on `*q6`. `int v1, q4(const char *s);` is right only by luck of order.
`int f6(char *p, char *q), f7(char *r);` (out/h/a1.yc) gives `f6(char const * p, char const * q), f7(char const * r) __attribute__((__nonnull__(1)))`: f7 gets the nonnull and f6 none. (Inference, not tried: an umbrella's name list naming `q2` finds no piece, since yasc_piece_declared records only `q1`.)

## Root cause
module.c: yasc_export_piece lines 4927-4938 use `!strchr(names.data, ',')` as "one declarator", but
yasc_piece_declared (4202-4214) records only `fn ? fn : last`, never both a function and a later variable,
so a declarator list is not recognised as one.

## Regression lock
none.

## Likely fix
Missing condition: a list of declarators is detected as one (count top-level ',' outside parentheses) before the attribute is placed; skip the nonnull (or place it after the right declarator), and let yasc_piece_declared list every declared name.

**Fix complexity:** M
