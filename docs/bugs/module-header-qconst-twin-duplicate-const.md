# The `const?` _Generic twin in the C header says `const char const *` for an `in` parameter

**Status:** open · **Severity:** wrong generated C header (warning) · **Found:** 2026-12-10 (review of yasc_export_piece) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`char *view fnd(char *s, const? char *t)`: the standard prototype gets the `in` const
(`char const * t`), yasc_qconst_twin then copies those tokens and puts `const` back at QPOS, so the
twin is `char * __yasc_cg_fnd(char const * s, const char const * t)` and the _Generic type is
`const char const *`.

## Reproducer
out/h/b1.yc (also out/b1_header_probe.yc), `armv8m-tcc -c -fmodule-header=inc`:
```
char * __yasc_cg_fnd(char const * s, const char const * t) __asm__("fnd");
#define fnd(s, t) _Generic((t), const char const *: __yasc_cg_fnd, default: fnd)(s, t)
```
gcc -Wall: `duplicate 'const' declaration specifier` (a -Werror build of any includer fails).

## Root cause
module.c yasc_export_piece 4833-4834 adds the `in` const for the parameter whose own `const?` was dropped
at 4712-4713; yasc_qconst_twin (3106-3111) then adds a second.

## Regression lock
none.

## Likely fix
Missing condition: the `in` const is not added to a parameter that said `const?` (or the twin removes it).

**Fix complexity:** S
