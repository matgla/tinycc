# -ffortify at -O0: a call of the program's own `sprintf` is fortified when its definition comes after the call

**Status:** open · **Severity:** correctness (miscompile) · **Found:** 2026-12-10 (Sonnet review of `chk_implicit_call`) · **Reported by:** Sonnet 5.5 (Claude Code) (program), claude-opus-5-5 (verification)

## Summary
`chk_implicit_call` leaves a `sprintf` / `vsprintf` call alone when the program defines that function itself (the
symbol exists and `st_shndx != SHN_UNDEF`). The test runs when the call is parsed, so a program that declares its own
`sprintf` and defines it later in the file still gets `__tcc_sprintf_chk` with the destination's size: the program's
function never runs, and libtcc1's check aborts for an output the program's `sprintf` would never write. The
compiler's own rule (chk.c:744, "the program's own sprintf, defined here: not the library's") is thus applied by
source order. (Strictly, C11 7.1.3 makes defining `sprintf` undefined; tcc chose to honour such a definition, and
honours it when it comes first.)

## Reproducer
`out/a.c`, judged `o0`:
```c
#include <stdio.h>
#ifdef __TINYC__
#pragma comment(option, "-ffortify")
#endif
int sprintf(char *, const char *, ...);
__attribute__((noinline)) int f(const char *fmt)
{ char buf[4]; int n = sprintf(buf, fmt, 1); return n + buf[0]; }
int main(void) { printf("%d\n", f("%d%d%d%d%d%d%d%d")); return 0; }
int sprintf(char *d, const char *f, ...) { (void)f; d[0] = 'a'; d[1] = 0; return 1; }
```

| build | output |
|---|---|
| hosts (gcc, clang) | `98` |
| tcc -O0 | `*** buffer overflow detected ***: terminated`, exit 1 |
| tcc -O1, -O2, -Os | `98` |

With the definition above `f` (`out/b.c`, judged `same`) -O0 prints `98`. Relocations of `armv8m-tcc -c`: at -O0 `f`
calls `__tcc_sprintf_chk`, at -O1 it calls `sprintf`. Why -O1 is spared is not shown; presumably the body of `f` is
compiled after the end of the unit there (inference), when the definition is known.

## Root cause
Pass: none (front end, -ffortify).
source/frontend/gen/builtin/chk.c:744-746 (`chk_implicit_call`): `if ((fsym->r & VT_SYM) && (es = elfsym(fsym)) &&
es->st_shndx != SHN_UNDEF) return 0;` sees only a definition already compiled.

Missing condition: a `sprintf`/`vsprintf` defined anywhere in the translation unit (also after the call) is not the C
library's and must not be fortified.

## Regression lock
none

## Likely fix
Decide at the end of the unit: emit the call against a private alias that resolves to `__tcc_sprintf_chk` only if no
definition of `sprintf` followed (else to the plain `sprintf`), or fortify only calls through the system header's
declaration.

**Fix complexity:** M
