# `-Wformat` checks the wrong arguments of a format function that returns a struct in memory

**Status:** open · **Severity:** diagnostics (missing and false warnings) · **Found:** 2026-12-13 (Sonnet review of `unary_funcall_body`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
For a struct returned through a hidden pointer, the hidden argument is counted in `nb_args`, and that count is what the
format checker is given as the argument's position. Every argument is seen one place late: a wrong call gets no warning,
and a correct call can get one, because the argument before the format string is taken for the format.

## Reproducer
`out/fmt_sret.c` (judge: o0; the warning is expected on the marked line, tcc -O0 gives none):

```c
// diag: -Wformat
#include <stdarg.h>
struct S { int a, b, c, d, e; };
__attribute__((format(printf, 1, 2))) struct S mk(const char *f, ...)
{
  struct S s = {0, 0, 0, 0, 0};
  return s;
}
int main(void)
{
  struct S s = mk("%d\n", 1);
  s = mk("%s\n", "x");
  s = mk("%s\n", 1); // expect-warning: format
  return s.a;
}
```

False warning, `out/fmt_sret2.c` (verifier; judge: o0, the hosts are silent):

```c
// diag: -Wformat
struct S { int a, b, c, d, e; };
__attribute__((format(printf, 2, 3))) struct S mk(const char *tag, const char *f, ...);
void g(void)
{
  struct S s = mk("%s%s", "%d\n", 1);
}
```

tcc: `6: warning: format '%s' expects argument of type 'char *', but argument 4 has type 'int'` (the tag is read as the
format). The same declaration returning `int` gives no warning.

Control `out/fmt_ctl.c` (same attribute, `int` return): the warning comes at every level (judge: same).

## Root cause
`source/frontend/gen/builtin/call.c: unary_funcall_body`, lines 2012, 2038 and 2180: `attr_format_before`,
`attr_format_arg` and `call_arg_checks_end` get `nb_args`, not `nb_args - nb_implicit_args`. `yasc_default_push`
(line 2020) does subtract. The same raw count goes to `yasc_pp_arg` (2032); not tested.

Missing condition: the argument position handed to a check must not count the hidden sret pointer.

## Regression lock
none

## Likely fix
Pass `nb_args - nb_implicit_args` to the argument checks.

**Fix complexity:** S
