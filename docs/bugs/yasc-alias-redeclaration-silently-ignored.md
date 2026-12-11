# A second `alias` of a name with another meaning is accepted and ignored

**Status:** open · **Severity:** missing diagnostic (contradictory declaration accepted, the later one has no effect) · **Found:** 2026-12-08 (Sonnet review of `yasc_alias_decl`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

**Fix complexity:** S

## Summary
Redeclaring a token alias with the same target but another argument order keeps the first order. An `alias` of an already defined function is ignored too. Neither is diagnosed.
These programs should be rejected: the judge's "o0" compares with the output the source appears to ask for, not with a host compiler.

## Reproducer
`out/dup.c`, -O0 prints `-7 -7` (second declaration ignored):

```c
#pragma yasc
#include <stdio.h>
__attribute__((noinline)) int sub(int a, int b) { return a - b; }
alias int f(int a, int b) = sub(a, b);
__attribute__((noinline)) int r1(int a) { return f(a, 10); }
alias int f(int a, int b) = sub(b, a);
__attribute__((noinline)) int r2(int a) { return f(a, 10); }
int main(void) { int x = r1(3); int y = r2(3); printf("%d %d\n", x, y); return 0; }
```

`out/dupself.c`: `int f(int a){return a+1;}` and `g` returning `a+2` are defined, then `alias int f(int a) = g;`. `f(2)` gives 3, with no error.

| program | tcc -O0 | tcc -O1 | wanted |
|---|---|---|---|
| dup.c | `-7 -7` | `-7 -7` | compile error |
| dupself.c | `3` | `3` | compile error |

## Root cause
Front end. `source/frontend/gen/decl/module.c:yasc_tok_alias_add` (line 1591) compares only the target, not the map or casts. `yasc_alias_decl` never checks whether `v` is already declared or defined (nothing between lines 2862 and 2912).

Missing condition: a name declared by `alias` must have no earlier meaning other than an identical alias.

## Regression lock
none

## Likely fix
In yasc_tok_alias_add compare nparams and map too. In yasc_alias_decl reject `v` if it already names a function that is not the same alias.

## Second way


**Status:** open · **Severity:** correctness (missing diagnostic, the later declaration has no effect) · **Found:** 2026-12-08 (Sonnet review of `yasc_tok_alias_add`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`yasc_tok_alias_add` compares only the target token of an existing entry. A second declaration of the same alias with
the same target but another argument list returns early: no error, and every use keeps the first mapping.
`nparams`, `map` and `cast` are not compared.

## Reproducer
`out/a2.c`. The program is contradictory and should be rejected. The `// expect:` line states the later declaration's
meaning only so that the judge can show which one was used.
```c
// expect: 7
extern int printf(const char *, ...);
static int sub(int a, int b) { return a - b; }
#pragma yasc
#pragma comment(option, "-fno-drop-unused-statics")
alias int f(int a, int b) = sub(b, a);
alias int f(int a, int b) = sub(a, b);
int main(void) { printf("%d\n", f(10, 3)); return 0; }
```
(The option avoids the separate bug `static-named-only-through-token-alias-dropped.md`.)

| program | expected | tcc |
|---|---|---|
| `out/a2.c` (`sub(b, a)` then `sub(a, b)`) | compile error | accepts, prints `-7` (the first) |
| `out/b2.c` (`= sub` then `= sub(b, a)`, `sub` static) | compile error | accepts, prints `7` (the first) |

The judge's verdict for both is `o0`; it reported no different output at -O1, -O2 or -Os.

## Root cause
`source/frontend/gen/decl/module.c`: `yasc_tok_alias_add`, lines 1591-1594. Not a pass.

**Missing condition:** a repeated alias must have the same parameter count, argument map and casts as the entry it
repeats, not only the same target.

## Regression lock
None known.

## Likely fix
In the found-entry branch, compare `nparams`, `map` (NULL or `map[0] + 1` bytes) and `cast`, and raise the existing
"already names" error on a difference. An identical repeat (other parameter names included) must stay accepted.
A plain `= target` alias of a non-static function makes no table entry (line 2909), so mixing that form with a list
needs its own check; that mix was not run.

**Fix complexity:** S
